/* Узлы ПЛИС помимо привода, см. board.h. */

#include "board.h"
#include "combo.h"
#include "font866.h"
#include "link.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "nvs.h"
#endif

static int     present;
static uint8_t feat, feat2;
static int     has_pal;            /* блок 5, байт 2, разряд 6: есть C_PALRD */
static int     is_rev5;            /* битстрим rev5 (combo_rev5_probe) */
static int     has_text;           /* текстовый режим: блок 6, байт 7 == A5h */
static int     has_snap;           /* снимки кадра в PSRAM: блок 6, байт 6 == C5h */
static board_settings_t cur = BOARD_SETTINGS_DEFAULT;

static int      was_alive;
static int      vvod_was_held;
static uint32_t keys_cmd_ms;        /* когда мы сами жали клавишу */
static volatile int reapply_flag;
static int      boot_kd;            /* rev5: квазидиск заново после ВВОД (hdd_esp.c) */
static int      vfd_letter;         /* rev5: виртуальный дисковод вместо A: (1) или B: (2) */

/* Порядок загрузки: устройства BD_* без повторов, после первого BD_NONE одни
 * BD_NONE. Пустой список разрешён: тогда загрузчик сразу уходит в магнитофон. */
static int boot_order_ok(const uint8_t *o)
{
    unsigned seen = 0;
    int i, end = 0;

    for (i = 0; i < 7; i++) {
        if (o[i] == BD_NONE) { end = 1; continue; }
        if (end || o[i] >= BD_COUNT || (seen & (1u << o[i]))) return 0;
        seen |= 1u << o[i];
    }
    return 1;
}

int board_settings_valid(const board_settings_t *s)
{
    int i;

    for (i = 0; i < (int)sizeof s->keymap; i++)
        if (!BD_KEY_OK(s->keymap[i])) return 0;
    return !(s->dev_off & ~DEV_MASK) && s->fdc_rdy <= 2 && s->fdc_pc <= 0x1F
        && s->vga60 <= 2 && s->vi53_off <= 1 && s->boot <= BOOT_VVOD
        && s->fdd_cable <= 3 && s->autostart <= 1 && s->cpy_off <= 1 && s->mouse_left <= 1
        && (s->vol[0] | s->vol[1] | s->vol[2] | s->vol[3] | s->vol[4] | s->vol[5] | s->vol[6] | s->vol[7]) <= 15
        && boot_order_ok(s->boot_order);
}

/* Раскладка блоков 4 и 5 — версия 1 в старшей тетраде байта 0x6E. Старый
 * битстрим отвечает на неизвестный код состоянием, а у состояния разряд 7
 * всегда единица (ST_ALIVE), то есть тетрада не меньше 8. Висящая линия даёт
 * 0xFF, прижатая — 0x00: тоже мимо. */
int board_probe(void)
{
    uint8_t b6 = combo_diag5(6), b7 = combo_diag5(7);

    present = (b6 >> 4) == 1;
    feat  = present ? b7 : 0;
    feat2 = present ? (uint8_t)(b6 & 0x0F) : 0;
    has_pal = present && (feat & BF_VIDEO) && (combo_diag5(2) & 0x40);
    /* rev5: буферы — по четырём линиям, если транспорт умеет (link_quad).
     * -DCOMBO_NO_QSPI=1 выключает: запасной выход, если QSPI опять начнёт терять данные
     * (16.12.2026 так портились записи сектора, причина была в link_qwrite, см. link_espidf.c;
     * проверка — POST /api/rev5/spitest?n=1000&wq=1). */
    is_rev5 = present && combo_rev5_probe();
#ifdef COMBO_NO_QSPI
    combo_set_quad(0);
#else
    combo_set_quad(is_rev5);
#endif
    /* Подпись — только у rev5 с блоком 6: старый битстрим на 0x77 отвечает
     * состоянием, а у него разряд 7 — единица, и A5h там возможно. */
    has_text = is_rev5 && (feat2 & BF2_KBD) && combo_diag6(7) == TXT_SIGN;
    has_snap = is_rev5 && (feat2 & BF2_KBD) && !has_text && combo_diag6(6) == SNAP_SIGN;
    return present ? 0 : -1;
}

int board_rev5(void) { return is_rev5; }

int     board_present(void)   { return present; }
uint8_t board_features(void)  { return feat; }
uint8_t board_features2(void) { return feat2; }

/* ТОЛЬКО ПРИ ОПОЗНАННОМ БИТСТРИМЕ. Битстрим, не знающий команд с аргументом,
 * принял бы аргумент за следующую команду: маска 0x30 стала бы запросом шины,
 * 0x32 — сбросом привода. Блоки 4 и 5 появились позже всех этих команд,
 * поэтому их наличие и служит пропуском. */
static void mix_send(const board_settings_t *s)
{
    int i;
    for (i = 0; i < 8; i++) combo_cmd_arg(C_MIX, (uint8_t)(i << 4 | (s->vol[i] & 15)));
}

static void apply(const board_settings_t *s)
{
    if (!present) return;
    combo_cmd_arg(C_DEV, s->dev_off & DEV_MASK);
    /* Разряд 2 байта — шлейф ПК. Битстрим до 23.10.2026 его не знает и
     * берёт только разряды 1..0, так что посылать можно всем. */
    /* разряд 5 — Шугарт с переставленными A:/B: (на rev4 — разряд 3, здесь
     * разряды 4..3 — виртуальный дисковод) */
    combo_cmd_arg(C_FDC_RDY, (uint8_t)(s->fdc_rdy | ((s->fdd_cable & 1) ? 4 : 0)
                                                  | ((s->fdd_cable & 2) ? 0x20 : 0) | (vfd_letter << 3)));
    combo_cmd_arg(C_FDC_PC, s->fdc_pc);
    /* vga60 = 2 — 5:4 60 Гц: разряды 0 и 1. Битстрим rev4 берёт только
     * разряд 0 и покажет 16:10 60 Гц. */
    combo_cmd_arg(C_VGA, s->vga60 == 2 ? 3 : (uint8_t)(s->vga60 & 1));
    combo_cmd(s->vi53_off ? C_VI53_OFF : C_VI53_ON);
    /* Разряд 1 — автозапуск загруженного (BOOT26 и ПЗУ). Битстрим до него
     * берёт только разряд 0 и после BOOT26 жмёт СБР всегда. */
    if (feat2 & BF2_KBD)
        combo_cmd_arg(C_BOOT, (uint8_t)((s->boot == BOOT_VVOD) | (s->autostart ? 2 : 0)
                                        | (boot_kd ? 4 : 0)));
    /* громкости смесителя (hdl/mixer.v): у ПЛИС rev5 он есть всегда */
    mix_send(s);
}

void board_set_vfd(int letter)
{
    vfd_letter = letter & 3;
    apply(&cur);
}

void board_boot_kd(int on)
{
    boot_kd = on;
    apply(&cur);
}

void board_init(void)
{
    board_settings_t s;

    if (board_settings_load(&s) == 0 && board_settings_valid(&s)) cur = s;
    board_probe();
    apply(&cur);
    was_alive = combo_alive();
    vvod_was_held = board_vvod_held();
}

void board_get(board_settings_t *out) { *out = cur; }

/* Загрузка со второго квазидиска (BOOTQ): на время окна загрузчика ПЛИС меняет квазидиски
 * местами (hdl/top.v, dev_off[7]). Настройки не трогаются, следующая apply снимает подмену. */
