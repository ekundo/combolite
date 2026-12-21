/* Сервер HTTP: API секторов и статика. Оговорки — в http.h. */

#include "http.h"
#include "sd_put.h"
#include "serve.h"
#include "srvwd.h"
#include "soft.h"
#include "dav.h"

#include "ota.h"
#include "roam.h"
#include "ata.h"
#include "board.h"
#include "font866.h"
#include "fpga.h"
#include "auth.h"
#include "jtag.h"
#include "xvc.h"
#include "hangwd.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <strings.h>       /* strncasecmp */
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>

#define HDR_MAX   2048
#define PATH_MAX_ 256
#define CHUNK     512

/* Кусок отдачи файла — НЕ 512, а весь общий буфер сервера (serve.h).
 *
 * Морда это 211 КБ, и по 512 байт она уезжала 12 секунд: 15 КБ/с, то есть
 * около тридцати посылок в секунду. Столько же, сколько даёт задержанное
 * подтверждение TCP: приёмник ждёт второй сегмент, отправитель ждёт ACK, и на
 * каждый кусок уходит около 33 мс. Сеть тут ни при чём — заголовок приходит за
 * 0,1 с, а мелкий файл отдаётся мгновенно.
 *
 * 4 КБ это почти три сегмента по 1440, так что ждать нечего и некому. Буфер
 * не на стеке: у главной задачи на плате всего 8 КБ стека. Это общий буфер
 * сервера (17.11.2026, как rev4 32a93f2): сервер однопоточный — srv_run
 * обходит сокеты по очереди в одном цикле, — и два ответа разом не собираются. */
#define FILE_CHUNK SRV_BUF

/* Всё, что ниже собирается в srv_buf, обязано в него влезать. */
typedef char srv_buf_fits[PAL_LOG_BYTES <= SRV_BUF &&
                          24 * sizeof(combo_net_t) <= SRV_BUF ? 1 : -1];

char http_www_tag[17];
/* If-None-Match текущего запроса (сервер однопоточный, см. serve.c). */
static char req_inm[48];

/* Большое тело — только при запасе памяти (17.11.2026, как rev4 cde68e0).
 * Тело читается целиком до проверки подписи, и 32 КБ (предел) из внутренней
 * кучи оставили бы Wi-Fi почти ничего. На rev5 оно берётся из PSRAM
 * (big_alloc), и тогда запас — там; без PSRAM (rev4) — 12 КБ внутренней
 * кучи сверх тела. Тела до 4 КБ (секторы, части по 2 КБ у combo.py) — как
 * раньше. */
/* big_alloc — и для ответов, которые собираются целиком (секторы и обход меток
 * до 32 КБ, звук зеркала ~10 КБ, текстовый экран 4 КБ, кадр): на rev5 — из
 * PSRAM. Обычный malloc до 16 КБ берёт сперва внутреннюю кучу
 * (SPIRAM_MALLOC_ALWAYSINTERNAL), и зеркало экрана, спрашивающее звук много раз
 * в секунду, дробило бы её под Wi-Fi. Сеть копирует отправляемое к себе, ей
 * PSRAM не мешает. */
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define BODY_SMALL 4096
#define BODY_KEEP  (12 * 1024)
static void *big_alloc(size_t n)
{
    return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
}
static int body_fits(long n)
{
    return n <= BODY_SMALL ||
           heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) >= (size_t)n ||
           heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) >= (size_t)n + BODY_KEEP;
}
#else
static void *big_alloc(size_t n) { return malloc(n); }
static int body_fits(long n) { (void)n; return 1; }
#endif

/* Повторов при отъёме шины — как в net.c и по той же причине. */
#define PREEMPT_TRIES 3

/* ------------------------------------------------------------- мелочи сокета */

/* Срок на один вызов приёма (17.12.2026). SO_RCVTIMEO (serve.c) -- 5 с на каждый
 * recv, и клиент, присылающий по байту раз в 4 с, держал бы однопоточный сервер
 * часами: порт принимает, ответа нет. Куски тела -- до 32 КБ (части заливок,
 * сектора), минуты на них не нужны. Образ OTA читается кусками по вызову на
 * кусок, так что общий срок OTA это не ограничивает. */
#define RD_MAX_S 60
static uint32_t now_s(void);

static int rd_all(int s, void *buf, size_t n)
{
    uint8_t *p = buf;
    uint32_t t0 = now_s();
    while (n) {
        ssize_t k;
        if ((uint32_t)(now_s() - t0) > RD_MAX_S) return -1;
        k = recv(s, p, n, 0);
        if (k == 0) return -1;
        if (k < 0) { if (errno == EINTR) continue; return -1; }
        hangwd_progress();
        srvwd_beat();
        p += k; n -= (size_t)k;
    }
    return 0;
}

/* Срок на один ответ (17.11.2026, как rev4 419e0c5). SO_SNDTIMEO (serve.c)
 * ловит только полную остановку: клиент, который берёт по сегменту в несколько
 * секунд, держал бы однопоточный сервер сколько угодно, и все прочие ждали бы.
 * Отсчёт — от начала ответа (say). */
#define RESP_MAX_S 60
static uint32_t resp_t0;
static uint32_t now_s(void);

static int wr_all(int s, const void *buf, size_t n)
{
    const uint8_t *p = buf;
    while (n) {
        ssize_t k;
        if ((uint32_t)(now_s() - resp_t0) > RESP_MAX_S) k = -1;
        else k = send(s, p, n, 0);
        if (k > 0) srvwd_beat();
        if (k < 0) {
            if (errno == EINTR) continue;
            /* Недосланное бросить, а не досылать минутами после close:
             * нулевой linger — см. close_now в serve.c. */
            struct linger lg = { 1, 0 };
            setsockopt(s, SOL_SOCKET, SO_LINGER, &lg, sizeof lg);
            return -1;
        }
        hangwd_progress();
        p += k; n -= (size_t)k;
    }
    return 0;
}

/* Отправка файла len байт из f. Чтение с SD (около 6 мс на 4 КБ под нагрузкой Wi-Fi)
 * шло между отправками, сокет простаивал: 427 против 939 КБ/с из ОЗУ. Большой файл
 * (>= PF_MIN) читает отдельная задача на шаг вперёд (кольцо из четырёх буферов в
 * PSRAM), эта задача отправляет: 616-673 КБ/с. Стек задачи 6 КБ внутренней кучи
 * живёт только на время передачи, одновременно такая одна (сервер однопоточный).
 * pad: недочитанное дополнить 0xE5 (длина уже объявлена); иначе вернуть -1. */
#define PF_MIN (24 * 1024)
#define PF_CK 8192
#ifndef PF_CORE
#define PF_CORE tskNO_AFFINITY      /* ядро задачи чтения: 0, 1 или любое */
#endif
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
typedef struct { FILE *f; uint8_t *buf[4]; size_t len[4]; long left; int short_read;
                 SemaphoreHandle_t full, empty, done; volatile int abort; } pf_t;
static void pf_reader(void *a)
{
    pf_t *p = a;
    for (int i = 0; p->left > 0; i = (i + 1) & 3) {
        xSemaphoreTake(p->empty, portMAX_DELAY);
        if (p->abort) break;
        size_t k = p->left < PF_CK ? (size_t)p->left : PF_CK;
        size_t got = fread(p->buf[i], 1, k, p->f);
        if (got < k) { memset(p->buf[i] + got, 0xE5, k - got); p->short_read = 1; }
        p->len[i] = k; p->left -= (long)k;
        xSemaphoreGive(p->full);
    }
    xSemaphoreGive(p->done);
    vTaskDelete(NULL);
}
#endif

static int send_file(int s, FILE *f, long len, int pad)
{
    uint8_t *b;
#ifdef ESP_PLATFORM
    if (len >= PF_MIN) {
        pf_t *p = calloc(1, sizeof *p);
        int ok = p != NULL;
        if (ok) {
            p->f = f; p->left = len;
            p->full = xSemaphoreCreateCounting(4, 0);
            p->empty = xSemaphoreCreateCounting(4, 4);
            p->done = xSemaphoreCreateBinary();
            for (int i = 0; i < 4; i++)
                if (!(p->buf[i] = heap_caps_malloc(PF_CK, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))) ok = 0;
            if (!p->full || !p->empty || !p->done) ok = 0;
        }
        if (ok && xTaskCreatePinnedToCore(pf_reader, "pfrd", 6144, p, 5, NULL, PF_CORE) == pdPASS) {
            int rc = 0;
            for (long left = len; left > 0 && rc == 0; ) {
                int i = (int)((len - left) / PF_CK) & 3;
                xSemaphoreTake(p->full, portMAX_DELAY);
                if (wr_all(s, p->buf[i], p->len[i]) < 0) rc = -1;
                left -= (long)p->len[i];
                xSemaphoreGive(p->empty);
            }
            p->abort = 1; xSemaphoreGive(p->empty);
            xSemaphoreTake(p->done, portMAX_DELAY);
            if (p->short_read && !pad) rc = -1;
            for (int i = 0; i < 4; i++) free(p->buf[i]);
            vSemaphoreDelete(p->full); vSemaphoreDelete(p->empty); vSemaphoreDelete(p->done);
            free(p);
            return rc;
        }
        if (p) {
            for (int i = 0; i < 4; i++) free(p->buf[i]);
            if (p->full) vSemaphoreDelete(p->full);
            if (p->empty) vSemaphoreDelete(p->empty);
            if (p->done) vSemaphoreDelete(p->done);
            free(p);
        }
        /* нет памяти или задачи: обычным путём ниже */
    }
#endif
    b = srv_buf;
    while (len > 0) {
        size_t k = len > SRV_BUF ? SRV_BUF : (size_t)len, got = fread(b, 1, k, f);
        if (got < k) {
            if (!pad) return -1;
            memset(b + got, 0xE5, k - got);
        }
        if (wr_all(s, b, k) < 0) return -1;
        len -= (long)k;
    }
    return 0;
}

/* keep — оставляем ли соединение открытым. Заявленное в заголовке должно
 * совпадать с тем, что мы сделаем на самом деле, иначе клиент будет ждать
 * следующий ответ в сокете, который мы закрыли. */
static int say(int s, int keep, int code, const char *reason, const char *type,
               long len, const char *extra)
{
    char h[256];
    int n;

    resp_t0 = now_s();
    n = snprintf(h, sizeof h,
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: %s\r\n"
                     "Content-Length: %ld\r\n"
                     "Connection: %s\r\n"
                     "%s"
                     "\r\n",
                     code, reason, type, len, keep ? "keep-alive" : "close",
                     extra ? extra : "");
    if (n < 0) return -1;
    if (n >= (int)sizeof h) n = (int)sizeof h - 1;     /* не читать за буфером */
    return wr_all(s, h, (size_t)n);
}

static void fail_hdr(int s, int keep, int code, const char *reason,
                     const char *msg, const char *extra)
{
    char body[192];
    int n = snprintf(body, sizeof body, "{\"error\":\"%s\"}\n", msg);
    if (say(s, keep, code, reason, "application/json", n, extra) == 0)
        wr_all(s, body, (size_t)n);
}

#define fail(s, keep, code, reason, msg) fail_hdr(s, keep, code, reason, msg, 0)

/* --------------------------------------------------------------- пропуск */

/* Значение заголовка по имени, без учёта регистра. Возвращает out или ноль. */
static const char *hdr_val(const char *hdr, const char *end, const char *name,
                           char *out, size_t max)
{
    size_t nlen = strlen(name);
    const char *p;

    for (p = hdr; p + nlen < end; p++) {
        const char *v;
        size_t i = 0;
        if (p != hdr && p[-1] != '\n') continue;      /* только начало строки */
        if (strncasecmp(p, name, nlen) || p[nlen] != ':') continue;
        v = p + nlen + 1;
        while (*v == ' ' || *v == '\t') v++;
        while (v[i] && v[i] != '\r' && v[i] != '\n' && i < max - 1) { out[i] = v[i]; i++; }
        out[i] = '\0';
        return out;
    }
    return 0;
}

/* Разрешение записи: до какого момента оно действует.
 *
 * Статик, а не поле настройки: сервер в процессе один и цикл у него один, а
 * настройка приходит как const. Заводить ради этого ещё один изменяемый
 * объект и протаскивать его сквозь все обработчики — дороже пользы. */
static uint32_t unlock_until;

/* Часы те же, что у цикла обслуживания: монотонные, без привязки к дате. */
static uint32_t now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec;
}

/* 1 — писать можно. Сравнение вычитанием: часы заворачиваются на 49 сутках. */
static int writable(const http_cfg_t *cfg)
{
    if (cfg->read_only) return 0;
    if (!cfg->write_window_s) return 1;          /* окна не требуется */
    return (int32_t)(now_s() - unlock_until) < 0;
}

/* Дочитать и выбросить остаток тела.
 *
 * ЗАЧЕМ. Закрыть сокет, в приёмном буфере которого лежат непрочитанные данные,
 * значит послать RST вместо FIN — а RST затирает уже отправленный ответ, и
 * клиент вместо внятного кода ошибки видит обрыв связи. Поэтому при любом
 * отказе на запрос с телом тело надо сперва дочитать.
 *
 * Ограничение сверху есть: дочитывать мегабайты ради вежливости незачем, такое
 * соединение проще закрыть. Возвращает 0, если можно продолжать. */
#define DRAIN_MAX 1048576L

static int drain(int s, long n, const uint8_t *pre, size_t pre_len)
{
    uint8_t junk[CHUNK];

    (void)pre;                 /* сам кусок не нужен — важно лишь, сколько его */
    if (n < 0 || n > DRAIN_MAX) return -1;
    if ((long)pre_len >= n) return 0;
    n -= (long)pre_len;
    while (n > 0) {
        size_t k = (size_t)(n < (long)sizeof junk ? n : (long)sizeof junk);
        if (rd_all(s, junk, k) < 0) return -1;
        n -= (long)k;
    }
    return 0;
}

/* ------------------------------------------------------------------- диск */

static int one_sector(int write, uint32_t lba, uint8_t *buf)
{
    int rc = ATA_OK, t;
    for (t = 0; t < PREEMPT_TRIES; t++) {
        rc = write ? ata_write(lba, buf) : ata_read(lba, buf);
        if (rc != ATA_E_PREEMPT) return rc;
    }
    return rc;
}

/* Чтение пачкой с повтором по отъёму. Повторяем ИМЕННО кусок, а не весь заказ:
 * иначе отъём на последнем куске заставил бы перечитывать всё сначала. */
static int read_span(uint32_t lba, uint32_t count, uint8_t *buf, uint32_t *at)
{
    uint32_t first = lba;
    while (count) {
        uint32_t k = count > ATA_RUN ? ATA_RUN : count, done = 0;
        int rc = ATA_OK, t;
        for (t = 0; t < PREEMPT_TRIES; t++) {
            rc = ata_read_run(lba, k, buf, &done);
            if (rc != ATA_E_PREEMPT) break;
        }
        if (rc != ATA_OK) {
            if (at) *at = lba + done;       /* именно этот сектор и не дался */
            return rc;
        }
        lba += k; count -= k; buf += (size_t)k * ATA_SECTOR;
    }
    if (at) *at = first;
    return ATA_OK;
}

/* --------------------------------------------------------------- статика */

