/* Журнал платы, доступный без кабеля.
 *
 * ЗАЧЕМ. Всё, что плата рассказывает о себе, — почему не подключилась, какую
 * точку выбрала, отчего не ожил привод, — уходило в UART. Чтобы это прочесть,
 * нужен провод и монитор, то есть ровно то, ради избавления от чего плату и
 * ставят. Морда при этом показывает «привод: dead» и молчит о причине.
 *
 * КАК. esp_log_set_vprintf подменяет вывод журнала: строка идёт и в UART, как
 * прежде, и в кольцо в памяти. Кольцо отдаётся по /api/wifi-соседу /api/log.
 *
 * ЧЕГО ЗДЕСЬ НЕТ. printf мимо журнала (приветствия при старте, ответы консоли)
 * не перехватывается: подменяется именно вывод ESP_LOGx, а не поток stdout.
 * Ловить stdout целиком пришлось бы через подмену файлового потока, и ради
 * трёх строк приветствия это не стоит риска — важное идёт через журнал.
 *
 * ЖУРНАЛ ПРОШЛОЙ ЗАГРУЗКИ (03.11.2026). Плата пропадала из сети, и после
 * перезагрузки руками журнал начинался заново — причина пропадала вместе с
 * ним. Кольцо лежит в памяти без обнуления при старте (__NOINIT_ATTR): сброс
 * программой, паника и сторож её не трогают, теряется она только с питанием.
 * При старте прошлое кольцо (если метка цела) переносится в кучу и отдаётся
 * по /api/log?prev=1.
 *
 * СЕКРЕТ В ЖУРНАЛ НЕ ПОПАДАЕТ. При первом запуске он печатается один раз с
 * пометкой «запишите», и это единственное место, где его видно. Строки от
 * этого тега в кольцо не кладутся: журнал отдаётся по сети, и класть туда то,
 * что даёт доступ к самой плате, нельзя. В UART он по-прежнему выводится.
 */
#include "sdkconfig.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

#include "eslog.h"

/* Восемь килобайт: примерно сотня строк журнала, чего хватает и на разбор
   подключения, и на историю разрывов. Больше — уже расточительно для памяти,
   которой на плате около двухсот килобайт свободной. */
#define RING 8192
#define PREV_MAX 4095           /* хвост прошлой загрузки: см. eslog_start */

/* После включения питания здесь мусор: целость — по метке и по at. */
#define MAGIC 0xC0B01065u
static __NOINIT_ATTR struct {
    uint32_t magic;
    uint32_t at;           /* куда писать следующий байт */
    uint32_t wrapped;      /* кольцо уже обернулось хоть раз */
    char     ring[RING];
} L;
#define ring    L.ring
#define at      L.at
#define wrapped L.wrapped
static vprintf_like_t next; /* прежний вывод: UART */
/* Кольцо пишут все задачи разом (17.11.2026): без замка две строки из разных
 * задач перемешивались, а гонка на at (++at == RING) могла проскочить RING и
 * писать за кольцо. Под замком — только копия строки, до 256 байт. */
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static char  *prev;         /* журнал прошлой загрузки, по порядку */
static size_t prev_len;

/* Тег, чьи строки в кольцо не попадают: там печатается секрет платы. */
static const char *HIDDEN = "secret:";

/* Цвет по дороге выбрасывается.
 *
 * ESP-IDF красит уровни журнала управляющими последовательностями вида
 * ESC[0;32m. В терминале это цвет, в морде — мусор посреди текста, а в кольце
 * ещё и место: по десятку байт на строку, то есть примерно каждый десятый
 * байт памяти под журнал. В UART цвет остаётся: туда строка уходит
 * нетронутой. */
static void put(const char *s, size_t n)
{
    size_t i;
    int esc = 0;

    for (i = 0; i < n; i++) {
        char c = s[i];

        if (esc) {                      /* последовательность идёт до буквы */
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) esc = 0;
            continue;
        }
        if (c == 0x1B) { esc = 1; continue; }

        ring[at] = c;
        if (++at == RING) { at = 0; wrapped = 1; }
    }
}

static int hook(const char *fmt, va_list ap)
{
    char line[256];
    va_list copy;
    int n;

    va_copy(copy, ap);
    n = vsnprintf(line, sizeof line, fmt, copy);
    va_end(copy);

    if (n > 0) {
        size_t len = (size_t)n < sizeof line ? (size_t)n : sizeof line - 1;
        /* Тег стоит после «W (1234) », поэтому ищем по всей строке, а не с
           начала: формат журнала задаёт ESP-IDF, и подстраиваться под его
           разметку надёжнее по подстроке. */
        if (!strstr(line, HIDDEN)) {
            portENTER_CRITICAL(&mux);
            put(line, len);
            portEXIT_CRITICAL(&mux);
        }
    }
    return next ? next(fmt, ap) : 0;
}

/* Хвост кольца по порядку: последние take байт. */
static void tail(char *out, size_t take)
{
    size_t start = (at + RING - take) % RING;
    if (start + take <= RING) {
        memcpy(out, ring + start, take);
    } else {
        size_t first = RING - start;
        memcpy(out, ring + start, first);
        memcpy(out + first, ring, take - first);
    }
}

void eslog_start(void)
{
    if (L.magic == MAGIC && at < RING && wrapped <= 1) {
        /* Только хвост, который отдаётся по сети (/api/log?prev=1: ответ не
         * больше общего буфера сервера, 4 КБ): прежде в куче до конца работы
         * лежали все 8 КБ, и половину из них отдать было нельзя (17.11.2026). */
        size_t have = wrapped ? RING : at;
        if (have > PREV_MAX) have = PREV_MAX;
        prev = have ? malloc(have) : NULL;
        if (prev) { tail(prev, have); prev_len = have; }
    }
    L.magic = MAGIC; at = 0; wrapped = 0;
    next = esp_log_set_vprintf(hook);
}

int eslog_prev_text(char *out, size_t max)
{
    size_t take;

    if (!max) return -1;
    take = prev_len < max - 1 ? prev_len : max - 1;
    /* тоже хвост: конец прошлой загрузки — самое нужное */
    if (take) memcpy(out, prev + prev_len - take, take);
    out[take] = 0;
    return (int)take;
}

int eslog_text(char *out, size_t max)
{
    size_t have, take;

    if (!max) return -1;
    /* Отдаём ХВОСТ: когда места меньше, чем накопилось, интересны последние
       строки, а не первые. */
    portENTER_CRITICAL(&mux);
    have = wrapped ? RING : at;
    take = have < max - 1 ? have : max - 1;
    tail(out, take);
    portEXIT_CRITICAL(&mux);
    out[take] = 0;
    return (int)take;
}
