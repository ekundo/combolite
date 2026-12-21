/* rev5: виртуальный дисковод на ESP — образ .fdd с карты как привод для ВГ93
 * платы. Поток и разбор записи — vfd_mfm.c (переносимый, проверен ядром ВГ93
 * в hdl/tb_vfd_mfm.v); здесь — железо S3. ПЛИС подменяет привод A: или B:
 * линиями vfd_* (hdl/top.v, раздел ВГ93; буква — разряды 4..3 команды 4Ah).
 *
 * ЧТЕНИЕ. Дорожка — поток отсчётов по 1 мкс (vfd_mfm.h), его гонит I2S: такт
 * 1 МГц, кадр — два слота по 16 разрядов, данные — на IO48, такт и выбор
 * слова никуда не выведены. Задача пишет оборот за оборотом без пауз, DMA
 * держит очередь. Индекс — по счёту отданного DMA (on_sent): оборот пройден
 * — импульс 1 мс на IO42, отметка времени для разбора записи.
 *
 * ШАГИ. STEP (IO16) — прерывание по фронту, DIR (IO17) — к центру единицей
 * (hdl/top.v: vfd_dir = ~c_dir_n). Дорожка меняется — задача собирает новую в
 * запасной буфер и подменяет на следующем обороте; TRK00 (IO2) — на нуле.
 * Сторона — уровень IO18.
 *
 * ЗАПИСЬ. RMT принимает WDATA (IO21) с разрешением 1 мкс, приём кончается на
 * 20 мкс тишины — это конец записи сектора. Какой сектор писали, говорит
 * время подъёма WGATE (IO8) от индекса: ближайшее начало поля данных
 * (mfm_data_at). Разобранное с верной CRC ложится в образ и в поток.
 * Форматирование (Write Track): геометрия образа одна, поэтому первое поле данных (FORMAT.COM набивает дорожку
 * одним байтом) кладётся во все пять секторов дорожки (take_format).
 *
 * НЕ ЗАПУСКАЛОСЬ НА ПЛАТЕ: смещение индекса относительно потока (глубина
 * очереди DMA) и полярность импульсов на живой ПЛИС — сверить первым делом. */
#include "sdkconfig.h"
#ifdef CONFIG_COMBO_REV5
#include "vfd_esp.h"
#include "vfd_mfm.h"

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "driver/rmt_rx.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "vfd";

#define PIN_STEP  16
#define PIN_DIR   17
#define PIN_SIDE  18
#define PIN_WGATE 8
#define PIN_WDATA 21
#define PIN_RDATA 48
#define PIN_INDEX 42
#define PIN_TRK00 2
#define PIN_WPT   1
#define PIN_RDY   3

#define CYL_MAX   83
#define TRACK     (MFM_SECTORS * MFM_SECLEN)
#define RX_SYMS   1024                      /* буфер приёма RMT: два узла DMA по 512 символов. Драйвер берёт не больше 2*4092 байт
                                             * (mem_block_symbols = 64 -> 2 узла), прежние 32 КБ rmt_receive отклонял, а arm_rx
                                             * не смотрел на ответ: запись через дисковод не принималась вовсе */
#define WR_SYMS   9000                      /* принято одной записью: сектор — 6000 импульсов, весь из FF — 8330 */
#define WR_TRACK  12000                     /* импульсов выше этого — Write Track (дорожка 20000 и больше), не сектор */

static FILE *img;
/* img закрывает и открывает заново vfd_start/vfd_stop из задачи HTTP или vchan (смена настроек), пока vfd_task читает
 * и пишет через него: без замка fread шёл по уже освобождённому FILE и дескриптору FatFs (аудит падений 18.12.2026). */
static SemaphoreHandle_t img_mx;
static char  img_path[96];
static void (*wr_hook)(void);              /* после записи сектора в файл: винт забывает открытые файлы (hdd_esp.c) */
static int   img_ro;
static volatile int cyl, cur_cyl = -1, cur_side = -1;
static volatile int inval;                  /* образ изменился под тем же положением головки: собрать на границе оборота */
static uint8_t *buf[2];                     /* поток I2S: текущий и запасной */
static int      cur;
/* Дорожка образа и разбор записи — из кучи при первом vfd_start, а не
 * статикой (17.11.2026): 38 КБ внутренней памяти были заняты и у платы, где
 * виртуальным дисководом не пользуются. Промежутки записи (32 КБ) и сектор —
 * в PSRAM: их трогает только процессор. Дорожку читает карта, ей — сперва
 * внутренняя (DMA без промежуточного буфера). */
