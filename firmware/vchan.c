/* Канал «Вектор» <-> ESP: модем или кадры настроек. Протокол — vchan.h. */

#include "vchan.h"
#include "board.h"
#include "combo.h"
#include "modem.h"

#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- разбор */
enum { R_SYNC, R_SEQ, R_OP, R_LEN, R_DATA, R_SUM };

static int      st = R_SYNC;
static uint8_t  seq, op, len, pos, sum;
static uint8_t  data[VCHAN_MAX];
static uint32_t last_ms;

/* Ответы копятся здесь, пока в очереди ПЛИС нет места. Двух кадров хватает:
 * «Вектор» ждёт ответа на каждый запрос, прежде чем слать следующий. */
#define TXQ 128
static uint8_t txq[TXQ];
static int     tx_head, tx_len;

/* Режим канала: модем, пока сразу после очистки не пришла строка VCHAN_CL. */
static const char cl_word[] = VCHAN_CL;
static const char bq_word[] = VCHAN_BQ;
static int      cand = 3;               /* какие слова ещё могут совпасть: разряд 0 — CL, 1 — BQ */
static int      bqn = -1;                  /* короткий запрос: сколько из двух байт получено */
static uint8_t  bqb[2];
static int      frames;                 /* 1 — кадры настроек */
static int      fresh = 1;              /* очистка была, VCHAN_CL ещё может прийти */
static int      held;                   /* сколько знаков VCHAN_CL уже совпало */

static void tn_free(void);
void vchan_reset(void) { st = R_SYNC; frames = 0; fresh = 1; held = 0; cand = 3; bqn = -1; tn_free(); }
int  vchan_frames(void) { return frames; }

static void tx_put(uint8_t b)
{
    if (tx_len >= TXQ) return;          /* переполнение: «Вектор» не забирает */
    txq[(tx_head + tx_len) % TXQ] = b;
    tx_len++;
}

static void reply(uint8_t status, const uint8_t *body, int n)
{
    uint8_t s, l = (uint8_t)(n + 1), o = (uint8_t)(op | 0x80);
    int i;

    s = (uint8_t)(seq + o + l + status);
    tx_put(VCHAN_SYNC); tx_put(seq); tx_put(o); tx_put(l); tx_put(status);
    for (i = 0; i < n; i++) { tx_put(body[i]); s = (uint8_t)(s + body[i]); }
    tx_put(s);
}

/* Настройка rev5 с «Вектора» (hdd_esp.c, doc/SETUP.md). Слабые заглушки, как
 * card_root в http.c: линкер мака неразрешённую слабую ссылку не пропускает.
 * Без hdd_esp.c (rev2, мак) числа дают -1, и поля rev5 отвечают VS_FIELD, а
 * запросы STRGET, STRSET и FILE — VS_OP. */
__attribute__((weak)) int rev5_num_get(int id) { (void)id; return -1; }
__attribute__((weak)) int rev5_num_set(int id, int v) { (void)id; (void)v; return -1; }
__attribute__((weak)) int rev5_str_get(int id, char *out, int max) { (void)id; (void)out; (void)max; return -1; }
__attribute__((weak)) int rev5_str_set(int id, const char *name, int len) { (void)id; (void)name; (void)len; return -1; }
__attribute__((weak)) int rev5_file_count(int kind) { (void)kind; return -1; }
__attribute__((weak)) void board_kd_swap(int on) { (void)on; }
__attribute__((weak)) void rev5_file_rescan(int kind) { (void)kind; }
__attribute__((weak)) int rev5_wifi_apply(void) { return -1; }
__attribute__((weak)) int rev5_dav_apply(void) { return -1; }
__attribute__((weak)) int rev5_key_apply(void) { return -1; }
__attribute__((weak)) int rev5_pcm_tone(int right) { (void)right; return -1; }
__attribute__((weak)) int rev5_file_name(int kind, int i, char *out, int max)
{ (void)kind; (void)i; (void)out; (void)max; return -1; }
/* Вход в настройку платы по АР2 (hdd_esp.c): сохранить квазидиск и поставить в него
 * образ настройки. Слабая заглушка: без hdd_esp.c ничего не делает. */
