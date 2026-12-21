/* rev5: такт ESP раз в 2 мс — мышь и громкость, которые прежде считала ПЛИС
 * (02.12.2026, место в ПЛИС под свод слоёв блиттера; hdl/mouse.v,
 * hdl/mixer.v).
 *
 * ЗА ТАКТ:
 *   1. Мышь (если есть или только что пропала): регистры из mouse_tab.c —
 *      пакетом C_MOUSE (заголовок + 16 байт), в конце пакета ПЛИС
 *      переключает копии.
 *   2. Журнал ПЛИС — выдачей C_SCRRD (у rev5 строки экрана нет, выдача
 *      свободна): {сброс}, какие посылки мыши легли при переключении, цели
 *      громкости восьми источников. Посылки, что не легли, — обратно в
 *      накопители; сброс мыши «Вектором» (управляющее слово D4h) — сброс счёта.
 *   2б. «Кадр готов» в двойном буфере со слоем ждёт ESP (журнал, байт 0
 *      разряд 1): блиттер досчитывает кольцо, выгружает страницу, метит
 *      строки и отвечает «досчитала» (combo_blit_ctl). Без блиттера слой не
 *      включается (нет признака g), и ждать нечего.
 *   2а. Ящик порта 3Fh (hdl/db_port.v): слова, которые «Вектор» шлёт
 *      блиттеру (INIT, STOP), — обработчику blit_mailbox по порядку. Пока
 *      блиттера в прошивке нет, обработчик — пустышка ниже, признак «блиттер
 *      готов» не ставится, и программа на «Векторе» ящиком не пользуется.
 *   3. Громкость: коэффициент каждого источника идёт к цели (ступень в 3 дБ,
 *      как задал «Вектор» портом 3Dh или морда) на 24 за такт — те же 21 мс от
 *      полной до тишины, что давала ПЛИС (1 за 82 мкс). Раз в секунду — все
 *      коэффициенты заново: после перезаливки ПЛИС у неё по умолчанию 255.
 *
 * Отчёты USB приходят из задачи мыши (mouse_esp.c), счёт общий — под замком.
 * SPI за такт — около 30 байт, на 8 МГц ~40 мкс. */
#include "board.h"
#include "combo.h"
#include "link.h"
#include "hangwd.h"
#include "mouse_tab.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "tick";
static portMUX_TYPE mlock = portMUX_INITIALIZER_UNLOCKED;
static mtab_t mt;
static volatile int ms_present, ms_sent_present = -1;

static uint8_t cur_c[8];                /* что, по нашим сведениям, стоит в ПЛИС */
static volatile int coef_unknown = 1;

/* Блиттер (будет): слово ящика. Пустышка — только в журнал ESP. */
__attribute__((weak)) void blit_mailbox(uint8_t w)
{
    ESP_LOGI(TAG, "3Fh mailbox %02x: no blitter in this firmware", w | 0x80);
}

/* Блиттер (будет): досчитать кадр по запросу ПЛИС и ответить. */
__attribute__((weak)) void blit_frame_request(void)
{
    ESP_LOGW(TAG, "frame request without a blitter");
}

static uint8_t coef(int n)
{
    static const uint8_t c[16] = { 0, 2, 3, 4, 6, 8, 11, 16, 23, 32, 45, 64, 91, 128, 181, 255 };
    return c[n & 15];
}

void board_tick_mouse(uint8_t btn, int8_t dx, int8_t dy, int8_t wh)
{
    portENTER_CRITICAL(&mlock);
    mtab_report(&mt, btn, dx, dy, wh);
    portEXIT_CRITICAL(&mlock);
}

void board_tick_mouse_present(int on) { ms_present = on; }

/* Блиттер: ПЛИС перезалита, слой и страницу — заново. */
__attribute__((weak)) void blit_fpga_reset(void) { }
/* Сброс машины: блиттер прошлого сеанса перестаёт читать заголовок кольца (blit_esp.c). */
__attribute__((weak)) void blit_machine_reset(void) { }