static const char *mime(const char *path)
{
    const char *d = strrchr(path, '.');
    if (!d) return "application/octet-stream";
    if (!strcmp(d, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(d, ".css"))  return "text/css; charset=utf-8";
    if (!strcmp(d, ".js"))   return "application/javascript; charset=utf-8";
    /* Модуль с чужим типом браузер выполнять откажется, а морда без него
     * не поднимется вовсе. */
    if (!strcmp(d, ".mjs"))  return "application/javascript; charset=utf-8";
    if (!strcmp(d, ".json")) return "application/json";
    if (!strcmp(d, ".svg"))  return "image/svg+xml";
    if (!strcmp(d, ".png"))  return "image/png";
    if (!strcmp(d, ".ico"))  return "image/x-icon";
    if (!strcmp(d, ".woff2"))return "font/woff2";
    if (!strcmp(d, ".woff")) return "font/woff";
    if (!strcmp(d, ".txt"))  return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

/* Путь приходит снаружи, поэтому проверяется, а не чинится. Любая точка-точка,
 * обратная косая или управляющий знак — отказ целиком: чинить такие пути
 * значит соревноваться с тем, кто их придумывает. */
static int path_ok(const char *p)
{
    size_t i;
    if (p[0] != '/') return 0;
    for (i = 0; p[i]; i++) {
        unsigned char c = (unsigned char)p[i];
        if (c < 0x20 || c == 0x7F) return 0;
        if (c == '\\') return 0;
        if (c == '.' && p[i + 1] == '.') return 0;
    }
    return i < PATH_MAX_ - 32;
}

static const char *const UI_PAGE[UI_COUNT] = { "/win.html", "/nc.html", "/win.html" };

static int ui_now(const http_cfg_t *cfg)
{
    int ui = cfg->ui_get ? cfg->ui_get() : UI_DEFAULT;
    return ui == UI_NC || ui == UI_WIN ? ui : UI_DEFAULT;
}

static void serve_file(int s, int keep, const http_cfg_t *cfg, const char *path)
{
    char full[PATH_MAX_ + 64];
    FILE *f;
    long len;

    if (!path_ok(path)) { fail(s, keep, 400, "Bad Request", "bad path"); return; }
    /* /m — мобильная морда (www/m.html): короткий адрес, чтобы набрать его
     * на телефоне. Выбор морды по «/» ее не касается: телефон туда уводит
     * сама страница (узкий экран), а компьютер остается на своей. */
    snprintf(full, sizeof full, "%s%s", cfg->root,
             strcmp(path, "/") == 0 ? UI_PAGE[ui_now(cfg)] : strcmp(path, "/m") == 0 ? "/m.html" : path);

    f = fopen(full, "rb");
    if (!f) { fail(s, keep, 404, "Not Found", "no such file"); return; }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);

    /* Кэш браузера (16.11.2026, из rev4-pcm 9972917). Без ETag браузер при
     * каждом открытии морды тянул все модули заново, около 300 КБ; на rev4 под
     * музыкой MP3 ESP не хватало кучи. Метка — хеш раздела www и длина файла:
     * перезаливка морды меняет хеш. У «/» еще и номер морды: файл за ним
     * выбирает настройка. no-cache — браузер спрашивает каждый раз, но ответ
     * 304 пустой. */
    if (http_www_tag[0]) {
        char et[56], extra[104];
        snprintf(et, sizeof et, "\"%s-%lx%s%d\"", http_www_tag, len,
                 strcmp(path, "/") == 0 ? "-u" : "", strcmp(path, "/") == 0 ? ui_now(cfg) : 0);
        if (req_inm[0] && strstr(req_inm, et)) {
            char h[160];
            int n = snprintf(h, sizeof h,
                             "HTTP/1.1 304 Not Modified\r\n"
                             "ETag: %s\r\n"
                             "Cache-Control: no-cache\r\n"
                             "Connection: %s\r\n\r\n",
                             et, keep ? "keep-alive" : "close");
            fclose(f);
            wr_all(s, h, (size_t)n);
            return;
        }
        snprintf(extra, sizeof extra, "ETag: %s\r\nCache-Control: no-cache\r\n", et);
        if (say(s, keep, 200, "OK", mime(full), len, extra) == 0) {
            send_file(s, f, len, 0);
        }
        fclose(f);
        return;
    }

    if (say(s, keep, 200, "OK", mime(full), len, 0) == 0) {
        send_file(s, f, len, 0);
    }
    fclose(f);
}

/* ------------------------------------------------------------------- API */

/* Опознание делается ОДИН РАЗ при старте, а сюда приходит готовое. Раньше
 * здесь стоял ata_init на каждый запрос: полный цикл IDENTIFY с захватом шины
 * на каждую загрузку страницы, да ещё и поперёк работы «Вектора». */
static const char *drive_word(void)
{
    switch (ata_drive_state()) {
    case ATA_DRIVE_RESET: return "resetting";
    case ATA_DRIVE_READY: return "ready";
    case ATA_DRIVE_DEAD:  return "dead";
    default:              return "unknown";
    }
}

/* Ответ, который целиком пишет сама плата: обзор эфира, журнал. Текстом, как
 * есть: это ответ ЧЕЛОВЕКУ, и раскладывать его по полям, чтобы морда собрала
 * обратно, незачем. Килобайта хватает обоим — журнал отдаёт хвост. */
static void api_text(int s, int keep, int (*make)(char *, size_t),
                     const char *absent)
{
    char *text = (char *)srv_buf;
    int n = make ? make(text, SRV_BUF) : -1;

    if (n >= SRV_BUF) n = SRV_BUF - 1;      /* snprintf отдаёт желаемую длину */
    if (n < 0)
        fail(s, keep, 501, "Not Implemented", absent);
    else if (say(s, keep, 200, "OK", "text/plain", n, 0) == 0)
        wr_all(s, text, (size_t)n);
}

/* Приём обновления: прошивки или статики морды.
 *
 * Отличается от всего прочего тем, что тело НЕ ПОМЕЩАЕТСЯ в память: около
 * мегабайта при сотнях килобайт свободных. Поэтому оно течёт кусками прямо в
 * раздел, а хеш считается по дороге — и подпись проверяется В КОНЦЕ, когда
 * хеш готов.
 *
 * Порядок важен: пока подпись не сошлась, ota_finish(0) забывает написанное,
 * и загрузочным остаётся прежний раздел. То есть чужой запрос может испортить
 * запасной раздел, но не может подсунуть плате свою прошивку.
 *
 * Со статикой хуже: раздел под неё один, и неудачная запись портит морду до
 * следующей попытки. Прошивка при этом цела, попытку принять есть чему —
 * потому такой обмен и допустим.
 */
static int api_ota(int s, int keep, const http_cfg_t *cfg, const char *path,
                   char *qmark, const char *method,
                   const char *hdr, const char *body, size_t body_have,
                   long body_len)
{
    uint8_t *chunk = srv_buf;
    int what = strcmp(path, "/api/ota/www") ? OTA_APP : OTA_WWW;
    sha256_t sum;
    uint8_t hash[SHA256_SIZE];
    long left = body_len;
    int ok = 1;

    int signed_ota = cfg->auth && auth_on(cfg->auth);
    uint8_t declared[SHA256_SIZE];

    if (body_len <= 0) {
        fail(s, keep, 400, "Bad Request", "empty body");
        return keep ? 0 : -1;
    }
    /* Подпись проверяется ДО записи во флеш. Она покрывает sha256 тела, а тело образа идёт потоком в мегабайты, и
     * проверка после записи оставляла плату без прошивки или без морды для любого узла сети (стирание раздела
     * www шло до проверки). Поэтому клиент объявляет хеш образа в X-Combo-Sha256 и подписывает запрос по нему;
     * здесь подпись проверяется по объявленному хешу, а в конце объявленный сверяется с посчитанным на лету. */
    if (signed_ota) {
        char dh[SHA256_SIZE * 2 + 8], n[AUTH_NONCE_HEX + 8], q[24], m[SHA256_SIZE * 2 + 8];
        const char *dv = hdr_val(hdr, body, "X-Combo-Sha256", dh, sizeof dh);
        int rc;
        if (!dv || auth_unhex(dv, SHA256_SIZE, declared) < 0) {
            if (drain(s, body_len, (const uint8_t *)body, body_have) < 0) keep = 0;
            fail(s, keep, 400, "Bad Request", "X-Combo-Sha256 header required");
            return keep ? 0 : -1;
        }
        if (qmark) *qmark = '?';        /* подпись - по пути с запросом: склеить обратно */
        rc = auth_check(cfg->auth, now_s(),
                        hdr_val(hdr, body, "X-Combo-Nonce", n, sizeof n),
                        hdr_val(hdr, body, "X-Combo-Seq", q, sizeof q),
                        hdr_val(hdr, body, "X-Combo-Mac", m, sizeof m),
                        method, path, declared, 0);
        if (qmark) *qmark = '\0';
        if (rc != AUTH_OK) {
            if (drain(s, body_len, (const uint8_t *)body, body_have) < 0) keep = 0;
            fail(s, keep, rc == AUTH_HELD ? 429 : 401,
                 rc == AUTH_HELD ? "Too Many Requests" : "Unauthorized", auth_strerror(rc));
            return keep ? 0 : -1;
        }
    }
    if (ota_begin(what, (size_t)body_len) < 0) {
        if (drain(s, body_len, (const uint8_t *)body, body_have) < 0) keep = 0;
        fail(s, keep, 501, "Not Implemented", ota_error());
        return keep ? 0 : -1;
    }

    combo_sha256_init(&sum);

    /* Хвост заголовка — это уже начало тела: читая заголовок, мы прихватили
       сколько пришло, и терять его нельзя. */
    if (body_have) {
        size_t take = body_have < (size_t)left ? body_have : (size_t)left;
        combo_sha256_update(&sum, body, take);
        if (ota_write((const uint8_t *)body, take) < 0) ok = 0;
        left -= (long)take;
    }
    while (left > 0) {
        size_t want = (size_t)left < SRV_BUF ? (size_t)left : SRV_BUF;
        if (rd_all(s, chunk, want) < 0) { ok = 0; keep = 0; break; }
        combo_sha256_update(&sum, chunk, want);
        /* Читать продолжаем даже после сбоя записи: недочитанное тело оставило
           бы в сокете мусор, который следующий запрос принял бы за свой. */
        if (ok && ota_write(chunk, want) < 0) ok = 0;
        left -= (long)want;
    }
    combo_sha256_final(&sum, hash);

    /* Подпись уже проверена по объявленному хешу: теперь тело обязано дать именно его. */
    if (ok && signed_ota && !auth_same(hash, declared, SHA256_SIZE)) {
        ota_finish(0);
        fail(s, keep, 400, "Bad Request", "body does not match the signed sha256");
        return keep ? 0 : -1;
    }

    if (ota_finish(ok) < 0) {
        fail(s, keep, 500, "Internal Server Error", ota_error());
        return keep ? 0 : -1;
    }

    {
        /* Перезагрузку заказывает морда отдельным запросом, а не мы сами:
           ответ должен дойти. Оборви мы соединение перезагрузкой, человек
           увидел бы «сеть недоступна» и не понял бы, приняла плата обновление
           или нет. */
        const char *out = what == OTA_APP
            ? "{\"ok\":true,\"reboot\":\"required\"}\n"
            : "{\"ok\":true,\"reboot\":\"not needed\"}\n";
        long k = (long)strlen(out);
        if (say(s, keep, 200, "OK", "application/json", k, 0) == 0)
            wr_all(s, out, (size_t)k);
    }
    return keep ? 0 : -1;
}

/* Выдрать строковое поле из JSON: "ssid":"дом". Свой разбор, а не библиотека,
   потому что полей ровно два и оба простые; тащить сюда парсер JSON значило бы
   отвечать на вопрос, которого никто не задавал. Экранирование понимаем только
   для кавычки и обратной косой — большего в имени сети и пароле не бывает. */
static int json_str(const char *body, long len, const char *key,
                    char *out, size_t max)
{
    char pat[24];
    const char *p, *end = body + len;
    size_t at = 0;
    int k = snprintf(pat, sizeof pat, "\"%s\"", key);

    out[0] = '\0';
    if (k <= 0 || len <= 0) return -1;
    for (p = body; p + k < end; p++)
        if (!strncmp(p, pat, (size_t)k)) break;
    if (p + k >= end) return -1;

    p += k;
    while (p < end && (*p == ' ' || *p == ':')) p++;
    if (p >= end || *p != '"') return -1;
    p++;
    while (p < end && *p != '"' && at + 1 < max) {
        if (*p == '\\' && p + 1 < end) p++;
        out[at++] = *p++;
    }
    out[at] = '\0';
    return 0;
}

/* Настройка сети. Все три запроса идут БЕЗ ПОДПИСИ и только пока плата в
 * режиме настройки: секрета человек ещё не знает, а спросить его неоткуда.
 * Безопасно это ровно потому, что в этот миг плата не в сети — дотянуться до
 * неё можно лишь через её собственную точку, стоя рядом. */
static void api_setup(int s, int keep, const http_cfg_t *cfg, const char *path,
                      const char *method, const char *body, long body_len)
{
    char out[512];
    int n;

    if (!cfg->setup) {
        fail(s, keep, 404, "Not Found", "the board is not in setup mode");
        return;
    }

    if (!strcmp(path, "/api/setup") && !strcmp(method, "GET")) {
        n = snprintf(out, sizeof out, "{\"setup\":true,\"secret\":\"%s\",\"ui\":%d}\n",
                     cfg->setup_secret ? cfg->setup_secret : "", ui_now(cfg));
        if (say(s, keep, 200, "OK", "application/json", n, 0) == 0)
            wr_all(s, out, (size_t)n);
        return;
    }

    if (!strcmp(path, "/api/setup/nets") && !strcmp(method, "GET")) {
        /* в общем буфере сервера, а не статикой: нужен лишь в настройке */
        combo_net_t *nets = (combo_net_t *)(void *)srv_buf;
        int k = cfg->nets ? cfg->nets(nets, 24) : -1;
        int i;

        if (k < 0) { fail(s, keep, 503, "Service Unavailable", "scan failed"); return; }
        n = snprintf(out, sizeof out, "[");
        for (i = 0; i < k && n < (int)sizeof out - 80; i++)
            n += snprintf(out + n, sizeof out - (size_t)n,
                          "%s{\"ssid\":\"%s\",\"rssi\":%d,\"secure\":%s}",
                          i ? "," : "", nets[i].ssid, nets[i].rssi,
                          nets[i].secure ? "true" : "false");
        n += snprintf(out + n, sizeof out - (size_t)n, "]\n");
        if (say(s, keep, 200, "OK", "application/json", n, 0) == 0)
            wr_all(s, out, (size_t)n);
        return;
    }

    if (!strcmp(path, "/api/setup/join") && !strcmp(method, "POST")) {
        char ssid[33], pass[65];

        if (json_str(body, body_len, "ssid", ssid, sizeof ssid) < 0 || !ssid[0]) {
            fail(s, keep, 400, "Bad Request", "no network name given");
            return;
        }
        if (json_str(body, body_len, "pass", pass, sizeof pass) < 0) pass[0] = '\0';
        /* Морда выбирается тут же, при первой настройке: строкой с номером. */
        {
            char ui[4];
            if (json_str(body, body_len, "ui", ui, sizeof ui) == 0 && ui[0] >= '0' + UI_NC &&
                ui[0] < '0' + UI_COUNT && !ui[1] && cfg->ui_set)
                cfg->ui_set(ui[0] - '0');
        }
        if (!cfg->join || cfg->join(ssid, pass) < 0) {
            fail(s, keep, 500, "Internal Server Error", "cannot store the network");
            return;
        }
        /* Перезагрузка — не лень, а честность. Подключиться на ходу значило бы
           уронить точку, через которую с нами сейчас говорят, и человек увидел
           бы обрыв, не зная, принято ли. А так ответ уходит, и плата поднимается
           уже в новой сети. */
        n = snprintf(out, sizeof out,
                     "{\"ok\":true,\"joining\":\"%s\"}\n", ssid);
        if (say(s, keep, 200, "OK", "application/json", n, 0) == 0)
            wr_all(s, out, (size_t)n);
        ota_reboot();
        return;
    }

    fail(s, keep, 404, "Not Found", "no such setup call");
}

/* Что известно про обновление и что с ним делать.
 *
 * Три действия под одним путём: узнать, спросить заново, поставить. Все под
 * подписью — это распоряжения плате, а не сведения о ней.
 *
 * Проверка и установка идут ДОЛГО: скачать мегабайт по чужой сети — секунды и
 * десятки секунд, и всё это время сервер занят, он однопоточный. Морда об этом
 * знает и ждёт; заводить ради такого отдельную задачу и опрос состояния
 * значило бы усложнить обе стороны ради дела, которое делают раз в месяц. */
static void api_update(int s, int keep, const http_cfg_t *cfg, const char *path,
                       const char *method)
{
    char out[400];
    int n;

    if (!cfg->update) {
        fail(s, keep, 501, "Not Implemented", "this build cannot update itself");
        return;
    }

    if (!strcmp(path, "/api/update/check") && !strcmp(method, "POST")) {
        cfg->update_check();
    }
    else if (!strcmp(path, "/api/update/apply") && !strcmp(method, "POST")) {
        if (cfg->update_apply() < 0) {
            const update_state_t *u = cfg->update();
            fail(s, keep, 502, "Bad Gateway",
                 u->error[0] ? u->error : "update failed");
            return;
        }
        n = snprintf(out, sizeof out, "{\"ok\":true,\"reboot\":\"%s\"}\n",
                     cfg->update()->reboot ? "required" : "none");
        if (say(s, keep, 200, "OK", "application/json", n, 0) == 0)
            wr_all(s, out, (size_t)n);
        return;
    }
    else if (strcmp(path, "/api/update") || strcmp(method, "GET")) {
        fail(s, keep, 404, "Not Found", "no such update call");
        return;
    }

    {
        const update_state_t *u = cfg->update();
        n = snprintf(out, sizeof out,
                     "{\"checked\":%s,\"available\":%s,\"app\":%s,\"fpga\":%s,"
                     "\"version\":\"%s\",\"error\":\"%s\"}\n",
                     u->checked ? "true" : "false",
                     u->available ? "true" : "false",
                     u->app ? "true" : "false",
                     u->fpga ? "true" : "false",
                     u->version, u->error);
        if (say(s, keep, 200, "OK", "application/json", n, 0) == 0)
            wr_all(s, out, (size_t)n);
    }
}

/* Винт-папка и файлы карты (hdd_esp.c). Без карты — нет их. */
__attribute__((weak)) const char *card_root(void) { return 0; }
__attribute__((weak)) int fold_active(void) { return 0; }
__attribute__((weak)) int fold_names(int (*fn)(void *ctx, int n, const char *name), void *ctx)
{
    (void)fn; (void)ctx;
    return -1;
}
__attribute__((weak)) int fold_rescan(void) { return -1; }
__attribute__((weak)) int fold_change(int (*fn)(void *ctx), void *ctx, const char *from, const char *to, int rescan)
{
    (void)from; (void)to; (void)rescan;
    return fn(ctx);
}

static void api_info(int s, int keep, const http_cfg_t *cfg)
{
    /* 640, а не 512: два счётчика наблюдателя добавили строке под сорок байт,
     * а модель и серийник у настоящего привода длинные. Обрезанный JSON морда
     * не разберёт вовсе, и выглядело бы это как «плата не отвечает». */
    /* Ответ — в общем буфере сервера (serve.h), а не на стеке главной задачи
     * (8 КБ на весь путь от srv_run), как rev4 32a93f2. */
    enum { BODY = SRV_BUF };
    char *body = (char *)srv_buf;
    /* 1400: к здоровью платы добавилась внутренняя куча (iheap...), в
     * last_crash — адрес, задачи и трасса прошлого падения (до 208 знаков,
     * crashlog.c), в hang_info — сводка сторожа зависаний (до 1000 знаков,
     * hangwd.h), к этому crash_more (до 232 знаков), stk_low и память PSRAM/DMA
     * (18.12.2026); обрезанные сведения ломали бы весь JSON. static: сервер
     * однопоточный, как и общий буфер выше. */
    static char sys[2048];
    uint16_t cc; uint8_t ch, cs;
    int n;

    ata_chs(&cc, &ch, &cs);
    sys[0] = 0;
    if (cfg->sys && cfg->sys(sys, sizeof sys) < 0) sys[0] = 0;
    n = snprintf(body, BODY,
                 "{\"model\":\"%s\",\"serial\":\"%s\",\"sectors\":%u,"
                 "\"chs\":[%u,%u,%u],"
                 "\"sector_size\":%d,\"read_only\":%s,"
                 "\"max_count\":%d,\"scan_bytes\":%d,\"drive\":\"%s\","
                 "\"write_window\":%u,\"write_left\":%d,"
                 "\"vector_touched\":%s,\"vector_quiet\":%s,"
                 "\"rssi\":%d,\"signal_fair\":%d,\"signal_poor\":%d,"
                 "\"kvaz\":%u,\"kvaz_seen\":%u,\"kvaz_writes\":%u,"
                 "\"kvaz_std\":%u,\"kvaz_bar\":%u,\"kvaz_stk\":%u,"
                 "\"stk_unstable\":%u,\"ras_glitch\":%u,"
                 "\"stk_late\":%u,\"ras_lo_min\":%u,\"ras_hi_min\":%u,"
                 "\"rd_len_min\":%u,\"stb_after_min\":%u,"
                 "\"rd_ras_max\":%u,\"wr_ras_max\":%u,\"rd_len_max\":%u,"
                 "\"ras_to_rd_min\":%u,\"ras_to_rd_max\":%u,"
                 "\"stb_after_max\":%u,\"stb_max\":%u,"
                 "\"vid_state\":%u,\"vid_lost\":%u,"
                 "\"stb_before_min\":%u,\"stb_before_max\":%u,"
                 "%s%s\"firmware\":\"%s\",\"version\":\"%s\",\"setup\":%s,\"ui\":%d}\n",
                 cfg->model ? cfg->model : "", cfg->serial ? cfg->serial : "",
                 /* Свежий объём, а не снятая при старте копия: после сброса
                  * привод переопознаётся, и число меняется. */
                 (unsigned)(ata_sectors() ? ata_sectors() : cfg->sectors),
                 (unsigned)cc, (unsigned)ch, (unsigned)cs,
                 ATA_SECTOR,
                 cfg->read_only ? "true" : "false",
                 HTTP_MAX_COUNT, HTTP_SCAN_BYTES, drive_word(),
                 (unsigned)cfg->write_window_s,
                 /* Сколько секунд разрешение ещё действует: -1 — окна не
                  * требуется, 0 — заперто. Морда рисует по этому обратный
                  * отсчёт, чтобы «почему не пишется» не было загадкой. */
                 cfg->read_only ? 0
                 : !cfg->write_window_s ? -1
                 : (int32_t)(now_s() - unlock_until) < 0
                   ? (int)(unlock_until - now_s()) : 0,
                 /* «Вектор» трогал привод с тех пор, как спрашивали в прошлый
                  * раз, — значит его каталог мог разойтись с нашим, и морде
                  * пора перечитать. И трогает ли прямо сейчас: пока нет
                  * тишины, запись не пройдёт, и лучше сказать об этом заранее,
                  * чем отказом на середине. */
                 ata_cpu_touched() ? "true" : "false",
                 ata_cpu_quiet()   ? "true" : "false",
                 /* Сила сигнала: ноль на стенде и когда радио молчит. */
                 cfg->rssi ? cfg->rssi() : 0,
                 /* Границы, по которым МОРДА красит показатель сигнала. Отдаёт
                  * их плата, а не морда знает сама, и это не педантизм: по этим
                  * же числам плата решает, перебираться ли на другую точку
                  * (см. roam.h). Знай их морда отдельно — они разошлись бы при
                  * первой же правке порогов, и цвет начал бы врать про то, что
                  * плата собирается делать. */
                 ROAM_POOR_SOFT, ROAM_POOR,
                 /* ДИАГНОСТИКА КВАЗИДИСКА. Регистр порта 0x10 на плате только
                  * для записи, и что пишет туда MicroDOS, иначе не узнать: от
                  * этого зависит выбранная страница, стековый режим и окна
                  * Баркаря (разряды 6-7 открывают 0x8000-0x9FFF и
                  * 0xE000-0xFFFF, то есть область экрана и верхнюю память).
                  * Липкий байт важнее прочих: одиночную запись мусора в
                  * регистр по текущему значению не поймать вообще. */
                 (unsigned)ata_kvaz_diag(0),
                 (unsigned)ata_kvaz_diag(1),
                 (unsigned)ata_kvaz_diag(2),
                 /* Обращений по окнам. kvaz_bar важнее прочих: если он не ноль,
                  * плата отвечает за 0x8000-0x9FFF и 0xE000-0xFFFF, то есть за
                  * область экрана и верхнюю память, где живёт сама MicroDOS. */
                 (unsigned)ata_kvaz_diag(3),
                 (unsigned)ata_kvaz_diag(4),
                 (unsigned)ata_kvaz_diag(5),
                 /* Наблюдатель за шиной: аномалии на СТЕК и ~RAS, bus_watch.v */
                 (unsigned)ata_kvaz_diag(6),
                 (unsigned)ata_kvaz_diag(7),
                 /* Второй блок: измерения наблюдателя. Минимумы приходят от
                  * 255 вниз, и 255 читается как «ни одного законченного
                  * уровня не видели» — например, на старом битстриме. */
                 (unsigned)ata_kvaz_diag2(0),
                 (unsigned)ata_kvaz_diag2(1),
                 (unsigned)ata_kvaz_diag2(2),
                 /* БЫЛИ adr_setup_min/adr_hold_min и оказались негодными: они
                  * мерили ~ШАВВ, а защёлку 574 тактует ~ШАП, которой в ПЛИС нет
                  * вовсе. Теперь здесь минимумы по НАШИМ чтениям — длина строба
                  * и число спадов ~CAS внутри него. */
                 (unsigned)ata_kvaz_diag2(3),
                 (unsigned)ata_kvaz_diag2(4),
                 /* Сколько спадов ~RAS попало ВНУТРЬ одного строба, сверх
                  * начального. Единица у чтения означала бы, что защёлка
                  * адреса внутри чтения не перезахватывается. */
                 (unsigned)ata_kvaz_diag2(5),
                 (unsigned)ata_kvaz_diag2(6),
                 (unsigned)ata_kvaz_diag2(7),
                 /* Фаза строба и ПЕРИОДИЧНОСТЬ ВИДЕОСПАДОВ ~RAS. По документу
                  * Шашкова (1994) такт 1 каждого цикла шины — обращение
                  * видеоадаптера, значит видеоспады идут строго через 1333 нс.
                  * Различает потоки НЕ по периоду (оба периодичны из-за READY,
                  * на этом провалилась первая версия), а по стробу: строб
                  * принадлежит предыдущему спаду. `cpu_off` — смещение
                  * процессорного спада от видео, оно и выдаёт подмену потока.
                  * `vid_state`: разряд 0 захват, 1 окно, 7:4 счёт совпадений. */
                 (unsigned)ata_kvaz_diag3(0),
                 (unsigned)ata_kvaz_diag3(1),
                 (unsigned)ata_kvaz_diag3(2),
                 (unsigned)ata_kvaz_diag3(3),
                 (unsigned)ata_kvaz_diag3(4),
                 (unsigned)ata_kvaz_diag3(5),
                 (unsigned)ata_kvaz_diag3(6),
                 (unsigned)ata_kvaz_diag3(7),
                 /* время работы, причина сброса, память (main_esp.c) */
                 sys,
                 /* винт — папка образов /fdd (hdd_esp.c): морды заводят,
                  * переносят и удаляют дискеты файлами (/api/sd, /api/hdd) */
                 fold_active() ? "\"hdd\":\"fold\",\"hdd_dir\":\"/fdd\"," : "",
                 /* Из какого раздела работаем. После обновления это
                  * единственный способ убедиться, что плата поднялась с новой
                  * прошивки, а не откатилась к прежней. */
                 ota_running(),
                 /* Версия прошивки, а не имя раздела. Морда показывала «ota_1»
                  * там, где человек ждёт номер: раздел говорит, откуда плата
                  * загрузилась, и это полезно после обновления, но на вопрос
                  * «что у меня стоит» не отвечает вовсе. */
                 ota_version(),
                 /* Морда по этому признаку показывает не диск, а выбор сети. */
                 cfg->setup ? "true" : "false", ui_now(cfg));
    /* snprintf возвращает длину, которая ПОНАДОБИЛАСЬ БЫ. Без этой проверки
     * wr_all при переполнении читал бы за границей буфера: ответ рос вместе с
     * числом полей, а размер буфера — нет. Обрезанный JSON морда не разберёт,
     * и это правильно: молча отдать половину хуже, чем явно сломаться. */
    if (n < 0) return;
    if (n >= BODY) n = BODY - 1;
    if (say(s, keep, 200, "OK", "application/json", n, 0) == 0)
        wr_all(s, body, (size_t)n);
}

/* Обход меток. Ответ собирается в памяти целиком — 32 Кбайт потолок, — потому
 * что иначе об ошибке на середине пришлось бы сообщать обрывом соединения:
 * длина в заголовке уже объявлена. */
static void api_scan(int s, int keep, uint32_t start, uint32_t stride,
                     uint32_t count, uint32_t len)
{
    uint8_t sec[ATA_SECTOR], *out;
    uint32_t i;
    int rc = ATA_OK;

    out = big_alloc((size_t)count * len);
    if (!out) { fail(s, keep, 503, "Service Unavailable", "out of memory"); return; }

    for (i = 0; i < count; i++) {
        rc = one_sector(0, start + i * stride, sec);
        if (rc != ATA_OK) break;
        memcpy(out + (size_t)i * len, sec, len);
    }

    if (rc != ATA_OK) {
        char msg[128];
        snprintf(msg, sizeof msg, "%s at label %u (sector %u)",
                 ata_strerror(rc), (unsigned)i, (unsigned)(start + i * stride));
        fail(s, keep, rc == ATA_E_RANGE ? 416 : 502,
             rc == ATA_E_RANGE ? "Range Not Satisfiable" : "Bad Gateway", msg);
    }
    else {
        char extra[64];
        snprintf(extra, sizeof extra, "X-Combo-Stride: %u\r\n", (unsigned)stride);
        if (say(s, keep, 200, "OK", "application/octet-stream",
                (long)count * len, extra) == 0)
            wr_all(s, out, (size_t)count * len);
    }
    free(out);
}

/* Программы «Вектора» в прошивке (soft.h): на плате — soft_esp.c, на маке —
 * soft_none.c. Слабых заглушек здесь нет нарочно: из архива компонента ESP-IDF
 * объект с настоящими тогда не брался бы вовсе. */

static void api_soft(int s, int keep, const char *name)
{
    int i;
    if (!*name) {
        char b[512];
        int n = snprintf(b, sizeof b, "[");
        for (i = 0; i < soft_count() && n < (int)sizeof b - 48; i++) {
            size_t len;
            soft_data(i, &len);
            n += snprintf(b + n, sizeof b - (size_t)n, "%s{\"name\":\"%s\",\"size\":%u}",
                          i ? "," : "", soft_name(i), (unsigned)len);
        }
        n += snprintf(b + n, sizeof b - (size_t)n, "]\n");
        if (say(s, keep, 200, "OK", "application/json", n, "Cache-Control: no-store\r\n") == 0)
            wr_all(s, b, (size_t)n);
        return;
    }
    for (i = 0; i < soft_count(); i++)
        if (!strcmp(soft_name(i), name)) {
            size_t len;
            const uint8_t *d = soft_data(i, &len);
            if (say(s, keep, 200, "OK", "application/octet-stream", (long)len,
                    "Cache-Control: no-store\r\n") == 0)
                wr_all(s, d, len);
            return;
        }
    fail(s, keep, 404, "Not Found", "no such program");
}

/* rev5: вызовы /api/rev5... (hdd_esp.c). Без rev5 — нет таких. */
__attribute__((weak)) int rev5_api(const char *method, const char *path, const char *query,
                                   char *out, int outlen)
{
    (void)method; (void)path; (void)query; (void)out; (void)outlen;
    return 0;
}

/* Разбор ?a=1&b=2: значение по имени или заданное по умолчанию. */
static unsigned long qval(const char *query, const char *name, unsigned long dflt)
{
    size_t n = strlen(name);
    const char *p = query;

    while (p && *p) {
        if (!strncmp(p, name, n) && p[n] == '=')
            return strtoul(p + n + 1, 0, 10);
        p = strchr(p, '&');
        if (p) p++;
    }
    return dflt;
}

/* Слово из ?k=vvod: копия до '&' или конца, не длиннее max-1. 0 — нет такого. */
static int qword(const char *query, const char *name, char *out, size_t max)
{
    size_t n = strlen(name), k = 0;
    const char *p = query;

    while (p && *p) {
        if (!strncmp(p, name, n) && p[n] == '=') {
            p += n + 1;
            while (p[k] && p[k] != '&' && k + 1 < max) { out[k] = p[k]; k++; }
            out[k] = '\0';
            return 1;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    return 0;
}

/* Путь из запроса: qword и раскодировка %XX (как rev4 d455a33). Запись в
 * запросе (с %XX) длиннее max - 1 — пути нет: обрезанный путь назвал бы
 * чужой файл (put писал бы не туда). */
static int qpath(const char *query, const char *name, char *out, size_t max)
{
    char *r, *w;
    const char *v = query;
    size_t nl = strlen(name);

    if (qword(query, name, out, max) <= 0) return 0;
    while (v && strncmp(v, name, nl) | (v[nl] != '=')) if ((v = strchr(v, '&'))) v++;
    if (v && strcspn(v + nl + 1, "&") >= max) return 0;   /* та же запись, что нашла qword */
    for (r = w = out; *r; r++) {
        if (r[0] == '%' && isxdigit((unsigned char)r[1]) && isxdigit((unsigned char)r[2])) {
            char h[3] = { r[1], r[2], 0 };
            *w++ = (char)strtol(h, 0, 16);
            r += 2;
        } else
            *w++ = *r;
    }
    *w = '\0';
    /* Обратная косая для FatFs тоже разделитель, а «//» даёт пустое звено: оба обходили бы сравнения с префиксом
     * «/fdd/» ниже. Отказ, как у обрезанного пути. */
    if (strchr(out, '\\') || strstr(out, "//")) return 0;
    /* FatFs не различает регистр: /FDD/x.fdd - тот же образ под читающим винтом. Приводим префикс к «/fdd», и все
     * проверки и fold_change (замок винта, забытые файлы дискет) видят его одинаково. */
    if (!strncasecmp(out, "/fdd", 4) && (out[4] == '/' || !out[4])) memcpy(out, "/fdd", 4);
    return 1;
}

/* ------------------------------------------- файлы карты и винт-папка
 * Тот же API, что у rev4 (fw/http.c ветки rev4): морды правят набор дискет
 * винта файлами — без WebDAV и его входа. Пути — от корня карты.
 *   GET  /api/sd/ls?path=/fdd           каталог (JSON items name/dir/size)
 *   GET  /api/sd/get?path=&off=&len=    кусок файла, до 256 КБ
 *   POST /api/sd/put?path=&off=[&overwrite=1][&pad=N]  часть файла по порядку
 *   GET  /api/sd/mv?from=&to=           переименовать
 *   POST /api/sd/rm?path=               удалить файл
 *   POST /api/sd/mkdir?path=, /api/sd/rmdir?path=   завести папку, убрать пустую
 * Путь — до SD_PATH - 1 байт (199), с %XX. ls отдаёт предел в «max».
 *   GET  /api/hdd/list, POST /api/hdd/rescan    дискеты винта-папки по номерам
 * В /fdd всё — под замком винта с забытыми файлами дискет (fold_change);
 * образ дискеты пересобирает список винта (norescan=1 — морда пересоберёт
 * сама после пачки правок). */

/* Имя в строку JSON: байты выше 7Fh и спецзнаки — \u00XX; морда шлёт их
 * обратно тем же байтом (%XX), и файл находится при любой кодировке FatFs. */
static void json_name(char *out, size_t max, const char *name)
{
    size_t k = 0;
    const unsigned char *p = (const unsigned char *)name;
    for (; *p && k + 7 < max; p++) {
        if (*p < 0x20 || *p >= 0x80 || *p == '"' || *p == '\\')
            k += (size_t)snprintf(out + k, max - k, "\\u%04x", *p);
        else
            out[k++] = (char)*p;
    }
    out[k] = 0;
}

/* Ответ JSON потоком в два прохода: длина, потом текст через общий буфер. */
typedef struct { int fd, pass, first, bad; long total, room; size_t at; } jstream_t;
static int js_put(jstream_t *l, const char *s, size_t n)
{
    if (l->pass == 1) { l->total += (long)n; return 0; }
    if ((long)n > l->room) return 1;                 /* выросло между проходами */
    l->room -= (long)n;
    while (n) {
        size_t k = SRV_BUF - l->at < n ? SRV_BUF - l->at : n;
        memcpy(srv_buf + l->at, s, k);
        l->at += k; s += k; n -= k;
        if (l->at == SRV_BUF) {
            if (wr_all(l->fd, srv_buf, l->at) < 0) { l->bad = 1; return -1; }
            l->at = 0;
        }
    }
    return 0;
}
static int js_end(jstream_t *l, int keep)
{
    static const char tail[] = "]}\n";
    while (!l->bad && l->room > (long)sizeof tail - 1) {
        size_t k = l->room - (long)(sizeof tail - 1) < 8 ? (size_t)(l->room - (long)(sizeof tail - 1)) : 8;
        js_put(l, "        ", k);
    }
    if (!l->bad) js_put(l, tail, sizeof tail - 1);
    if (!l->bad && l->at && wr_all(l->fd, srv_buf, l->at) < 0) l->bad = 1;
    return !l->bad && keep ? 0 : -1;
}

/* ПУТИ КАРТЫ (подпапки music, «/music/Артист/Альбом/файл», как rev4
 * b10584a): путь из запроса — до SD_PATH - 1 байт, было 95. Буферы —
 * статикой, а не на стеке: сервер однопоточный, стек главной задачи 8 КБ, а
 * под запросом бывает FatFs с длинным именем. sd_p* — путь из запроса, sd_f*
 * — он же с точкой монтирования. */
#define SD_PATH 200
#define SD_ROOT 64                      /* точка монтирования: на плате "/sd", на маке — папка стенда */
static char sd_pa[SD_PATH], sd_pb[SD_PATH], sd_fa[SD_ROOT + SD_PATH], sd_fb[SD_ROOT + SD_PATH];

static int full_path(char *out, size_t max, const char *p)
{
    const char *root = card_root();
    int n;
    if (!root || p[0] != '/' || strstr(p, "..")) return -1;
    n = snprintf(out, max, "%s%s", root, p);
    return n < 0 || (size_t)n >= max ? -1 : 0;   /* обрезанный путь — чужой файл */
}

static void ls_dir(jstream_t *l, const char *dir)
{
    static char f[sizeof sd_fa + 256];  /* папка и имя FatFs (до 255) */
    char e[320], nm[200];
    struct dirent *d;
    struct stat st;
    DIR *dd = opendir(dir);
    while (dd && (d = readdir(dd))) {
        int dir_ = 0;
        long size = 0;
        int n;
        snprintf(f, sizeof f, "%s/%s", dir, d->d_name);
        if (stat(f, &st) == 0) { dir_ = S_ISDIR(st.st_mode); size = dir_ ? 0 : (long)st.st_size; }
        json_name(nm, sizeof nm, d->d_name);
        n = snprintf(e, sizeof e, "%s{\"name\":\"%s\",\"dir\":%s,\"size\":%ld}",
                     l->first ? "" : ",", nm, dir_ ? "true" : "false", size);
        if (n < 0 || n >= (int)sizeof e) continue;
        l->first = 0;
        if (js_put(l, e, (size_t)n)) break;
    }
    if (dd) closedir(dd);
}

static int __attribute__((noinline)) api_sd_ls(int fd, int keep, const char *query)
{
    char *p = sd_pa, *full = sd_fa, head[SD_PATH + 96];
    jstream_t l;
    struct stat st;
    int n;
    if (qpath(query, "path", p, SD_PATH) <= 0 || strchr(p, '"')) strcpy(p, "/");
    if (full_path(full, sizeof sd_fa, p) || stat(full, &st) != 0 || !S_ISDIR(st.st_mode)) {
        n = snprintf(head, sizeof head, "{\"ok\":false,\"path\":\"%s\"}\n", p);
        if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0) wr_all(fd, head, (size_t)n);
        return keep ? 0 : -1;
    }
    memset(&l, 0, sizeof l);
    l.fd = fd; l.pass = 1; l.first = 1;
    ls_dir(&l, full);
    /* max — предел пути в запросе, mkdir — есть /api/sd/mkdir и rmdir
     * (как у rev4: морда NC rev4 по ним заводит подпапки music) */
    n = snprintf(head, sizeof head, "{\"ok\":true,\"path\":\"%s\",\"max\":%d,\"mkdir\":1,\"items\":[", p, SD_PATH - 1);
    if (say(fd, keep, 200, "OK", "application/json", (long)n + l.total + 3, "Cache-Control: no-store\r\n") != 0) return -1;
    l.pass = 2; l.first = 1; l.room = (long)n + l.total + 3;
    js_put(&l, head, (size_t)n);
    ls_dir(&l, full);
    return js_end(&l, keep);
}

static int hl_item(void *ctx, int n, const char *name)
{
    jstream_t *l = ctx;
    char e[220];
    size_t k;
    (void)n;
    json_name(e + 2, sizeof e - 4, name);
    e[0] = l->first ? ' ' : ',';
    e[1] = '"';
    k = strlen(e);
    e[k++] = '"';
    l->first = 0;
    return js_put(l, e, k);
}

static int __attribute__((noinline)) api_hdd_list(int fd, int keep, int rescan)
{
    char head[96];
    jstream_t l;
    int n, disks;
    if (!fold_active() || (rescan && fold_rescan() < 0)) {
        fail(fd, keep, 503, "Service Unavailable", "no folder hard disk");
        return keep ? 0 : -1;
    }
    memset(&l, 0, sizeof l);
    l.fd = fd; l.pass = 1; l.first = 1;
    disks = fold_names(hl_item, &l);
    n = snprintf(head, sizeof head, "{\"ok\":true,\"dir\":\"/fdd\",\"count\":%d,\"disks\":[", disks);
    if (say(fd, keep, 200, "OK", "application/json", (long)n + l.total + 3, "Cache-Control: no-store\r\n") != 0) return -1;
    l.pass = 2; l.first = 1; l.room = (long)n + l.total + 3;
    js_put(&l, head, (size_t)n);
    fold_names(hl_item, &l);
    return js_end(&l, keep);
}

#define SD_GET_MAX (256L * 1024)
static int __attribute__((noinline)) api_sd_get(int fd, int keep, const char *query)
{
    char *p = sd_pa, *full = sd_fa;
    struct stat st;
    long off = (long)qval(query, "off", 0), len = (long)qval(query, "len", (unsigned long)SD_GET_MAX);
    FILE *f;
    if (qpath(query, "path", p, SD_PATH) <= 0 || full_path(full, sizeof sd_fa, p)) {
        fail(fd, keep, 400, "Bad Request", "need path=/... and an SD card");
        return keep ? 0 : -1;
    }
    if (stat(full, &st) != 0 || S_ISDIR(st.st_mode) || !(f = fopen(full, "rb"))) {
        fail(fd, keep, 404, "Not Found", "no such file");
        return keep ? 0 : -1;
    }
    if (off > (long)st.st_size) off = (long)st.st_size;
    if (len > SD_GET_MAX) len = SD_GET_MAX;
    if (len > (long)st.st_size - off) len = (long)st.st_size - off;
    if (fseek(f, off, SEEK_SET) != 0 || say(fd, keep, 200, "OK", "application/octet-stream", len, 0) != 0) {
        fclose(f);
        return -1;
    }
    if (send_file(fd, f, len, 1) < 0) { fclose(f); return -1; }
    fclose(f);
    return keep ? 0 : -1;
}

/* Замер карты изнутри (rev5): GET /api/sd/bench?mb=N&blk=B&ext=0|1[&sync=1].
 * Пишет и читает /bench.bin блоками B байт из внутреннего (ext=0) или PSRAM
 * (ext=1) буфера, без сети и без FatFs-окна морды. Нужен, чтобы отделить
 * скорость карты и драйвера SDMMC от Wi-Fi (16.12.2026: через сеть 7 КБ/с). */
#ifdef ESP_PLATFORM
#include "esp_timer.h"
#include <fcntl.h>
static int __attribute__((noinline)) api_sd_bench(int fd, int keep, const char *query)
{
    long mb = (long)qval(query, "mb", 1), blk = (long)qval(query, "blk", 4096);
    int ext = (int)qval(query, "ext", 0), sync = (int)qval(query, "sync", 0);
    char *full = sd_fa, b[300];
    uint8_t *buf;
    int f, n;
    long total, done = 0, wmax = 0, rmax = 0, i;
    int64_t t0, t1, w_us, r_us;
    if (mb < 1) mb = 1;
    if (mb > 4) mb = 4;
    if (blk < 512) blk = 512;
    if (blk > 65536) blk = 65536;
    blk &= ~511L;
    total = mb << 20;
    if (full_path(full, sizeof sd_fa, "/bench.bin")) {
        fail(fd, keep, 400, "Bad Request", "no SD card");
        return keep ? 0 : -1;
    }
    buf = heap_caps_malloc((size_t)blk, ext ? (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
                                            : (MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
    if (!buf) {
        fail(fd, keep, 503, "Service Unavailable", "no memory for buffer");
        return keep ? 0 : -1;
    }
    for (i = 0; i < blk; i++) buf[i] = (uint8_t)(i * 131 + 7);
    f = open(full, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (f < 0) { free(buf); fail(fd, keep, 500, "Internal Server Error", "cannot open"); return keep ? 0 : -1; }
    t0 = esp_timer_get_time();
    while (done < total) {
        int64_t a = esp_timer_get_time();
        if (write(f, buf, (size_t)blk) != blk) break;
        srvwd_beat();
        hangwd_progress();
        a = esp_timer_get_time() - a;
        if (a > wmax) wmax = (long)a;
        done += blk;
        if (sync) fsync(f);
    }
    close(f);
    t1 = esp_timer_get_time();
    w_us = t1 - t0;
    f = open(full, O_RDONLY);
    done = 0;
    t0 = esp_timer_get_time();
    while (f >= 0 && done < total) {
        int64_t a = esp_timer_get_time();
        if (read(f, buf, (size_t)blk) != blk) break;
        srvwd_beat();
        hangwd_progress();
        a = esp_timer_get_time() - a;
        if (a > rmax) rmax = (long)a;
        done += blk;
    }
    if (f >= 0) close(f);
    r_us = esp_timer_get_time() - t0;
    unlink(full);
    free(buf);
    n = snprintf(b, sizeof b,
                 "{\"mb\":%ld,\"blk\":%ld,\"ext\":%d,\"write_kbs\":%ld,\"write_max_ms\":%ld,"
                 "\"read_kbs\":%ld,\"read_max_ms\":%ld,\"read_bytes\":%ld}\n",
                 mb, blk, ext, w_us ? (long)((total * 1000000LL / 1024) / w_us) : 0, wmax / 1000,
                 r_us ? (long)((done * 1000000LL / 1024) / r_us) : 0, rmax / 1000, done);
    if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0) wr_all(fd, b, (size_t)n);
    return keep ? 0 : -1;
}
#endif

/* Образ дискеты в /fdd (не в подпапке): после правки нужен новый список */
static int fdd_image_path(const char *p)
{
    size_t l = strlen(p);
    return !strncmp(p, "/fdd/", 5) && !strchr(p + 5, '/') && p[5] != '.' &&
           l > 9 && !strcasecmp(p + l - 4, ".fdd");
}

/* Карта не отвечает на опрос сторожа (hdd_esp.c, sd_wd_task): запись начинать
 * не из чего, каждая команда ждала бы таймаута драйвера (5 с) — сразу 503. */
__attribute__((weak)) int sd_wd_down(void) { return 0; }

typedef struct { const char *a, *b; sdput_req_t *put; long end; int fresh, flush; } fs_op_t;
static int op_rename(void *c) { fs_op_t *o = c; return rename(o->a, o->b); }
static int op_unlink(void *c) { fs_op_t *o = c; return unlink(o->a); }
/* Кусок заливки (sd_put.c): файл остаётся открытым до последнего куска. flush
 * — закрыть сразу: за куском винт пересоберёт список дискет (fold_change), и
 * в записи каталога должен стоять настоящий размер. */
static int op_put(void *c)
{
    fs_op_t *o = c;
    o->end = sdput_part(o->put, now_s(), &o->fresh);
    if (o->flush && sdput_close() != 0 && o->end >= 0) o->end = SDPUT_WRITE;
    return o->end < 0 ? -1 : 0;
}

/* Запись файла на карту частями: off == нынешний размер, off=0 создаёт
 * (существующий — только с overwrite=1). Между кусками файл открыт
 * (sd_put.c, rev4 1f7a7da): следующий кусок того же пути — просто write, FAT и
 * каталог пишутся один раз при закрытии. last=1 закрывает на последнем куске,
 * без него — через SDPUT_IDLE_S секунд (http_tick). Перед прочими запросами
 * к карте, винту, WebDAV, OTA файл закрывается (put_conflict). */
static void __attribute__((noinline)) api_sd_put(int fd, int keep, const char *query, const uint8_t *body, long len)
{
    char *p = sd_pa, *full = sd_fa, o_[24], b[96];
    struct stat st;
    sdput_req_t r;
    fs_op_t o;
    int n, rescan = 0;
    memset(&o, 0, sizeof o);
    memset(&r, 0, sizeof r);
    if (qpath(query, "path", p, SD_PATH) <= 0 || qword(query, "off", o_, sizeof o_) <= 0 ||
        full_path(full, sizeof sd_fa, p)) {
        fail(fd, keep, 400, "Bad Request", "need path=/..., off=N and an SD card");
        return;
    }
    r.path = full; r.body = body; r.len = len;
    r.off = strtol(o_, 0, 10);
    r.pad = (long)qval(query, "pad", 0);
    if (r.pad > 4L * 1024 * 1024) r.pad = 4L * 1024 * 1024;
    r.overwrite = strstr(query, "overwrite=1") != 0;
    r.last = strstr(query, "last=1") != 0;
    r.tmp = srv_buf; r.tmp_len = SRV_BUF;
    o.a = full; o.put = &r;
    if (sd_wd_down()) {
        sdput_close();
        fail(fd, keep, 503, "Service Unavailable", "SD card does not answer");
        return;
    }
    /* новый образ дискеты в /fdd: винт пересобирает список сразу (norescan=1
     * — морда пересоберёт сама после пачки правок) */
    if (r.off == 0 && fdd_image_path(p) && !strstr(query, "norescan=1") && stat(full, &st) != 0) rescan = 1;
    o.flush = rescan;
#ifndef ESP_PLATFORM
    {   /* стенд: карта на плате пишет кусок ~100 мс, на маке мгновенно, и гонки по времени не видны (tools/test_nonblock.py) */
        const char *d = getenv("COMBO_PUT_DELAY_MS");
        if (d) usleep((useconds_t)atoi(d) * 1000);
    }
#endif
    o.end = SDPUT_BUSY;                 /* fold_change не взял замок: op_put не вызывался */
    if (!strncmp(p, "/fdd/", 5)) fold_change(op_put, &o, 0, 0, rescan);
    else op_put(&o);
    if (o.end == SDPUT_BUSY) { fail(fd, keep, 503, "Service Unavailable", "card is busy, try again"); return; }
    if (o.end == SDPUT_EXISTS) { fail(fd, keep, 409, "Conflict", "file exists, add overwrite=1"); return; }
    if (o.end == SDPUT_ORDER) { fail(fd, keep, 409, "Conflict", "parts must come in order"); return; }
    if (o.end == SDPUT_OPEN) { fail(fd, keep, 500, "Internal Server Error", "cannot open"); return; }
    if (o.end < 0) { fail(fd, keep, 500, "Internal Server Error", "write failed"); return; }
    n = snprintf(b, sizeof b, "{\"ok\":true,\"size\":%ld}\n", o.end);
    if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0) wr_all(fd, b, (size_t)n);
}

/* Запросы, перед которыми открытый заливкой файл закрывается: всё прочее на
 * карте (каталог, чтение, mv, rm — им нужен настоящий размер в записи
 * каталога, а rm и mv открытый файл испортили бы), винт-папка (читает /fdd),
 * квазидиски и живая дискета (/api/rev5 пишет образы на карту), ПЛИС,
 * обновление и перезагрузка (хвост данных и запись каталога пропали бы).
 * WebDAV и OTA закрывают его в http_request. Опрос /api/info морды раз в 5 с
 * файл не закрывает. */
static int put_conflict(const char *path)
{
    static const char *const pre[] = {
        "/api/sd/", "/api/hdd/", "/api/rev5", "/api/fpga", "/api/jtag",
        "/api/update", "/api/reboot", "/api/wifi/forget", "/api/forget", "/api/flush",
    };
    size_t i;
    if (!strcmp(path, "/api/sd/put")) return 0;
    for (i = 0; i < sizeof pre / sizeof pre[0]; i++)
        if (!strncmp(path, pre[i], strlen(pre[i]))) return 1;
    return 0;
}

/* Папка на карте (подпапки music, rev4 b450ddf): POST /api/sd/mkdir?path=
 * /music/A — завести одну (родитель должен быть; уже есть — тоже успех),
 * /api/sd/rmdir — убрать пустую. В /fdd — нельзя: там винт, у дискет
 * подпапок нет. */
static void __attribute__((noinline)) api_sd_dir(int fd, int keep, const char *query, int mk)
{
    struct stat st;
    int r = -1;
    if (qpath(query, "path", sd_pa, SD_PATH) > 0 && sd_pa[1] && strncmp(sd_pa, "/fdd", 4)
        && !full_path(sd_fa, sizeof sd_fa, sd_pa)) {
        if (mk) r = mkdir(sd_fa, 0777) == 0 || (stat(sd_fa, &st) == 0 && S_ISDIR(st.st_mode)) ? 0 : -1;
        else r = rmdir(sd_fa);
    }
    {
        const char *t = r ? (mk ? "mkdir failed\n" : "rmdir failed\n") : "ok\n";
        say(fd, keep, r ? 500 : 200, r ? "Error" : "OK", "text/plain", (long)strlen(t), 0);
        wr_all(fd, t, strlen(t));
    }
}

static void __attribute__((noinline)) api_sd_mvrm(int fd, int keep, const char *query, int mv)
{
    char *a = sd_pa, *b = sd_pb, *fa = sd_fa, *fb = sd_fb;
    fs_op_t o;
    int r = -1;
    memset(&o, 0, sizeof o);
    o.a = fa; o.b = fb;
    if (qpath(query, mv ? "from" : "path", a, SD_PATH) > 0 && !full_path(fa, sizeof sd_fa, a) &&
        (!mv || (qpath(query, "to", b, SD_PATH) > 0 && !full_path(fb, sizeof sd_fb, b)))) {
        int in_fdd = !strncmp(a, "/fdd/", 5) || (mv && !strncmp(b, "/fdd/", 5));
        int rs = (fdd_image_path(a) || (mv && fdd_image_path(b))) && !strstr(query, "norescan=1");
        if (in_fdd) r = fold_change(mv ? op_rename : op_unlink, &o, a, mv ? b : 0, rs);
        else r = mv ? rename(fa, fb) : unlink(fa);
    }
    {
        const char *t = r ? (mv ? "rename failed\n" : "remove failed\n") : (mv ? "renamed\n" : "removed\n");
        say(fd, keep, r ? 500 : 200, r ? "Error" : "OK", "text/plain", (long)strlen(t), 0);
        wr_all(fd, t, strlen(t));
    }
}

/* Узлы ПЛИС помимо привода, board.h. Настройки меняются по одной: что не
 * названо в запросе, остаётся прежним. */
static void api_board(int s, int keep)
{
    /* в общем буфере сервера: 1400 байт на стеке главной задачи давали на
     * rev4 по оценке -fcallgraph-info до 7,3 КБ из 8 (17.11.2026, e688cb5) */
    char *b = (char *)srv_buf;
    int n = board_json(b, SRV_BUF);
    if (n < 0) { fail(s, keep, 500, "Internal Server Error", "board state"); return; }
    if (n >= SRV_BUF) n = SRV_BUF - 1;
    if (say(s, keep, 200, "OK", "application/json", n, "Cache-Control: no-store\r\n") == 0)
        wr_all(s, b, (size_t)n);
}

static void api_board_settings(int s, int keep, const char *query)
{
    const unsigned long NONE = 0xFFFFFFFFul;
    board_settings_t st;
    unsigned long v;

    board_get(&st);
    if ((v = qval(query, "dev_off", NONE)) != NONE) st.dev_off  = (uint8_t)(v > 255 ? 255 : v);
    if ((v = qval(query, "fdc_rdy", NONE)) != NONE) st.fdc_rdy  = (uint8_t)(v > 255 ? 255 : v);
    if ((v = qval(query, "fdc_pc",  NONE)) != NONE) st.fdc_pc   = (uint8_t)(v > 255 ? 255 : v);
    if ((v = qval(query, "vga60",   NONE)) != NONE) st.vga60    = (uint8_t)(v > 255 ? 255 : v);
    if ((v = qval(query, "vi53",    NONE)) != NONE) st.vi53_off = v == 0 ? 1 : v == 1 ? 0 : 255;
    if ((v = qval(query, "boot",    NONE)) != NONE) st.boot     = (uint8_t)(v > 255 ? 255 : v);
    if ((v = qval(query, "fdd_cable", NONE)) != NONE) st.fdd_cable = (uint8_t)(v > 255 ? 255 : v);
    if ((v = qval(query, "autostart", NONE)) != NONE) st.autostart = (uint8_t)(v > 255 ? 255 : v);
    /* копировщик 3Eh: 1 — включён, как vi53 */
    if ((v = qval(query, "copier",  NONE)) != NONE) st.cpy_off  = v == 0 ? 1 : v == 1 ? 0 : 255;
    /* мышь для левши: 1 — левая и правая кнопки переставлены */
    if ((v = qval(query, "mouse_left", NONE)) != NONE) st.mouse_left = (uint8_t)(v > 255 ? 255 : v);
    {
        /* громкости: v0..v7 (hdl/mixer.v) */
        char k[3] = "v0";
        int i;
        for (i = 0; i < 8; i++) {
            k[1] = (char)('0' + i);
            if ((v = qval(query, k, NONE)) != NONE) st.vol[i] = (uint8_t)(v > 255 ? 255 : v);
        }
    }
    if (board_set(&st) != 0) {
        fail(s, keep, 400, "Bad Request",
             "dev_off 0..127, fdc_rdy 0..2, fdc_pc 0..31, vga60 0..2, fdd_cable 0..3, vi53, autostart, copier and mouse_left 0 or 1, boot 0..2, v0..v7 0..15");
        return;
    }
    api_board(s, keep);
}

/* Снимок экрана машины: 256 строк по 128 байт, раскладка в board.h, и за ними
 * 17 байт, если битстрим их отдаёт: палитра (BBGGGRRR, ячейки 0..15) и порт B
 * (разряд 4 — режим 512 точек). Без них — ровно 32768 байт, и цвета морда
 * берёт условные. */
/* Журнал записей в порты палитры (hdl/vid_rec.v): 2048 байт как есть, разбор
 * - tools/combo.py palog. */
static void api_palog(int s, int keep)
{
    uint8_t *buf = srv_buf;

    if (board_pal_log(buf) != 0)
        fail(s, keep, 501, "Not Implemented", "no palette readout in this bitstream");
    else if (say(s, keep, 200, "OK", "application/octet-stream",
                 (long)PAL_LOG_BYTES, "Cache-Control: no-store\r\n") == 0)
        wr_all(s, buf, PAL_LOG_BYTES);
}

/* Звук для зеркала экрана: готовые кадры машины начиная с from (0..63), не
 * больше SND_MAX. Ответ: {кадр, который идёт сейчас; число кадров n}, потом n
 * раз {номер кадра; 312 x (левый, правый)} (fw/board.h, www/vscreen.mjs).
 * from давний или не задан — с SND_LEAD кадров назад. */
#define SND_MAX  16
#define SND_LEAD 4
static void api_audio(int s, int keep, const char *query)
{
    uint8_t b[SCR_BORDER_LINES + 1];
    uint8_t *out;
    int now, from, k, n = 0;
    size_t len = 2;

    if (board_border(b) != 0) { fail(s, keep, 501, "Not Implemented", "no sound tap in this bitstream"); return; }
    now  = b[SCR_BORDER_LINES] & (SCR_FRAMES - 1);
    from = (int)qval(query, "from", 0xFFu);
    if (from >= SCR_FRAMES || ((now - from) & (SCR_FRAMES - 1)) > SCR_FRAMES / 2)
        from = (now - SND_LEAD) & (SCR_FRAMES - 1);
    out = big_alloc(2 + SND_MAX * (1 + SND_FRAME_BYTES));
    if (!out) { fail(s, keep, 503, "Service Unavailable", "out of memory"); return; }
    for (k = from; k != now && n < SND_MAX; k = (k + 1) & (SCR_FRAMES - 1), n++) {
        out[len] = (uint8_t)k;
        if (board_snd_frame(k, out + len + 1) != 0) break;
        len += 1 + SND_FRAME_BYTES;
    }
    out[0] = (uint8_t)now; out[1] = (uint8_t)n;
    if (say(s, keep, 200, "OK", "application/octet-stream", (long)len, "Cache-Control: no-store\r\n") == 0)
        wr_all(s, out, len);
    free(out);
}

/* ТЕКСТОВЫЙ ЭКРАН (doc/TEXT.md) — только тем, кто спросил ?text=1: старая
 * морда и combo.py ждут снимок кадра и получают его, как раньше. Ответ: 8 байт
 * блока 6 (режим, адрес экрана, верхняя строка, курсор, рамка, A5h), 4000 байт
 * экрана в порядке буфера и метки кадра машины в начале и в конце, как у
 * снимка. Длина — 4010, у снимка — не меньше 32768: так морда их и
 * различает. Режим выключен — снимок кадра, как без text=1. 1 — ответ
 * отправлен, 0 — текста нет, -1 — нет памяти (ответ тоже отправлен). */
static int api_screen_text(int s, int keep)
{
    uint8_t *t, b0[SCR_BORDER_LINES + 1];
    size_t n = TXT_HDR + TXT_BYTES;
    int rc, fc0;

    if (!board_text_present()) return 0;
    t = big_alloc(TXT_HDR + TXT_BYTES + 2);
    if (!t) { fail(s, keep, 503, "Service Unavailable", "out of memory"); return -1; }
    fc0 = board_border(b0) == 0 ? b0[SCR_BORDER_LINES] : -1;
    rc = board_text(t);
    if (rc != 1) { free(t); return 0; }
    if (fc0 >= 0 && board_border(b0) == 0) {
        t[n]     = (uint8_t)fc0;
        t[n + 1] = b0[SCR_BORDER_LINES];
        n += 2;
    }
    if (say(s, keep, 200, "OK", "application/octet-stream", (long)n, "Cache-Control: no-store\r\n") == 0)
        wr_all(s, t, n);
    free(t);
    return 1;
}

/* Шрифт текстового режима — тот же, что ESP льёт в статику: морда рисует
 * текстовый экран им. */
static void api_font(int s, int keep)
{
    if (say(s, keep, 200, "OK", "application/octet-stream", FONT866_BYTES,
            "Cache-Control: no-cache\r\n") == 0)
        wr_all(s, font866, FONT866_BYTES);
}

/* ?delta=N (doc/NEXT.md 16.3): плата со снимком в PSRAM отдаёт карту и
 * строки памяти, изменённые после своего кадра N (0 — все показанные), в
 * формате board_screen_delta (board.h); хвост — палитра, бордюр и метки
 * кадра, как у снимка. Без снимка в PSRAM — обычный снимок: морда различает
 * их по подписи VDL1. */
static uint32_t now_ms_(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}
static uint32_t now_us_(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000000u + ts.tv_nsec / 1000u);
}
uint32_t http_stream_dbg[8], http_stream_dbg_max, http_stream_hist[6];

/* Отправка кадра потока: на ESP — отдельная задача (stream_send_esp.c), здесь — запасной синхронный вариант. */
__attribute__((weak)) int http_stream_busy(void) { return 0; }
__attribute__((weak)) int http_stream_failed(void) { return 0; }
__attribute__((weak)) int http_stream_post(int fd, const uint8_t *data, size_t n) { return wr_all(fd, data, n); }
__attribute__((weak)) void http_stream_reset(void) {}
__attribute__((weak)) void http_stream_quiesce(void) {}       /* среднее за кадр, мкс: 0 граница до, 1 дельта, 2 палитра, 3 граница после, 4 отправка, 5 кадров всего, 6 пустых витков */

/* Кадр (снимок или дельта) вместе с хвостом: палитра, бордюр по строкам, номера кадров. frame — не меньше
 * SCR_DELTA_MAX + хвост. flags — как у board_screen_delta2; delta — просят дельту. Возвращает rc платы. */
static int screen_payload(uint8_t *frame, int delta, uint32_t since, int flags, size_t *np)
{
    uint8_t b0[SCR_BORDER_LINES + 1];
    size_t n = (size_t)SCR_ROWS * SCR_ROW_BYTES;
    int rc, fc0;

    /* Номер кадра машины в начале и в конце снимка: по нему браузер ставит
       кадр экрана рядом со звуком того же кадра (www/vscreen.mjs). */
    uint32_t u0 = now_us_(), u1, u2, u3;
    /* Поток (flags & 2): бордюр читается один раз, после снимка, а не до и после. Каждое чтение статики через ПЛИС
     * стоит ~1,5 мс на общей шине SPI, а на кадр в 20 мс их и так набиралось на 5 мс (16.12.2026). Номер кадра берётся
     * из этого одного чтения; оборванный бордюр на одном кадре не виден. */
    fc0 = (flags & 2) ? 0 : board_border(b0) == 0 ? b0[SCR_BORDER_LINES] : -1;
    u1 = now_us_();
    rc = delta ? board_screen_delta2(frame, since, &n, flags) : board_screen(frame);
    u2 = now_us_();
    if ((flags & 2) && rc == 0) {          /* суммы за всё время: среднее = сумма / http_stream_dbg[7] */
        http_stream_dbg[0] += u1 - u0; http_stream_dbg[1] += u2 - u1; http_stream_dbg[7]++;
        if (u2 - u1 > http_stream_dbg_max) http_stream_dbg_max = u2 - u1;
        { uint32_t d = u2 - u1; http_stream_hist[d < 3000 ? 0 : d < 6000 ? 1 : d < 10000 ? 2 : d < 20000 ? 3 : d < 40000 ? 4 : 5]++; }
    }
    if (rc == 0 && board_palette(frame + n) == 0) {
        n += SCR_PAL_BYTES;
        u3 = now_us_();
        if (flags & 2) http_stream_dbg[2] += u3 - u2;
        /* за палитрой — бордюр по строкам и номера кадров, если плата их ведёт */
        if (fc0 >= 0 && board_border(b0) == 0) {
            if (flags & 2) http_stream_dbg[3] += now_us_() - u3;
            memcpy(frame + n, b0, SCR_BORDER_LINES);
            if (flags & 2) fc0 = b0[SCR_BORDER_LINES];
            frame[n + SCR_BORDER_LINES]     = (uint8_t)fc0;
            frame[n + SCR_BORDER_LINES + 1] = b0[SCR_BORDER_LINES];
            n += SCR_BORDER_LINES + 2;
        }
    }
    *np = n;
    return rc;
}

static void api_screen(int s, int keep, const char *query)
{
    const size_t fsz = (size_t)SCR_ROWS * SCR_ROW_BYTES;
    unsigned long since = qval(query, "delta", 0xFFFFFFFFul);
    int delta = since != 0xFFFFFFFFul && board_snap_present();
    uint8_t *frame;
    size_t n = fsz;
    int rc;

    if (qval(query, "text", 0) && api_screen_text(s, keep)) return;
    frame = big_alloc((delta ? SCR_DELTA_MAX : fsz) + SCR_PAL_BYTES + SCR_BORDER_LINES + 2);
    if (!frame) { fail(s, keep, 503, "Service Unavailable", "out of memory"); return; }
    rc = screen_payload(frame, delta, (uint32_t)since, qval(query, "v2", 0) != 0 ? 1 : 0, &n);
    if (rc == -1)
        fail(s, keep, 501, "Not Implemented", "no frame generator in this bitstream");
    else if (rc != 0)
        fail(s, keep, 502, "Bad Gateway", "screen row did not arrive: the fetch is not running");
    else if (say(s, keep, 200, "OK", "application/octet-stream",
                 (long)n, "Cache-Control: no-store\r\n") == 0)
        wr_all(s, frame, n);
    free(frame);
}

/* ПОТОК КАДРОВ: GET /api/screen/stream. Один зритель. Ответ без длины, Connection: close; дальше плата сама шлёт
 * кадр, как только он есть (serve.c зовёт http_stream_tick на каждом витке, 2 мс): 4 байта длины (младший первым)
 * и тот же ответ, что у /api/screen?delta=N&v2=1 (первый — целый кадр, дальше "VDL2" с хвостом). Нет круга запрос-ответ,
 * поэтому частота ограничена радио, а не задержкой. Кадр, который не успели отправить, пропускается: дельта берётся
 * от последнего ОТПРАВЛЕННОГО. */
static struct { int fd; uint32_t since; uint8_t *buf; size_t cap; int z; } strm = { -1, 0, 0, 0, 0 };

static int api_screen_stream(int s, const char *query)
{
    static const char h[] = "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                            "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
    if (!board_snap_present()) { fail(s, 0, 501, "Not Implemented", "no frame snapshot in this bitstream"); return -1; }
    if (!strm.buf) {
        strm.cap = 4 + SCR_DELTA_MAX + SCR_PAL_BYTES + SCR_BORDER_LINES + 2;
        strm.buf = big_alloc(strm.cap);
        if (!strm.buf) { fail(s, 0, 503, "Service Unavailable", "out of memory"); return -1; }
    }
    resp_t0 = now_s();
    if (wr_all(s, h, sizeof h - 1) != 0) return -1;
    http_stream_reset();
    strm.fd = s;
    strm.since = 0;
    strm.z = query && strstr(query, "z=1") != 0;     /* зритель умеет распаковывать (www/vscreen.mjs) */
    return 2;
}

int http_stream_fd(void) { return strm.fd; }

/* Один шаг потока. 0 — всё в порядке, <0 — закрыть соединение. */
int http_stream_tick(int fd)
{
    size_t n = 0;
    int rc;
    uint8_t *f;

    if (fd != strm.fd || !strm.buf) return -1;
    if (http_stream_failed()) { strm.fd = -1; return -1; }
    if (http_stream_busy()) return 0;        /* прошлый кадр ещё уходит: пропуск, since тот же */
    static uint32_t acc_build, acc_send, acc_n, acc_bytes, acc_t0;
    uint32_t t0 = now_ms_();
    f = strm.buf + 4;
    rc = screen_payload(f, 1, strm.since, 1 | 2 | (strm.z ? 4 : 0), &n);
    if (rc == -3) { http_stream_dbg[6]++; return 0; }                 /* нового кадра нет */
    if (rc == -1) return -1;
    if (rc != 0) { strm.since = 0; return 0; }   /* снимок не вышел: начать с целого кадра */
    strm.buf[0] = (uint8_t)n; strm.buf[1] = (uint8_t)(n >> 8); strm.buf[2] = (uint8_t)(n >> 16); strm.buf[3] = (uint8_t)(n >> 24);
    resp_t0 = now_s();
    acc_build += now_ms_() - t0;
    t0 = now_ms_();
    if (http_stream_post(fd, strm.buf, n + 4) != 0) { strm.fd = -1; return -1; }
    http_stream_dbg[4] += (now_ms_() - t0) * 1000; http_stream_dbg[5]++;
    acc_send += now_ms_() - t0; acc_bytes += (uint32_t)n + 4;
    if (!acc_t0) acc_t0 = now_ms_();
    if (++acc_n == 200) {
        uint32_t dt = now_ms_() - acc_t0;
        fprintf(stderr, "stream: 200 frames in %u ms (%u fps): build %u ms, send %u ms avg, %u B avg\n", (unsigned)dt,
                 (unsigned)(200000u / (dt ? dt : 1)), (unsigned)(acc_build / 200), (unsigned)(acc_send / 200), (unsigned)(acc_bytes / 200));
        acc_n = acc_build = acc_send = acc_bytes = acc_t0 = 0;
    }
    strm.since = (uint32_t)f[8] | (uint32_t)f[9] << 8 | (uint32_t)f[10] << 16 | (uint32_t)f[11] << 24;
    return 0;
}

void http_stream_closed(int fd) { if (fd == strm.fd) { http_stream_quiesce(); strm.fd = -1; } }

/* Прошивка ПЛИС по SSPI (rev4), fpga.h: образ частями, потом одна команда. */
static void api_fpga_part(int s, int keep, const char *query,
                          const uint8_t *body, long body_len)
{
    const char *msg = "";
    unsigned long off = qval(query, "off", 0xFFFFFFFFul);
    uint32_t have, total;
    char b[96];
    int rc, n;

    if (off == 0xFFFFFFFFul || body_len <= 0) {
        fail(s, keep, 400, "Bad Request", "off= and a body are required");
        return;
    }
    rc = fpga_part((uint32_t)off, body, (size_t)body_len, &msg);
    if (rc != 0) {
        fail(s, keep, rc == -2 ? 507 : 400, rc == -2 ? "Insufficient Storage" : "Bad Request", msg);
        return;
    }
    fpga_progress(&have, &total);
    n = snprintf(b, sizeof b, "{\"have\":%u,\"total\":%u}\n", (unsigned)have, (unsigned)total);
    if (say(s, keep, 200, "OK", "application/json", n, 0) == 0) wr_all(s, b, (size_t)n);
}

static void api_fpga_flash(int s, int keep, const char *query)
{
    const char *msg = "";
    sspi_report rep;
    char b[512];
    int flags = 0, rc, n;

    if (qval(query, "refresh", 1)) flags |= SSPI_REFRESH;
    if (qval(query, "force", 0))   flags |= SSPI_FORCE;
    /* Без сверки — запасной выход: если сверка на живом кристалле разойдётся
     * ложно, DONE не выставится, и ПЛИС не загрузится после выключения. */
    if (!qval(query, "verify", 1)) flags |= SSPI_NOVERIFY;
    rc = fpga_flash(flags, &rep, &msg);
    n = snprintf(b, sizeof b,
                 "{\"ok\":%s,\"error\":\"%s\",\"idcode\":\"0x%08x\",\"status\":\"0x%08x\","
                 "\"row\":%u,\"feature\":\"%02x%02x%02x%02x%02x%02x%02x%02x\","
                 "\"feabits\":\"%02x%02x\",\"erase_ms\":%u,\"prog_ms\":%u,\"verify_ms\":%u}\n",
                 rc == SSPI_OK ? "true" : "false", rc == SSPI_OK ? "" : msg,
                 (unsigned)rep.idcode, (unsigned)rep.status, (unsigned)rep.row,
                 rep.feature[0], rep.feature[1], rep.feature[2], rep.feature[3],
                 rep.feature[4], rep.feature[5], rep.feature[6], rep.feature[7],
                 rep.feabits[0], rep.feabits[1],
                 (unsigned)rep.erase_ms, (unsigned)rep.prog_ms, (unsigned)rep.verify_ms);
    /* Коды: образ не тот — 400, кристалл не тот или строка настроек —
     * 409 (повтор с force решает человек), нет SSPI — 501, всё прочее —
     * отказ железа, 502. Тело одно: в нём отчёт. */
    {
        int code = rc == SSPI_OK ? 200 : rc == SSPI_E_IMAGE ? 400
                 : rc == SSPI_E_ID || rc == SSPI_E_FEATURE || rc == SSPI_E_LOCKED ? 409
                 : rc == SSPI_E_NOHW ? 501 : 502;
        const char *why = code == 200 ? "OK" : code == 400 ? "Bad Request" : code == 409 ? "Conflict"
                        : code == 501 ? "Not Implemented" : "Bad Gateway";
        if (n >= (int)sizeof b) n = (int)sizeof b - 1;
        if (say(s, keep, code, why, "application/json", n, 0) == 0) wr_all(s, b, (size_t)n);
    }
}

/* Клавиши и загрузчик: действие, а не настройка, — ничего не сохраняется. */
static void api_board_act(int s, int keep, const char *query, int loader)
{
    char k[8];
    int what = -1, rc;

    if (qword(query, "k", k, sizeof k)) {
        if (!loader) what = !strcmp(k, "vvod") ? KEY_VVOD : !strcmp(k, "sbr") ? KEY_SBR
                          : !strcmp(k, "release") ? KEY_RELEASE : -1;
        else         what = !strcmp(k, "off") ? LOADER_OFF : !strcmp(k, "arm") ? LOADER_ARM
                          : !strcmp(k, "boot") ? LOADER_BOOT : -1;
    }
    if (what < 0) {
        fail(s, keep, 400, "Bad Request",
             loader ? "k=off|arm|boot" : "k=vvod|sbr|release");
        return;
    }
    rc = loader ? board_loader(what) : board_keys(what);
    if (rc != 0) {
        fail(s, keep, 501, "Not Implemented",
             loader ? "no boot loader in this bitstream" : "no keys in this bitstream");
        return;
    }
    api_board(s, keep);
}

/* Ответ собирается в памяти ЦЕЛИКОМ, и только потом уходит.
 *
 * Раньше сектора шли потоком сразу за заголовком. Это дёшево по памяти, но у
 * такого способа нет места для запоздалой ошибки: `Content-Length` уже
 * объявлен, и сбой на середине оставалось сообщать обрывом соединения. Клиент
 * видел, что ответ не дочитан, но не знал ни причины (сбойный сектор? выход за
 * край? отобрали шину?), ни номера сектора — а значит не мог ни показать
 * внятное, ни повторить точечно.
 *
 * Теперь читаем всё, а потом отвечаем: любая беда превращается в честный код с
 * номером сектора в теле. Платим пределом в 64 сектора, то есть 32 Кбайт. */
static int api_read(int s, int keep, uint32_t lba, uint32_t count)
{
    size_t len = (size_t)count * ATA_SECTOR;
    uint8_t *buf = big_alloc(len);
    uint32_t at = lba;
    int rc, sent;

    if (!buf) { fail(s, keep, 503, "Service Unavailable", "out of memory"); return keep ? 0 : -1; }

    rc = read_span(lba, count, buf, &at);

    if (rc != ATA_OK) {
        char msg[128];
        /* Состояние привода в сообщении: без него «не поднял DRQ» ничего не
         * говорит о том, чем он в это время был занят. */
        snprintf(msg, sizeof msg, "%s at sector %u, status 0x%02x, error 0x%02x",
                 ata_strerror(rc), (unsigned)at, ata_last_status(),
                 ata_last_error());
        fail(s, keep, rc == ATA_E_RANGE ? 416 : 502,
             rc == ATA_E_RANGE ? "Range Not Satisfiable" : "Bad Gateway", msg);
        free(buf);
        return keep ? 0 : -1;
    }

    sent = say(s, keep, 200, "OK", "application/octet-stream",
               (long)len, "Cache-Control: no-store\r\n") == 0
           && wr_all(s, buf, len) == 0;
    free(buf);
    return sent && keep ? 0 : -1;
}

/* pre/pre_len — начало тела, уже прочитанное вместе с заголовком. Тело часто
 * приходит тем же пакетом, и без этого куска чтение поехало бы со сдвигом. */
/* Тело приходит уже прочитанным целиком: его хеш входит в подпись, и читать
 * его по ходу записи нельзя — проверять подпись было бы поздно. */
static int api_write(int s, int keep, const http_cfg_t *cfg, uint32_t lba,
                     const uint8_t *buf, long body_len)
{
    uint32_t n, i;
    int rc = ATA_OK;

    if (body_len <= 0 || body_len % ATA_SECTOR) {
        fail(s, keep, 400, "Bad Request", "body length must be a multiple of 512");
        return keep ? 0 : -1;
    }
    n = (uint32_t)(body_len / ATA_SECTOR);
    if (n > HTTP_MAX_COUNT) {
        fail(s, keep, 413, "Payload Too Large", "too many sectors");
        return keep ? 0 : -1;
    }

    /* Всю запись держим шину ДОЛГИМ захватом: между секторами процессор не
     * должен вклиниться. Иначе машина увидит диск наполовину переписанным, а
     * её собственный кэш — тем более. Зависшую сторону страхует сторож в ПЛИС.
     *
     * Вложенные захваты внутри ata_write режима не меняют. */
    if (cfg->read_only) {
        fail(s, keep, 403, "Forbidden", "disk is exported read-only");
        return keep ? 0 : -1;
    }
    if (!writable(cfg)) {
        fail(s, keep, 403, "Forbidden", "writing is locked, POST /api/unlock first");
        return keep ? 0 : -1;
    }
    if (ata_lock_long() != ATA_OK) {
        fail(s, keep, 503, "Service Unavailable", "bus not granted");
        return keep ? 0 : -1;
    }

    for (i = 0; i < n && rc == ATA_OK; i++)
        rc = one_sector(1, lba + i, (uint8_t *)(buf + (size_t)i * ATA_SECTOR));

    ata_unlock();

    if (rc == ATA_E_RANGE)   fail(s, keep, 416, "Range Not Satisfiable", ata_strerror(rc));
    /* 409, а не 502: это не сбой, а занятость, и повторить попытку через
     * секунду совершенно разумно. Клиент по коду и отличает одно от другого,
     * не разбирая текст. */
    else if (rc == ATA_E_CPU_BUSY)
        fail(s, keep, 409, "Conflict", ata_strerror(rc));
    else if (rc != ATA_OK)   fail(s, keep, 502, "Bad Gateway", ata_strerror(rc));
    else {
        const char *ok = "{\"written\":%u}\n";
        char body[64];
        int k = snprintf(body, sizeof body, ok, (unsigned)n);
        if (say(s, keep, 200, "OK", "application/json", k, 0) == 0)
            wr_all(s, body, (size_t)k);
    }
    return keep ? 0 : -1;
}

/* --------------------------------------------------------------- разбор */

int http_listen(uint16_t port)
{
    struct sockaddr_in a;
    int ls, one = 1;

    ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) return -1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(ls, (struct sockaddr *)&a, sizeof a) < 0) { close(ls); return -1; }
    if (listen(ls, 8) < 0) { close(ls); return -1; }
    return ls;
}

/* Разбор пути и вызов обработчика. Вынесено из http_request отдельной
 * функцией не ради красоты: тело запроса лежит в куче, выходов отсюда полтора
 * десятка, и освобождать его на каждом — верный способ однажды забыть. */
static int dispatch(int fd, int keep, const http_cfg_t *cfg,
                    const char *line, const char *path, const char *query,
                    const uint8_t *bodybuf, long body_len)
{
    if (strncmp(path, "/api/", 5) != 0) {
        if (strcmp(line, "GET") != 0) {
            fail(fd, keep, 405, "Method Not Allowed", "GET only");
            return keep ? 0 : -1;
        }
        serve_file(fd, keep, cfg, path);
        return keep ? 0 : -1;
    }
    if (put_conflict(path)) sdput_close();

    if (!strncmp(path, "/api/update", 11)) {
        api_update(fd, keep, cfg, path, line);
        return keep ? 0 : -1;
    }
    if (!strncmp(path, "/api/setup", 10)) {
        api_setup(fd, keep, cfg, path, line, (const char *)bodybuf, body_len);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/info") && !strcmp(line, "GET")) {
        api_info(fd, keep, cfg);
        return keep ? 0 : -1;
    }
    /* Что плата видит в эфире. Ровно то же, что печатает консольная команда
     * wifi, — и по той же нужде: «сигнал слабый» звучит неправдоподобно, пока
     * не увидишь, что точек с одним именем несколько и выбрана не та.
     *
     * Отдаётся ТЕКСТОМ. Морда показывает его как есть, без разбора: это ответ
     * человеку, и раскладывать его по полям, чтобы потом собрать обратно,
     * незачем. */
    if (!strcmp(path, "/api/wifi") && !strcmp(line, "GET")) {
        api_text(fd, keep, cfg->survey, "no radio on this build");
        return keep ? 0 : -1;
    }
    /* Журнал платы. Читается ровно тогда, когда что-то пошло не так, и до сих
     * пор для этого нужен был кабель — при том что плату ставят ради обратного. */
    if (!strcmp(path, "/api/log") && !strcmp(line, "GET")) {
        api_text(fd, keep, qval(query, "prev", 0) ? cfg->log_prev : cfg->log,
                 "this build keeps no log");
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/scan") && !strcmp(line, "GET")) {
        unsigned long start  = qval(query, "start", 0);
        unsigned long stride = qval(query, "stride", 0);
        unsigned long count  = qval(query, "count", 0);
        unsigned long len    = qval(query, "len", 64);

        if (!stride || !count)
            fail(fd, keep, 400, "Bad Request", "stride and count are required");
        else if (len < 1 || len > ATA_SECTOR)
            fail(fd, keep, 400, "Bad Request", "len must be 1..512");
        /* count отдельно: на ESP unsigned long 32-битный, и count * len
         * заворачивался — count = 2^23 + 1 при len = 512 проходил проверку
         * и писал за буфер (как rev4 32a93f2) */
        else if (count > HTTP_SCAN_BYTES || count * len > HTTP_SCAN_BYTES)
            fail(fd, keep, 400, "Bad Request", "count*len over the limit");
        /* Переполнение проверяем до обращения к диску, а не после. */
        else if (start > 0x0FFFFFFFul || stride > 0x0FFFFFFFul ||
                 start + (unsigned long long)(count - 1) * stride > 0x0FFFFFFFull)
            fail(fd, keep, 416, "Range Not Satisfiable", "scan runs past LBA28");
        else
            api_scan(fd, keep, (uint32_t)start, (uint32_t)stride,
                     (uint32_t)count, (uint32_t)len);
        return keep ? 0 : -1;
    }
    /* Разрешение записи. Повтор ему НЕ безразличен — он продлевает окно, — и
     * потому проверка требует уже заведённой сессии (need_slot в auth.c). */
    if (!strcmp(path, "/api/unlock") && !strcmp(line, "POST")) {
        char out[96];
        int k;
        if (cfg->read_only) {
            fail(fd, keep, 403, "Forbidden", "disk is exported read-only");
            return keep ? 0 : -1;
        }
        if (!cfg->write_window_s) {
            fail(fd, keep, 409, "Conflict", "no write window configured");
            return keep ? 0 : -1;
        }
        unlock_until = now_s() + cfg->write_window_s;
        k = snprintf(out, sizeof out, "{\"write_left\":%u}\n",
                     (unsigned)cfg->write_window_s);
        if (say(fd, keep, 202, "Accepted", "application/json", k, 0) == 0)
            wr_all(fd, out, (size_t)k);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/lock") && !strcmp(line, "POST")) {
        unlock_until = now_s();          /* сразу истёкшее */
        if (say(fd, keep, 204, "No Content", "application/json", 0, 0) != 0) keep = 0;
        return keep ? 0 : -1;
    }

    /* «Я учла, что «Вектор» трогал привод» — снять липкий признак.
     *
     * Без этого признак бесполезен: он взводится любым обращением машины и,
     * раз поднявшись, стоит навсегда, так что отличить «трогала когда-то» от
     * «трогала пока мы читали» было бы нечем. Порядок такой: снять — прочитать
     * — спросить снова. */
    /* Перезагрузка — отдельным запросом, после обновления прошивки. Разрешение
     * на запись не требуется: диска это не касается вовсе, а сессия и так
     * проверена подписью. */
    if (!strcmp(path, "/api/reboot") && !strcmp(line, "POST")) {
        if (say(fd, keep, 202, "Accepted", "application/json",
                (long)sizeof "{\"rebooting\":true}\n" - 1, 0) == 0)
            wr_all(fd, "{\"rebooting\":true}\n", sizeof "{\"rebooting\":true}\n" - 1);
        ota_reboot_reset_machine();
        return -1;
    }
    /* Забыть сеть и перезагрузиться в настройку. Под подписью: у платы,
     * которая уже в сети, это действие уводит её из этой сети, и делать такое
     * без спросу нельзя. Нужно, когда сеть сменилась, а шнурка нет. */
    if (!strcmp(path, "/api/wifi/forget") && !strcmp(line, "POST")) {
        if (!cfg->join || cfg->join("", "") < 0)
            fail(fd, keep, 500, "Internal Server Error", "cannot clear the network");
        else {
            static const char out[] = "{\"forgotten\":true}\n";
            if (say(fd, keep, 202, "Accepted", "application/json",
                    (long)sizeof out - 1, 0) == 0)
                wr_all(fd, out, sizeof out - 1);
            ota_reboot();
        }
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/forget") && !strcmp(line, "POST")) {
        ata_cpu_forget();
        if (say(fd, keep, 204, "No Content", "application/json", 0, 0) != 0) keep = 0;
        return keep ? 0 : -1;
    }

    /* Сброс НЕ ждёт завершения: привод поднимается секунды, а мёртвый не
     * поднимется никогда, и всё это время цикл сервера никого бы не обслужил.
     * Отвечаем «начат», дальше клиент смотрит поле drive в /api/info. */
    /* Опознание ПЛИС по JTAG. В кристалле не меняет НИЧЕГО: после сброса TAP
     * в IR по стандарту стоит IDCODE, и мы лишь сдвигаем тридцать два бита.
     * Нужна как первая проверка навесных проводов — до того, как этим путём
     * начнут что-то писать. Разбор — doc/HW.md, раздел про JTAG на ESP. */
    /* Прозвонка проводов JTAG. Отвечает на вопрос, который сам JTAG решить не
     * может: провод не припаян или кристалл не отвечает. Разбор признаков —
     * в jtag.h. */
    /* Поиск замыканий между линиями JTAG: одну вести вниз, остальные слушать.
     * Прежние замеры вольтметром этого поймать не могли — там все три выхода
     * задавались одинаковыми, а при равных уровнях перемычка невидима. */
    if (!strcmp(path, "/api/jtag/bridge") && !strcmp(line, "GET")) {
        int m[4][4], i, j;
        if (jtag_bridges(m) != 0) {
            fail(fd, keep, 501, "Not Implemented", "no JTAG on this build");
        } else {
            char b[256];
            int k = snprintf(b, sizeof b, "{\"m\":[");
            for (i = 0; i < 4; i++) {
                k += snprintf(b + k, sizeof b - (size_t)k, "%s[", i ? "," : "");
                for (j = 0; j < 4; j++)
                    k += snprintf(b + k, sizeof b - (size_t)k,
                                  "%s%d", j ? "," : "", m[i][j]);
                k += snprintf(b + k, sizeof b - (size_t)k, "]");
            }
            k += snprintf(b + k, sizeof b - (size_t)k, "]}\n");
            if (say(fd, keep, 200, "OK", "application/json", k, 0) == 0)
                wr_all(fd, b, (size_t)k);
        }
        return keep ? 0 : -1;
    }
    /* Пройти по автомату TAP вручную и замереть. Состояние между вызовами
     * сохраняется: без фронтов TCK автомат не движется. Позволяет довести TAP
     * до Shift-DR отдельными шагами и померить TDO вольтметром. */
    if (!strcmp(path, "/api/jtag/step") && !strcmp(line, "GET")) {
        int tms  = (int)qval(query, "tms", 0);
        int tdi  = (int)qval(query, "tdi", 0);
        int clk  = (int)qval(query, "clocks", 1);
        int secs = (int)qval(query, "secs", 5);
        jtag_speed((int)qval(query, "us", 1));
        if (jtag_step(tms, tdi, clk, secs) != 0) {
            fail(fd, keep, 501, "Not Implemented", "no JTAG on this build");
        } else {
            char b[96];
            int n = snprintf(b, sizeof b,
                             "{\"clocks\":%d,\"tms\":%d,\"tdi\":%d,\"secs\":%d}\n",
                             clk, tms, tdi, secs);
            if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0)
                wr_all(fd, b, (size_t)n);
        }
        return keep ? 0 : -1;
    }
    /* Удержать постоянные уровни на выходах JTAG, чтобы померить их
     * вольтметром прямо на XS3. Такт в полмегагерца вольтметром не поймать, а
     * постоянный уровень — можно; это последний способ узнать, доходят ли наши
     * уровни до разъёма, когда провода прозвонены, а автомат не двигается. */
    if (!strcmp(path, "/api/jtag/hold") && !strcmp(line, "GET")) {
        int tck  = (int)qval(query, "tck", 0);
        int tms  = (int)qval(query, "tms", 0);
        int tdi  = (int)qval(query, "tdi", 0);
        int secs = (int)qval(query, "secs", 5);
        if (jtag_hold(tck, tms, tdi, secs) != 0) {
            fail(fd, keep, 501, "Not Implemented", "no JTAG on this build");
        } else {
            char b[96];
            int n = snprintf(b, sizeof b,
                             "{\"held\":{\"tck\":%d,\"tms\":%d,\"tdi\":%d},"
                             "\"secs\":%d}\n", tck, tms, tdi, secs);
            if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0)
                wr_all(fd, b, (size_t)n);
        }
        return keep ? 0 : -1;
    }
    /* Поиск заблудившегося провода: опросить разом все свободные ноги ESP.
     * Признак искомой — держится в единице под нашей подтяжкой вниз. */
    if (!strcmp(path, "/api/jtag/scan") && !strcmp(line, "GET")) {
        int pin[16], up[16], down[16], n = 16, i;
        if (jtag_scan(pin, up, down, &n) != 0) {
            fail(fd, keep, 501, "Not Implemented", "no JTAG on this build");
        } else {
            char *b = (char *)srv_buf;
            const int bl = 512;
            int k = snprintf(b, bl, "{\"pins\":[");
            for (i = 0; i < n && k < bl - 40; i++)
                k += snprintf(b + k, (size_t)(bl - k),
                              "%s{\"pin\":%d,\"up\":%d,\"down\":%d}",
                              i ? "," : "", pin[i], up[i], down[i]);
            k += snprintf(b + k, (size_t)(bl - k), "]}\n");
            if (say(fd, keep, 200, "OK", "application/json", k, 0) == 0)
                wr_all(fd, b, (size_t)k);
        }
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/jtag/pins") && !strcmp(line, "GET")) {
        jtag_pins p;
        if (jtag_check_pins(&p) != 0) {
            fail(fd, keep, 501, "Not Implemented", "no JTAG on this build");
        } else {
            char b[160];
            int n = snprintf(b, sizeof b,
                "{\"up\":[%d,%d,%d,%d],\"down\":[%d,%d,%d,%d]}\n",
                p.up[0], p.up[1], p.up[2], p.up[3],
                p.down[0], p.down[1], p.down[2], p.down[3]);
            if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0)
                wr_all(fd, b, (size_t)n);
        }
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/jtag") && !strcmp(line, "GET")) {
        uint32_t id = 0;
        jtag_speed((int)qval(query, "us", 1));
        if (jtag_probe(&id) != 0) {
            fail(fd, keep, 501, "Not Implemented", "no JTAG on this build");
        } else {
            /* Три разных сведения, и каждое отдается отдельно: сам код (он
               прочитан в любом случае), опознан ли он, и чей он. Раньше
               «known» означало «это кристалл rev2», и на rev3 морда сказала бы
               про исправную плату «неизвестный кристалл». */
            const char *dev = jtag_device_name(id);
            char b[160];
            int n = snprintf(b, sizeof b,
                             "{\"idcode\":\"%08X\",\"known\":%s,"
                             "\"device\":\"%s\",\"board\":%s}\n",
                             (unsigned)id, dev ? "true" : "false",
                             dev ? dev : "",
                             id == JTAG_IDCODE_BOARD ? "true" : "false");
            if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0)
                wr_all(fd, b, (size_t)n);
        }
        return keep ? 0 : -1;
    }
    /* Открыть JTAG по сети (XVC, xvc.h) на `secs` секунд — только для того
     * адреса, с которого пришла эта подписанная команда. Заливка битстрима
     * дальше идёт с мака openFPGALoader'ом: `combo.py fpga <файл.jed>`. */
    if (!strcmp(path, "/api/jtag/xvc") && !strcmp(line, "POST")) {
        struct sockaddr_in peer;
        socklen_t plen = sizeof peer;
        int secs = (int)qval(query, "secs", 600);
        if (getpeername(fd, (struct sockaddr *)&peer, &plen) != 0) {
            fail(fd, keep, 500, "Internal Server Error", "no peer address");
        } else if (jtag_xvc_open(peer.sin_addr.s_addr, secs) != 0) {
            fail(fd, keep, 501, "Not Implemented", "no JTAG on this build");
        } else {
            char b[64];
            int n = snprintf(b, sizeof b, "{\"port\":%d,\"secs\":%d}\n",
                             XVC_PORT, secs);
            if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0)
                wr_all(fd, b, (size_t)n);
        }
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/board") && !strcmp(line, "GET")) {
        api_board(fd, keep);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/fpga") && !strcmp(line, "GET")) {
        char *b = (char *)srv_buf;      /* не на стеке dispatch: он общий для всех запросов */
        int n = fpga_json(b, 512);
        if (n >= 512) n = 511;
        if (n > 0 && say(fd, keep, 200, "OK", "application/json", n, 0) == 0)
            wr_all(fd, b, (size_t)n);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/fpga/part") && !strcmp(line, "POST")) {
        api_fpga_part(fd, keep, query, bodybuf, body_len);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/fpga/flash") && !strcmp(line, "POST")) {
        api_fpga_flash(fd, keep, query);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/screen/stream") && !strcmp(line, "GET")) return api_screen_stream(fd, query);
    if (!strcmp(path, "/api/screen") && !strcmp(line, "GET")) {
        api_screen(fd, keep, query);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/font") && !strcmp(line, "GET")) {
        api_font(fd, keep);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/audio") && !strcmp(line, "GET")) {
        api_audio(fd, keep, query);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/palog") && !strcmp(line, "GET")) {
        api_palog(fd, keep);
        return keep ? 0 : -1;
    }
    /* Какую морду отдавать по «/». Распоряжение — под подписью, как всё. */
    if (!strcmp(path, "/api/ui") && !strcmp(line, "POST")) {
        unsigned long ui = qval(query, "n", UI_COUNT);
        char out[32];
        int n;
        if (ui < UI_NC || ui >= UI_COUNT || !cfg->ui_set || cfg->ui_set((int)ui) < 0) {
            fail(fd, keep, 400, "Bad Request", "n is 1 or 2");
            return keep ? 0 : -1;
        }
        n = snprintf(out, sizeof out, "{\"ui\":%lu}\n", ui);
        if (say(fd, keep, 200, "OK", "application/json", n, 0) == 0) wr_all(fd, out, (size_t)n);
        return keep ? 0 : -1;
    }
    /* Громкость одного источника, сразу (морда двигает её стрелками):
     * POST /api/board/vol?src=0..7&vol=0..15 (hdl/mixer.v, слой пользователя). */
    if (!strcmp(path, "/api/board/vol") && !strcmp(line, "POST")) {
        unsigned long sv = qval(query, "src", 99), vv = qval(query, "vol", 99);
        if (!board_has_mix()) fail(fd, keep, 501, "Not Implemented", "board not found");
        else if (board_set_vol((int)sv, (int)vv) != 0) fail(fd, keep, 400, "Bad Request", "src 0..7, vol 0..15");
        else {
            const char *b = "{\"ok\":true}\n";
            if (say(fd, keep, 200, "OK", "application/json", (int)strlen(b), "Cache-Control: no-store\r\n") == 0)
                wr_all(fd, b, strlen(b));
        }
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/board/settings") && !strcmp(line, "POST")) {
        api_board_settings(fd, keep, query);
        return keep ? 0 : -1;
    }
    if ((!strcmp(path, "/api/board/keys") || !strcmp(path, "/api/board/loader"))
        && !strcmp(line, "POST")) {
        api_board_act(fd, keep, query, path[11] == 'l');
        return keep ? 0 : -1;
    }
    /* Обнулить счётчики наблюдателя за шиной. Без этого насыщенный счётчик
     * говорит лишь «за всё время с включения хоть раз было»; со сбросом можно
     * мерить заданный отрезок — скажем, минуту прогона теста. */
    if (!strcmp(path, "/api/diag/clear") && !strcmp(line, "POST")) {
        const char *b = "{\"ok\":true}\n";
        ata_kvaz_diag_clr();
        if (say(fd, keep, 200, "OK", "application/json",
                (long)strlen(b), 0) == 0)
            wr_all(fd, b, strlen(b));
        return keep ? 0 : -1;
    }
    /* Счётчик падений платы (main_esp.c) — обнуляется только так. */
    if (!strcmp(path, "/api/health/clear") && !strcmp(line, "POST")) {
        const char *b = "{\"ok\":true}\n";
        if (!cfg->health_clear || cfg->health_clear() < 0)
            fail(fd, keep, 501, "Not Implemented", "no crash counter on this build");
        else if (say(fd, keep, 200, "OK", "application/json",
                     (long)strlen(b), 0) == 0)
            wr_all(fd, b, strlen(b));
        return keep ? 0 : -1;
    }
    /* Заморозка защёлки адреса — опыт, разбор в hdl/vu_bus.v. Уровень в ПЛИС,
     * по сбросу кристалла возвращается в ноль. */
    if ((!strcmp(path, "/api/ceby/cas") || !strcmp(path, "/api/ceby/stb"))
        && !strcmp(line, "POST")) {
        const char *b = "{\"ok\":true}\n";
        ata_kvaz_ceby(path[10] == 'c');
        if (say(fd, keep, 200, "OK", "application/json",
                (long)strlen(b), 0) == 0)
            wr_all(fd, b, strlen(b));
        return keep ? 0 : -1;
    }
    if ((!strcmp(path, "/api/cegate/on") || !strcmp(path, "/api/cegate/off"))
        && !strcmp(line, "POST")) {
        const char *b = "{\"ok\":true}\n";
        ata_kvaz_cegate(path[12] == 'o' && path[13] == 'n');
        if (say(fd, keep, 200, "OK", "application/json",
                (long)strlen(b), 0) == 0)
            wr_all(fd, b, strlen(b));
        return keep ? 0 : -1;
    }
    if ((!strcmp(path, "/api/latch/on") || !strcmp(path, "/api/latch/off"))
        && !strcmp(line, "POST")) {
        const char *b = "{\"ok\":true}\n";
        ata_kvaz_latch(path[11] == 'o' && path[12] == 'n');
        if (say(fd, keep, 200, "OK", "application/json",
                (long)strlen(b), 0) == 0)
            wr_all(fd, b, strlen(b));
        return keep ? 0 : -1;
    }
    if ((!strcmp(path, "/api/vid/pola") || !strcmp(path, "/api/vid/polb"))
        && !strcmp(line, "POST")) {
        const char *b = "{\"ok\":true}\n";
        ata_kvaz_vid_pol(path[12] == 'b');
        if (say(fd, keep, 200, "OK", "application/json",
                (long)strlen(b), 0) == 0)
            wr_all(fd, b, strlen(b));
        return keep ? 0 : -1;
    }
    if ((!strcmp(path, "/api/vid/on") || !strcmp(path, "/api/vid/off"))
        && !strcmp(line, "POST")) {
        const char *b = "{\"ok\":true}\n";
        ata_kvaz_vid(path[9] == 'o' && path[10] == 'n');
        if (say(fd, keep, 200, "OK", "application/json",
                (long)strlen(b), 0) == 0)
            wr_all(fd, b, strlen(b));
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/reset") && !strcmp(line, "POST")) {
        int rc = ata_reset_start();
        if (rc != ATA_OK) fail(fd, keep, 502, "Bad Gateway", ata_strerror(rc));
        else {
            const char *b = "{\"drive\":\"resetting\"}\n";
            if (say(fd, keep, 202, "Accepted", "application/json",
                    (long)strlen(b), 0) == 0)
                wr_all(fd, b, strlen(b));
        }
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/flush") && !strcmp(line, "POST")) {
        int rc = ata_flush();
        if (rc != ATA_OK) fail(fd, keep, 502, "Bad Gateway", ata_strerror(rc));
        else {
            const char *b = "{\"ok\":true}\n";
            if (say(fd, keep, 200, "OK", "application/json", (long)strlen(b), 0) == 0)
                wr_all(fd, b, strlen(b));
        }
        return keep ? 0 : -1;
    }
    if (!strncmp(path, "/api/sectors/", 13)) {
        char *end;
        unsigned long lba = strtoul(path + 13, &end, 10);
        unsigned long count;

        if (end == path + 13 || *end) {
            fail(fd, keep, 400, "Bad Request", "malformed sector number");
            return keep ? 0 : -1;
        }
        if (lba > 0x0FFFFFFFul) {
            fail(fd, keep, 416, "Range Not Satisfiable", "sector number outside LBA28");
            return keep ? 0 : -1;
        }
        if (!strcmp(line, "GET")) {
            count = qval(query, "count", 1);
            if (count < 1 || count > HTTP_MAX_COUNT) {
                fail(fd, keep, 400, "Bad Request", "count out of range");
                return keep ? 0 : -1;
            }
            return api_read(fd, keep, (uint32_t)lba, (uint32_t)count);
        }
        if (!strcmp(line, "PUT"))
            return api_write(fd, keep, cfg, (uint32_t)lba, bodybuf, body_len);

        fail(fd, keep, 405, "Method Not Allowed", "GET and PUT only");
        return keep ? 0 : -1;
    }
    if ((!strcmp(path, "/api/soft") || !strncmp(path, "/api/soft/", 10)) && !strcmp(line, "GET")) {
        api_soft(fd, keep, path[9] ? path + 10 : "");
        return keep ? 0 : -1;
    }
    /* файлы карты и винт-папка — общий с rev4 API (см. api_sd_ls) */
    if (!strcmp(path, "/api/sd/ls") && !strcmp(line, "GET")) return api_sd_ls(fd, keep, query);
    if (!strcmp(path, "/api/sd/get") && !strcmp(line, "GET")) return api_sd_get(fd, keep, query);
