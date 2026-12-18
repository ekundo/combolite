/* rev5: блиттер в ESP — эталонное ядро (fw/vendor/blit2, общее с
 * эмуляторами) на железе платы. Спецификация — doc/programming/blitter.md, раздел 3; ПЛИС — hdl/fb_snap.v (свод слоёв), hdl/db_port.v
 * (ящик, признак g), команда 0x52 (combo_blit_ctl, combo_blit_marks).
 *
 * СВОЯ ЗАДАЧА, раз в 2 мс:
 *   1. слова ящика 3Fh (их забирает такт board_tick_esp.c) -> blit_mbox;
 *   2. изменённые блоки квазидиска (kvaz_poll_dirty, hdd_esp.c) -> blit_kd_dirty:
 *      кэш картинок BLITK не отдаёт переписанное процессором. Карту ядро велит
 *      опросить само (kd_sync) — после чтения указателя записи и до команд:
 *      картинку процессор переписал до команды, команду — до указателя, так
 *      что опрос после указателя видит все такие записи;
 *   3. порция команд кольца (blit_run);
 *   4. SHOW сменил страницу — выгрузить её строки в PSRAM платы, сказать ПЛИС
 *      страницу и пометить строки (пересводятся только они); курсор сдвинулся
 *      — выгрузить его строки в показываемую;
 *   5. ПЛИС ждёт кадр («кадр готов» со слоем, журнал 53h): досчитать кольцо,
 *      выгрузить, ответить «досчитала»;
 *   6. раз в секунду — признак g заново (ПЛИС могли перезалить).
 *
 * КВАЗИДИСК. Чтение — переносом блока по 512 байт через буфер 0 под общим
 * замком (board_ps_lock, тот же, что у винта и проигрывателя). Запись — только
 * заголовок кольца, и только по СЛОВУ (указатель с разрядом 21, hdl/
 * ide_remote.v, x_one): в том же блоке процессор пишет свои поля и данные
 * кольца, и запись блоком их затёрла бы. Слово, задетое наполовину, читается и
 * пишется обратно — окно в десятки микросекунд, и так только для версии (байт 6
 * рядом с курсором 7) по INIT.
 *
 * СЛОЙ В PSRAM: страница k — A0000h + k * 10000h, строка r — 256 байт, в
 * них 4 куска по 48 байт с шагом 64: 8 колонок по {M01, P0, P1, M23, P2, P3},
 * маска на пару планов ради режима 512 (hdl/fb_snap.v, blt_a). Окно ESP «как
 * есть» (указатель с разрядами 20 и 19): 80000h + A18..A0, то есть A18..A16 =
 * 2 + k. Две строки — один блок 512 байт. */
#include "sdkconfig.h"
#ifdef CONFIG_COMBO_REV5

#include "vendor/blit2/blit_core.h"
#include "board.h"
#include "combo.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <string.h>

static const char *TAG = "blit";
static blit_ctx ctx;
static int fpga_page;                   /* страница слоя, которую показывает ПЛИС */
static volatile int resync = 1;         /* ПЛИС перезалита: страницу — целиком */

/* от задачи такта: ящик и запрос кадра */
static portMUX_TYPE qlock = portMUX_INITIALIZER_UNLOCKED;
static uint8_t mbq[16];
static unsigned mb_head, mb_tail;
static volatile int frame_req;
static volatile uint16_t kd_blocks;

static uint8_t blk[COMBO_SECTOR];

static void plock(int on) { if (board_ps_lock) board_ps_lock(on); }

/* ------------------------------------------------------------ колбэки ядра */
/* PSRAM у модуля N8R2 — 2 МБ на всех (морда, дисковод, проигрыватель).
 * Постоянная часть ядра — около 300 КБ (холст, Z, две страницы, черновик);
 * остальное — ресурсы и кэш картинок. Кэш растёт, пока выделение удаётся,
 * поэтому потолок свой: отказ заставляет ядро вытеснить старое. */
