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
 * Форматирование (Write Track) не разбирается: образ размечают на ПК.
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
#define WR_SYMS   8192                      /* символов RMT на сектор: ~6000 импульсов */

static FILE *img;
/* img закрывает и открывает заново vfd_start/vfd_stop из задачи HTTP или vchan (смена настроек), пока vfd_task читает
 * и пишет через него: без замка fread шёл по уже освобождённому FILE и дескриптору FatFs (аудит падений 18.12.2026). */
static SemaphoreHandle_t img_mx;
static char  img_path[96];
static void (*wr_hook)(void);              /* после записи сектора в файл: винт забывает открытые файлы (hdd_esp.c) */
static int   img_ro;
static volatile int cyl, cur_cyl = -1, cur_side = -1;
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
static rmt_symbol_word_t *syms;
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
        esp_timer_start_once(idx_off, 1000);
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

static bool IRAM_ATTR on_recv(rmt_channel_handle_t ch, const rmt_rx_done_event_data_t *e, void *ctx)
{
    BaseType_t woke = pdFALSE;
    (void)ch; (void)ctx;
    xQueueSendFromISR(wr_q, &e->num_symbols, &woke);
    return woke == pdTRUE;
}

static void arm_rx(void)
{
    rmt_receive_config_t rc = { .signal_range_min_ns = 300, .signal_range_max_ns = 20000 };
    rmt_receive(rx, syms, WR_SYMS * sizeof *syms, &rc);
}

/* Импульсы -> промежутки между передними фронтами (импульс — единица), мкс. */
static int to_gaps(size_t n, uint16_t *g)
{
    size_t i;
    int k = 0, h, started = 0;
    uint32_t acc = 0;

    for (i = 0; i < n && k < WR_SYMS * 2; i++)
        for (h = 0; h < 2; h++) {
            int lvl = h ? syms[i].level1 : syms[i].level0;
            uint32_t dur = h ? syms[i].duration1 : syms[i].duration0;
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

static void take_write(size_t n)
{
    uint8_t *data = wdata;
    int64_t pos = (wgate_us - index_us) % 200000;
    int s, best = 1, rc, k;
    int64_t bd = 1 << 30;

    for (s = 1; s <= MFM_SECTORS; s++) {        /* строб — за 16 байт до A1 */
        int64_t d = pos - ((int64_t)mfm_data_at(s) - 16 * 32);
        if (d < 0) d = -d;
        if (d < bd) { bd = d; best = s; }
    }
    k = to_gaps(n, gaps);
    rc = mfm_decode_data(gaps, k, data);
    if (rc != 0) { ESP_LOGW(TAG, "write on %d/%d not decoded (%d, %d pulses)", cur_cyl, cur_side, rc, k); return; }
    xSemaphoreTake(img_mx, portMAX_DELAY);
    if (img_ro || !img) {
        xSemaphoreGive(img_mx);
        ESP_LOGW(TAG, "write to a read-only image dropped");
        return;
    }
    if (fseek(img, (long)((cur_cyl * 2 + cur_side) * TRACK + (best - 1) * MFM_SECLEN), SEEK_SET) == 0 &&
        fwrite(data, 1, MFM_SECLEN, img) == MFM_SECLEN) {
        fflush(img);
        xSemaphoreGive(img_mx);
        cur_cyl = -1;                           /* поток — собрать заново */
        if (wr_hook) wr_hook();
        ESP_LOGI(TAG, "sector %d/%d/%d written", cyl, cur_side, best);
    } else {
        xSemaphoreGive(img_mx);
        ESP_LOGE(TAG, "card write failed");
    }
}

/* -------------------------------------------------------------- задача */

static void vfd_task(void *arg)
{
    (void)arg;
    for (;;) {
        size_t n, done;
        int c = cyl, s = gpio_get_level(PIN_SIDE);
        if (c != cur_cyl || s != cur_side) {    /* новая дорожка — в запасной буфер */
            build(c, s, buf[cur ^ 1]);
            cur ^= 1;
            cur_cyl = c; cur_side = s;
        }
        i2s_channel_write(tx, buf[cur], MFM_BYTES, &done, portMAX_DELAY);
        while (xQueueReceive(wr_q, &n, 0) == pdTRUE) { take_write(n); arm_rx(); }
    }
}

void vfd_invalidate(void) { cur_cyl = -1; }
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
    if (!buf[0]) buf[0] = heap_caps_malloc(MFM_BYTES, MALLOC_CAP_DMA);
    if (!buf[1]) buf[1] = heap_caps_malloc(MFM_BYTES, MALLOC_CAP_DMA);
    if (!syms) syms = heap_caps_malloc(WR_SYMS * sizeof *syms, MALLOC_CAP_DMA);
    if (!track) track = malloc(TRACK);
    if (!gaps) gaps = heap_caps_malloc_prefer(WR_SYMS * 2 * sizeof *gaps, 2,
                                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    if (!wdata) wdata = heap_caps_malloc_prefer(MFM_SECLEN, 2,
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
    if (!buf[0] || !buf[1] || !syms || !track || !gaps || !wdata) {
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
        gpio_install_isr_service(0);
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
                                       .flags.with_dma = 1 };
        rmt_rx_event_callbacks_t cb = { .on_recv_done = on_recv };
        wr_q = xQueueCreate(4, sizeof(size_t));
        if (rmt_new_rx_channel(&rc, &rx) == ESP_OK) {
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