void board_kd_swap(int on)
{
    if (!present) return;
    combo_cmd_arg(C_DEV, (uint8_t)((cur.dev_off & DEV_MASK) | (on ? DEV_SWAPKD : 0)));
}

/* Копировщик ведёт hdd_esp.c (только rev5 на плате); без него — эти
 * заглушки (слабые определения, как card_root в http.c: линкер мака
 * неразрешённую слабую ссылку не пропускает). */
__attribute__((weak)) void hdd_esp_copier(int on) { (void)on; }
__attribute__((weak)) int  hdd_esp_cpy_state(int *hw, int *on) { *hw = *on = 0; return -1; }

int board_cpy_state(int *hw, int *on) { return hdd_esp_cpy_state(hw, on); }

int board_mouse_left(void) { return cur.mouse_left; }

int board_set(const board_settings_t *s)
{
    if (!board_settings_valid(s)) return -1;
    cur = *s;
    apply(&cur);
    board_settings_save(&cur);
    /* выключатель копировщика — не ПЛИС, а задача проигрывателя */
    hdd_esp_copier(!cur.cpy_off);
    return 0;
}

int board_has_mix(void) { return present; }

/* Сброс машины громкости в ПЛИС не трогает, но программа могла приглушить
 * источник через порт 3Dh: после сброса — уровни пользователя заново, как
 * main (board_mix_reapply, hdd_emu_stat.resets). */
void board_mix_reapply(void)
{
    if (present) mix_send(&cur);
}

int board_set_vol(int src, int vol)
{
    if (src < 0 || src > 7 || vol < 0 || vol > 15) return -1;
    cur.vol[src] = (uint8_t)vol;
    if (present) combo_cmd_arg(C_MIX, (uint8_t)(src << 4 | vol));
    board_settings_save(&cur);
    return 0;
}

/* Шрифт — заново после каждой перезаливки ПЛИС: статику она не стирает, но
 * битстрим мог смениться на другой, а шрифт мог и не лечь (перезаливка шла,
 * пока ESP заливала). 8 КБ по SPI — миллисекунды. */
/* Такт ESP (board_tick_esp.c) есть только на плате; в сборке для мака —
 * пустышка, как hdd_esp_copier выше. */
__attribute__((weak)) void board_tick_fpga_reset(void) { }

void board_reapply(void)
{
    board_tick_fpga_reset();
    if (board_probe() == 0) {
        apply(&cur);
        board_text_font();
    }
}

void board_reapply_later(void) { reapply_flag = 1; }

/* ВВОД «Вектору», как после настройки (hdd_esp.c): при подставном загрузчике — его загрузка, иначе ВВОД на 50 мс.
 * После обновления ESP на ходу: программа машины в режиме блиттера осталась без слоя ESP и рисует мусор. */
void board_reset_machine(void)
{
    if (cur.boot != BOOT_ROM && board_loader(LOADER_BOOT) == 0) { keys_cmd_ms = link_ms(); return; }
    board_keys(KEY_VVOD);
}

int board_keys(int what)
{
    if (!(feat & BF_KEYS)) return -1;
    combo_cmd_arg(C_KEYS, (uint8_t)(what & 3));
    keys_cmd_ms = link_ms();
    return 0;
}

int board_vvod_held(void)
{
    return (feat & BF_KEYS) && (combo_diag4(0) & 0x10);
}

/* Между проверкой и командой удержание может истечь само, и тогда команда 3
 * нажмёт ВВОД заново. Машина в этот миг только что вышла из сброса и ничего не
 * успела — она просто стартует на 2 с позже. Закрыть щель целиком можно лишь
 * в ПЛИС («продлить, только если нажат»), а цена ошибки — одна задержка. */
int board_vvod_extend(void)
{
    if (!(feat & BF_KEYS)) return -1;
    if (!board_vvod_held()) return 0;
    combo_cmd_arg(C_KEYS, 3);
    keys_cmd_ms = link_ms();
    return 1;
}

int board_loader(int what)
{
    if (!(feat & BF_LOADER)) return -1;
    combo_cmd_arg(C_LOADER, (uint8_t)(what & 3));
    return 0;
}

/* После ВВОД с клавиатуры, который ПЛИС придержала ради квазидиска: то, что
 * сделал бы сам ВВОД. Подставной загрузчик — только при BOOT_VVOD; при
 * BOOT_POWER ВВОД с клавиатуры ведёт в ПЗУ. */
int board_release_vvod(void)
{
    /* kd_req в ПЛИС (hdl/top.v) гасит только команда клавишам 0x4B, а команда загрузчика 0x4C его не трогает:
     * без этого ESP на следующем же такте видела бы «ВВОД узнан» снова и лила квазидиск по кругу, пока не
     * отпустят клавиши (17.12.2026, одно нажатие ВВОД+БЛК дало цикл перезаливок через 0,45 с). Отпускаем ВВОД
     * явно; загрузчик после этого делает то же, что делал: ПЗУ успевает начать, потом СБР платы. */
    if (cur.boot == BOOT_VVOD) board_keys(KEY_RELEASE);
    if (cur.boot == BOOT_VVOD && board_loader(LOADER_BOOT) == 0) {
        keys_cmd_ms = link_ms();
        return 1;
    }
    return board_keys(KEY_RELEASE);
}

int board_release(void)
{
    if (cur.boot != BOOT_ROM && board_loader(LOADER_BOOT) == 0) {
        keys_cmd_ms = link_ms();
        return 1;
    }
    return board_keys(KEY_RELEASE);
}

/* ПОРЯДОК СТРОК — ЧЕРЕЗ ВОСЕМЬ. Буфер строки в ПЛИС один, и заявленная строка
 * ловится, когда выборка до неё дойдёт (scr_buf.v): строка у неё идёт за
 * ~70 мкс, кадр — за 17-20 мс. Пока ESP читает 131 байт на 4 МГц, выборка
 * уходит на четыре-пять строк, и заявка следующей подряд опоздала бы на целый
 * кадр: 256 кадров, пять секунд. Строка через восемь ещё впереди, так что за
 * кадр проходит каждая восьмая, а весь экран — за восемь кадров. */
#define SCR_STRIDE  8
/* rev5, строка по QSPI: 131 байт — 66 мкс вместо 262, выборка за это время
 * уходит на одну-две строки, и следующей годится строка через четыре: весь
 * экран — за четыре кадра, вдвое чаще. Кривая строка по QSPI (на плате путь не
 * проверялся) возвращает экран на одну линию и шаг 8 до перезагрузки. */
#define SCR_STRIDE_Q 4
/* Не пришла за ~100 мс, пять кадров, — выборка стоит. Срок в опросах, а не в
 * миллисекундах: опрос с паузой — около 35 мкс и на плате, и в совместной
 * симуляции, а часы у симуляции идут вразнобой с настенными. */
#define SCR_POLLS   3000

/* ЭКРАН — ПО КАДРУ МАШИНЫ. Чаще, чем «Вектор» рисует (50 раз в секунду),
 * снимать нечего: лишний снимок — тот же кадр, а Wi-Fi, ESP и SPI, по
 * которому идут и диски, заняты зря. Поэтому снимок начинается с начала
 * следующего кадра машины, и стрим в браузере сам идёт не чаще её.
 *
 * Начало кадра — строка растра 0 (vid_raster.v). ПЛИС отдаёт младший байт
 * номера строки (блок 5, байт 3), за кадр он проходит 0..255 и 0..55. Шаг
 * вниз со значения меньше 56 — это строка 0, со значения больше — строка
 * 256: с 56-й до переполнения байта 200 строк, 12 мс, а опрос идёт раз в
 * доли миллисекунды. Нет опоры растра (блок 4, байт 0, разряд 0) или кадр не
 * пришёл за ~5 кадров — снимаем сразу, как раньше: ждать нечего. Срок — в
 * опросах, по той же причине, что SCR_POLLS. */