static uint8_t  *track;                     /* TRACK байт */
static uint16_t *gaps;                      /* WR_SYMS * 2 промежутка */
static uint8_t  *wdata;                     /* сектор записи, MFM_SECLEN */
static i2s_chan_handle_t tx;
static rmt_channel_handle_t rx;
static rmt_symbol_word_t *syms;             /* буфер приёма RMT (внутренняя память, DMA) */
static rmt_symbol_word_t *wacc;             /* PSRAM: сюда ISR копирует блоки по мере приёма (на WR_SYMS символов) */
static rmt_symbol_word_t *wsyms;            /* PSRAM: копия принятого для разбора; приём перезаряжается до разбора, следующий сектор не теряется */
struct wr_ev { uint32_t n, total; };        /* принято в wacc, всего символов записи (сверх WR_SYMS не копируется) */
static volatile uint32_t wacc_n, wtotal;
static QueueHandle_t wr_q;
static volatile int64_t index_us, wgate_us;
static volatile uint32_t sent;              /* байт потока отдано DMA в этом обороте */
static esp_timer_handle_t idx_off;
static TaskHandle_t task;

/* -------------------------------------------------------------- поток */

/* 16-разрядный слот I2S уходит старшим разрядом вперёд, а в памяти лежит
 * младшим байтом: пары байтов потока меняются местами. */
static void swap_pairs(uint8_t *p)
{
    int i;
    for (i = 0; i < MFM_BYTES; i += 2) { uint8_t t = p[i]; p[i] = p[i + 1]; p[i + 1] = t; }
}

static void build(int c, int s, uint8_t *out)
{
    size_t got = 0;
    xSemaphoreTake(img_mx, portMAX_DELAY);
    if (img && fseek(img, (long)(c * 2 + s) * TRACK, SEEK_SET) == 0) got = fread(track, 1, TRACK, img);
    xSemaphoreGive(img_mx);
    if (got < TRACK) memset(track + got, 0xE5, TRACK - got);
    mfm_track(track, c, s, out);
    swap_pairs(out);
}

static void idx_clear(void *arg) { (void)arg; gpio_set_level(PIN_INDEX, 0); }

static bool IRAM_ATTR on_sent(i2s_chan_handle_t h, i2s_event_data_t *e, void *ctx)
{
    (void)h; (void)ctx;
    sent += (uint32_t)e->size;
    if (sent >= MFM_BYTES) {
        sent -= MFM_BYTES;
        index_us = esp_timer_get_time();
        gpio_set_level(PIN_INDEX, 1);
        esp_timer_start_once(idx_off, 2000);
    }
    return false;
}

static void IRAM_ATTR on_step(void *arg)
{
    (void)arg;
    if (gpio_get_level(PIN_DIR)) { if (cyl < CYL_MAX) cyl++; }
    else if (cyl > 0) cyl--;
    gpio_set_level(PIN_TRK00, cyl == 0);
}

static void IRAM_ATTR on_wgate(void *arg) { (void)arg; wgate_us = esp_timer_get_time(); }

/* -------------------------------------------------------------- запись */

/* Частичный приём (en_partial_rx): блок DMA отдаётся, как только заполнен, последний — по 20 мкс тишины (конец записи).
 * Копируем каждый блок в wacc; запись любой длины (Write Track — целый оборот) укладывается в одно событие. */
