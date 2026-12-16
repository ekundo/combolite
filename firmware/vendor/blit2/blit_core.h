/* Блиттер платы ComboLite rev5 (ESP): эталонное ядро.
 * Спецификация: VGA-DBUF-BLIT.md, редакция 3, раздел 3.
 *
 * Переносимый C99, только целые числа, без malloc и без глобальных переменных: всё состояние в blit_ctx,
 * память (холст, Z, страницы выгрузки, ресурсы, кэш) выделяется колбэком mem_alloc, квазидиск и заголовок
 * кольца читаются и пишутся колбэками kd_read/kd_write. Ядро однопоточное.
 *
 * Как крутить (ESP или эмулятор):
 *   blit_init(ctx, &io, &cfg)          -- один раз; выделяет холст, Z, две страницы выгрузки
 *   blit_mbox(ctx, byte)               -- слово ящика (OUT 3Fh, 80h..FFh): 80h|p; A0h|A11..A8, B0h|A7..A4 (заголовок
 *                                         с точностью до 16 байт, необязательно); 90h|A15..A12 = INIT; FFh = STOP
 *   blit_kd_dirty(ctx, block)          -- процессор писал в блок квазидиска {p, A15} (0..15): кэш BLITK сбросить
 *   blit_run(ctx, max_cmds, budget_ns) -- выполнить порцию команд кольца; вернёт, сколько выполнено
 *   blit_page_dirty(ctx, k, map)       -- забрать карту строк страницы k, изменённых с прошлой выгрузки
 *   blit_row(ctx, k, r, out)           -- строка памяти r страницы k для ПЛИС (160 байт, с курсором)
 *
 * Выход для ПЛИС (ред. 3.7): строка памяти r = 4 куска по 8 колонок, кусок = 8 x {M01, P0, P1, M23, P2, P3} =
 * 48 байт. M01 -- маска планов 8000h/A000h, M23 -- C000h/E000h; 1 -- точка блиттера. P0, P1 наложены на M01,
 * P2, P3 -- на M23. P0 -- план 8000h, разряд 7 -- левая точка. ПЛИС сводит по парам планов: (процессор & ~M) | P.
 * Режим 256: M01 = M23 = маска. Режим 512 (байт 12 заголовка = 1): точка 256 делится пополам, левая (чётная)
 * точка 512 -- планы C000h/E000h (значение v: C000h = v1, E000h = v0), правая -- 8000h/A000h (8000h = v1).
 */
#ifndef BLIT_CORE_H
#define BLIT_CORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BLIT_VERSION     3          /* заголовок кольца, байт 6 */
#define BLIT_NRES        64         /* ресурсы-холсты 0..63 */
#define BLIT_RING_SIZE   0x1000     /* кольцо: 4 КБ */
#define BLIT_RING_HDR    16         /* заголовок */
#define BLIT_RING_DATA   (BLIT_RING_SIZE - BLIT_RING_HDR)   /* 4080 байт данных по кругу */
#define BLIT_ROW_BYTES   192        /* строка выгрузки: 4 куска x 8 колонок x {M01, P0, P1, M23, P2, P3} */
#define BLIT_NWIN        8          /* окна чтения квазидиска: 8 x 512 байт, сброс на каждой команде */
#define BLIT_WIN         512

/* заголовок кольца (смещения) */
#define BLIT_H_WP        0          /* указатель записи, 2 байта, младший первым (процессор) */
#define BLIT_H_RP        2          /* указатель чтения, 2 байта (ESP) */
#define BLIT_H_FENCE     4          /* номер последнего FENCE (ESP) */
#define BLIT_H_ERR       5          /* код первой ошибки (ESP) */
#define BLIT_H_VER       6          /* версия (ESP, по INIT) */
#define BLIT_H_CURX      7          /* курсор: x (процессор) */
#define BLIT_H_CURY      8          /* курсор: y, строка памяти верхней строки курсора */
#define BLIT_H_CURS      9          /* курсор: номер ресурса-холста; FFh -- нет */
#define BLIT_H_VR0       10         /* кольцо в зеркале видеоОЗУ: первая строка памяти r0 (процессор, до INIT) */
#define BLIT_H_VN        11         /* кольцо в зеркале: строк n; 0 -- данные кольца в квазидиске за заголовком */
#define BLIT_H_MODE      12         /* режим холста: 0 -- 256 точек, 1 -- 512 (процессор, до INIT; ред. 3.7) */
#define BLIT_H_CURX0     13         /* курсор в режиме 512: разряд 0 -- младший разряд x (x = байт 7 * 2 + он) */