#ifdef ESP_PLATFORM
    if (!strcmp(path, "/api/sd/bench") && !strcmp(line, "GET")) return api_sd_bench(fd, keep, query);
#endif
    /* Замер сети без карты и файлов (16.12.2026): GET /api/netbench?kb=N отдаёт N КБ нулей из srv_buf */
    if (!strcmp(path, "/api/netbench") && !strcmp(line, "GET")) {
        long left = (long)qval(query, "kb", 256) * 1024;
        if (left > 8L * 1024 * 1024) left = 8L * 1024 * 1024;
        memset(srv_buf, 0, SRV_BUF);
        if (say(fd, keep, 200, "OK", "application/octet-stream", left, 0) != 0) return -1;
        while (left > 0) {
            size_t k = left > SRV_BUF ? SRV_BUF : (size_t)left;
            if (wr_all(fd, srv_buf, k) < 0) return -1;
            left -= (long)k;
        }
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/sd/put") && !strcmp(line, "POST")) {
        api_sd_put(fd, keep, query, bodybuf, body_len);
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/sd/mv") && !strcmp(line, "GET")) { api_sd_mvrm(fd, keep, query, 1); return keep ? 0 : -1; }
    if (!strcmp(path, "/api/sd/rm") && !strcmp(line, "POST")) { api_sd_mvrm(fd, keep, query, 0); return keep ? 0 : -1; }
    if ((!strcmp(path, "/api/sd/mkdir") || !strcmp(path, "/api/sd/rmdir")) && !strcmp(line, "POST")) {
        api_sd_dir(fd, keep, query, path[8] == 'm');
        return keep ? 0 : -1;
    }
    if (!strcmp(path, "/api/hdd/list") && !strcmp(line, "GET")) return api_hdd_list(fd, keep, 0);
    if (!strcmp(path, "/api/hdd/rescan") && !strcmp(line, "POST")) return api_hdd_list(fd, keep, 1);
    /* rev5: SD-карта, квазидиск, живая дискета (hdd_esp.c). */
    if (!strncmp(path, "/api/rev5", 9)) {
        char *out = (char *)srv_buf;      /* общий буфер сервера, serve.h */
        int code = rev5_api(line, path, query ? query : "", out, SRV_BUF);
        if (code) {
            size_t n = strlen(out);
            if (code == 200) {
                if (say(fd, keep, 200, "OK", "application/json", (long)n,
                        "Cache-Control: no-store\r\n") == 0)
                    wr_all(fd, out, n);
            } else fail(fd, keep, code, code == 404 ? "Not Found" : code == 409 ? "Conflict"
                                       : code == 503 ? "Service Unavailable" : "Bad Request", out);
            return keep ? 0 : -1;
        }
    }
    fail(fd, keep, 404, "Not Found", "no such path");
    return keep ? 0 : -1;
}