#define BLIT_MEM_CAP (1024u * 1024u)
static uint32_t mem_taken;

static void *m_alloc(void *u, uint32_t n)
{
    void *p;
    (void)u;
    if (mem_taken + n > BLIT_MEM_CAP) return 0;
    p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) mem_taken += n;
    return p;
}

static void m_free(void *u, void *p, uint32_t n)
{
    (void)u;
    if (!p) return;
    heap_caps_free(p);
    mem_taken -= n;
}

/* страница ядра -> указатель: 0..7 — статика (КД 1 — 0..3, КД 2 — 4..7,
 * kvaz_img.h); BLIT_PAGE_VRAM — зеркало видеоОЗУ, «DD6B» страница 0 по адресам
 * процессора (перестановку в PSRAM делает ПЛИС, hdl/ps_map.v) */
static uint32_t page_xa(int page)
{
    return page == BLIT_PAGE_VRAM ? 0x80000u : (uint32_t)page << 16;
}

static unsigned kd_read_fail, kd_read_retry;   /* блок КД не пришёл: дважды подряд; пришёл со второй попытки */

static void kd_read(void *u, int page, uint16_t addr, uint16_t len, uint8_t *buf)
{
    (void)u;
    while (len) {
        uint32_t a = addr, base = a & ~(uint32_t)(COMBO_SECTOR - 1), off = a - base;
        uint32_t n = COMBO_SECTOR - off;
        if (n > len) n = len;
        plock(1);                       /* замок — на блок: винт не ждёт долго */
        /* Блок не пришёл за срок: один повтор. Подстановка 0xFF вместо данных читалась ядром как испорченное
         * кольцо (E_RING) и выключала слой до следующего INIT; случайный сбой шины этого не стоит. Если и
         * повтор не удался, 0xFF остаётся (ядро решит само), а сбой считается и виден в журнале. */
        {
            int try_;
            for (try_ = 0; try_ < 2; try_++) {
                combo_xaddr(page_xa(page) | base);
                combo_block_read_n(0);
                if (combo_block_wait() >= 0) { combo_buf_read_n(0, blk); break; }
            }
            if (try_ == 2) {
                memset(blk, 0xFF, sizeof blk);
                if (++kd_read_fail % 16 == 1)
                    ESP_LOGW(TAG, "kd_read: block did not arrive twice (%u times, %u saved by a retry), 0xFF given to the core",
                             (unsigned)kd_read_fail, (unsigned)kd_read_retry);
            } else if (try_) {
                kd_read_retry++;
            }
        }
        memcpy(buf, blk + off, n);
        plock(0);
        buf += n; addr = (uint16_t)(addr + n); len = (uint16_t)(len - n);
    }
}

/* одно слово статики: xa чётный; байт по указателю — последнее слово буфера */
static void word_io(uint32_t xa, uint8_t w[2], int wr)
{
    combo_xaddr(xa | COMBO_XADDR_ONE);
    if (wr) {
        memset(blk, 0, sizeof blk);
        blk[COMBO_SECTOR - 2] = w[0]; blk[COMBO_SECTOR - 1] = w[1];
        combo_buf_write_n(0, blk);
        combo_block_write_n(0);
        combo_block_wait();
    } else {
        combo_block_read_n(0);
        if (combo_block_wait() < 0) { w[0] = w[1] = 0xFF; return; }
        combo_buf_read_n(0, blk);
        w[0] = blk[COMBO_SECTOR - 2]; w[1] = blk[COMBO_SECTOR - 1];
    }
    combo_xaddr(0);                     /* снять разряд 21: следующий перенос — блоком */
}