/* страница-признак для kd_read: зеркало видеоОЗУ, адрес процессора 8000h..FFFFh (ESP читает его у ПЛИС) */
#define BLIT_PAGE_VRAM   8

#define BLIT_CUR_BUILTIN 0xFE   /* байт 9 заголовка: встроенная стрелка (ред. 3.10) */

/* команды */
enum {
    BLIT_C_BLIT = 0x01, BLIT_C_FILL = 0x02, BLIT_C_COPY = 0x03, BLIT_C_PUT = 0x04, BLIT_C_CLIP = 0x05,
    BLIT_C_BLITK = 0x06, BLIT_C_DST = 0x07,
    BLIT_C_TEXT = 0x08 /* ред. 3.10, расширение ComboLite: строка знаков из одноцветного атласа */,
    BLIT_C_RES = 0x10, BLIT_C_LOADK = 0x11, BLIT_C_PUTR = 0x12, BLIT_C_FREE = 0x13,
    BLIT_C_ZLOAD = 0x18 /* p, адрес(2), fmt (8 или 58h) */, BLIT_C_ZFILL = 0x19, BLIT_C_ZPUT = 0x1A,
    BLIT_C_SHOW = 0x20, BLIT_C_FENCE = 0x21, BLIT_C_RESET = 0x22
};

/* флаги f у BLIT и BLITK */
#define BLIT_F_TRANSP    0x01       /* прозрачность картинки: маска формата 1, цвет 0 форматов 2 и 4, T ресурса */
#define BLIT_F_MIRROR    0x02       /* зеркало по X */
#define BLIT_F_ZTEST     0x04       /* точка рисуется, если Z <= d */
#define BLIT_F_MASK      0x08       /* маска -- ресурс-холст m */
#define BLIT_F_ERASE     0x10       /* рисовать прозрачным */
#define BLIT_F_ZWRITE    0x20       /* нарисованные непрозрачные точки пишут Z = d */
#define BLIT_F_XNEG      0x40       /* X_NEG: x цели = dx - 256 (спрайт, заходящий слева); дальше режет CLIP */
#define BLIT_F_XHI       0x80       /* X_HI: x цели = dx + 256 (режим 512); вместе с X_NEG x = -256..511 */

/* форматы */
#define BLIT_FMT_ZX0     0x50       /* 50h | внутренний (0..4, 8): сжато ZX0 (v2, прямой порядок) */

/* коды ошибок (заголовок, байт 5): код первой ошибки после INIT */
enum {
    BLIT_E_OK = 0,
    BLIT_E_CMD = 1,      /* неизвестный код команды: разбор кольца стоит до STOP/INIT */
    BLIT_E_RES = 2,      /* ресурса нет (или номер > 63) */
    BLIT_E_MEM = 3,      /* не хватило памяти */
    BLIT_E_SIZE = 4,     /* плохие размеры или координаты (прямоугольник вне ресурса, w = 0 или > 32 колонок) */
    BLIT_E_FMT = 5,      /* формат неизвестен или данных не хватает */
    BLIT_E_ZX0 = 6,      /* поток ZX0 битый или больше картинки */
    BLIT_E_RING = 7      /* указатель записи вне 0..4079: разбор стоит до STOP/INIT */
};

/* Колбэки. page -- страница статики платы 0..7 ({КД, страница}: КД 2 -- 4..7) или BLIT_PAGE_VRAM (зеркало
 * видеоОЗУ, только чтение кольца), addr + len <= 10000h (ядро само делит чтение на границе страницы и столбика). mem_alloc может вернуть NULL -- тогда ядро выбросит старое из кэша
 * и попробует снова, а не выйдет -- ошибка BLIT_E_MEM. Память нулями ядро заполняет само. */
typedef struct blit_io {
    void * user;
    void * (*mem_alloc)(void * user, uint32_t size);
    void (*mem_free)(void * user, void * p, uint32_t size);
    void (*kd_read)(void * user, int page, uint16_t addr, uint16_t len, uint8_t * buf);
    void (*kd_write)(void * user, int page, uint16_t addr, uint16_t len, const uint8_t * buf);
    /* после удачного чтения указателя записи, до выполнения команд: ESP опрашивает карту изменённых блоков ПЛИС и
     * зовёт blit_kd_dirty (из колбэка можно). NULL -- не вызывать */
    void (*kd_sync)(void * user);
} blit_io;