#define FRAME_POLLS 400

static void wait_machine_frame(void)
{
    int prev = -1, polls;

    if (!(combo_diag4(0) & 0x01)) return;
    for (polls = 0; polls < FRAME_POLLS; polls++) {
        int l = combo_diag5(3);
        if (prev >= 0 && l < prev && prev < 56) return;
        prev = l;
        link_delay_us(200);
    }
}

int (*board_ps_fn)(const uint32_t *xaddr, int n, uint8_t *dst);

int board_frame_seq(void) { return has_snap ? combo_diag6(1) : -1; }
int board_snap_present(void) { return has_snap && board_ps_fn; }

/* КАДР ИЗ PSRAM. С начала кадра машины F+1 снимок чётности кадра F (байт 0
 * блока 6 — его чётность до строки 40) целый, и переписывать его начнут в
 * строке 40 кадра F+2: 352 строки, 22 мс. Блоки по 512 байт (четыре строки
 * памяти) берём в порядке показа — в том же, в каком их будет переписывать
 * луч кадра F+2, — и он нас не догонит: блок у нас — около 0,3 мс на
 * четыре строки, у луча — 0,25 мс, а форы 22 мс. Карта (строка экрана ->
 * строка памяти) — первым блоком, по ней порядок; строка памяти в снимке —
 * 128 байт по ходу луча, {колонка, слой}, здесь — слой 0..3 x колонка. */
/* Горизонтальная прокрутка (порт 3Bh, rev5): ПЛИС сдвигает картинку VGA, а
 * снимок лежит как в памяти. Строка кадра — слой 0..3 x колонка; точка экрана
 * x — точка памяти x + hs по кругу. Прокрутку снимка p ПЛИС отдаёт байтом
 * 2 + p блока 6 (hdl/top.v, snap_diag). */
static void hs_row(uint8_t *row, uint8_t hs)
{
    uint8_t t[SCR_ROW_BYTES];
    int q, x, c0 = hs >> 3, f = hs & 7;
    if (!hs) return;
    for (q = 0; q < 4; q++)
        for (x = 0; x < 32; x++) {
            unsigned a = row[q * 32 + ((c0 + x) & 31)], b = row[q * 32 + ((c0 + x + 1) & 31)];
            t[q * 32 + x] = (uint8_t)(((a << 8 | b) << f) >> 8);
        }
    memcpy(row, t, sizeof t);
}

static int screen_ps(uint8_t *frame)
{
    static uint8_t *rows;                 /* 32 КБ: строки памяти как в снимке */
    uint8_t map[COMBO_SECTOR], seen[SCR_ROWS / 4];
    uint32_t xa[SCR_ROWS / 4], base;
    int n = 0, y, j, par;
    uint8_t hs;

    if (!rows && !(rows = malloc((size_t)SCR_ROWS * SCR_ROW_BYTES))) return -2;
    wait_machine_frame();
    par = combo_diag6(0) & 1;
    hs = combo_diag6((uint8_t)(2 + par));
    base = SNAP_XRAW | (par ? SNAP_PAR : 0);
    xa[0] = base | SNAP_MAP;
    if (board_ps_fn(xa, 1, map) < 0) return -2;
    memset(seen, 0, sizeof seen);
    for (y = 0; y < SCR_ROWS; y++) {
        int b = map[y] >> 2;
        if (!seen[b]) { seen[b] = 1; xa[n++] = base | (uint32_t)b << 9; }
    }
    /* блок b ложится в rows + b * 512: board_ps_fn кладёт подряд, поэтому
     * сначала во frame (он того же размера), потом раскладываем */
    if (board_ps_fn(xa, n, frame) < 0) return -2;
    for (j = 0; j < n; j++)
        memcpy(rows + ((xa[j] & 0x7FFFu) >> 9) * COMBO_SECTOR, frame + (size_t)j * COMBO_SECTOR, COMBO_SECTOR);
    for (y = 0; y < SCR_ROWS; y++) {
        const uint8_t *src = rows + (size_t)map[y] * SCR_ROW_BYTES;
        uint8_t *dst = frame + (size_t)y * SCR_ROW_BYTES;
        for (j = 0; j < SCR_ROW_BYTES; j++) dst[(j & 3) * 32 + (j >> 2)] = src[j];
        hs_row(dst, hs);
    }
    return 0;
}

/* ИЗМЕНЁННЫЕ СТРОКИ (board.h, doc/NEXT.md 16.3). */
void (*board_ps_lock)(int on);
static void ps_lock(int on) { if (board_ps_lock) board_ps_lock(on); }

static struct {
    uint32_t seq;                 /* наш номер последнего взятого кадра, 0 — нет */
    uint32_t chg[SCR_ROWS];       /* строка памяти изменилась / показалась в кадре chg */
    uint32_t at_ms, used_ms;      /* когда взят; когда спрашивали дельту */
    uint8_t  hw, par, cont, bad_hold;
    uint8_t  hs;                  /* горизонтальная прокрутка снимка par (поток сдвигает браузер) */
    uint8_t  map[SCR_ROWS];
    uint8_t  shown[SCR_ROWS / 8];
} trk;

uint32_t board_snap_used(void) { return trk.used_ms; }

/* номер и состояние кадра из блока 6: номер — до и после, чтобы байты были
 * от одного кадра */
static int snap_state(uint8_t *seq, uint8_t *b0, uint8_t *hs)
{
    int i;
    for (i = 0; i < 4; i++) {
        uint8_t s1 = combo_diag6(1), b = combo_diag6(0);
        uint8_t h = combo_diag6((uint8_t)(2 + ((b >> 1) & 1))), s2 = combo_diag6(1);
        if (s1 == s2) { *seq = s1; *b0 = b; if (hs) *hs = h; return 0; }
    }
    return -1;
}

int board_snap_track(void)
{
    uint8_t s, b0, s2, b2, hs, blk[COMBO_SECTOR], now[SCR_ROWS / 8];
    uint32_t xa, next;
    int y, r, all;

    if (!board_snap_present()) return -1;
    if (snap_state(&s, &b0, &hs)) return -1;
    if (trk.seq && s == trk.hw) return 0;
    xa = SNAP_XRAW | ((b0 & 2) ? SNAP_PAR : 0) | SNAP_MAP;
    if (board_ps_fn(&xa, 1, blk) < 0) return -1;
    if (snap_state(&s2, &b2, 0)) return -1;
    /* снимок s переписывают с кадра s + 2: за чтение прошло два — не верим */
    if ((uint8_t)(s2 - s) > 1) { trk.cont = 0; return 0; }
    next = trk.seq + 1;
    all = !trk.seq || !trk.cont || s != (uint8_t)(trk.hw + 1);
    /* задание терялось: строки и отметки этого кадра — от кадра раньше, и
     * следующий той же чётности снимается целиком — три кадра не верим */
    if (b0 & 4) trk.bad_hold = 3;
    if (trk.bad_hold) { all = 1; trk.bad_hold--; }
    memset(now, 0, sizeof now);
    for (y = 0; y < SCR_ROWS; y++) now[blk[y] >> 3] |= (uint8_t)(1u << (blk[y] & 7));
    for (r = 0; r < SCR_ROWS; r++) {
        int on = (now[r >> 3] >> (r & 7)) & 1, was = (trk.shown[r >> 3] >> (r & 7)) & 1;
        /* снова показанная: в снимке она могла быть старой */
        if (all || (on && !was)) trk.chg[r] = next;
    }
    if (!all)
        for (y = 0; y < SCR_ROWS; y++)
            if (blk[SCR_ROWS + y] & 1) trk.chg[blk[y]] = next;
    memcpy(trk.map, blk, SCR_ROWS);
    memcpy(trk.shown, now, sizeof now);
    trk.hw = s; trk.par = (b0 >> 1) & 1; trk.hs = hs; trk.seq = next; trk.cont = 1;
    trk.at_ms = link_ms();
    return 1;
}

