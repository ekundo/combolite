/* rev5: живая дискета <-> образ .fdd через мост ESP -> ВГ93. Разбор — в
 * fdd_snap.h. */

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if !defined(ESP_PLATFORM) || defined(CONFIG_COMBO_REV5)

#include "fdd_snap.h"
#include "combo.h"
#include "link.h"

#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

/* Буфер дорожки (5 КБ) — на время снимка или записи, а не статикой: два
 * таких лежали во внутренней памяти всегда, а дискету снимают редко
 * (17.11.2026). На плате — из PSRAM: его трогают только процессор, мост и
 * карта через свой промежуточный буфер. */
static uint8_t *trk_alloc(void)
{
#ifdef ESP_PLATFORM
    return heap_caps_malloc_prefer(FDD_TRACK, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
#else
    return malloc(FDD_TRACK);
#endif
}

/* Регистры моста: 18h + n. */
#define R_DATA 0
#define R_SEC  1
#define R_TRK  2
#define R_CMD  3
#define R_SEL  4

/* Команды ВГ93. Шаг 00 — 6 мс на 1 МГц: медленнее не бывает нужно. */
#define CMD_RESTORE 0x08              /* с загрузкой головки, без проверки */
#define CMD_SEEK    0x18              /* то же, на дорожку из регистра данных */
#define CMD_READ    0x80
#define CMD_WRITE   0xA0
#define CMD_IRQ     0xD0              /* прервать */

#define ST_BUSY     0x01
#define ST_ERRMASK  0x1C              /* не найден, CRC, потеря данных */
#define ST_WPROT    0x40

#define TRIES       3
#define CMD_MS      3000              /* дольше пяти оборотов — ядро молчит */

static uint8_t saved_trk, saved_sec;
static int     knocked;

static int knock(void) { return knocked || (knocked = (combo_fe_state() & FE_ST_KNOCK) != 0); }

/* Ждать конца команды без данных (тип I, прерывание). При возврате
 * контроллера стук уже известен и ждать надо до конца: stop_on_knock = 0. */
static int wait_idle_k(uint8_t *st, int stop_on_knock)
{
    uint32_t t0 = link_ms();
    for (;;) {
        *st = combo_fe_read(R_CMD);
        if (!(*st & ST_BUSY)) return 0;
        if (stop_on_knock && knock()) return FDD_KNOCKED;
        if (link_ms() - t0 > CMD_MS) return FDD_ERROR;
        link_delay_us(500);
    }
}
static int wait_idle(uint8_t *st) { return wait_idle_k(st, 1); }

static void sel(int drive, int side)
{
    combo_fe_write(R_SEL, (uint8_t)(0x30 | (side ? 0 : 4) | (drive & 1)));
}

static int seek(int cyl, uint8_t *st)
{
    combo_fe_write(R_DATA, (uint8_t)cyl);
    combo_fe_write(R_CMD, CMD_SEEK);
    return wait_idle(st);
}

/* Сектор: чтение — очередь забирается, пока байты идут; конец — по
 * занятости. Состояние ВГ93 — в *st. */
static int sector_io(int wr, int sec, uint8_t *buf, uint8_t *st)
{
    uint32_t t0 = link_ms(), quiet = link_ms();
    int n = 0;

    combo_fe_write(R_SEC, (uint8_t)sec);
    if (wr) {                                   /* очередь — до команды */
        combo_fe_qwrite(buf, FE_QUEUE);
        n = FE_QUEUE;
    }
    combo_fe_write(R_CMD, wr ? CMD_WRITE : CMD_READ);
    for (;;) {
        uint8_t q = combo_fe_state();
        int c = q & FE_ST_COUNT;

        if (q & FE_ST_KNOCK) { knocked = 1; return FDD_KNOCKED; }
        if (!wr && c) {
            if (c > FDD_SEC - n) c = FDD_SEC - n;
            if (c > 0) { combo_fe_qread(buf + n, c); n += c; }
            quiet = link_ms();
            continue;
        }
        if (wr && c < FE_QUEUE && n < FDD_SEC) {
            int k = FE_QUEUE - c;
            if (k > FDD_SEC - n) k = FDD_SEC - n;
            combo_fe_qwrite(buf + n, k);
            n += k;
            quiet = link_ms();
            continue;
        }
        /* Байтов нет: уступить (очередь держит 2 мс, link_delay_us уступает
         * планировщику не дольше такта) и раз в 5 мс спросить, не кончилась
         * ли команда. */
        link_delay_us(100);
        if (link_ms() - quiet >= 5) {
            *st = combo_fe_read(R_CMD);
            if (!(*st & ST_BUSY)) break;
            quiet = link_ms();
        }
        if (link_ms() - t0 > CMD_MS) { combo_fe_write(R_CMD, CMD_IRQ); *st = 0xFF; return FDD_ERROR; }
    }
    if (!wr) {                                  /* хвост очереди после конца */
        int c = combo_fe_state() & FE_ST_COUNT;
        if (c > FDD_SEC - n) c = FDD_SEC - n;
        if (c > 0) { combo_fe_qread(buf + n, c); n += c; }
        if (n != FDD_SEC && !(*st & ST_ERRMASK)) *st |= 0x04;   /* недобор — как потеря */
    }
    return (*st & ST_ERRMASK) ? FDD_ERROR : FDD_OK;
}

/* Взять контроллер. Машина посреди своей команды — не брать. */
static int take(void)
{
    uint8_t st;
    knocked = 0;
    combo_fe_take(1);
    st = combo_fe_read(R_CMD);
    if (st & ST_BUSY) { combo_fe_take(0); return FDD_BUSY; }
    saved_trk = combo_fe_read(R_TRK);
    saved_sec = combo_fe_read(R_SEC);
    return FDD_OK;
}

/* Вернуть всё как было и отдать: головку — на дорожку, которую помнит
 * регистр «Вектора», регистры — его значения. Записи «Вектора», пришедшие
 * за это время, мост повторит сам. */
static void give_back(int cur_cyl)
{
    uint8_t st;
    combo_fe_write(R_CMD, CMD_IRQ);
    link_delay_us(100);
    if (cur_cyl >= 0 && cur_cyl != saved_trk) {
        combo_fe_write(R_TRK, (uint8_t)cur_cyl);
        combo_fe_write(R_DATA, saved_trk);
        combo_fe_write(R_CMD, 0x10);            /* поиск без загрузки и проверки */
        wait_idle_k(&st, 0);
    }
    combo_fe_write(R_TRK, saved_trk);
    combo_fe_write(R_SEC, saved_sec);
    combo_fe_take(0);
}

static int track_io(int wr, int drive, int cyl, int side, uint8_t *trk, fdd_report_t *rep)
{
    int s, t, e = FDD_OK;
    uint8_t st = 0;

    sel(drive, side);
    for (s = 1; s <= FDD_SPT; s++) {
        for (t = 0; t < TRIES; t++) {
            e = sector_io(wr, s, trk + (s - 1) * FDD_SEC, &st);
            if (e != FDD_ERROR || (st & ST_WPROT)) break;
        }
        rep->cyl = cyl; rep->side = side; rep->sec = s; rep->status = st;
        if (e != FDD_OK) return e;
    }
    return FDD_OK;
}

static int snap_in(int drive, FILE *out, void (*progress)(int, int), fdd_report_t *rep,
                   uint8_t *trk)
{
    fdd_report_t dummy;
    int cyl, side, e, cur = -1;
    uint8_t st;

    if (!rep) rep = &dummy;
    memset(rep, 0, sizeof *rep);
    if ((e = take()) != FDD_OK) return e;
    sel(drive, 0);
    combo_fe_write(R_CMD, CMD_RESTORE);
    if ((e = wait_idle(&st)) != FDD_OK) goto out;
    cur = 0;
    for (cyl = 0; cyl < FDD_CYL_MAX; cyl++) {
        if (cyl && (e = seek(cyl, &st)) != FDD_OK) goto out;
        cur = cyl;
        for (side = 0; side < 2; side++) {
            e = track_io(0, drive, cyl, side, trk, rep);
            if (e == FDD_ERROR && cyl >= FDD_CYL_MIN && side == 0 && rep->sec == 1) {
                e = FDD_OK;                     /* за 80-м цилиндром дорожек нет — конец */
                goto out;
            }
            if (e != FDD_OK) goto out;
            if (fwrite(trk, 1, FDD_TRACK, out) != FDD_TRACK) { e = FDD_ERROR; goto out; }
            rep->tracks++;
        }
        if (progress) progress(cyl + 1, FDD_CYL_MIN);
    }
out:
    give_back(cur);
    return e;
}

int fdd_snap(int drive, FILE *out, void (*progress)(int, int), fdd_report_t *rep)
{
    uint8_t *trk = trk_alloc();
    int e;
    if (!trk) { if (rep) memset(rep, 0, sizeof *rep); return FDD_ERROR; }
    e = snap_in(drive, out, progress, rep, trk);
    free(trk);
    return e;
}

static int write_in(int drive, FILE *in, void (*progress)(int, int), fdd_report_t *rep,
                    uint8_t *trk)
{
    fdd_report_t dummy;
    long size;
    int tracks, t, e, cur = -1;
    uint8_t st;

    if (!rep) rep = &dummy;
    memset(rep, 0, sizeof *rep);
    if (fseek(in, 0, SEEK_END) != 0 || (size = ftell(in)) < FDD_TRACK) return FDD_ERROR;
    rewind(in);
    tracks = (int)(size / FDD_TRACK);
    if (tracks > 2 * FDD_CYL_MAX) tracks = 2 * FDD_CYL_MAX;
    if ((e = take()) != FDD_OK) return e;
    sel(drive, 0);
    combo_fe_write(R_CMD, CMD_RESTORE);
    if ((e = wait_idle(&st)) != FDD_OK) goto out;
    cur = 0;
    for (t = 0; t < tracks; t++) {
        int cyl = t / 2, side = t % 2;
        size_t n = fread(trk, 1, FDD_TRACK, in);
        if (n < FDD_TRACK) memset(trk + n, 0xE5, FDD_TRACK - n);
        if (side == 0 && cyl) {
            if ((e = seek(cyl, &st)) != FDD_OK) goto out;
            cur = cyl;
        }
        if ((e = track_io(1, drive, cyl, side, trk, rep)) != FDD_OK) goto out;
        rep->tracks++;
        if (progress && side) progress(cyl + 1, (tracks + 1) / 2);
    }
out:
    give_back(cur);
    return e;
}

int fdd_write(int drive, FILE *in, void (*progress)(int, int), fdd_report_t *rep)
{
    uint8_t *trk = trk_alloc();
    int e;
    if (!trk) { if (rep) memset(rep, 0, sizeof *rep); return FDD_ERROR; }
    e = write_in(drive, in, progress, rep, trk);
    free(trk);
    return e;
}

#endif