__attribute__((weak)) void setup_enter(void) {}
/* Файл из /sd/rom для клавиши (слот BD_FILE + n в keymap, по умолчанию F5 — TEST.COM): та же подмена квазидиска.
 * 0 — образ стоит, -1 — нет карты, файла или он не годится: загрузчику отвечают следующим устройством. */
__attribute__((weak)) int setup_enter_file(int slot) { (void)slot; return -1; }
/* Выход из настройки (запрос SETUPX): вернуть квазидиск и перезагрузить машину. */
__attribute__((weak)) void setup_leave(void) {}
/* Машина грузится без АР2 (BOOTQ, k = 0), а образ настройки еще в квазидиске —
 * прошлая настройка не дошла до выхода: вернуть квазидиск, машину не трогать. */
__attribute__((weak)) void setup_abort(void) {}
static int rev5_present(void) { return rev5_num_get(0) >= 0; }

static void fields(const board_settings_t *s, uint8_t f[VF_COUNT])
{
    int i;
    f[VF_DEV_OFF]   = s->dev_off;
    f[VF_FDC_RDY]   = s->fdc_rdy;
    f[VF_FDC_PC]    = s->fdc_pc;
    f[VF_VGA60]     = s->vga60;
    f[VF_VI53_OFF]  = s->vi53_off;
    f[VF_BOOT]      = s->boot;
    f[VF_FDD_CABLE] = s->fdd_cable;
    f[VF_AUTOSTART] = s->autostart;
    f[VF_CPY_OFF]   = s->cpy_off;
    f[VF_MOUSE_LEFT] = s->mouse_left;
    for (i = 0; i < 8; i++) f[VF_VOL0 + i] = s->vol[i];
    for (i = 0; i < 7; i++) {
        int v = rev5_num_get(i);
        f[VF_KD_VVOD + i] = (uint8_t)(v < 0 ? 0 : v);
    }
}

/* Допустимые значения чисел rev5 (как cfg_ok в hdd_esp.c): проверяются до записи,
 * чтобы пары SET применялись вместе или никак. */
static int rev5_num_ok(int field, int v)
{
    return v >= 0 && v <= (field == VF_VFD_LETTER ? 2 : field == VF_KD_VVOD || field == VF_KD_SAVE ? 3 : 1);
}

/* Имена полей (FNAME): как у полей board_settings_t, по номеру поля. */
static const char *const fnames[VF_COUNT] = {
    "DEV_OFF", "FDC_RDY", "FDC_PC", "VGA60", "VI53_OFF", "BOOT", "FDD_CABLE", "AUTOSTART",
    "CPY_OFF", "MOUSE_LEFT", "VOL0", "VOL1", "VOL2", "VOL3", "VOL4", "VOL5", "VOL6", "VOL7",
    "KD_VVOD", "KD_SAVE", "VFD_LETTER", "DAV_ON", "MOUSE_OFF", "LANG", "PCM_OFF"
};

static void set_field(board_settings_t *s, int id, uint8_t v)
{
    switch (id) {
    case VF_DEV_OFF:   s->dev_off   = v; break;
    case VF_FDC_RDY:   s->fdc_rdy   = v; break;
    case VF_FDC_PC:    s->fdc_pc    = v; break;
    case VF_VGA60:     s->vga60     = v; break;
    case VF_VI53_OFF:  s->vi53_off  = v; break;
    case VF_BOOT:      s->boot      = v; break;
    case VF_FDD_CABLE: s->fdd_cable = v; break;
    case VF_AUTOSTART: s->autostart = v; break;
    case VF_CPY_OFF:   s->cpy_off   = v; break;
    case VF_MOUSE_LEFT: s->mouse_left = v; break;
    default:           s->vol[id - VF_VOL0] = v; break;  /* VF_VOL0..VF_VOL7 */
    }
}