/* ------------------------------------------------- неблокирующий приём запроса
 *
 * Прежде http_request читал заголовок и тело блокирующим recv: пока клиент А
 * досылал тело заливки (SO_RCVTIMEO 5 с на вызов, RD_MAX_S 60 с на тело), весь
 * однопоточный сервер стоял, и прочие клиенты ждали секунды (18.12.2026: ответы
 * по 5-100 с и «request failed, close» при нескольких заливках на SD).
 *
 * Теперь цикл (serve.c) копит запрос на соединение сам: http_rq_feed читает
 * сокет только тем, что уже в нём лежит (MSG_DONTWAIT), и возвращает 1, когда
 * запрос можно отдавать обработчику, не ожидая сети:
 *   - заголовок принят целиком;
 *   - тело до HTTP_MAX_BODY (все JSON-вызовы, части заливок на SD, малые PUT
 *     WebDAV) лежит в буфере целиком. Буфер берётся, когда стал известен
 *     Content-Length, и из PSRAM (big_alloc);
 *   - потоковые тела (OTA, PUT WebDAV больше предела или chunked) начинаются с
 *     готового заголовка, а остаток обработчик по-прежнему дочитывает
 *     блокирующе (rd_all, RD_MAX_S).
 * Состояние запроса живёт, пока запрос принимается: после ответа serve.c
 * освобождает его (http_rq_free), и простаивающее keep-alive-соединение не
 * держит ничего. */