static void kd_write(void *u, int page, uint16_t addr, uint16_t len, const uint8_t *buf)
{
    (void)u;
    plock(1);
    while (len) {
        uint32_t wa = ((uint32_t)page << 16) | (addr & 0xFFFEu);
        uint8_t w[2];
        if ((addr & 1) || len == 1) word_io(wa, w, 0);      /* слово задето наполовину */
        if (addr & 1) { w[1] = *buf++; addr++; len--; }
        else {
            w[0] = *buf++; addr++; len--;
            if (len) { w[1] = *buf++; addr++; len--; }
        }
        word_io(wa, w, 1);
    }
    plock(0);
}

/* после указателя записи, до команд (ядро) */
static void kd_sync(void *u)
{
    uint16_t v;
    int i;
    (void)u;
    kvaz_poll_dirty();
    portENTER_CRITICAL(&qlock);
    v = kd_blocks; kd_blocks = 0;
    portEXIT_CRITICAL(&qlock);
    for (i = 0; i < 16; i++) if (v >> i & 1) blit_kd_dirty(&ctx, i);
}

/* ------------------------------------------------------------ выгрузка слоя */
static uint32_t layer_xa(int k, int r)
{
    return SNAP_XRAW | ((uint32_t)(2 + k) << 16) | ((uint32_t)r << 8);
}

/* Что лежит в PSRAM: сумма каждой строки обеих страниц (known — строка
 * выгружалась после перезаливки ПЛИС). ПЛИС пересводит только помеченные
 * строки, поэтому при смене страницы помечаются строки, где страницы
 * расходятся, — в том числе давно не менявшиеся на новой. */
static uint32_t rsum[2][256];
static uint8_t known[2][32];

static int bit(const uint8_t m[32], int r) { return m[r >> 3] >> (r & 7) & 1; }