/* ---------------------------------------------------------------- дорожки */
/* Дорожки и папки проигрывателя (запросы TRACKS, TNAME, DIR, ENAME, PLAY,
 * MODE, NOW; MP3.COM). Списки даёт pcm4.c; на плате без проигрывателя
 * (rev2) его нет — запросы получают VS_OP, как от старой прошивки. Имена
 * — в CP866 подряд в куче, пока канал в кадрах: очистка (выход MP3.COM)
 * их освобождает. */
extern int pcm4_tracks(void (*fn)(void *ctx, const char *name), void *ctx) __attribute__((weak));
extern int pcm4_now(int *vol) __attribute__((weak));
extern int pcm4_cd(int act, int i) __attribute__((weak));
extern int pcm4_list(void (*fn)(void *ctx, const char *name, int dir), void *ctx, int *nf, int *nt,
                     int *depth, char *cwd, int max) __attribute__((weak));
extern int pcm4_play(int n, int m) __attribute__((weak));
extern void pcm4_mode(int m) __attribute__((weak));
extern int pcm4_playing(int *here, unsigned *chg, int *mode, int *seq, int *vol, char *path, int max) __attribute__((weak));

#define TN_MAX (127 + 64)               /* дорожки и подпапки (music.h) */
#define TN_NONE 0xFFFF                  /* имени нет: не хватило памяти */
#define UPATH 200                       /* путь от music, как его даёт pcm4.c (MUSIC_PATH + имя — обрезано) */
static char    *tn_buf;
static uint16_t tn_off[TN_MAX];
static int      tn_n, tn_len, tn_cap, tn_ok, tn_nf;
/* Пути в CP866 — хвостом, если длинные: папка из DIR и что играет из NOW
 * (ENAME 0 и FFh). */
static uint8_t  cwd866[VCHAN_PATH], now866[VCHAN_PATH];
static int      cwd_l, now_l;
static char     ubuf[UPATH];            /* путь от pcm4.c, до перевода */

static void tn_free(void)
{
    free(tn_buf);
    tn_buf = 0; tn_n = tn_len = tn_cap = tn_ok = tn_nf = 0;
}

/* Знак юникода -> CP866: латиница, кириллица; прочее — «?». */
static uint8_t to866(uint32_t u)
{
    if (u >= 0x20 && u < 0x7F) return (uint8_t)u;
    if (u >= 0x0410 && u <= 0x043F) return (uint8_t)(0x80 + (u - 0x0410));   /* А..п */
    if (u >= 0x0440 && u <= 0x044F) return (uint8_t)(0xE0 + (u - 0x0440));   /* р..я */
    switch (u) {
    case 0x0401: return 0xF0;           /* Ё ё */
    case 0x0451: return 0xF1;
    case 0x0404: return 0xF2;           /* Є є */
    case 0x0454: return 0xF3;
    case 0x0407: return 0xF4;           /* Ї ї */
    case 0x0457: return 0xF5;
    case 0x040E: return 0xF6;           /* Ў ў */
    case 0x045E: return 0xF7;
    case 0x0406: return 'I';            /* І і — в CP866 их нет */
    case 0x0456: return 'i';
    }
    return '?';
}

/* Имя файла (UTF-8, а с FatFs в кодировке OEM — байты не UTF-8) -> CP866,
 * не больше max знаков, первые skip знаков — мимо; out = 0 — только
 * счёт. Возвращает сколько записано (или насчитано). */