#define RQ_HDR_MAX_S   20               /* заголовок целиком за столько секунд с первого байта */
#define RQ_BODY_BUDGET (96 * 1024)      /* тел, принимаемых одновременно (PSRAM) */

enum { RQ_HDR, RQ_BODY, RQ_WAIT, RQ_READY };

struct http_rq {
    uint32_t t0;            /* первый байт запроса; в теле -- конец заголовка */
    size_t   got;           /* байт в hdr (заголовок и прихваченное за ним тело) */
    size_t   hlen;          /* длина заголовка с \r\n\r\n; 0, пока не принят */
    long     body_len;
    uint8_t *bodybuf;       /* тело целиком (big_alloc) или 0 */
    size_t   body_got;
    int      mode;
    int      err;           /* errno последней ошибки приёма, 0 -- клиент закрыл (журнал) */
    char     hdr[HDR_MAX + 1];
};

static size_t rq_inflight;              /* байт в bodybuf у всех соединений */

http_rq_t *http_rq_new(uint32_t now)
{
    http_rq_t *q = big_alloc(sizeof *q);
    if (!q) return 0;
    memset(q, 0, offsetof(http_rq_t, hdr));
    q->t0 = now;
    return q;
}

static void rq_drop_body(http_rq_t *q)
{
    if (!q->bodybuf) return;
    rq_inflight -= (size_t)q->body_len;
    free(q->bodybuf);
    q->bodybuf = 0;
}