/* Строки из снимка trk.par: блоками по 512 байт (четыре строки памяти) в
 * порядке показа, как screen_ps, — луч следующего кадра той же чётности идёт
 * за нами тем же порядком. */
uint32_t board_delta_prof[10];      /* мс суммарно: отпустить замок, board_ps_fn, взять замок; блоков; разница строк; сбор отрезков; склейка;
                                     * 7 сжатие, 8 весь delta_build, 9 весь board_screen_delta2 */
uint32_t board_delta_dbg[10];       /* 0 блоков в последней сборке, 1 сборок с отказом, 2 full последней, 3 s2-hw при отказе, 4 since, 5 trk.seq, 6 слежение<0, 7 успехов */
/* База для прямоугольников (VDL2): строки памяти, какими их знает браузер после последнего ответа, и номер того
 * ответа. Дельта-прямоугольниками отдаётся только тому, кто просит ровно с него (один зритель); остальным — строки. */
static uint8_t *base_rows;
static uint32_t base_seq;
static uint8_t base_map[SCR_ROWS];
static int base_ok;

static int rects_build(uint8_t *out, const uint8_t *rows, const uint8_t *bm, const uint8_t *map, size_t *len);


/* VDL2: прямоугольники. Байт строки памяти r, слоя q (0..3), колонки c — rows[r*128 + c*4 + q]. Колонка
 * на экране — 8 точек по горизонтали, а Вектор пишет вертикальными полосками, поэтому прямоугольник —
 * несколько соседних колонок одного слоя на одинаковом отрезке строк. Заголовок: "VDL2", байт 4 разряд 1 —
 * карта в ответе, 5 — прокрутка, 8..11 — номер кадра; затем (если разряд 1) карта 256 байт; затем число
 * прямоугольников (2 байта, младший первым) и сами: слой, колонка, строка, число колонок w, высота-1, данные
 * колонка за колонкой (h байт). Возвращает 0 и длину; -1 — не влезло в SCR_DELTA_MAX. */
static int rects_build(uint8_t *out, const uint8_t *rows, const uint8_t *bm, const uint8_t *map, size_t *len)
{
    enum { GAP = 3 };                       /* до GAP неизменённых строк внутри отрезка его не разрывают */
    size_t at = 12, cnt_at;
    int q, c, r, n = 0;
    uint32_t tp0 = link_ms();
    static uint32_t chm[SCR_ROWS][4];       /* разряд j (= колонка * 4 + слой) строки r: байт отличается от базы */
    uint8_t rch[SCR_ROWS];                  /* строка памяти отличается от базы: PSRAM читаем только по ним */
    /* строки вне ответа (bm) с прошлого ответа не менялись: их не сравниваем (PSRAM медленная) */
    /* Различия — один раз, подряд по строке, в маску во внутренней памяти: прежний обход по колонкам сравнивал байты
     * rows и base_rows вразброс (две PSRAM, шаг 128 Б) и стоил 130 мс на кадр при полной перерисовке (16.12.2026). */
    for (r = 0; r < SCR_ROWS; r++) {
        uint32_t *m = chm[r];
        m[0] = m[1] = m[2] = m[3] = 0;
        rch[r] = 0;
        if ((bm[r >> 3] >> (r & 7)) & 1) {
            const uint8_t *a = rows + (size_t)r * SCR_ROW_BYTES, *b0 = base_rows + (size_t)r * SCR_ROW_BYTES;
            int j;
            for (j = 0; j < SCR_ROW_BYTES; j++)
                if (a[j] != b0[j]) m[j >> 5] |= 1u << (j & 31);
            rch[r] = (m[0] | m[1] | m[2] | m[3]) != 0;
        }
    }
    board_delta_prof[4] += link_ms() - tp0; tp0 = link_ms();
    if (memcmp(map, base_map, SCR_ROWS)) { out[4] |= 2; memcpy(out + at, map, SCR_ROWS); at += SCR_ROWS; }
    cnt_at = at; at += 2;
    for (q = 0; q < 4; q++)
        for (c = 0; c < 32; c++) {
            int y0 = -1, last = -1;
            for (r = 0; r <= SCR_ROWS; r++) {
                int j = c * 4 + q;
                int ch = r < SCR_ROWS && rch[r] && ((chm[r][j >> 5] >> (j & 31)) & 1);
                if (ch) { if (y0 < 0) y0 = r; last = r; }
                if (y0 >= 0 && (r == SCR_ROWS || r - last > GAP)) {
                    int h = last - y0 + 1, x;
                    if (at + 5 + (size_t)h > SCR_DELTA_MAX || n >= 65535) return -1;
                    out[at] = (uint8_t)q; out[at + 1] = (uint8_t)c; out[at + 2] = (uint8_t)y0;
                    out[at + 3] = 1; out[at + 4] = (uint8_t)(h - 1);
                    for (x = 0; x < h; x++) out[at + 5 + x] = rows[(y0 + x) * SCR_ROW_BYTES + c * 4 + q];
                    at += 5 + (size_t)h; n++;
                    y0 = last = -1;
                }
            }
        }
    board_delta_prof[5] += link_ms() - tp0; tp0 = link_ms();
    /* соседние колонки одного слоя с тем же отрезком строк — один прямоугольник */
    {
        size_t rd = cnt_at + 2, wr = rd;
        uint8_t *prev = 0;
        int m = 0, i;
        for (i = 0; i < n; i++) {
            uint8_t *p = out + rd;
            size_t h = (size_t)p[4] + 1, sz = 5 + (size_t)p[3] * h;
            if (prev && prev[0] == p[0] && prev[2] == p[2] && prev[4] == p[4] && prev[1] + prev[3] == p[1]) {
                size_t w = p[3];                /* до memmove: он может затереть заголовок p */
                memmove(out + wr, p + 5, w * h);
                prev[3] = (uint8_t)(prev[3] + w);
                wr += w * h;
            } else {
                if (wr != rd) memmove(out + wr, p, sz);
                prev = out + wr; wr += sz; m++;
            }
            rd += sz;
        }
        n = m; at = wr;
    }
    board_delta_prof[6] += link_ms() - tp0;
    out[cnt_at] = (uint8_t)n; out[cnt_at + 1] = (uint8_t)(n >> 8);
    *len = at;
    return 0;
}