static int name866s(const char *name, uint8_t *out, int max, int skip)
{
    const uint8_t *p = (const uint8_t *)name;
    uint32_t u;
    int n = 0;
    while (*p && n < max) {
        if (*p < 0x80) u = *p++;
        else if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
            u = (uint32_t)(p[0] & 0x1F) << 6 | (p[1] & 0x3F);
            p += 2;
        }
        else if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
            u = (uint32_t)(p[0] & 0x0F) << 12 | (uint32_t)(p[1] & 0x3F) << 6 | (p[2] & 0x3F);
            p += 3;
        }
        else if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80
                 && (p[3] & 0xC0) == 0x80) {
            u = 0x10000;
            p += 4;
        }
        else { u = 0xFFFD; p++; }       /* не UTF-8 */
        if (skip) { skip--; continue; }
        if (out) out[n] = to866(u);
        n++;
    }
    return n;
}
static int name866(const char *name, uint8_t *out, int max) { return name866s(name, out, max, 0); }

/* Путь -> CP866 в out (VCHAN_PATH): длинный — «..» и хвост. */
static int path866(const char *path, uint8_t *out)
{
    int n = name866s(path, 0, UPATH, 0);
    if (n <= VCHAN_PATH) return name866(path, out, VCHAN_PATH);
    out[0] = out[1] = '.';
    return 2 + name866s(path, out + 2, VCHAN_PATH - 2, n - (VCHAN_PATH - 2));
}

static void tn_add(void *ctx, const char *name)
{
    uint8_t t[VCHAN_TNAME];
    int n = name866(name, t, VCHAN_TNAME), cap;
    char *b;
    (void)ctx;
    if (tn_n >= TN_MAX) return;
    if (tn_len + n + 1 > tn_cap) {
        cap = tn_cap ? tn_cap * 2 : 512;
        while (cap < tn_len + n + 1) cap *= 2;
        if (!(b = realloc(tn_buf, (size_t)cap))) { tn_off[tn_n++] = TN_NONE; return; }
        tn_buf = b; tn_cap = cap;
    }
    tn_off[tn_n++] = (uint16_t)tn_len;
    memcpy(tn_buf + tn_len, t, (size_t)n);
    tn_buf[tn_len + n] = 0;
    tn_len += n + 1;
}
static void tn_add2(void *ctx, const char *name, int dir) { (void)dir; tn_add(ctx, name); }

/* Список заново: папку — прочесть, имена — перевести. Только дорожки
 * (TRACKS) или подпапки и дорожки (DIR). */
static int tn_nt, tn_depth;
static void tn_scan(int dirs)
{
    int nf = 0;
    tn_free();
    tn_nt = tn_depth = 0;
    if (dirs) {
        if (pcm4_list(tn_add2, 0, &nf, &tn_nt, &tn_depth, ubuf, sizeof ubuf) < 0) ubuf[0] = 0;
        cwd_l = path866(ubuf, cwd866);
    }
    else tn_nt = pcm4_tracks(tn_add, 0);
    if (tn_nt < 0) tn_nt = 0;
    tn_nf = nf;
    tn_ok = 1 + dirs;
}

/* Имя записи e (с 0) кусками: статус, длина, байты с off. */
static void tn_reply(const uint8_t *nm, int l, int off)
{
    uint8_t r[VCHAN_MAX];
    int i;
    r[0] = (uint8_t)l;
    for (i = 0; off + i < l && i < VCHAN_MAX - 2; i++) r[1 + i] = nm[off + i];
    reply(VS_OK, r, 1 + i);
}

static const uint8_t *tn_name(int e, int *l)
{
    int k = tn_off[e];
    const char *nm = k == TN_NONE ? "" : tn_buf + k;
    *l = (int)strlen(nm);
    return (const uint8_t *)nm;
}