static bool IRAM_ATTR on_recv(rmt_channel_handle_t ch, const rmt_rx_done_event_data_t *e, void *ctx)
{
    BaseType_t woke = pdFALSE;
    (void)ch; (void)ctx;
    if (wacc && wacc_n < WR_SYMS) {
        uint32_t room = WR_SYMS - wacc_n, c = e->num_symbols < room ? (uint32_t)e->num_symbols : room;
        memcpy(wacc + wacc_n, e->received_symbols, c * sizeof *wacc);
        wacc_n += c;
    }
    wtotal += (uint32_t)e->num_symbols;
    if (e->flags.is_last) {
        struct wr_ev ev = { wacc_n, wtotal };
        wacc_n = 0; wtotal = 0;
        xQueueSendFromISR(wr_q, &ev, &woke);
    }
    return woke == pdTRUE;
}

static void arm_rx(void)
{
    rmt_receive_config_t rc = { .signal_range_min_ns = 300, .signal_range_max_ns = 20000, .flags.en_partial_rx = 1 };
    esp_err_t e = rmt_receive(rx, syms, RX_SYMS * sizeof *syms, &rc);
    if (e != ESP_OK) ESP_LOGE(TAG, "rmt_receive: %s", esp_err_to_name(e));
}

/* Импульсы -> промежутки между передними фронтами (импульс — единица), мкс. */
static int to_gaps(size_t n, uint16_t *g)
{
    size_t i;
    int k = 0, h, started = 0;
    uint32_t acc = 0;

    for (i = 0; i < n && k < WR_SYMS * 2; i++)
        for (h = 0; h < 2; h++) {
            int lvl = h ? wsyms[i].level1 : wsyms[i].level0;
            uint32_t dur = h ? wsyms[i].duration1 : wsyms[i].duration0;
            if (!dur) continue;
            if (lvl) {                          /* передний фронт */
                if (started) g[k++] = (uint16_t)(acc > 0xFFFF ? 0xFFFF : acc);
                started = 1;
                acc = 0;
            }
            acc += dur;
        }
    return k;
}

/* Сектора дорожки cur_cyl/cur_side в образ: first — номер первого (1..5), count штук подряд из data (count*1024 байт). */
static int store_sectors(int first, const uint8_t *data, int count)
{
    int ok = 0;
    xSemaphoreTake(img_mx, portMAX_DELAY);
    if (img_ro || !img) {
        xSemaphoreGive(img_mx);
        ESP_LOGW(TAG, "write to a read-only image dropped");
        return 0;
    }
    if (fseek(img, (long)((cur_cyl * 2 + cur_side) * TRACK + (first - 1) * MFM_SECLEN), SEEK_SET) == 0 &&
        fwrite(data, 1, (size_t)count * MFM_SECLEN, img) == (size_t)count * MFM_SECLEN) {
        fflush(img);
        ok = 1;
    }
    xSemaphoreGive(img_mx);
    if (ok) {
        inval = 1;                              /* поток — собрать заново, головка на месте */
        if (wr_hook) wr_hook();
    } else {
        ESP_LOGE(TAG, "card write failed");
    }
    return ok;
}

/* Write Track (форматирование). Поток целой дорожки (80 x 4E, ID и данные пяти секторов, F5..F7 уже раскрыты ВГ93)
 * по длине в образ не уложить, да и геометрия у образа одна: 5 x 1024. FORMAT.COM для Вектора набивает все сектора
 * одним байтом (E5), поэтому первое поле данных — весь результат: его копию кладём во все пять секторов дорожки.
 * Прежде форматирование не меняло образ: RMT на таком потоке переполнялся. Не разобралось поле — образ не трогаем
 * (чужая разметка: другой размер сектора, другое число секторов). */
static void take_format(uint32_t n)
{
    int k, s, rc;
    if (cur_cyl < 0) return;
    k = to_gaps(n, gaps);
    rc = mfm_decode_data(gaps, k, wdata);
    if (rc != 0) { ESP_LOGW(TAG, "format on %d/%d: first data field not decoded (%d), image untouched", cur_cyl, cur_side, rc); return; }
    for (s = 0; s < MFM_SECTORS; s++) memcpy(track + s * MFM_SECLEN, wdata, MFM_SECLEN);
    if (store_sectors(1, track, MFM_SECTORS))
        ESP_LOGI(TAG, "format %d/%d: 5 sectors filled with %02X", cur_cyl, cur_side, wdata[0]);
}