/* Перезалили ПЛИС: коэффициенты у неё — 255, счёт мыши — с нуля. */
void board_tick_fpga_reset(void)
{
    blit_fpga_reset();
    portENTER_CRITICAL(&mlock);
    mtab_reset(&mt);
    portEXIT_CRITICAL(&mlock);
    coef_unknown = 1;
    ms_sent_present = -1;
}

static void coef_send(int i, uint8_t c)
{
    link_hold();                        /* пара C_MIX — без чужих C_MIX между */
    combo_cmd_arg(C_MIX, (uint8_t)(0x80 | i << 4));
    combo_cmd_arg(C_MIX, c);
    link_release();
}

static void tick(int resend)
{
    uint8_t regs[16], hdr, lg[14];
    int i, committed = 0, pres = ms_present;

    if (pres || pres != ms_sent_present) {
        portENTER_CRITICAL(&mlock);
        mtab_build(&mt, pres, regs, &hdr);
        portEXIT_CRITICAL(&mlock);
        combo_mouse_tab(hdr, regs);
        ms_sent_present = pres;
        committed = 1;
    }
    combo_board_log(lg);
    portENTER_CRITICAL(&mlock);
    if (committed) mtab_log(&mt, (uint16_t)(lg[1] | lg[2] << 8));
    if (lg[0] & 1) mtab_reset(&mt);
    portEXIT_CRITICAL(&mlock);
    if (lg[0] & 1) blit_machine_reset();    /* до слов ящика того же журнала: порядок сохраняется */
    if (lg[0] & 2) blit_frame_request();
    if (lg[11] >= 2) blit_mailbox(lg[12]);
    if (lg[11] >= 1) blit_mailbox(lg[13]);

    if (coef_unknown) {
        for (i = 0; i < 8; i++) cur_c[i] = 255;
        coef_unknown = 0;
        resend = 1;
    }
    for (i = 0; i < 8; i++) {
        int t = coef(lg[3 + i]), c = cur_c[i];
        if (c != t) c = c < t ? (t - c > 24 ? c + 24 : t) : (c - t > 24 ? c - 24 : t);
        if (c != cur_c[i] || resend) { cur_c[i] = (uint8_t)c; coef_send(i, (uint8_t)c); }
    }
}

static void tick_task(void *arg)
{
    TickType_t last = xTaskGetTickCount();
    unsigned n = 0;
    (void)arg;
    portENTER_CRITICAL(&mlock);
    mtab_reset(&mt);
    portEXIT_CRITICAL(&mlock);
    int64_t prev = esp_timer_get_time(), rep = prev;
    uint32_t gap_max = 0, gap_slow = 0, gap_n = 0;
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(2));
        hangwd_beat(HW_TICK);
        {   /* Разрывы такта: курсор рывками при обращении к винту (19.12.2026) — видно, кто задерживает. */
            int64_t now = esp_timer_get_time();
            uint32_t g = (uint32_t)(now - prev);
            prev = now; gap_n++;
            if (g > gap_max) gap_max = g;
            if (g > 8000) gap_slow++;
            if (now - rep >= 10000000) {
                if (gap_slow) ESP_LOGW(TAG, "tick gaps in 10 s: %u ticks, %u over 8 ms, longest %u us", (unsigned)gap_n, (unsigned)gap_slow, (unsigned)gap_max);
                rep = now; gap_max = gap_slow = gap_n = 0;
            }
        }
        if (!board_present() || !board_rev5() || fpga_jtag_busy()) continue;
        tick(++n % 500 == 0);
    }
}

void board_tick_start(void)
{
    if (xTaskCreate(tick_task, "btick", 3072, 0, 4, 0) != pdPASS)
        ESP_LOGE(TAG, "tick task not started: no mouse, no volume steps");
}