static void tracks(void)
{
    uint8_t r[VCHAN_MAX];
    int v = 16, l, rc;
    const uint8_t *nm;

    switch (op) {
    case VOP_TRACKS:
        if (!pcm4_tracks) break;
        if (len) { reply(VS_LEN, 0, 0); return; }
        tn_scan(0);
        r[0] = (uint8_t)tn_nt;
        r[1] = (uint8_t)(pcm4_now ? pcm4_now(&v) : 0);
        r[2] = (uint8_t)v;
        reply(VS_OK, r, 3);
        return;
    case VOP_TNAME:
        if (!pcm4_tracks) break;
        if (len != 2) { reply(VS_LEN, 0, 0); return; }
        if (!tn_ok) tn_scan(0);
        if (data[0] < 1 || data[0] > tn_nt) { reply(VS_VALUE, 0, 0); return; }
        nm = tn_name(tn_nf + data[0] - 1, &l);
        tn_reply(nm, l, data[1]);
        return;
    case VOP_DIR: {
        int here, mode, seq, back = 0, now;
        unsigned chg;
        if (!pcm4_list || !pcm4_cd || !pcm4_playing) break;
        if (len < 1 || len > 2 || data[0] > 3 || (data[0] == 1) != (len == 2)) { reply(VS_LEN, 0, 0); return; }
        rc = pcm4_cd(data[0], len == 2 ? data[1] : 0);
        if (rc == -2) { reply(VS_DEEP, 0, 0); return; }
        if (rc < 0) { reply(VS_VALUE, 0, 0); return; }
        if (data[0] == 2) back = rc;
        tn_scan(1);
        now = pcm4_playing(&here, &chg, &mode, &seq, &v, ubuf, sizeof ubuf);
        r[0] = (uint8_t)tn_depth;
        r[1] = (uint8_t)tn_nf;
        r[2] = (uint8_t)tn_nt;
        r[3] = (uint8_t)(here ? now : 0);
        r[4] = (uint8_t)v;
        r[5] = (uint8_t)back;
        r[6] = (uint8_t)cwd_l;
        reply(VS_OK, r, 7);
        return;
    }
    case VOP_ENAME:
        if (!pcm4_list) break;
        if (len != 2) { reply(VS_LEN, 0, 0); return; }
        if (data[0] == 0) { tn_reply(cwd866, cwd_l, data[1]); return; }
        if (data[0] == 0xFF) { tn_reply(now866, now_l, data[1]); return; }
        if (tn_ok != 2 || data[0] > tn_nf + tn_nt) { reply(VS_VALUE, 0, 0); return; }
        nm = tn_name(data[0] - 1, &l);
        tn_reply(nm, l, data[1]);
        return;
    case VOP_PLAY:
        if (!pcm4_play) break;
        if (len != 2) { reply(VS_LEN, 0, 0); return; }
        rc = pcm4_play(data[0], data[1]);
        reply(rc == 0 ? VS_OK : VS_VALUE, 0, 0);
        return;
    case VOP_MODE:
        if (!pcm4_mode) break;
        if (len != 1) { reply(VS_LEN, 0, 0); return; }
        if (data[0] > 3) { reply(VS_VALUE, 0, 0); return; }
        pcm4_mode(data[0]);
        reply(VS_OK, 0, 0);
        return;
    case VOP_NOW: {
        int here, mode, seq, now;
        unsigned chg;
        if (!pcm4_playing) break;
        if (len) { reply(VS_LEN, 0, 0); return; }
        now = pcm4_playing(&here, &chg, &mode, &seq, &v, ubuf, sizeof ubuf);
        now_l = path866(ubuf, now866);
        r[0] = (uint8_t)now;
        r[1] = (uint8_t)(here != 0);
        r[2] = (uint8_t)chg;
        r[3] = (uint8_t)mode;
        r[4] = (uint8_t)(seq != 0);
        r[5] = (uint8_t)v;
        r[6] = (uint8_t)now_l;
        reply(VS_OK, r, 7);
        return;
    }
    }
    reply(VS_OP, 0, 0);
}

/* Запрос загрузчика: устройство BD_* для кода клавиш keys и попытки k. Попытка 0 решает, входить ли в настройку
 * (АР2) или вернуть квазидиск после прошлой, не доведённой до выхода. short_q — короткий запрос VCHAN_BQ: вход в
 * настройку отвечает VCHAN_BQ_SETUP (КД, но другая иконка), кадровый BOOTQ — BD_KVAZ, как раньше. */