static int delta_build(uint8_t *out, uint32_t since, size_t *len, int v2)
{
    static uint8_t *rows;
    uint8_t seen[SCR_ROWS / 4], *bm = out + 12 + SCR_ROWS, s2, b2;
    uint32_t xa[SCR_ROWS / 4], base = SNAP_XRAW | (trk.par ? SNAP_PAR : 0);
    int full = !since || since > trk.seq, n = 0, y, r, j;
    size_t at = SCR_DELTA_HDR;

    uint8_t map[SCR_ROWS], hs = trk.hs;
    uint32_t seq = trk.seq;
    int use_v2 = v2 && base_ok && base_rows && since == base_seq && !(!since || since > trk.seq);

    if (!rows && !(rows = malloc((size_t)SCR_ROWS * SCR_ROW_BYTES))) return -2;
    memcpy(map, trk.map, SCR_ROWS);
    memset(bm, 0, 32);
    memset(seen, 0, sizeof seen);
    for (y = 0; y < SCR_ROWS; y++) {
        r = map[y];
        if (!full && trk.chg[r] <= since) continue;
        bm[r >> 3] |= (uint8_t)(1u << (r & 7));
        if (!seen[r >> 2]) { seen[r >> 2] = 1; xa[n++] = base | (uint32_t)(r >> 2) << 9; }
    }
    /* Блоки пачкой: конвейер board_ps_fn (0,5 мс на блок) вместо по одному (0,65 мс). */
    if (n) {
        static uint8_t *tmpb;
        int k, c;
        if (!tmpb && !(tmpb = malloc((size_t)(SCR_ROWS / 4) * COMBO_SECTOR))) return -2;
        /* По 8 блоков (~4 мс), между пачками замок отпущен: слежение (snap_task) успевает взять каждый кадр,
         * иначе после большого ответа оно пропускает кадры и помечает изменёнными ВСЕ строки. Что нужно
         * ответу от слежения (номер, карта, состояние), скопировано выше. */
        for (k = 0; k < n; k += 8) {
            c = n - k < 8 ? n - k : 8;
            uint32_t t0 = link_ms();
            ps_lock(0);
            uint32_t t1 = link_ms();
            j = board_ps_fn(xa + k, c, tmpb + (size_t)k * COMBO_SECTOR);
            uint32_t t2 = link_ms();
            ps_lock(1);
            board_delta_prof[0] += t1 - t0; board_delta_prof[1] += t2 - t1; board_delta_prof[2] += link_ms() - t2; board_delta_prof[3] += (uint32_t)c;
            if (j < 0) return -2;
        }
        for (j = 0; j < n; j++)
            memcpy(rows + ((xa[j] & 0x7FFFu) >> 9) * COMBO_SECTOR, tmpb + (size_t)j * COMBO_SECTOR, COMBO_SECTOR);
    }
    /* Весь кадр (первый ответ или после обрыва) читается дольше окна снимка (64 блока, ~32 мс против ~22):
     * его не бракуем, как screen_ps. Строки, которые луч успел переписать, попадут в следующую дельту
     * (их кадр новее номера этого ответа), так что рваным кадр остаётся не дольше одного ответа. */
    board_delta_dbg[0] = (uint32_t)n; board_delta_dbg[2] = full;
    if (snap_state(&s2, &b2, 0)) { trk.cont = 0; return -2; }
    board_delta_dbg[3] = (uint32_t)(uint8_t)(s2 - trk.hw);
    /* Окно снимка не проверяем: чтение блоков пачкой занимает ~0,5 мс на блок, 64 блока — дольше окна (22 мс), и
     * проверка бракует каждый большой ответ; а он держит замок, слежение пропускает кадры и помечает все
     * строки изменёнными, то есть следующий ответ снова большой (замкнутый круг, 16.12.2026). Рваная строка не
     * опасна: её испортил кадр s+2 или позже, а такая строка помечена изменённой в этом кадре (chg > номера
     * ответа) и придёт в следующей дельте. */
    if (use_v2) {
        size_t l2 = 0;
        uint8_t bmc[32];
        memcpy(bmc, bm, sizeof bmc);          /* bm лежит в самом out, и прямоугольники его затрут */
        memcpy(out, "VDL2", 4);
        out[4] = 0; out[5] = hs; out[6] = out[7] = 0;
        out[8] = (uint8_t)seq; out[9] = (uint8_t)(seq >> 8);
        out[10] = (uint8_t)(seq >> 16); out[11] = (uint8_t)(seq >> 24);
        uint32_t tb0 = link_ms();
        if (rects_build(out, rows, bm, map, &l2) == 0) {
            board_delta_dbg[8] = link_ms() - tb0;
            for (r = 0; r < SCR_ROWS; r++)
                if (((bmc[r >> 3] >> (r & 7)) & 1) &&
                    memcmp(rows + (size_t)r * SCR_ROW_BYTES, base_rows + (size_t)r * SCR_ROW_BYTES, SCR_ROW_BYTES))
                    memcpy(base_rows + (size_t)r * SCR_ROW_BYTES, rows + (size_t)r * SCR_ROW_BYTES, SCR_ROW_BYTES);
            memcpy(base_map, map, SCR_ROWS);
            base_seq = seq;
            *len = l2;
            return 0;
        }
        /* не влезло (почти весь экран иначе) — обычной дельтой */
    }
    if (!base_rows) base_rows = malloc((size_t)SCR_ROWS * SCR_ROW_BYTES);
    if (base_rows) {
        memcpy(base_rows, rows, (size_t)SCR_ROWS * SCR_ROW_BYTES);
        memcpy(base_map, map, SCR_ROWS);
        base_seq = seq;
        base_ok = 1;
    }
    memcpy(out, "VDL1", 4);
    out[4] = (uint8_t)full; out[5] = hs; out[6] = out[7] = 0;
    out[8] = (uint8_t)seq; out[9] = (uint8_t)(seq >> 8);
    out[10] = (uint8_t)(seq >> 16); out[11] = (uint8_t)(seq >> 24);
    memcpy(out + 12, map, SCR_ROWS);
    for (r = 0; r < SCR_ROWS; r++) {
        const uint8_t *src = rows + (size_t)r * SCR_ROW_BYTES;
        if (!((bm[r >> 3] >> (r & 7)) & 1)) continue;
        for (j = 0; j < SCR_ROW_BYTES; j++) out[at + (j & 3) * 32 + (j >> 2)] = src[j];
        at += SCR_ROW_BYTES;
    }
    *len = at;
    return 0;
}


int board_screen_delta(uint8_t *out, uint32_t since, size_t *len) { return board_screen_delta2(out, since, len, 0); }

/* СЖАТИЕ КАДРА (flags & 4): всё после 12-байтного заголовка VDL1/VDL2 кодируется PackBits (байт c < 128 -- c + 1
 * байт как есть, c >= 128 -- следующий байт повторить c - 126 раз) и ставится после двух слов: длина до и после
 * сжатия (32 бит, младший первым); байт 6 заголовка = 1. Хвост ответа (палитра, бордюр) к кадру добавляет
 * вызывающий, и он остаётся несжатым. Смена сцены (весь экран за кадр) на записи реальной игры -- 26% от 32 КБ в
 * среднем, 47% в худшем (16.12.2026); сжимаем, только если стало меньше 90%. Декодер -- www/vscreen.mjs. */