static uint32_t row_sum(const uint8_t *p)
{
    uint32_t h = 2166136261u;           /* FNV-1a */
    int i;
    for (i = 0; i < BLIT_ROW_BYTES; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

/* кусок строки для ПЛИС: 8 колонок по {M01, P0, P1, M23, P2, P3} — ядро
 * (ред. 3.7) отдаёт строку уже так, 4 куска подряд */
#define CHUNK 48
#if BLIT_ROW_BYTES != 4 * CHUNK
#error "blitter core row layout does not match hdl/fb_snap.v"
#endif

/* строки страницы k по карте map и ещё не выгруженные -> PSRAM, две строки на
 * блок; в chg — строки, у которых содержимое сменилось */
static void upload(int k, const uint8_t map[32], uint8_t chg[32])
{
    uint8_t line[BLIT_ROW_BYTES];
    int r, h, kk, b = 0, busy = 0, run = 0;

    /* Два буфера ПЛИС поочерёдно, как kvaz_img.c: пока блок из одного уходит
     * в PSRAM, ESP собирает строки и шлёт по SPI в другой. Указатель статики
     * ставится заново только после конца предыдущего переноса (он его
     * двигает). Замок держится не дольше 8 блоков подряд (~1 мс): винт и
     * проигрыватель между ними успевают. */
    for (r = 0; r < 256; r += 2) {
        if (!bit(map, r) && !bit(map, r + 1) && bit(known[k], r) && bit(known[k], r + 1)) continue;
        memset(blk, 0, sizeof blk);
        for (h = 0; h < 2; h++) {
            int q = r + h;
            uint32_t sum;
            blit_row(&ctx, k, q, line);
            for (kk = 0; kk < 4; kk++) memcpy(blk + h * 256 + kk * 64, line + kk * CHUNK, CHUNK);
            sum = row_sum(line);
            if (!bit(known[k], q) || sum != rsum[k][q]) chg[q >> 3] |= (uint8_t)(1u << (q & 7));
            rsum[k][q] = sum;
            known[k][q >> 3] |= (uint8_t)(1u << (q & 7));
        }
        if (!busy) plock(1);
        combo_buf_write_n(b, blk);
        if (busy) combo_block_wait();
        combo_xaddr(layer_xa(k, r));
        combo_block_write_n(b);
        b ^= 1; busy = 1;
        if (++run == 8) { combo_block_wait(); plock(0); busy = 0; run = 0; }
    }
    if (busy) { combo_block_wait(); plock(0); }
}

static void sync_page(int k, int all)
{
    uint8_t map[32], chg[32], rows[256];
    int r, n = 0, old = fpga_page;

    blit_page_dirty(&ctx, k, map);
    memset(chg, 0, sizeof chg);
    if (all) { memset(known, 0, sizeof known); old = -1; }
    upload(k, map, chg);
    for (r = 0; r < 256; r++) {
        int m;
        if (old < 0) m = 1;                                     /* перезаливка: всё */
        else if (old != k) m = !bit(known[old], r) || rsum[old][r] != rsum[k][r];
        else m = bit(chg, r);
        if (m) rows[n++] = (uint8_t)r;
    }
    if (k != old) { combo_blit_ctl(1, k, 0); fpga_page = k; }
    if (n) combo_blit_marks(rows, (size_t)n);
}

/* Бит 0 журнала ставит не только сброс машины, но и запись программы в D4h со сброшенным разрядом 5 (сброс мыши
 * KTSerg: OUT D4h,FFh), поэтому по нему нельзя безусловно слать STOP: живая программа потеряла бы слой (найдено агентом
 * 17.12.2026, подтверждено на плате). Вместо этого следим за заголовком кольца: после сброса машины в квазидиске
 * появляется другой образ, и ядро прошлого сеанса читает из него «курсор» (байты 7..13): случайные байты выглядели как
 * «курсор есть, ресурс 0», и поверх слоя рисовался атлас знаков прошлой программы (мелькание при загрузке SETUP после
 * TEST.COM). Версия ядра в байте 6 заголовка пишется по INIT; пока она на месте, заголовок наш, и сеанс жив (в том числе
 * после сброса мыши). Исчезла: слать STOP. Окно слежения 8 с после бита: образ подменяют в первую секунду-две. */
static volatile uint32_t guard_until;           /* тик, до которого следим; 0 - не следим */

void blit_machine_reset(void)
{
    uint32_t t = (uint32_t)xTaskGetTickCount() + pdMS_TO_TICKS(8000);
    guard_until = t ? t : 1;
}

static void session_guard(void)
{
    uint8_t v;
    uint32_t g = guard_until;
    if (!g) return;
    if ((int32_t)((uint32_t)xTaskGetTickCount() - g) >= 0) { guard_until = 0; return; }
    if (!ctx.active) { guard_until = 0; return; }
    kd_read(0, ctx.page, (uint16_t)(ctx.base + BLIT_H_VER), 1, &v);
    if (v != BLIT_VERSION) { blit_mbox(&ctx, 0xFF); guard_until = 0; }      /* заголовок чужой: STOP */
}

/* ------------------------------------------------------------ задача */
static void step(void)
{
    uint8_t b;
    int k, fr;

    /* запрос забираем до счёта: пришедший во время счёта — следующему шагу
     * (лишний ответ безвреден: шаг сперва досчитывает кольцо) */
    fr = frame_req;
    if (fr) frame_req = 0;

    for (;;) {
        portENTER_CRITICAL(&qlock);
        int have = mb_tail != mb_head;
        if (have) b = mbq[mb_tail++ % sizeof mbq];
        portEXIT_CRITICAL(&qlock);
        if (!have) break;
        /* Новый сеанс (INIT) начинается с прозрачного слоя, что бы ни показывала прошлая программа: страница, оставшаяся
         * в PSRAM и у ПЛИС, показывалась бы поверх экрана, как только программа включит слой (OUT 3Fh,04h). Страницу
         * очищаем и выгружаем ДО INIT: ответ ядра (версия в заголовке) для программы означает «слой можно включать», и
         * выгрузка 128 блоков, начатая после ответа, шла бы на глазах (старые строки стирались бы сверху вниз). 17.12.2026 */
        if ((b & 0xf0) == 0x90) {
            int p, i;
            for (p = 0; p < 2; p++) {
                memset(ctx.page_out[p], 0, 256 * BLIT_ROW_BYTES);       /* нули: прозрачно (gen_row) */
                memset(ctx.odirty[p], 0xff, 32);
                memset(ctx.stale[p], 0xff, 32);
            }
            for (i = 0; i < 32; i++) ctx.cv_dirty[i] = 0xff;
            guard_until = 0;
            resync = 0;
            sync_page(blit_shown(&ctx), 1);
            vTaskDelay(pdMS_TO_TICKS(80));      /* ПЛИС пересводит помеченные строки по кадрам: три кадра, и только потом версия */
        }
        blit_mbox(&ctx, b);
    }
    session_guard();
    kd_sync(0);                         /* и без новых команд: кэш не копит старое */

    if (fr) {
        /* ПЛИС ждёт кадр: кольцо — до указателя записи, прочитанного ОДИН
         * раз (blit_run читает его в начале вызова), потом выгрузка и
         * «досчитала». Команды, которые программа пишет после OUT 3Fh,7, —
         * уже следующему кадру: перечитай указатель порциями, в кадр попал бы
         * чужой SHOW. Один вызов без предела не держит планировщик: задачи
         * той же очерёдности делят ядро по тику. */
        blit_run(&ctx, 0, 0);
    } else blit_run(&ctx, 64, 0);

    k = blit_shown(&ctx);
    if (resync) { resync = 0; sync_page(k, 1); }
    else sync_page(k, 0);                  /* смена страницы или курсор */
    if (fr) combo_blit_ctl(1, fpga_page, 1);
}

static TaskHandle_t blit_th;

static void blit_task(void *arg)
{
    unsigned n = 0;
    (void)arg;
    for (;;) {
        /* Шаг раз в 2 мс или сразу, как такт увидел запрос кадра: иначе
         * запрос ждал бы своего шага до 2 мс сверх опроса такта (фаза
         * двух задач случайна). Теперь от запроса до ответа — 0..2 мс. */
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2));
        if (!board_present() || !board_rev5() || fpga_jtag_busy()) continue;
        step();
        if (++n % 500 == 0) combo_blit_ctl(1, fpga_page, 0);   /* признак g: перезаливка ПЛИС его снимает */
    }
}