/* Модель скорости ESP: условное время в наносекундах. Ядро копит его в ctx->cost_ns; blit_run останавливается,
 * когда истратит бюджет. Числа -- прикидка (SPI 8 МГц ~ 1 мкс/байт, QSPI в PSRAM платы ~ 4 МБ/с). */
typedef struct blit_cost {
    uint32_t cmd;        /* разбор команды */
    uint32_t ring_byte;  /* байт кольца по SPI */
    uint32_t kd_byte;    /* байт квазидиска по SPI (промах кэша, LOADK, ZLOAD) сверх цены вызова */
    uint32_t px;         /* точка рисования */
    uint32_t zx0_byte;   /* байт распаковки ZX0 */
    uint32_t row_out;    /* строка страницы в PSRAM платы (160 байт по QSPI + сборка) */
    uint32_t kd_call;    /* один вызов kd_read картинки или карты (блок SPI 512 байт ~ 0,7 мс); кольцо -- на 512 байт */
} blit_cost;

typedef struct blit_cfg {
    uint32_t cache_slots;   /* записей кэша BLITK/ZLOAD (таблица выделяется колбэком), 0 -- 512 */
    blit_cost cost;         /* 0 во всех полях -- значения по умолчанию (blit_default_cost) */
} blit_cfg;

/* запись кэша: картинка квазидиска, развёрнутая в точки (или сырая карта fmt 8) */
typedef struct blit_cache_ent {
    uint8_t * data;
    uint32_t size;
    uint32_t lru;
    uint16_t addr;
    uint16_t blocks;     /* блоки квазидиска {p, A15}, из которых читали */
    uint8_t page, fmt, w, h;   /* w -- колонки, h -- строки (0 = 256) */
    uint8_t used;
} blit_cache_ent;

/* ресурс-холст: точки по байту (разряд 7 -- прозрачно, 0..3 -- цвет), строка y -- px[y * w + x] */
typedef struct blit_res {
    uint8_t * px;
    uint16_t w, h;       /* точки режима, строки */
    uint8_t clip[4];     /* x0, y0, x1, y1 (в режиме 512 x -- парами точек) */
    uint32_t gen;        /* меняется при любой записи (курсор из ресурса перевыгружается) */
} blit_res;

typedef struct blit_stat {
    uint32_t cmds, shows, errors;
    uint32_t cache_hit, cache_miss, cache_evict;
    uint64_t px;                 /* нарисованных точек */
    uint64_t kd_bytes, ring_bytes;
    uint32_t kd_calls;           /* вызовов kd_read картинок и карт (блоков SPI) */
    uint32_t frame_ns_last;      /* условное время ESP от SHOW до SHOW */
    uint32_t frame_ns_max;
    uint32_t rows_out_last;      /* строк страницы, переписанных последним SHOW */
} blit_stat;