static size_t packbits(const uint8_t *src, size_t n, uint8_t *dst, size_t cap)
{
    size_t i = 0, o = 0;
    while (i < n) {
        size_t j = i + 1;
        while (j < n && j - i < 129 && src[j] == src[i]) j++;
        if (j - i >= 3) {
            if (o + 2 > cap) return 0;
            dst[o++] = (uint8_t)(126 + (j - i)); dst[o++] = src[i];
            i = j;
        } else {
            size_t k = i;
            while (k < n && k - i < 128 && !(k + 2 < n && src[k] == src[k + 1] && src[k] == src[k + 2])) k++;
            if (k == i) k++;
            if (o + 1 + (k - i) > cap) return 0;
            dst[o++] = (uint8_t)(k - i - 1);
            memcpy(dst + o, src + i, k - i); o += k - i;
            i = k;
        }
    }
    return o;
}

static void frame_compress(uint8_t *out, size_t *len)
{
    static uint8_t *tmp;
    size_t raw = *len - 12, c;
    if (*len <= 12 + 64) return;
    if (!tmp && !(tmp = malloc(SCR_DELTA_MAX))) return;
    c = packbits(out + 12, raw, tmp, raw * 9 / 10);
    if (!c) return;
    memcpy(out + 20, tmp, c);
    out[12] = (uint8_t)raw; out[13] = (uint8_t)(raw >> 8); out[14] = (uint8_t)(raw >> 16); out[15] = (uint8_t)(raw >> 24);
    out[16] = (uint8_t)c; out[17] = (uint8_t)(c >> 8); out[18] = (uint8_t)(c >> 16); out[19] = (uint8_t)(c >> 24);
    out[6] = 1;
    *len = 20 + c;
}

int board_screen_delta2(uint8_t *out, uint32_t since, size_t *len, int flags)
{
    int tries, rc, v2 = flags & 1, tries_max = (flags & 2) ? 1 : 60;

    uint32_t tcall = link_ms();
    if (!board_snap_present()) return -1;
    trk.used_ms = link_ms();
    /* Свежий кадр: только что взятый (с его конца до перезаписи — 22 мс) или
     * взятый слежением не позже 8 мс назад. Ждём до трёх кадров машины. */
    for (tries = 0; tries < tries_max; tries++) {
        ps_lock(1);
        rc = board_snap_track();
        if (rc < 0) { board_delta_dbg[6]++; ps_lock(0); return -2; }
        board_delta_dbg[4] = since; board_delta_dbg[5] = trk.seq;
        if (trk.seq && trk.seq != since && (rc == 1 || link_ms() - trk.at_ms <= 8)) {
            { uint32_t tb = link_ms(); rc = delta_build(out, since, len, v2); board_delta_dbg[9] = link_ms() - tb; board_delta_prof[8] += board_delta_dbg[9]; }
            ps_lock(0);
            if (rc < 0) board_delta_dbg[1]++; else board_delta_dbg[7]++;
            if (rc == 0 && (flags & 4)) { uint32_t tc = link_ms(); frame_compress(out, len); board_delta_prof[7] += link_ms() - tc; }
            board_delta_prof[9] += link_ms() - tcall;
            return rc;
        }
        ps_lock(0);
        if (flags & 2) return -3;           /* без ожидания: нового кадра ещё нет */
        link_delay_us(1000);
    }
    return -2;
}

int board_screen(uint8_t *frame)
{
    uint8_t buf[3 + SCR_ROW_BYTES], ready, row;
    int pass, y;

    int stride = combo_scr_quad() ? SCR_STRIDE_Q : SCR_STRIDE;

    if (!(feat & BF_VIDEO)) return -1;
    if (board_snap_present()) return screen_ps(frame);
    /* У rev5 строки экрана (C_SCRROW, C_SCRRD; hdl/scr_buf.v) нет с ужимки
     * 21.11.2026 (doc/REV5-SHRINK.md): кадр — только из снимков PSRAM. Без
     * снимка (текстовый режим, нет board_ps_fn) кадра нет. */
    if (is_rev5) return -1;
    wait_machine_frame();
    for (pass = 0; pass < stride; pass++)
        for (y = pass; y < SCR_ROWS; y += stride) {
            int polls = 0;
            combo_cmd_arg(C_SCRROW, (uint8_t)y);
            for (;;) {
                combo_scr_peek(&ready, &row);
                if (ready == 0xA5 && row == y) break;
                if (++polls > SCR_POLLS) return -2;
                link_delay_us(20);
            }
            combo_scr_read(buf);
            if ((buf[0] != 0xA5 || buf[1] != y) && combo_scr_quad()) {
                combo_scr_quad_off();           /* QSPI не годится — назад на одну линию */
                return -2;
            }
            if (buf[0] != 0xA5 || buf[1] != y) return -2;
            memcpy(frame + (size_t)y * SCR_ROW_BYTES, buf + 3, SCR_ROW_BYTES);
        }
    return 0;
}

int board_palette(uint8_t pal[SCR_PAL_BYTES])
{
    if (!has_pal) return -1;
    combo_pal_read(pal);
    return 0;
}

int (*board_sram_fn)(uint32_t xaddr, uint8_t *dst, int len);

/* Статика DD6B (микросхема 1), адрес — процессорный (esp_mem.v). Бордюр и
 * звук ведут все битстримы rev5: плат rev5 со старой ПЛИС нет. */
static int sram1(int page, unsigned a, uint8_t *dst, int len)
{
    if (!has_pal || !is_rev5 || !board_sram_fn) return -1;
    return board_sram_fn(0x80000u | ((uint32_t)page << 16) | a, dst, len);
}

int board_border(uint8_t b[SCR_BORDER_LINES + 1])
{
    return sram1(1, 0x4200u, b, SCR_BORDER_LINES + 1);
}

int board_snd_frame(int k, uint8_t out[SND_FRAME_BYTES])
{
    return sram1(3, (unsigned)(k & (SCR_FRAMES - 1)) << 10, out, SND_FRAME_BYTES);
}

/* ----------------------------------------------------- текстовый режим */

int (*board_sram_wr_fn)(uint32_t xaddr, const uint8_t *src, int len);

int board_text_present(void) { return has_text; }

int board_text_font(void)
{
    if (!has_text || !board_sram_wr_fn) return -1;
    return board_sram_wr_fn(TXT_FONT_XADDR, font866, FONT866_BYTES);
}

/* Экран может начинаться где угодно, и 4000 байт с адреса выше F060h уходят за
 * FFFFh: у «Вектора» адрес там заворачивается на 0000h, а указатель статики —
 * нет (20 разрядов, ушёл бы на страницу 1). Поэтому два куска. */
int board_text(uint8_t out[TXT_HDR + TXT_BYTES])
{
    unsigned a, k;
    int i;

    if (!has_text || !board_sram_fn) return -1;
    /* Выключен — сразу назад, без ожидания кадра: /api/screen пойдёт за
     * снимком, а тот ждёт кадр сам. Включён — регистры заново после
     * ожидания: программа могла их сменить. */
    if (!(combo_diag6(0) & TXT_ON)) return 0;
    wait_machine_frame();
    for (i = 0; i < TXT_HDR; i++) out[i] = combo_diag6((uint8_t)i);
    if (out[7] != TXT_SIGN) return -2;             /* ПЛИС ушла посреди чтения */
    if (!(out[0] & TXT_ON)) return 0;
    a = out[1] | (unsigned)out[2] << 8;
    k = 0x10000u - a < TXT_BYTES ? 0x10000u - a : TXT_BYTES;
    if (board_sram_fn(0x80000u | a, out + TXT_HDR, (int)k) < 0) return -2;
    if (k < TXT_BYTES && board_sram_fn(0x80000u, out + TXT_HDR + k, (int)(TXT_BYTES - k)) < 0)
        return -2;
    return 1;
}