void http_rq_free(http_rq_t *q)
{
    if (!q) return;
    rq_drop_body(q);
    free(q);
}

/* Ждёт памяти под тело: serve.c не опрашивает сокет, но зовёт feed каждый виток. */
int http_rq_waiting(const http_rq_t *q) { return q && q->mode == RQ_WAIT; }

/* Сколько секунд запросу уже ждут: в заголовке -- с первого байта, в теле и в
 * ожидании памяти -- с конца заголовка. Часы свои, а не витка цикла: serve.c
 * читает время один раз на виток, а обработчики соседей идут по 0,1-3 с (запись
 * на SD), и время витка отстаёт от метки, поставленной в rq_take_body. Разность
 * беззнаковых тогда выходила огромной, и запрос, у которого тело ещё шло,
 * считался просроченным (18.12.2026: обрывы при 2-6 заливках по keep-alive). */
int http_rq_age(const http_rq_t *q)
{
    int32_t d = (int32_t)(now_s() - q->t0);
    return d < 0 ? 0 : d;
}

/* 1 -- срок вышел: заголовок не принят за RQ_HDR_MAX_S с первого байта, тело --
 * за RD_MAX_S с конца заголовка. */
int http_rq_expired(const http_rq_t *q)
{
    if (!q || q->mode == RQ_READY) return 0;
    return http_rq_age(q) > (q->mode == RQ_HDR ? RQ_HDR_MAX_S : RD_MAX_S);
}