static void take_write(const struct wr_ev *ev)
{
    uint8_t *data = wdata;
    int64_t pos = (wgate_us - index_us) % 200000;
    int s, best = 1, rc, k;
    int64_t bd = 1 << 30;

    if (ev->total >= WR_TRACK) { take_format(ev->n); return; }
    if (pos < 0) pos += 200000;
    for (s = 1; s <= MFM_SECTORS; s++) {        /* строб — за 16 байт до A1 */
        int64_t d = pos - ((int64_t)mfm_data_at(s) - 16 * 32);
        if (d < 0) d = -d;
        if (d < bd) { bd = d; best = s; }
    }
    k = to_gaps(ev->n, gaps);
    rc = mfm_decode_data(gaps, k, data);
    if (rc != 0) { ESP_LOGW(TAG, "write on %d/%d not decoded (%d, %d pulses)", cur_cyl, cur_side, rc, k); return; }
    if (store_sectors(best, data, 1)) ESP_LOGI(TAG, "sector %d/%d/%d written", cur_cyl, cur_side, best);
}

/* -------------------------------------------------------------- задача */

/* ПОТОК И ГОЛОВКА. Привод с живой головкой не отдаёт данные старой дорожки после шага: пока головка едет и
 * успокаивается, на выходе нет ни меток, ни импульсов. Драйверы с собственным разбором (B-ICE.COM) на этом держатся:
 * после Seek они читают поле адреса (Read Address), по номеру дорожки в нём узнают, где головка, и если он не тот,
 * шагают ещё раз от этого номера. Старая задача смотрела на cyl и сторону раз за оборот и успевала 200 мс отдавать
 * ПРЕЖНЮЮ дорожку: Read Address возвращал чужой номер, драйвер добавлял шаги, головка уходила за дорожку 80
 * (стенд tools/vfd_stale_sim.py: seek 4 -> 18 не сходится никогда). Теперь поток режется кусками по CHUNK байт и после каждого
 * сверяется с головкой; при движении недописанное бросается, DMA идёт нулями (auto_clear), дорожку собирают, когда
 * шаги кончились (STEP_QUIET_MS без новых), и поток стартует заново с импульсом индекса. */
#define CHUNK          1250                 /* 10 мс потока (байт потока — 8 отсчётов по 1 мкс): шаг заметен не позже */
#define STEP_QUIET_MS  15                   /* шаг ВГ93 — 6..30 мс: столько тишины считаем концом движения */

static int head_moved(void) { return cyl != cur_cyl || gpio_get_level(PIN_SIDE) != cur_side; }

/* Запись сектора ВГ93: Vector пишет по сектору за команду, следующий — через 1-2 мс..36 мс. RMT одноразовый, значит
 * перезаряжать его надо сразу, а разбирать (карта, CRC) по копии, иначе следующий сектор того же оборота пропал бы молча
 * (раньше запись принималась раз в оборот, после его конца). Принятое сразу попадает в поток: тот же оборот Vector
 * читает записанное, а не прежние данные (проверка записи, копирование). Образ собирается в запасной буфер и
 * подменяется на границе куска: оба буфера — одна и та же дорожка, поток не рвётся, кроме паузы на карту. */
static void service_writes(void)
{
    struct wr_ev ev;
    while (xQueueReceive(wr_q, &ev, 0) == pdTRUE) {
        if (ev.n > WR_SYMS) ev.n = WR_SYMS;
        if (wsyms && wacc) memcpy(wsyms, wacc, ev.n * sizeof *wacc);
        arm_rx();                               /* wacc свободен: следующая запись копится в него, разбор идёт по wsyms */
        if (wsyms && wacc) take_write(&ev);
    }
    if (inval && !head_moved()) {
        build(cur_cyl, cur_side, buf[cur ^ 1]);
        cur ^= 1;
        inval = 0;
    }
}