int board_pal_log(uint8_t buf[PAL_LOG_BYTES])
{
    if (!has_pal) return -1;
    combo_pal_log(buf);
    return 0;
}

void board_diag(uint8_t d4[8], uint8_t d5[8])
{
    int i;
    for (i = 0; i < 8; i++) {
        d4[i] = combo_diag4((uint8_t)i);
        d5[i] = combo_diag5((uint8_t)i);
    }
}

void board_diag6(uint8_t d6[8])
{
    int i;
    for (i = 0; i < 8; i++)
        d6[i] = (feat2 & BF2_KBD) ? combo_diag6((uint8_t)i) : 0;
}

/* ПЛИС ожила после молчания — значит её перезалили или она загрузилась
 * заново, и настройки в ней снова умолчательные. Второй признак — ВВОД,
 * нажатый не нами: так ПЛИС делает только с включения (hdl/autostart.v). Он
 * ловит перезаливку в фоновом режиме, когда ПЛИС молчит считанные миллисекунды
 * и шаг раз в секунду этого не заметил бы. */
void board_tick(void)
{
    int alive = combo_alive(), held = 0, restarted = 0;

    if (alive && present) {
        held = board_vvod_held();
        if (held && !vvod_was_held && (uint32_t)(link_ms() - keys_cmd_ms) > 3000)
            restarted = 1;
    }
    if (alive && (!was_alive || restarted || reapply_flag)) {
        reapply_flag = 0;
        board_reapply();
    }
    was_alive = alive;
    vvod_was_held = held;
}

/* --------------------------------------------------------------- разбор */

static const char *tf(int v) { return v ? "true" : "false"; }

/* Сброс с клавиатуры, блок 6 (hdl/rom_sense.v): ПЗУ или ОЗУ ответило на
 * первые чтения после сброса. first — первые пять байт последнего сброса;
 * после своего ВВОД это и есть подпись ПЗУ. */
static int kbd_json(char *out, int max)
{
    static const char *const kinds[4] = { "unknown", "own", "not_vvod", "vvod" };
    uint8_t d6[8];

    board_diag6(d6);
    return snprintf(out, (size_t)max,
        ",\"kbd\":{\"rom_known\":%s,\"kind\":\"%s\",\"own_vvod\":%s,"
        "\"pending\":%s,\"reading\":%s,\"rom_live\":%s,\"same\":%u,\"events\":%u,"
        "\"vvod\":%u,\"first\":\"%02x%02x%02x%02x%02x\"},"
        "\"diag6\":\"%02x%02x%02x%02x%02x%02x%02x%02x\"",
        tf(d6[0] & 0x80), kinds[d6[0] & 3], tf(d6[0] & 0x20),
        tf(d6[0] & 0x40), tf(d6[0] & 0x10), tf(d6[0] & 0x04), d6[1], d6[2] & 15, d6[2] >> 4,
        d6[3], d6[4], d6[5], d6[6], d6[7],
        d6[0], d6[1], d6[2], d6[3], d6[4], d6[5], d6[6], d6[7]);
}

/* ВГ93, блок 7 (hdl/fdc.v, dbg): последняя команда, состояние, дорожка и
 * сектор, и счётчики по кругу — байты данных из 0x18, найденные метки,
 * импульсы данных / 256, индексы. Битстрим до 23.10.2026 блока не знает и
 * отвечает байтом состояния: тогда все восемь байт одинаковы и не меньше 0x80. */
static int fdc_json(char *out, int max)
{
    uint8_t d7[8];
    int i;

    for (i = 0; i < 8; i++) d7[i] = combo_diag7((uint8_t)i);
    return snprintf(out, (size_t)max,
        ",\"fdc\":{\"cmd\":%u,\"status\":%u,\"track\":%u,\"sector\":%u,"
        "\"data_reads\":%u,\"marks\":%u,\"pulses_256\":%u,\"index\":%u},"
        "\"diag7\":\"%02x%02x%02x%02x%02x%02x%02x%02x\"",
        d7[0], d7[1], d7[2], d7[3], d7[4], d7[5], d7[6], d7[7],
        d7[0], d7[1], d7[2], d7[3], d7[4], d7[5], d7[6], d7[7]);
}

/* Сколько дописать, чтобы не выйти за max: snprintf отдаёт длину, которая
 * получилась бы, и следующий кусок надо писать уже не туда. */
static int room(int n, int max) { return n < max ? max - n : 0; }

/* Текстовый режим — внутри "video": регистры, какими их видит ПЛИС (блок 6). */
static void text_json(char *out, int max)
{
    uint8_t d6[8];
    int i;

    out[0] = 0;
    if (!has_text) return;
    for (i = 0; i < 8; i++) d6[i] = combo_diag6((uint8_t)i);
    snprintf(out, (size_t)max,
        ",\"text\":{\"on\":%s,\"cursor\":%s,\"blink\":%s,\"mode\":%u,\"addr\":%u,"
        "\"top\":%u,\"cur_x\":%u,\"cur_y\":%u,\"border\":%u}",
        tf(d6[0] & TXT_ON), tf(d6[0] & TXT_CURSOR), tf(d6[0] & TXT_BLINK), d6[0],
        d6[1] | (unsigned)d6[2] << 8, d6[3], d6[4], d6[5], d6[6]);
}