int http_rq_mode(const http_rq_t *q) { return q ? q->mode : -1; }
/* Для журнала: режим приёма (0-3), принято байт, errno, возраст, одним словом на два числа. */
int http_rq_diag(const http_rq_t *q, int *b)
{
    *b = (q->err << 16) | (http_rq_age(q) & 0xFFFF);
    return (q->mode << 24) | (int)((q->mode == RQ_BODY ? q->body_got : q->got) & 0xFFFFFF);
}
int http_rq_empty(const http_rq_t *q) { return !q || q->got == 0; }

/* Content-Length и «потоковость» запроса по принятому заголовку. */
static int rq_classify(http_rq_t *q)
{
    const char *p, *end = q->hdr + q->hlen;
    const char *t = strchr(q->hdr, ' ');        /* цель запроса */

    q->body_len = 0;
    for (p = q->hdr; p < end; p++)
        if ((*p == 'C' || *p == 'c') && p != q->hdr && p[-1] == '\n' &&
            !strncasecmp(p, "Content-Length:", 15))
            q->body_len = strtol(p + 15, 0, 10);
    if (!t) return 0;
    t++;
    /* OTA и PUT WebDAV (большой или chunked) текут кусками прямо в обработчик. */
    if (!strncmp(q->hdr, "POST ", 5) && !strncmp(t, "/api/ota", 8)) return 1;
    if (!strncmp(t, "/dav", 4) && (t[4] == ' ' || t[4] == '/' || t[4] == '?') &&
        (q->body_len > HTTP_MAX_BODY || (q->body_len <= 0 && !strncmp(q->hdr, "PUT ", 4))))
        return 1;
    return 0;
}