static void vfd_task(void *arg)
{
    (void)arg;
    for (;;) {
        size_t done;
        size_t off;

        if (head_moved()) {                     /* головка пошла: старый поток уже нулевой, ждём конца шагов */
            int c, s;
            for (;;) {
                c = cyl; s = gpio_get_level(PIN_SIDE);
                vTaskDelay(pdMS_TO_TICKS(STEP_QUIET_MS));
                if (c == cyl && s == gpio_get_level(PIN_SIDE)) break;
            }
            build(c, s, buf[cur ^ 1]);
            cur ^= 1;
            cur_cyl = c; cur_side = s;
            inval = 0;
            sent = 0;                           /* оборот считается от начала нового потока */
            index_us = esp_timer_get_time();
            gpio_set_level(PIN_INDEX, 1);
            esp_timer_start_once(idx_off, 2000);
        }
        for (off = 0; off < MFM_BYTES; off += CHUNK) {
            size_t len = MFM_BYTES - off < CHUNK ? MFM_BYTES - off : CHUNK;
            i2s_channel_write(tx, buf[cur] + off, len, &done, portMAX_DELAY);
            service_writes();                   /* до проверки головки: запись относится к дорожке cur_cyl */
            if (head_moved()) break;            /* остаток оборота не нужен: DMA доиграет очередь и замолчит */
        }
    }
}

void vfd_invalidate(void) { inval = 1; }
void vfd_set_write_hook(void (*cb)(void)) { wr_hook = cb; }
int vfd_is_path(const char *path)
{
    int r;
    if (!img_mx) return 0;
    xSemaphoreTake(img_mx, portMAX_DELAY);
    r = img && !strcmp(img_path, path);
    xSemaphoreGive(img_mx);
    return r;
}