/* ------------------------------------------------------------ входы */
void blit_mailbox(uint8_t w)              /* из такта (board_tick_esp.c) */
{
    portENTER_CRITICAL(&qlock);
    if (mb_head - mb_tail < sizeof mbq) mbq[mb_head++ % sizeof mbq] = (uint8_t)(w | 0x80);
    portEXIT_CRITICAL(&qlock);
}

void blit_frame_request(void)
{
    frame_req = 1;
    if (blit_th) xTaskNotifyGive(blit_th);
}

void blit_kd_blocks(uint16_t v)           /* из kvaz_poll_dirty (hdd_esp.c) */
{
    portENTER_CRITICAL(&qlock);
    kd_blocks |= v;
    portEXIT_CRITICAL(&qlock);
}

void blit_fpga_reset(void) { resync = 1; }



void blit_start(void)
{
    blit_io io = { 0, m_alloc, m_free, kd_read, kd_write, kd_sync };
    blit_cfg cfg;
    memset(&cfg, 0, sizeof cfg);
    if (blit_init(&ctx, &io, &cfg) != 0) {
        ESP_LOGE(TAG, "no PSRAM for the blitter (%u bytes taken)", (unsigned)blit_mem_used(&ctx));
        return;
    }
    ESP_LOGI(TAG, "blitter ready, %u bytes of PSRAM", (unsigned)blit_mem_used(&ctx));
    if (xTaskCreate(blit_task, "blit", 6144, 0, 2, &blit_th) != pdPASS)
        ESP_LOGE(TAG, "blitter task not started");
}

#endif