static int boot_query(uint8_t keys, uint8_t k, int short_q)
{
    board_settings_t s;
    int r, setup = 0;

    board_get(&s);
    r = board_boot_dev(&s, keys, k);
    if (k == 0) {
        if (!(keys & 0x04))     { setup_enter(); setup = 1; }
        else if (BD_IS_FILE(r)) {
            if (setup_enter_file(r - BD_FILE) == 0) { setup = 1; r = BD_KVAZ; }   /* файл лежит в квазидиске */
            else { setup_abort(); r = board_boot_dev(&s, keys, 1); }              /* нет файла: дальше по порядку */
        }
        else                    setup_abort();
    }
    board_kd_swap(r == BD_KVAZ2);                   /* второй квазидиск: плата меняет их местами */
    if (r == BD_KVAZ2) r = BD_KVAZ;
    if (short_q) {
        if (setup && r == BD_KVAZ) r = VCHAN_BQ_SETUP;
        else if (r == BD_TAPE)     r = VCHAN_BQ_TAPE;
    }
    return r;
}

static void handle(void)
{
    board_settings_t s;
    uint8_t f[VF_COUNT], info[5], diag[1 + SCR_PAL_BYTES + 1];
    int i, status = VS_OK;

    if (op >= VOP_TRACKS && op <= VOP_NOW) { tracks(); return; }
    if (op == VOP_DIAG) {
        /* Что TERM.COM вернёт ОС на выходе: регистр квазидиска видит ПЛИС
         * (0x38), палитру — журнал кадра. Без палитры (старый битстрим) —
         * чёрный и белый, как у консоли. */
        if (len) { reply(VS_LEN, 0, 0); return; }
        diag[0] = combo_diag(0);
        if (board_palette(diag + 1) != 0)
            for (i = 0; i < 16; i++) diag[1 + i] = (i & 6) ? 0xF6 : 0x00;
        diag[17] = (uint8_t)(modem_online() != 0);  /* прошлая программа не положила трубку */
        reply(VS_OK, diag, 18);
        return;
    }
    board_get(&s);
    switch (op) {
    case VOP_INFO:
        if (len) { reply(VS_LEN, 0, 0); return; }
        info[0] = VCHAN_PROTO; info[1] = VF_COMMON;
        info[2] = board_features(); info[3] = board_features2();
        info[4] = (uint8_t)(board_present() != 0);
        reply(VS_OK, info, 5);
        return;
    case VOP_GET:
        if (len) { reply(VS_LEN, 0, 0); return; }
        break;
    case VOP_FNAME:
        if (len != 1) { reply(VS_LEN, 0, 0); return; }
        if (data[0] >= VF_COUNT) { reply(VS_FIELD, 0, 0); return; }
        reply(VS_OK, (const uint8_t *)fnames[data[0]], (int)strlen(fnames[data[0]]));
        return;
    case VOP_STRGET:
    case VOP_STRSET: {
        char nm[VCHAN_MAX];
        int n;

        if (!rev5_present()) { reply(VS_OP, 0, 0); return; }
        if (len < 1 || (op == VOP_STRGET && len != 1)) { reply(VS_LEN, 0, 0); return; }
        if (op == VOP_STRSET && rev5_str_set(data[0], (const char *)data + 1, len - 1) != 0) {
            reply(VS_VALUE, 0, 0);
            return;
        }
        n = rev5_str_get(data[0], nm, (int)sizeof nm - 1);
        if (n < 0) { reply(VS_FIELD, 0, 0); return; }
        reply(VS_OK, (const uint8_t *)nm, n);
        return;
    }
    case VOP_FILE: {
        char nm[VCHAN_MAX];
        uint8_t r[VCHAN_MAX];
        int cnt, n;

        if (!rev5_present()) { reply(VS_OP, 0, 0); return; }
        if (len != 2 || data[0] > 3) { reply(VS_LEN, 0, 0); return; }
        if (data[0] == 2 && data[1] == 0) rev5_file_rescan(2);     /* сети: обзор эфира — раз за список */
        cnt = rev5_file_count(data[0]);
        r[0] = (uint8_t)(cnt > 255 ? 255 : cnt);
        n = rev5_file_name(data[0], data[1], nm, (int)sizeof nm - 2);
        if (n < 0) { reply(VS_VALUE, r, 1); return; }
        memcpy(r + 1, nm, (size_t)n);
        reply(VS_OK, r, 1 + n);
        return;
    }
    case VOP_BOOTQ: {
        uint8_t r;

        if (len != 2) { reply(VS_LEN, 0, 0); return; }
        r = (uint8_t)boot_query(data[0], data[1], 0);
        reply(VS_OK, &r, 1);
        return;
    }
    case VOP_WIFI:
        if (!rev5_present()) { reply(VS_OP, 0, 0); return; }
        if (len) { reply(VS_LEN, 0, 0); return; }
        reply(rev5_wifi_apply() == 0 ? VS_OK : VS_VALUE, 0, 0);
        return;
    case VOP_DAV:
    case VOP_KEY:
        if (!rev5_present()) { reply(VS_OP, 0, 0); return; }
        if (len) { reply(VS_LEN, 0, 0); return; }
        reply((op == VOP_DAV ? rev5_dav_apply() : rev5_key_apply()) == 0 ? VS_OK : VS_VALUE, 0, 0);
        return;
    case VOP_TONE:
        if (!rev5_present()) { reply(VS_OP, 0, 0); return; }
        if (len != 1 || data[0] > 1) { reply(VS_LEN, 0, 0); return; }
        reply(rev5_pcm_tone(data[0]) == 0 ? VS_OK : VS_VALUE, 0, 0);
        return;
    case VOP_SETUPX:
        if (len) { reply(VS_LEN, 0, 0); return; }
        reply(VS_OK, 0, 0);
        setup_leave();
        return;
    case VOP_BORDER:
        if (len != 0 && len != sizeof s.boot_order) { reply(VS_LEN, 0, 0); return; }
        if (len) {
            memcpy(s.boot_order, data, sizeof s.boot_order);
            if (board_set(&s) != 0) { reply(VS_VALUE, 0, 0); return; }
            board_get(&s);
        }
        reply(VS_OK, s.boot_order, (int)sizeof s.boot_order);
        return;
    case VOP_KEYMAP:
        if (len != 0 && len != sizeof s.keymap) { reply(VS_LEN, 0, 0); return; }
        if (len) {
            memcpy(s.keymap, data, sizeof s.keymap);
            if (board_set(&s) != 0) { reply(VS_VALUE, 0, 0); return; }
            board_get(&s);
        }
        reply(VS_OK, s.keymap, (int)sizeof s.keymap);
        return;
    case VOP_SET:
        if (len == 0 || (len & 1)) { status = VS_LEN; break; }
        for (i = 0; i < len; i += 2) {
            if (data[i] >= VF_COUNT || (data[i] >= VF_KD_VVOD && !rev5_present())) { status = VS_FIELD; break; }
            if (data[i] >= VF_KD_VVOD && !rev5_num_ok(data[i], data[i + 1])) { status = VS_VALUE; break; }
        }
        if (status != VS_OK) break;
        for (i = 0; i < len; i += 2)
            if (data[i] < VF_KD_VVOD) set_field(&s, data[i], data[i + 1]);
        if (board_set(&s) != 0) status = VS_VALUE;
        board_get(&s);
        if (status == VS_OK)
            for (i = 0; i < len; i += 2)
                if (data[i] >= VF_KD_VVOD && rev5_num_set(data[i] - VF_KD_VVOD, data[i + 1]) != 0)
                    status = VS_VALUE;
        break;
    default:
        reply(VS_OP, 0, 0);
        return;
    }
    fields(&s, f);
    reply((uint8_t)status, f, VF_COUNT);
}