typedef struct blit_ctx {
    blit_io io;
    blit_cost cost;

    /* кольцо */
    uint8_t active;              /* INIT был, STOP не был */
    uint8_t halted;              /* неизвестная команда или плохой указатель: ждём STOP/INIT */
    uint8_t page, pend_page;     /* страница кольца; страница из ящика (80h|p) до INIT */
    uint8_t pend_lo;             /* A11..A4 заголовка из ящика (A0h|, B0h|) до INIT; 0 -- заголовок на n * 1000h */
    uint16_t base;               /* адрес заголовка кольца: n * 1000h + (A11..A4) * 10h */
    uint16_t rp, rp_hdr;         /* указатель чтения; что записано в заголовок */
    uint16_t ring_len;           /* данных кольца: 4080 (квазидиск) или 128 * n (зеркало) */
    uint8_t vr0, vn;             /* кольцо в зеркале: первая строка, строк (0 -- в квазидиске) */
    uint8_t mode;                /* 0 -- 256 точек, 1 -- 512 (по INIT, байт 12 заголовка) */
    uint16_t cw;                 /* ширина холста и Z в точках: 256 или 512 */
    uint16_t wp;                 /* последний прочитанный указатель записи */
    uint8_t err;                 /* код первой ошибки */

    /* разбор: команда целиком в cmd[], полезная нагрузка (PUT, PUTR, ZPUT) -- в pay */
    uint8_t cmd[16];
    uint8_t cmd_len;             /* байт заголовка команды уже взято (0 -- ждём новую) */
    uint8_t in_payload;
    uint8_t * pay;
    uint32_t pay_len, pay_got, pay_cap;
    uint8_t pay_err;             /* нагрузку только пропускаем: ошибка уже в заголовке */

    /* холст */
    uint8_t * cv;                /* cw x 256, cv[y * cw + x]; в режиме 512 значение точки 0..3 */
    uint8_t * z;                 /* cw x 256 */
    uint8_t * page_out[2];       /* страницы выгрузки: 256 строк x 160 байт */
    uint8_t * scratch;           /* cw x 256: COPY, BLIT ресурса в себя */
    uint8_t cv_clip[4];
    uint8_t dst;                 /* FFh -- холст, иначе ресурс */
    uint8_t cv_dirty[32];        /* строки холста, менявшиеся с прошлого SHOW */
    uint8_t stale[2][32];        /* строки страницы k, отставшие от холста */
    uint8_t odirty[2][32];       /* строки страницы k, изменённые с прошлой выгрузки */
    uint8_t shown;               /* показываемая страница */

    /* курсор: из заголовка; что было в выгрузке страницы k */
    uint16_t cur_x;              /* в точках режима */
    uint8_t cur_y, cur_s;
    struct { uint16_t x; uint8_t y, s, valid; uint16_t w, h; uint32_t gen; } cur_last[2];

    blit_res res[BLIT_NRES];

    blit_cache_ent * cache;
    uint32_t cache_slots;
    uint32_t lru_clock;

    /* окна чтения квазидиска: BLIT_NWIN x BLIT_WIN байт (память колбэка), сбрасываются на каждой команде */
    uint8_t * win;
    int8_t win_page[BLIT_NWIN];
    uint16_t win_addr[BLIT_NWIN];
    uint32_t win_lru[BLIT_NWIN];
    uint32_t win_clock;
    uint32_t ring_acc;           /* байт кольца с прошлого «блока» (цена kd_call на 512 байт) */
    uint16_t rd_blocks;          /* блоки, задетые текущим чтением */

    uint32_t mem_used, mem_peak;
    uint64_t cost_ns;            /* условное время ESP с пуска */
    uint64_t frame_start_ns;
    blit_stat st;
} blit_ctx;

void blit_default_cost(blit_cost * c);

/* 0 -- готово, иначе BLIT_E_MEM */
int blit_init(blit_ctx * ctx, const blit_io * io, const blit_cfg * cfg);
void blit_done(blit_ctx * ctx);

/* байт почтового ящика: 80h|p -- страница кольца, 90h|n -- INIT (кольцо с n * 1000h), FFh -- STOP */
void blit_mbox(blit_ctx * ctx, uint8_t b);
/* процессор писал в блок {p, A15}: block = p * 2 + A15 (0..15) */
void blit_kd_dirty(blit_ctx * ctx, int block);
/* до max_cmds команд (0 -- без предела), пока не истрачен budget_ns условного времени (0 -- без предела) и в
 * кольце есть целые команды. Команда выполняется целиком; сколько команд за вызов -- на результат не влияет */
uint32_t blit_run(blit_ctx * ctx, uint32_t max_cmds, uint32_t budget_ns);
/* в кольце нет невыполненных команд (после blit_run) */
int blit_idle(blit_ctx * ctx);

/* курсор из заголовка кольца (blit_run читает его и сам) */
void blit_cursor_poll(blit_ctx * ctx);
/* забрать карту строк страницы k (32 байта, разряд r & 7 байта r >> 3), изменённых с прошлой выгрузки,
 * включая строки курсора, если он сдвинулся; карта страницы после этого пустая */
void blit_page_dirty(blit_ctx * ctx, int k, uint8_t map[32]);
/* строка памяти r страницы k в виде для ПЛИС, с курсором поверх */
void blit_row(blit_ctx * ctx, int k, int r, uint8_t out[BLIT_ROW_BYTES]);
/* показываемая страница (после SHOW) */
static inline int blit_shown(const blit_ctx * ctx) { return ctx->shown; }
/* занято памяти колбэка, байт */
static inline uint32_t blit_mem_used(const blit_ctx * ctx) { return ctx->mem_used; }

#ifdef __cplusplus
}
#endif
#endif