int vfd_start(const char *path, int read_only)
{
    if (!img_mx) img_mx = xSemaphoreCreateMutex();
    if (!img_mx) return -1;
    /* Потоки дорожки (по 25 КБ) — в PSRAM: i2s_channel_write копирует их в собственные буферы драйвера, DMA-память от
     * них не нужна (проверено по i2s_common.c, IDF 5.3.1). Внутренней памяти на плате с открытым WebDAV бывало 29 КБ,
     * самый большой кусок 7 КБ: с DMA-буферами привод не монтировался (19.12.2026). */
    if (!buf[0]) buf[0] = heap_caps_malloc_prefer(MFM_BYTES, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    if (!buf[1]) buf[1] = heap_caps_malloc_prefer(MFM_BYTES, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    /* Буфер приёма записи — только внутренняя RAM и выравнивание по строке кэша (rmt_rx.c проверяет esp_ptr_internal).
     * Его нет — привод всё равно монтируется, читает, а записи теряет (ниже: RMT не заводится). */
    if (!syms) syms = heap_caps_aligned_alloc(64, RX_SYMS * sizeof *syms, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!syms) ESP_LOGW(TAG, "no internal memory for the write buffer: the drive reads, writes are lost");
    if (!wsyms) wsyms = heap_caps_malloc_prefer(WR_SYMS * sizeof *wsyms, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    if (!wacc) wacc = heap_caps_malloc_prefer(WR_SYMS * sizeof *wacc, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    if (!track) track = malloc(TRACK);
    if (!gaps) gaps = heap_caps_malloc_prefer(WR_SYMS * 2 * sizeof *gaps, 2,
                                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    if (!wdata) wdata = heap_caps_malloc_prefer(MFM_SECLEN, 2,
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    if (!buf[0] || !buf[1] || !track || !gaps || !wdata) {
        ESP_LOGE(TAG, "no memory for the track buffers");
        return -1;
    }
    xSemaphoreTake(img_mx, portMAX_DELAY);
    if (img) fclose(img);
    img = 0;
    snprintf(img_path, sizeof img_path, "%s", path);
    {
        FILE *f = fopen(path, read_only ? "rb" : "r+b");
        img_ro = read_only || !f;
        if (!f) f = fopen(path, "rb");
        img = f;
    }
    xSemaphoreGive(img_mx);
    if (!img) { ESP_LOGW(TAG, "%s: no image", path); return -1; }
    cur_cyl = -1;

    if (task) {                                 /* уже идёт — сменили образ */
        gpio_set_level(PIN_WPT, img_ro);
        gpio_set_level(PIN_RDY, 1);             /* vfd_stop его опустил: без этого после «выкл — вкл» привод остался бы не готов */
        return 0;
    }
    {
        gpio_config_t out = { .pin_bit_mask = (1ULL << PIN_INDEX) | (1ULL << PIN_TRK00) |
                                              (1ULL << PIN_WPT) | (1ULL << PIN_RDY),
                              .mode = GPIO_MODE_OUTPUT };
        gpio_config_t in = { .pin_bit_mask = (1ULL << PIN_DIR) | (1ULL << PIN_SIDE) | (1ULL << PIN_WDATA),
                             .mode = GPIO_MODE_INPUT };
        gpio_config_t st = { .pin_bit_mask = (1ULL << PIN_STEP) | (1ULL << PIN_WGATE),
                             .mode = GPIO_MODE_INPUT, .intr_type = GPIO_INTR_POSEDGE };
        gpio_config(&out); gpio_config(&in); gpio_config(&st);
        gpio_install_isr_service(ESP_INTR_FLAG_LEVEL2);   /* уровень 2: на 1-м USB-хосту нужна свободная линия (мышь, 19.12.2026) */
        gpio_isr_handler_add(PIN_STEP, on_step, 0);
        gpio_isr_handler_add(PIN_WGATE, on_wgate, 0);
        gpio_set_level(PIN_INDEX, 0);
        gpio_set_level(PIN_TRK00, cyl == 0);
        gpio_set_level(PIN_WPT, img_ro);
        gpio_set_level(PIN_RDY, 1);
    }
    {
        esp_timer_create_args_t ta = { .callback = idx_clear, .dispatch_method = ESP_TIMER_TASK, .name = "vfd_idx" };
        esp_timer_create(&ta, &idx_off);
    }
    {
        i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        i2s_std_config_t sc = {
            .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(31250),          /* 31250 x 32 = 1 МГц */
            .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
            .gpio_cfg = { .mclk = I2S_GPIO_UNUSED, .bclk = I2S_GPIO_UNUSED, .ws = I2S_GPIO_UNUSED,
                          .dout = PIN_RDATA, .din = I2S_GPIO_UNUSED },
        };
        i2s_event_callbacks_t cb = { .on_sent = on_sent };
        cc.intr_priority = 2;                   /* не занимать линии уровня 1: USB-хост берёт только их, при смонтированном дисководе мышь не заводилась */
        cc.auto_clear_after_cb = true;          /* очередь пуста (головка едет, дорожку собирают) — на выходе нули, а не повтор последних кадров */
        cc.dma_desc_num = 6;
        cc.dma_frame_num = 16;                  /* кадр 32 мкс: индекс — с точностью полмиллисекунды */
        if (i2s_new_channel(&cc, &tx, 0) != ESP_OK || i2s_channel_init_std_mode(tx, &sc) != ESP_OK) {
            ESP_LOGE(TAG, "I2S not set up"); return -1;
        }
        i2s_channel_register_event_callback(tx, &cb, 0);
        i2s_channel_enable(tx);
    }
    {
        rmt_rx_channel_config_t rc = { .gpio_num = PIN_WDATA, .clk_src = RMT_CLK_SRC_DEFAULT,
                                       .resolution_hz = 1000000, .mem_block_symbols = 64,
                                       .flags.with_dma = 1, .intr_priority = 2 };
        rmt_rx_event_callbacks_t cb = { .on_recv_done = on_recv };
        wr_q = xQueueCreate(4, sizeof(struct wr_ev));
        if (syms && rmt_new_rx_channel(&rc, &rx) == ESP_OK) {
            rmt_rx_register_event_callbacks(rx, &cb, 0);
            rmt_enable(rx);
            arm_rx();
        } else ESP_LOGW(TAG, "RMT not set up: writes to the virtual drive are lost");
    }
    xTaskCreatePinnedToCore(vfd_task, "vfd", 4096, 0, 5, &task, 1);
    ESP_LOGI(TAG, "virtual drive: %s%s", path, img_ro ? " (read-only)" : "");
    return 0;
}

void vfd_stop(void)
{
    if (img_mx) xSemaphoreTake(img_mx, portMAX_DELAY);
    if (img) fclose(img);
    img = 0;
    if (img_mx) xSemaphoreGive(img_mx);
    gpio_set_level(PIN_RDY, 0);
}

#endif