static void frame_rx(uint8_t b, uint32_t now_ms)
{
    if (st != R_SYNC && (uint32_t)(now_ms - last_ms) > VCHAN_IDLE_MS) st = R_SYNC;
    last_ms = now_ms;

    switch (st) {
    case R_SYNC: if (b == VCHAN_SYNC) st = R_SEQ; break;
    case R_SEQ:  seq = b; sum = b; st = R_OP; break;
    case R_OP:   op = b; sum = (uint8_t)(sum + b); st = R_LEN; break;
    case R_LEN:
        len = b; sum = (uint8_t)(sum + b); pos = 0;
        if (len > VCHAN_MAX) { st = R_SYNC; break; }   /* не кадр: ищем A5h дальше */
        st = len ? R_DATA : R_SUM;
        break;
    case R_DATA:
        data[pos++] = b; sum = (uint8_t)(sum + b);
        if (pos == len) st = R_SUM;
        break;
    default:
        st = R_SYNC;
        if (b != sum) reply(VS_SUM, 0, 0);
        else          handle();
        break;
    }
}

/* Байт с «Вектора». Сразу после очистки строка VCHAN_CL переводит канал в
 * кадры; пока она совпадает, байты придерживаются, разошлась — уходят модему
 * все. Так перехват работает и посреди соединения, а модем без SETUP.COM не
 * видит разницы: «AT*CL» у него — обычная неизвестная команда. */