/* Выделить тело под Content-Length, если на него хватает общего запаса. 1 --
 * дальше принимать нечего (тело уже целиком или будет блокирующий путь). */
static int rq_take_body(http_rq_t *q)
{
    size_t have = q->got - q->hlen;
    if (rq_inflight && rq_inflight + (size_t)q->body_len > RQ_BODY_BUDGET) { q->mode = RQ_WAIT; return 0; }
    if (body_fits(q->body_len)) q->bodybuf = big_alloc((size_t)q->body_len);
    if (!q->bodybuf) { q->mode = RQ_READY; return 1; }      /* 503 или дочитывание, как раньше, в http_request */
    rq_inflight += (size_t)q->body_len;
    if (have > (size_t)q->body_len) have = (size_t)q->body_len;
    memcpy(q->bodybuf, q->hdr + q->hlen, have);
    q->body_got = have;
    q->mode = RQ_BODY;
    q->t0 = now_s();
    return 0;
}

/* Принять, что есть в сокете, не ожидая. 0 -- ждём ещё (вернуться в poll),
 * 1 -- запрос можно отдавать http_request, -1 -- закрыть (ответ, если он был
 * нужен, уже отправлен). */
int http_rq_feed(int fd, http_rq_t *q)
{
    for (;;) {
        ssize_t k;
        if (q->mode == RQ_READY) return 1;
        if (q->mode == RQ_WAIT) {
            if (rq_take_body(q)) return 1;
            if (q->mode == RQ_WAIT) return 0;
        }
        if (q->mode == RQ_HDR) {
            char *e;
            size_t from = q->got >= 3 ? q->got - 3 : 0;
            k = recv(fd, q->hdr + q->got, HDR_MAX - q->got, MSG_DONTWAIT);
            if (k == 0) return -1;
            if (k < 0) { if (errno == EINTR) continue; if (errno == EAGAIN || errno == EWOULDBLOCK) return 0; q->err = errno; return -1; }
            hangwd_progress();
            q->got += (size_t)k;
            q->hdr[q->got] = '\0';
            e = strstr(q->hdr + from, "\r\n\r\n");
            if (!e) {
                if (q->got >= HDR_MAX) {
                    fail(fd, 0, 431, "Request Header Fields Too Large", "request header too large");
                    return -1;
                }
                continue;
            }
            q->hlen = (size_t)(e - q->hdr) + 4;
            if (rq_classify(q) || q->body_len <= 0 || q->body_len > HTTP_MAX_BODY) { q->mode = RQ_READY; return 1; }
            q->mode = RQ_WAIT;          /* дальше rq_take_body */
            continue;
        }
        /* RQ_BODY */
        if (q->body_got >= (size_t)q->body_len) { q->mode = RQ_READY; return 1; }
        k = recv(fd, q->bodybuf + q->body_got, (size_t)q->body_len - q->body_got, MSG_DONTWAIT);
        if (k == 0) return -1;
        if (k < 0) { if (errno == EINTR) continue; if (errno == EAGAIN || errno == EWOULDBLOCK) return 0; q->err = errno; return -1; }
        hangwd_progress();
        q->body_got += (size_t)k;
    }
}

/* Принятый запрос q (http_rq_feed вернул 1). Тело, если оно помещалось, уже в
 * q->bodybuf; потоковое и слишком большое обработчик дочитывает сам. */
int http_request(int fd, const http_cfg_t *cfg, http_rq_t *q)
{
    char *hdr = q->hdr;
    char *body, *line, *path, *query, *qmark, *ver;
    uint8_t body_hash[SHA256_SIZE], *bodybuf = 0;
    size_t got = q->got, body_have = 0;
    long body_len = q->body_len;
    int keep = 1, buffered = q->bodybuf && q->body_got >= (size_t)q->body_len;

    resp_t0 = now_s();              /* срок ответа (wr_all) — и для 304 без say */
    body = hdr + q->hlen;
    body_have = buffered ? (size_t)body_len : got - q->hlen;

    {   char *p;
        for (p = hdr; p < body; p++) {
            /* Заголовки ищем без учёта регистра, как велит стандарт. */
            /* Content-Length разобран при приёме (rq_classify). */
            if ((*p == 'C' || *p == 'c') && !strncasecmp(p, "Connection:", 11)) {
                char *v = p + 11;
                while (*v == ' ') v++;
                if (!strncasecmp(v, "close", 5)) keep = 0;
            }
        }
    }

    line = hdr;
    path = strchr(line, ' ');
    if (!path) { fail(fd, 0, 400, "Bad Request", "malformed request"); return -1; }
    *path++ = '\0';
    ver = strchr(path, ' ');
    if (!ver) { fail(fd, 0, 400, "Bad Request", "malformed request"); return -1; }
    *ver++ = '\0';
    /* HTTP/1.0 держать соединение не просит, если только не сказал явно. */
    if (!strncmp(ver, "HTTP/1.0", 8)) keep = 0;

    srvwd_what(line, path);             /* что делал сервер, если он встанет (srvwd.h) */

    /* Путь с запросом целиком — его покрывает подпись, иначе «?count=64» можно
     * было бы подменить безнаказанно. Разделяем на месте и помним, где стоял
     * «?»: на время проверки подписи его возвращают (check_sig). Копия в
     * буфере до 320 знаков, как было, обрезала длинный путь, и подпись
     * честного запроса с кириллицей в имени (6 знаков на букву) не сходилась. */
    query = strchr(path, '?');
    qmark = query;
    if (query) *query++ = '\0';
    hangwd_request(line, path);     /* что делает сервер: в сводке сторожа зависаний (hangwd.h) */

    /* WebDAV к SD-карте (dav.h): свой вход по Basic, мимо подписи — клиенты
     * WebDAV её не умеют. Пускает только в /dav, ни в один вызов платы. */
    if (!strncmp(path, "/dav", 4) && (path[4] == '\0' || path[4] == '/')) {
        sdput_close();                  /* размеры и файлы — настоящие (sd_put.c) */
        /* тело, что поместилось, лежит в q->bodybuf; хозяин -- q, освободит serve.c */
        return dav_request(fd, keep, line, path + 4, hdr, body, buffered ? (const char *)q->bodybuf : body,
                           body_have, body_len);
    }

    /* Вызов выдаётся БЕЗ подписи — с него всё и начинается. Состояния он не
     * заводит (см. auth.h), поэтому дёргать его без счёта бесполезно. */
    if (!strcmp(path, "/api/challenge") && !strcmp(line, "GET")) {
        char nonce[AUTH_NONCE_HEX + 1], out[128];
        int k;
        if (body_len > 0 && drain(fd, body_len, (const uint8_t *)body, body_have) < 0)
            keep = 0;
        if (!cfg->auth || !auth_on(cfg->auth)) {
            fail(fd, keep, 404, "Not Found", "authentication is disabled");
            return keep ? 0 : -1;
        }
        auth_challenge(cfg->auth, now_s(), nonce);
        k = snprintf(out, sizeof out, "{\"nonce\":\"%s\",\"ttl\":%u}\n",
                     nonce, (unsigned)AUTH_TTL_S);
        if (say(fd, keep, 200, "OK", "application/json", k, 0) == 0)
            wr_all(fd, out, (size_t)k);
        return keep ? 0 : -1;
    }

    /* ОБНОВЛЕНИЕ ИДЁТ МИМО ОБЩЕГО ПУТИ, и не по прихоти: прошивка весит около
     * мегабайта, а свободной памяти на плате сотни килобайт. Держать тело
     * целиком, как держат его все прочие запросы, тут нельзя.
     *
     * Значит и подпись проверяется иначе — не до дела, а после. Данные текут в
     * запасной раздел, хеш считается по дороге, и лишь когда он сошёлся с
     * подписью, новая прошивка объявляется загрузочной. Не сошёлся — раздел
     * остаётся невостребованным, будто ничего и не было. */
    if (!strncmp(path, "/api/ota", 8) && !strcmp(line, "POST")) {
        sdput_close();                  /* после OTA — перезапуск */
        return api_ota(fd, keep, cfg, path, qmark, line,
                       hdr, body, body_have, body_len);
    }

    /* Тело читается ЦЕЛИКОМ и до всего прочего: его хеш входит в подпись, и
     * проверять её после того, как сектора уже записаны, было бы поздно. */
    if (body_len > 0) {
        if (body_len > HTTP_MAX_BODY) {
            if (drain(fd, body_len, (const uint8_t *)body, body_have) < 0) keep = 0;
            fail(fd, keep, 413, "Payload Too Large", "body over the limit");
            return keep ? 0 : -1;
        }
        if (buffered) {                 /* принято целиком при приёме: хозяин теперь мы */
            bodybuf = q->bodybuf;
            q->bodybuf = 0;
            rq_inflight -= (size_t)body_len;
        } else
            bodybuf = body_fits(body_len) ? big_alloc((size_t)body_len) : 0;
        if (!bodybuf) {
            if (drain(fd, body_len, (const uint8_t *)body, body_have) < 0) keep = 0;
            fail(fd, keep, 503, "Service Unavailable", "out of memory");
            return keep ? 0 : -1;
        }
        if (!buffered) {
            size_t take = body_have < (size_t)body_len ? body_have : (size_t)body_len;
            memcpy(bodybuf, body, take);
            if (take < (size_t)body_len &&
                rd_all(fd, bodybuf + take, (size_t)body_len - take) < 0) {
                free(bodybuf);
                return -1;
            }
        }
    }
    combo_sha256(bodybuf, (size_t)(body_len > 0 ? body_len : 0), body_hash);

    /* Проверка доступа. Статика идёт без неё: подписать обычную загрузку
     * страницы браузер не может, её тянет он сам, а не наш скрипт. Секретов в
     * статике нет — см. оговорку в http.h. */
    /* Настройка идёт без подписи — но ТОЛЬКО в режиме настройки. У платы,
     * которая уже в сети, /api/setup отвечает «не в режиме настройки», и мимо
     * проверки этот путь не пускает никого. */
    if (cfg->auth && auth_on(cfg->auth) && !strncmp(path, "/api/", 5) &&
        !(cfg->setup && !strncmp(path, "/api/setup", 10))) {
        char n[AUTH_NONCE_HEX + 8], q[24], m[SHA256_SIZE * 2 + 8], msg[128];
        /* Повтор безразличен везде, кроме сброса привода: там он не действие
         * над данными, а рывок железа. Ему нужна уже заведённая сессия. */
        int need = !strcmp(path, "/api/reset") || !strcmp(path, "/api/unlock");
        int rc;
        if (qmark) *qmark = '?';
        rc = auth_check(cfg->auth, now_s(),
                        hdr_val(hdr, body, "X-Combo-Nonce", n, sizeof n),
                        hdr_val(hdr, body, "X-Combo-Seq", q, sizeof q),
                        hdr_val(hdr, body, "X-Combo-Mac", m, sizeof m),
                        line, path, body_hash, need);
        if (qmark) *qmark = '\0';
        if (rc != AUTH_OK) {
            free(bodybuf);
            snprintf(msg, sizeof msg, "%s", auth_strerror(rc));
            fail(fd, keep, rc == AUTH_HELD ? 429 : 401,
                 rc == AUTH_HELD ? "Too Many Requests" : "Unauthorized", msg);
            return keep ? 0 : -1;
        }
    }

    if (!hdr_val(hdr, body, "If-None-Match", req_inm, sizeof req_inm)) req_inm[0] = '\0';
    {
        int r;
        /* Законно долгие вызовы без обмена по сети: прошивка ПЛИС (стирание и запись
         * флеша кристалла) и ручные операции JTAG. Срок конечный (hangwd.h). */
        int slow = !strcmp(path, "/api/fpga/flash") || !strncmp(path, "/api/jtag/", 10);
        if (slow) { hangwd_busy(420); srvwd_disarm(); }     /* запасной сторож (90 с) о busy не знает */
        r = dispatch(fd, keep, cfg, line, path, query, bodybuf, body_len);
        if (slow) hangwd_idle();
        free(bodybuf);
        return r;
    }
}

/* http_serve_conn убрана. Она обслуживала соединение сама, но её никто не
   звал: сервер устроен иначе — один цикл на все сокеты, см. serve.c. Пока она
   лежала здесь, казалось, что TCP_NODELAY выставлен, а он не выставлялся
   нигде. Мёртвый код опасен ровно этим: он отвечает на вопрос, которого ему не
   задавали. */

void http_tick(uint32_t now)
{
    sdput_tick(now);                    /* заливка на карту замолчала — закрыть файл */
}