int board_json(char *out, int max)
{
    uint8_t d4[8], d5[8];
    char tx[160];
    int n, cpy_hw, cpy_on;

    if (!present)
        return snprintf(out, (size_t)max,
            "{\"present\":false,\"settings\":{\"dev_off\":%u,\"fdc_rdy\":%u,"
            "\"fdc_pc\":%u,\"vga60\":%u,\"vi53\":%s,\"boot\":%u,"
            "\"fdd_cable\":%u,\"autostart\":%u,\"copier\":%u,\"mouse_left\":%u}}\n",
            cur.dev_off, cur.fdc_rdy, cur.fdc_pc, cur.vga60, tf(!cur.vi53_off),
            cur.boot, cur.fdd_cable, cur.autostart, !cur.cpy_off, cur.mouse_left);

    board_diag(d4, d5);
    text_json(tx, sizeof tx);
    board_cpy_state(&cpy_hw, &cpy_on);
    n = snprintf(out, (size_t)max,
        "{\"present\":true,\"layout\":%u,"
        "\"features\":{\"fdc\":%s,\"vi53\":%s,\"mouse\":%s,\"keys\":%s,"
        "\"loader\":%s,\"mirror\":%s,\"watch\":%s,\"video\":%s,\"ay\":%s,"
        "\"kvaz2\":%s,\"audio_split\":%s,\"kbd_reset\":%s,\"palette\":%s,\"vga54\":%s,"
        "\"text\":%s,\"copier\":%s},"
        "\"settings\":{\"dev_off\":%u,\"fdc_rdy\":%u,\"fdc_pc\":%u,"
        "\"vga60\":%u,\"vi53\":%s,\"boot\":%u,\"fdd_cable\":%u,\"autostart\":%u,"
        "\"copier\":%u,\"mouse_left\":%u},"
        "\"copier\":{\"on\":%s},"
        "\"keys\":{\"vvod\":%s,\"sbr\":%s},"
        "\"loader\":{\"window\":%s,\"armed\":%s},"
        "\"video\":{\"raster_ok\":%s,\"vid_lock\":%s,\"vga60\":%s,"
        "\"lock_good\":%s,\"late_lines\":%u,\"fetch_aborts\":%u,"
        "\"journal_over\":%u,\"lock_err\":%d,\"slip_v\":%d,\"slip_h\":%d,"
        "\"scroll\":%u,\"cal_s\":%u,\"addr_ref\":%s,\"col_before0\":%u,"
        "\"line\":%u,\"rows\":%u,\"pll_ok\":%s%s},"
        "\"mirror_miss\":%u,"
        "\"fdd\":{\"ready34\":%s,\"write\":%s,\"protect\":%s,\"track0\":%s,"
        "\"index\":%s,\"motor\":%s,\"ds1\":%s,\"ds0\":%s},"
        "\"diag4\":\"%02x%02x%02x%02x%02x%02x%02x%02x\","
        "\"diag5\":\"%02x%02x%02x%02x%02x%02x%02x%02x\"",
        d5[6] >> 4,
        tf(feat & BF_FDC), tf(feat & BF_VI53), tf(feat & BF_MOUSE),
        tf(feat & BF_KEYS), tf(feat & BF_LOADER), tf(feat & BF_MIRROR),
        tf(feat & BF_WATCH), tf(feat & BF_VIDEO), tf(feat2 & BF2_AY),
        tf(feat2 & BF2_KVAZ2), tf(feat2 & BF2_AUDIO_SPLIT), tf(feat2 & BF2_KBD), tf(has_pal),
        tf(is_rev5 && (feat & BF_VIDEO)), tf(has_text), tf(cpy_hw),
        cur.dev_off, cur.fdc_rdy, cur.fdc_pc, cur.vga60, tf(!cur.vi53_off), cur.boot,
        cur.fdd_cable, cur.autostart, !cur.cpy_off, cur.mouse_left, tf(cpy_on),
        tf(d4[0] & 0x10), tf(d4[0] & 0x20),
        tf(d4[0] & 0x80), tf(d4[0] & 0x40),
        tf(d4[0] & 0x01), tf(d4[0] & 0x02), tf(d4[0] & 0x04), tf(d4[0] & 0x08),
        d4[1], d4[2], d4[3], (int8_t)d4[4], (int8_t)d4[5], (int8_t)d4[6],
        d5[0], d5[1], tf(d5[2] & 0x80), d5[2] & 0x1F, d5[3], d5[5], tf(d5[2] & 0x20), tx,
        d4[7],
        tf(d5[4] & 0x80), tf(d5[4] & 0x40), tf(d5[4] & 0x20), tf(d5[4] & 0x10),
        tf(d5[4] & 0x08), tf(d5[4] & 0x04), tf(d5[4] & 0x02), tf(d5[4] & 0x01),
        d4[0], d4[1], d4[2], d4[3], d4[4], d4[5], d4[6], d4[7],
        d5[0], d5[1], d5[2], d5[3], d5[4], d5[5], d5[6], d5[7]);
    /* С текстовым режимом и со снимками кадра (rev5, PSRAM) блок 6 занят ими, а не
     * rom_sense: разбор «подпись ПЗУ НЕТ, first 000000c500» был чужими данными */
    if ((feat2 & BF2_KBD) && !has_text && !has_snap) n += kbd_json(out + (n < max ? n : max), room(n, max));
    if (feat & BF_FDC)   n += fdc_json(out + (n < max ? n : max), room(n, max));
    n += snprintf(out + (n < max ? n : max), (size_t)room(n, max),
                  ",\"mix\":[%u,%u,%u,%u,%u,%u,%u,%u]",
                  cur.vol[0], cur.vol[1], cur.vol[2], cur.vol[3], cur.vol[4], cur.vol[5], cur.vol[6], cur.vol[7]);
    n += snprintf(out + (n < max ? n : max), (size_t)room(n, max), "}\n");
    return n;
}

/* ------------------------------------------------------------ хранение */

#ifdef ESP_PLATFORM

#define NS  "board"
#define KEY "cfg"
#define VER 9

/* Первый байт — версия записи: поля прибавятся, и запись старой прошивки
 * должна читаться как «не было», а не разъезжаться по полям. Старые версии
 * берём, недостающие поля — по умолчанию, иначе обновление сбросило бы хозяину
 * все настройки: версия 1 — без boot, версия 2 — без fdd_cable, версия 3 —
 * без autostart (берётся включённым: так плата вела себя до неё), версия 4 —
 * без громкостей смесителя (все полные), версия 5 — без cpy_off (копировщик
 * включён), версия 6 — без mouse_left (мышь для правши), версия 7 — без
 * boot_order и keymap (порядок и клавиши, как до настройки: BOARD_SETTINGS_DEFAULT). */
int board_settings_load(board_settings_t *out)
{
    const size_t v1 = offsetof(board_settings_t, boot);
    const size_t v2 = offsetof(board_settings_t, fdd_cable);
    const size_t v3 = offsetof(board_settings_t, autostart);
    const size_t v4 = offsetof(board_settings_t, vol);
    const size_t v5 = offsetof(board_settings_t, cpy_off);
    const size_t v6 = offsetof(board_settings_t, mouse_left);
    const size_t v7 = offsetof(board_settings_t, boot_order);
    board_settings_t d = BOARD_SETTINGS_DEFAULT;
    nvs_handle_t h;
    uint8_t b[1 + sizeof *out];
    size_t n = sizeof b;
    int rc = -1;

    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return -1;
    if (nvs_get_blob(h, KEY, b, &n) == ESP_OK) {
        if (n == sizeof b && b[0] == VER) {
            memcpy(out, b + 1, sizeof *out);
            rc = 0;
        }
        else if (b[0] == 8 && n == sizeof b - 1) {       /* версия 8: порядок на шесть устройств */
            const size_t bo = offsetof(board_settings_t, boot_order);
            memcpy(&d, b + 1, bo);
            memcpy(d.boot_order, b + 1 + bo, 6);
            d.boot_order[6] = BD_NONE;
            memcpy(d.keymap, b + 1 + bo + 6, sizeof d.keymap);
            *out = d;
            rc = 0;
        }
        else if ((n == 1 + v1 && b[0] == 1) || (n == 1 + v2 && b[0] == 2)
                 || (n == 1 + v3 && b[0] == 3) || (n == 1 + v4 && b[0] == 4)
                 || (n == 1 + v5 && b[0] == 5) || (n == 1 + v6 && b[0] == 6)
                 || (n == 1 + v7 && b[0] == 7)) {
            memcpy(&d, b + 1, n - 1);
            *out = d;
            rc = 0;
        }
    }
    nvs_close(h);
    return rc;
}

int board_settings_save(const board_settings_t *s)
{
    nvs_handle_t h;
    uint8_t b[1 + sizeof *s];
    esp_err_t e;

    b[0] = VER;
    memcpy(b + 1, s, sizeof *s);
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return -1;
    e = nvs_set_blob(h, KEY, b, sizeof b);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e == ESP_OK ? 0 : -1;
}

#else

/* На маке — в памяти: проверке нужна только сама связка «сохранить и
 * прочитать», флеша тут нет. */
static board_settings_t saved;
static int have_saved;

int board_settings_load(board_settings_t *out)
{
    if (!have_saved) return -1;
    *out = saved;
    return 0;
}

int board_settings_save(const board_settings_t *s)
{
    saved = *s;
    have_saved = 1;
    return 0;
}

#endif