void vchan_rx(uint8_t b, uint32_t now_ms)
{
    int i, m;
    if (frames) { frame_rx(b, now_ms); return; }
    if (bqn >= 0) {                     /* короткий запрос: код клавиш и номер попытки, ответ — байт */
        bqb[bqn++] = b;
        if (bqn == 2) {
            tx_put((uint8_t)boot_query(bqb[0], bqb[1], 1));
            bqn = -1; fresh = 0; cand = 3; held = 0;
        }
        return;
    }
    if (fresh) {
        m = 0;
        if ((cand & 1) && b == (uint8_t)cl_word[held]) m |= 1;
        if ((cand & 2) && b == (uint8_t)bq_word[held]) m |= 2;
        if (m) {
            cand = m; ++held;
            if ((m & 1) && !cl_word[held]) { frames = 1; fresh = 0; held = 0; cand = 3; st = R_SYNC; return; }
            if ((m & 2) && !bq_word[held]) { bqn = 0; held = 0; return; }
            return;
        }
        /* общее начало «AT*» совпало с обоими, расхождение — на четвёртом знаке: отдать модему то, что придержали */
        for (i = 0; i < held; i++) modem_put((uint8_t)cl_word[i]);
        fresh = 0; held = 0; cand = 3;
    }
    modem_put(b);
}

int vchan_tx_pending(void) { return tx_len; }

int vchan_tx_take(uint8_t *out, int max)
{
    int n = 0;
    while (n < max && tx_len) {
        out[n++] = txq[tx_head];
        tx_head = (tx_head + 1) % TXQ;
        tx_len--;
    }
    if (!frames)                        /* модем: его ответы и данные из сети */
        while (n < max && modem_get(&out[n])) n++;
    return n;
}

/* ---------------------------------------------------------------- обмен */
int vchan_poll(uint32_t now_ms)
{
    uint8_t buf[CHAN_DEPTH];
    int n, i, free, flushed, moved;

    n = combo_chan_read(buf, (int)sizeof buf, &free, &flushed);
    if (n < 0) return 0;
    /* Очистка с «Вектора»: начатый кадр и неотданные ответы — от прежней
     * программы, канал — снова модем. Байты, взятые этим же опросом, пришли
     * уже после очистки. Соединение модема и его неотданное не трогаются:
     * терминал, вернувшись, продолжит с того же места. */
    if (flushed) { vchan_reset(); tx_len = 0; }
    moved = n > 0;
    for (i = 0; i < n; i++) vchan_rx(buf[i], now_ms);
    if (free > 0) {
        n = vchan_tx_take(buf, free < (int)sizeof buf ? free : (int)sizeof buf);
        if (n) { combo_chan_write(buf, n); moved = 1; }
    }
    return moved ? 2 : 1;
}
