/* Блиттер платы ComboLite rev5 (ESP): эталонное ядро. Описание -- blit_core.h, спецификация -- VGA-DBUF-BLIT.md
 * ред. 3, раздел 3. Выборы там, где спецификация молчит, помечены «выбор:» и собраны в README.md.
 */
#include "blit_core.h"
#include <string.h>

#include "blit_font.h"
#define T_BIT     0x80               /* точка прозрачна */
#define F_RAW     0x100              /* внутренний флаг рисования: байт как есть (COPY) */

/* режим 512 (ред. 3.7): колонка -- 16 точек; x без флагов (FILL, COPY, PUT, ZFILL, LOADK, PUTR, sx у BLIT, CLIP,
 * курсор) -- парами точек; точка -- 2 разряда */
static int cpx(const blit_ctx * c) { return c->mode ? 16 : 8; }
static int xu(const blit_ctx * c, int x) { return c->mode ? x * 2 : x; }

/* ------------------------------------------------------------------ память */

static void cache_drop(blit_ctx * c, blit_cache_ent * e)
{
    if (e->used && e->data) {
        c->io.mem_free(c->io.user, e->data, e->size);
        c->mem_used -= e->size;
    }
    memset(e, 0, sizeof *e);
}

/* выбросить самую старую запись кэша; 0 -- нечего */
static int cache_evict_one(blit_ctx * c)
{
    blit_cache_ent * old = 0;
    uint32_t i;
    for (i = 0; i < c->cache_slots; ++i) {
        blit_cache_ent * e = &c->cache[i];
        if (e->used && (!old || (uint32_t)(c->lru_clock - e->lru) > (uint32_t)(c->lru_clock - old->lru))) old = e;
    }
    if (!old) return 0;
    cache_drop(c, old);
    ++c->st.cache_evict;
    return 1;
}

static void * xalloc(blit_ctx * c, uint32_t size)
{
    void * p;
    if (!size) size = 1;
    p = c->io.mem_alloc(c->io.user, size);
    while (!p && c->cache && cache_evict_one(c)) p = c->io.mem_alloc(c->io.user, size);
    if (!p) return 0;
    memset(p, 0, size);
    c->mem_used += size;
    if (c->mem_used > c->mem_peak) c->mem_peak = c->mem_used;
    return p;
}

static void xfree(blit_ctx * c, void * p, uint32_t size)
{
    if (!p) return;
    if (!size) size = 1;
    c->io.mem_free(c->io.user, p, size);
    c->mem_used -= size;
}

/* ------------------------------------------------------------------ квазидиск и кольцо */

static void kd_read(blit_ctx * c, int page, uint16_t addr, uint32_t len, uint8_t * buf)
{
    while (len) {
        uint32_t n = 0x10000u - addr;
        if (n > len) n = len;
        c->io.kd_read(c->io.user, page, addr, (uint16_t)n, buf);
        buf += n; len -= n; addr = (uint16_t)(addr + n);
    }
}

static void hdr_write(blit_ctx * c, int off, const uint8_t * b, int n)
{
    c->io.kd_write(c->io.user, c->page, (uint16_t)(c->base + off), (uint16_t)n, b);
}

static void set_err(blit_ctx * c, int code)
{
    ++c->st.errors;
    if (c->err) return;
    c->err = (uint8_t)code;
    if (c->active) { uint8_t b = c->err; hdr_write(c, BLIT_H_ERR, &b, 1); }
}

static void win_reset(blit_ctx * c)
{
    int i;
    for (i = 0; i < BLIT_NWIN; ++i) c->win_page[i] = -1;
}

/* байт квазидиска через окна по 512 байт (8 штук, вытесняется самое старое): фон формата 0 (4 плана вперемешку)
 * читается 64 вызовами на 32 КБ, остальные форматы -- подряд. Блоки {p, A15} копятся в rd_blocks (сброс кэша) */
static uint8_t kd_byte(blit_ctx * c, int page, uint16_t a)
{
    uint16_t w = (uint16_t)(a & ~(BLIT_WIN - 1));
    int i, k = -1;
    for (i = 0; i < BLIT_NWIN; ++i) if (c->win_page[i] == page && c->win_addr[i] == w) { k = i; break; }
    if (k < 0) {
        k = 0;
        for (i = 0; i < BLIT_NWIN; ++i) {
            if (c->win_page[i] < 0) { k = i; break; }
            if (c->win_lru[i] < c->win_lru[k]) k = i;
        }
        c->io.kd_read(c->io.user, page, w, BLIT_WIN, c->win + k * BLIT_WIN);
        c->win_page[k] = (int8_t)page; c->win_addr[k] = w;
        c->cost_ns += c->cost.kd_call + (uint64_t)c->cost.kd_byte * BLIT_WIN;
        c->st.kd_bytes += BLIT_WIN;
        ++c->st.kd_calls;
    }
    c->win_lru[k] = ++c->win_clock;
    c->rd_blocks |= (uint16_t)(1u << (page * 2 + (a >> 15)));
    return c->win[k * BLIT_WIN + (a & (BLIT_WIN - 1))];
}

/* источник байтов картинки: квазидиск (страница, база; адрес по модулю 10000h) или буфер */
typedef struct src_t {
    blit_ctx * c;
    int kd, page;
    uint16_t base;
    const uint8_t * mem;
    uint32_t len;
    int bad;
} src_t;

static uint8_t src_at(src_t * s, int32_t off)
{
    if (!s->kd) {
        if (off < 0 || (uint32_t)off >= s->len) { s->bad = 1; return 0; }
        return s->mem[off];
    }
    return kd_byte(s->c, s->page, (uint16_t)(s->base + off));
}

static uint16_t ring_avail(const blit_ctx * c)
{
    return (uint16_t)((c->wp + c->ring_len - c->rp) % c->ring_len);
}

/* n байт кольца с позиции rp (без сдвига). В квазидиске -- подряд за заголовком; в зеркале видеоОЗУ -- 128
 * столбиков по n байт: смещение i -- кусок s = i / n (план s / 32, колонка s % 32), строка r0 + i % n, адрес
 * 8000h + план * 2000h + колонка * 100h + строка = (80h + s) << 8 | строка; чтение режется по столбикам */
static void ring_peek(blit_ctx * c, uint8_t * buf, uint32_t n)
{
    uint32_t pos = c->rp;
    while (n) {
        uint32_t k;
        if (c->vn) {
            uint32_t s = pos / c->vn, row = (uint32_t)(c->vr0 + pos % c->vn) & 0xff;
            k = c->vn - pos % c->vn;
            if (k > 256 - row) k = 256 - row;        /* выбор: строка r0 + i mod n -- по модулю 256 в колонке */
            if (k > n) k = n;
            c->io.kd_read(c->io.user, BLIT_PAGE_VRAM, (uint16_t)((0x80 + s) << 8 | row), (uint16_t)k, buf);
        } else {
            k = c->ring_len - pos;
            if (k > n) k = n;
            kd_read(c, c->page, (uint16_t)(c->base + BLIT_RING_HDR + pos), k, buf);
        }
        buf += k; n -= k; pos = (pos + k) % c->ring_len;
    }
}

static void ring_skip(blit_ctx * c, uint32_t n)
{
    c->rp = (uint16_t)((c->rp + n) % c->ring_len);
    c->cost_ns += (uint64_t)c->cost.ring_byte * n;
    c->ring_acc += n;                    /* ESP читает кольцо блоками по 512 байт */
    while (c->ring_acc >= BLIT_WIN) { c->ring_acc -= BLIT_WIN; c->cost_ns += c->cost.kd_call; }
    c->st.ring_bytes += n;
}

static void rp_flush(blit_ctx * c)
{
    if (c->rp != c->rp_hdr) {
        uint8_t b[2] = { (uint8_t)c->rp, (uint8_t)(c->rp >> 8) };
        hdr_write(c, BLIT_H_RP, b, 2);
        c->rp_hdr = c->rp;
    }
}

/* указатель записи: читается, пока два чтения подряд не совпадут; 0 -- не удалось или он плохой */
static int read_wp(blit_ctx * c)
{
    uint8_t a[2], b[2];
    int i;
    kd_read(c, c->page, (uint16_t)(c->base + BLIT_H_WP), 2, a);
    for (i = 0; i < 8; ++i) {
        kd_read(c, c->page, (uint16_t)(c->base + BLIT_H_WP), 2, b);
        if (a[0] == b[0] && a[1] == b[1]) break;
        a[0] = b[0]; a[1] = b[1];
    }
    if (i == 8) return 0;
    {
        uint16_t wp = (uint16_t)(a[0] | a[1] << 8);
        if (wp >= c->ring_len) { set_err(c, BLIT_E_RING); c->halted = 1; return 0; }
        c->wp = wp;
    }
    return 1;
}

/* ------------------------------------------------------------------ форматы */

static uint32_t rows_of(uint8_t h) { return h ? h : 256; }

/* размер данных формата 0..4 (для fmt 4 -- наибольший), 0 -- формат неизвестен */
static uint32_t fmt_size(int fmt, uint32_t w, uint32_t h)
{
    switch (fmt) {
    case 0: return 0x6000 + w * 0x100;
    case 1: return w * h * 5;
    case 2: case 3: return w * h * 4;
    case 4: return w * (2 + h * 4);
    case 8: return 2 + 256 * 64;
    }
    return 0;
}

static uint8_t px_of(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3, int b)
{
    return (uint8_t)(((p0 >> b) & 1) << 3 | ((p1 >> b) & 1) << 2 | ((p2 >> b) & 1) << 1 | ((p3 >> b) & 1));
}

/* картинку формата 0..4 из s -- в точки out[j * w * 8 + i] (разряд 7 -- прозрачно по формату) */
static int decode(src_t * s, int fmt, uint32_t w, uint32_t h, uint8_t * out)
{
    uint32_t W = w * 8, c, j;
    int b, p;
    switch (fmt) {
    case 0: {   /* видеопамять: план p по p*2000h, колонка c по c*100h, строка j -- младший байт (lo - j) */
        int lo = s->base & 0xff;
        for (c = 0; c < w; ++c)
            for (j = 0; j < h; ++j) {
                uint8_t pl[4];
                int32_t o = (int32_t)(c * 0x100) + (int32_t)(((lo - (int)j) & 0xff) - lo);
                for (p = 0; p < 4; ++p) pl[p] = src_at(s, o + p * 0x2000);
                for (b = 7; b >= 0; --b) out[j * W + c * 8 + (7 - b)] = px_of(pl[0], pl[1], pl[2], pl[3], b);
            }
        break;
    }
    case 1:     /* по колонкам, ячейка: маска (1 -- прозрачно), P0..P3 */
        for (c = 0; c < w; ++c)
            for (j = 0; j < h; ++j) {
                int32_t o = (int32_t)((c * h + j) * 5);
                uint8_t m = src_at(s, o), p0 = src_at(s, o + 1), p1 = src_at(s, o + 2), p2 = src_at(s, o + 3),
                        p3 = src_at(s, o + 4);
                for (b = 7; b >= 0; --b)
                    out[j * W + c * 8 + (7 - b)] = (uint8_t)(px_of(p0, p1, p2, p3, b) | (((m >> b) & 1) ? T_BIT : 0));
            }
        break;
    case 2:     /* по колонкам, ячейка P0..P3, цвет 0 прозрачен */
        for (c = 0; c < w; ++c)
            for (j = 0; j < h; ++j) {
                int32_t o = (int32_t)((c * h + j) * 4);
                uint8_t p0 = src_at(s, o), p1 = src_at(s, o + 1), p2 = src_at(s, o + 2), p3 = src_at(s, o + 3);
                for (b = 7; b >= 0; --b) {
                    uint8_t v = px_of(p0, p1, p2, p3, b);
                    out[j * W + c * 8 + (7 - b)] = (uint8_t)(v | (v ? 0 : T_BIT));
                }
            }
        break;
    case 3:     /* по колонкам, план за планом */
        for (c = 0; c < w; ++c)
            for (j = 0; j < h; ++j) {
                int32_t o = (int32_t)(c * 4 * h + j);
                uint8_t p0 = src_at(s, o), p1 = src_at(s, o + (int32_t)h), p2 = src_at(s, o + 2 * (int32_t)h),
                        p3 = src_at(s, o + 3 * (int32_t)h);
                for (b = 7; b >= 0; --b) out[j * W + c * 8 + (7 - b)] = px_of(p0, p1, p2, p3, b);
            }
        break;
    case 4: {   /* на колонку (первая строка, число строк) + ячейки P0..P3, цвет 0 прозрачен; вне строк -- прозрачно */
        int32_t pos = 0;
        memset(out, T_BIT, W * h);
        for (c = 0; c < w; ++c) {
            uint32_t r0 = src_at(s, pos), n = src_at(s, pos + 1), k;
            pos += 2;
            if (r0 + n > h) return BLIT_E_FMT;
            for (k = 0; k < n; ++k, pos += 4) {
                uint8_t p0 = src_at(s, pos), p1 = src_at(s, pos + 1), p2 = src_at(s, pos + 2), p3 = src_at(s, pos + 3);
                for (b = 7; b >= 0; --b) {
                    uint8_t v = px_of(p0, p1, p2, p3, b);
                    out[(r0 + k) * W + c * 8 + (7 - b)] = (uint8_t)(v | (v ? 0 : T_BIT));
                }
            }
        }
        break;
    }
    default:
        return BLIT_E_FMT;
    }
    return s->bad ? BLIT_E_FMT : 0;
}

/* ZX0 v2 (прямой порядок, как tools/zx0): из s в out[cap]; *outlen -- распаковано */
typedef struct zx_t { src_t * s; int32_t pos; int mask, val, last, back; } zx_t;

static int zx_byte(zx_t * z) { z->last = src_at(z->s, z->pos++); return z->last; }
static int zx_bit(zx_t * z)
{
    if (z->back) { z->back = 0; return z->last & 1; }
    z->mask >>= 1;
    if (!z->mask) { z->mask = 128; z->val = zx_byte(z); }
    return (z->val & z->mask) ? 1 : 0;
}
static uint32_t zx_gamma(zx_t * z, int inv)
{
    uint32_t v = 1;
    while (!zx_bit(z)) {
        v = v << 1 | (uint32_t)(zx_bit(z) ^ inv);
        if (v > 0x20000 || z->pos > 0x10000) return 0;
    }
    return v;
}

static int unzx0(blit_ctx * c, src_t * s, uint8_t * out, uint32_t cap, uint32_t * outlen)
{
    zx_t z;
    uint32_t n = 0, off = 1, len, i;
    memset(&z, 0, sizeof z);
    z.s = s;
    for (;;) {
        /* литералы */
        len = zx_gamma(&z, 0);
        if (!len || n + len > cap) return BLIT_E_ZX0;
        for (i = 0; i < len; ++i) out[n++] = (uint8_t)zx_byte(&z);
        if (zx_bit(&z)) goto new_off;
        /* с прошлого смещения */
        len = zx_gamma(&z, 0);
        if (!len || off > n || n + len > cap) return BLIT_E_ZX0;
        for (i = 0; i < len; ++i, ++n) out[n] = out[n - off];
        if (!zx_bit(&z)) continue;
    new_off:
        for (;;) {
            uint32_t hi = zx_gamma(&z, 1);
            if (!hi) return BLIT_E_ZX0;
            if (hi == 256) goto done;
            off = hi * 128 - (uint32_t)(zx_byte(&z) >> 1);
            z.back = 1;
            len = zx_gamma(&z, 0) + 1;
            if (len == 1 || off > n || n + len > cap) return BLIT_E_ZX0;
            for (i = 0; i < len; ++i, ++n) out[n] = out[n - off];
            if (!zx_bit(&z)) break;
        }
        if (s->bad || z.pos > 0x10000) return BLIT_E_ZX0;
    }
done:
    if (s->bad) return BLIT_E_ZX0;
    *outlen = n;
    c->cost_ns += (uint64_t)c->cost.zx0_byte * n;
    return 0;
}

static int fmt_ok(int fmt, int allow8)
{
    int in = fmt & 0x0f;
    if ((fmt & 0xf0) != 0 && (fmt & 0xf0) != BLIT_FMT_ZX0) return 0;
    return in <= 4 || (allow8 && in == 8);
}

/* картинку (fmt 0..4, 50h..54h) из s -- в новый буфер точек *pix (w*8 x h); 0 -- готово */
static int load_image256(blit_ctx * c, src_t * s, int fmt, uint32_t w, uint32_t h, uint8_t ** pix);

/* картинка в точках режима: в 512 каждая точка 256 (индекс i, признак T) -- пара: чётная i & 3, нечётная i >> 2
 * (левая -- планы C000h/E000h, правая -- 8000h/A000h); прозрачность пары -- как у точки 256 (ред. 3.7) */
static int load_image(blit_ctx * c, src_t * s, int fmt, uint32_t w, uint32_t h, uint8_t ** pix)
{
    uint8_t * p8, * p16;
    uint32_t i, n = w * 8 * h;
    int e = load_image256(c, s, fmt, w, h, &p8);
    if (e || !c->mode) { *pix = p8; return e; }
    p16 = (uint8_t *)xalloc(c, n * 2);
    if (!p16) { xfree(c, p8, n); *pix = 0; return BLIT_E_MEM; }
    for (i = 0; i < n; ++i) {
        uint8_t v = p8[i], t = v & T_BIT;
        p16[2 * i] = (uint8_t)(t | (v & 3));
        p16[2 * i + 1] = (uint8_t)(t | ((v >> 2) & 3));
    }
    xfree(c, p8, n);
    *pix = p16;
    return 0;
}

static int load_image256(blit_ctx * c, src_t * s, int fmt, uint32_t w, uint32_t h, uint8_t ** pix)
{
    uint32_t sz = w * 8 * h;
    int e;
    uint8_t * out;
    *pix = 0;
    if (!fmt_ok(fmt, 0)) return BLIT_E_FMT;
    out = (uint8_t *)xalloc(c, sz);
    if (!out) return BLIT_E_MEM;
    if ((fmt & 0xf0) == BLIT_FMT_ZX0) {
        uint32_t cap = fmt_size(fmt & 0x0f, w, h), n = 0;
        uint8_t * raw = (uint8_t *)xalloc(c, cap);
        src_t m;
        if (!raw) { xfree(c, out, sz); return BLIT_E_MEM; }
        e = unzx0(c, s, raw, cap, &n);
        if (!e) {
            memset(&m, 0, sizeof m);
            m.c = c; m.mem = raw; m.len = n;
            e = decode(&m, fmt & 0x0f, w, h, out);
        }
        xfree(c, raw, cap);
    } else {
        e = decode(s, fmt, w, h, out);
    }
    if (e) { xfree(c, out, sz); return e; }
    *pix = out;
    return 0;
}

/* карта глубины (fmt 8, сырые байты) из s -- в новый буфер */
static int load_zmap(blit_ctx * c, src_t * s, int zx, uint8_t ** buf, uint32_t * size)
{
    uint32_t n, i;
    uint8_t * out;
    *buf = 0;
    if (zx) {
        uint32_t cap = fmt_size(8, 0, 0), got = 0;
        uint8_t * raw = (uint8_t *)xalloc(c, cap);
        int e;
        if (!raw) return BLIT_E_MEM;
        e = unzx0(c, s, raw, cap, &got);
        if (e) { xfree(c, raw, cap); return e; }
        if (got < 2 || got < 2u + raw[1] * 64u) { xfree(c, raw, cap); return BLIT_E_FMT; }
        n = 2u + raw[1] * 64u;
        out = (uint8_t *)xalloc(c, n);
        if (!out) { xfree(c, raw, cap); return BLIT_E_MEM; }
        memcpy(out, raw, n);
        xfree(c, raw, cap);
    } else {
        n = 2u + src_at(s, 1) * 64u;
        out = (uint8_t *)xalloc(c, n);
        if (!out) return BLIT_E_MEM;
        for (i = 0; i < n; ++i) out[i] = src_at(s, (int32_t)i);
        if (s->bad) { xfree(c, out, n); return BLIT_E_FMT; }
    }
    *buf = out; *size = n;
    return 0;
}

/* ------------------------------------------------------------------ кэш BLITK и ZLOAD */

static blit_cache_ent * cache_find(blit_ctx * c, int page, uint16_t addr, int fmt, int w, int h)
{
    uint32_t i;
    for (i = 0; i < c->cache_slots; ++i) {
        blit_cache_ent * e = &c->cache[i];
        if (e->used && e->page == page && e->addr == addr && e->fmt == fmt && e->w == w && e->h == h) {
            e->lru = ++c->lru_clock;
            ++c->st.cache_hit;
            return e;
        }
    }
    return 0;
}

static blit_cache_ent * cache_put(blit_ctx * c, int page, uint16_t addr, int fmt, int w, int h, uint8_t * data,
                                  uint32_t size, uint16_t blocks)
{
    uint32_t i;
    blit_cache_ent * e = 0;
    for (i = 0; i < c->cache_slots && !e; ++i) if (!c->cache[i].used) e = &c->cache[i];
    if (!e) { cache_evict_one(c); for (i = 0; i < c->cache_slots && !e; ++i) if (!c->cache[i].used) e = &c->cache[i]; }
    if (!e) return 0;
    e->used = 1; e->data = data; e->size = size; e->lru = ++c->lru_clock;
    e->page = (uint8_t)page; e->addr = addr; e->fmt = (uint8_t)fmt; e->w = (uint8_t)w; e->h = (uint8_t)h;
    e->blocks = blocks;
    return e;
}

/* картинка квазидиска через кэш; NULL -- ошибка в *err */
static const uint8_t * kd_image(blit_ctx * c, int page, uint16_t addr, int fmt, int w, int h, int * err)
{
    blit_cache_ent * e = cache_find(c, page, addr, fmt, w, h);
    src_t s;
    uint8_t * pix;
    *err = 0;
    if (e) return e->data;
    ++c->st.cache_miss;
    memset(&s, 0, sizeof s);
    s.c = c; s.kd = 1; s.page = page; s.base = addr;
    c->rd_blocks = 0;
    *err = load_image(c, &s, fmt, (uint32_t)w, rows_of((uint8_t)h), &pix);
    if (*err) return 0;
    e = cache_put(c, page, addr, fmt, w, h, pix, (uint32_t)(w * cpx(c)) * rows_of((uint8_t)h), c->rd_blocks);
    if (!e) { xfree(c, pix, (uint32_t)(w * cpx(c)) * rows_of((uint8_t)h)); *err = BLIT_E_MEM; return 0; }
    return pix;
}

/* ------------------------------------------------------------------ холст, цели, рисование */

typedef struct tgt_t {
    uint8_t * px;
    int w, h;                /* точки, строки */
    const uint8_t * clip;
    int canvas;
    blit_res * r;
} tgt_t;

static int tgt_get(blit_ctx * c, tgt_t * t)
{
    memset(t, 0, sizeof *t);
    if (c->dst == 0xff) { t->px = c->cv; t->w = c->cw; t->h = 256; t->clip = c->cv_clip; t->canvas = 1; return 0; }
    if (c->dst >= BLIT_NRES || !c->res[c->dst].px) return BLIT_E_RES;
    t->r = &c->res[c->dst];
    t->px = t->r->px; t->w = t->r->w; t->h = t->r->h; t->clip = t->r->clip;
    return 0;
}

static int clip_ok(const blit_ctx * c, const uint8_t * cl, int x, int y)
{
    if (c->mode) x >>= 1;                  /* 512: окно парами точек, x0*2 .. x1*2+1 */
    if (x < cl[0] || x > cl[2]) return 0;
    if (cl[1] <= cl[3]) return y >= cl[1] && y <= cl[3];
    return y >= cl[1] || y <= cl[3];       /* выбор: y0 > y1 -- окно через строку 0 (прокрутка) */
}

static void tgt_touch(blit_ctx * c, tgt_t * t, int y)
{
    if (t->canvas) c->cv_dirty[y >> 3] |= (uint8_t)(1u << (y & 7));
    else ++t->r->gen;
}

/* строка цели или ресурса из h строк: вниз по картинке -- убывание y по модулю h (ред. 3.2, 3.7 п. 3) */
static int ymod(int y, int h)
{
    int r = y % h;
    return r < 0 ? r + h : r;
}

/* вид источника: строка j (сверху вниз) -- px + y * stride + x0, где y = y0 + j (картинка) или ymod(y0 - j, rows) */
typedef struct sview { const uint8_t * px; int stride, x0, y0, down, rows; } sview;

static const uint8_t * srow(const sview * v, int j)
{
    int y = v->down ? ymod(v->y0 - j, v->rows) : (v->y0 + j);
    return v->px + (size_t)y * (size_t)v->stride + v->x0;
}

/* прямоугольник ресурса (x, y, wpx, h): строки y, y-1, ..., y-h+1 по модулю rh; выше ресурса -- ошибка */
static int res_rect_ok(int rw, int rh, int x, int y, int wpx, int h)
{
    (void)y;
    return x + wpx <= rw && h <= rh;
}

/* рисование wpx x h в цель с точки (dx, dy) вниз; f -- флаги BLIT (+ F_RAW), d -- глубина */
static void draw(blit_ctx * c, tgt_t * t, const sview * s, const sview * m, int wpx, int h, int dx, int dy, int f,
                 int d)
{
    int i, j;
    int zt = t->canvas && (f & BLIT_F_ZTEST), zw = t->canvas && (f & BLIT_F_ZWRITE) && !(f & BLIT_F_ERASE);
    uint64_t n = 0;
    for (j = 0; j < h; ++j) {
        int ty = ymod(dy - j, t->h), touched = 0;
        const uint8_t * sr, * mr = 0;
        uint8_t * tr;
        sr = srow(s, j);
        if (m) mr = srow(m, j);
        tr = t->px + (size_t)ty * (size_t)t->w;
        for (i = 0; i < wpx; ++i) {
            int tx = dx + i, si;
            uint8_t v;
            if (tx < 0) continue;                  /* X_NEG: левее холста */
            if (tx >= t->w) break;
            if (!clip_ok(c, t->clip, tx, ty)) continue;
            si = (f & BLIT_F_MIRROR) ? wpx - 1 - i : i;
            v = sr[si];
            if (f & F_RAW) { tr[tx] = v; touched = 1; ++n; continue; }
            if ((f & BLIT_F_TRANSP) && (v & T_BIT)) continue;
            if (mr && (mr[si] & T_BIT)) continue;
            if (zt && c->z[ty * c->cw + tx] > d) continue;
            tr[tx] = (f & BLIT_F_ERASE) ? T_BIT : (uint8_t)(v & (c->mode ? 3 : 15));
            if (zw) c->z[ty * c->cw + tx] = (uint8_t)d;
            touched = 1; ++n;
        }
        if (touched) tgt_touch(c, t, ty);
    }
    c->st.px += n;
    c->cost_ns += (uint64_t)c->cost.px * n;
}

/* ------------------------------------------------------------------ страницы выгрузки и курсор */

/* точка холста в строку выгрузки: колонка col, разряд b; в 512 -- половина пары (odd: правая, планы 8000h/A000h) */
static void put_px(uint8_t * out, int col, int b, int mode, int odd, uint8_t v)
{
    uint8_t * q = out + col * 6, bit = (uint8_t)(1u << b);
    if (!mode) {
        q[0] |= bit; q[3] |= bit;
        q[1] = (uint8_t)((q[1] & ~bit) | (((v >> 3) & 1) << b)); q[2] = (uint8_t)((q[2] & ~bit) | (((v >> 2) & 1) << b));
        q[4] = (uint8_t)((q[4] & ~bit) | (((v >> 1) & 1) << b)); q[5] = (uint8_t)((q[5] & ~bit) | ((v & 1) << b));
    } else if (odd) {
        q[0] |= bit;
        q[1] = (uint8_t)((q[1] & ~bit) | (((v >> 1) & 1) << b)); q[2] = (uint8_t)((q[2] & ~bit) | ((v & 1) << b));
    } else {
        q[3] |= bit;
        q[4] = (uint8_t)((q[4] & ~bit) | (((v >> 1) & 1) << b)); q[5] = (uint8_t)((q[5] & ~bit) | ((v & 1) << b));
    }
}

/* точка x режима -> колонка, разряд, половина пары */
static void px_pos(int mode, int x, int * col, int * b, int * odd)
{
    if (!mode) { *col = x >> 3; *b = 7 - (x & 7); *odd = 0; }
    else { *col = x >> 4; *b = 7 - ((x >> 1) & 7); *odd = x & 1; }
}

static void gen_row(const blit_ctx * c, const uint8_t * cv, uint8_t * out)
{
    int x, col, b, odd;
    memset(out, 0, BLIT_ROW_BYTES);
    for (x = 0; x < c->cw; ++x) {
        uint8_t v = cv[x];
        if (v & T_BIT) continue;
        px_pos(c->mode, x, &col, &b, &odd);
        put_px(out, col, b, c->mode, odd, v);
    }
}

static void do_show(blit_ctx * c)
{
    int k = c->shown ^ 1, r, i, rows = 0;
    uint8_t tmp[BLIT_ROW_BYTES];
    for (i = 0; i < 32; ++i) { c->stale[0][i] |= c->cv_dirty[i]; c->stale[1][i] |= c->cv_dirty[i]; c->cv_dirty[i] = 0; }
    for (r = 0; r < 256; ++r) {
        uint8_t bit = (uint8_t)(1u << (r & 7));
        if (!(c->stale[k][r >> 3] & bit)) continue;
        gen_row(c, c->cv + r * c->cw, tmp);
        if (memcmp(tmp, c->page_out[k] + r * BLIT_ROW_BYTES, BLIT_ROW_BYTES)) {
            memcpy(c->page_out[k] + r * BLIT_ROW_BYTES, tmp, BLIT_ROW_BYTES);
            c->odirty[k][r >> 3] |= bit;
            ++rows;
        }
    }
    memset(c->stale[k], 0, 32);
    c->cost_ns += (uint64_t)c->cost.row_out * (uint64_t)rows;
    c->shown = (uint8_t)k;
    ++c->st.shows;
    c->st.rows_out_last = (uint32_t)rows;
    c->st.frame_ns_last = (uint32_t)(c->cost_ns - c->frame_start_ns);
    if (c->st.frame_ns_last > c->st.frame_ns_max) c->st.frame_ns_max = c->st.frame_ns_last;
    c->frame_start_ns = c->cost_ns;
}

/* Встроенный курсор (ред. 3.10): стрелка 6 x 10 в ресурсе BLIT_NRES - 1, создаётся по первому запросу (байт 9
 * заголовка = FEh) и после RESET заново; значение точки — белый (3 в режиме 512, 15 в 256), остальное прозрачно. */
static const char * const cur_arrow[10] = { "#.....", "##....", "###...", "####..", "#####.", "######", "####..",
                                            "##.#..", "#..##.", "....#." };

static void full_clip(uint8_t * cl, int w, int h);

static uint8_t builtin_cursor(blit_ctx * c)
{
    blit_res * p = &c->res[BLIT_NRES - 1];
    int j, i, w = cpx(c);
    if (!p->px) {
        p->px = (uint8_t *)xalloc(c, (uint32_t)w * 10);
        if (!p->px) return 0xff;
        memset(p->px, T_BIT, (size_t)w * 10);
        for (j = 0; j < 10; ++j)
            for (i = 0; i < 6; ++i)
                if (cur_arrow[j][i] == '#') p->px[(size_t)(9 - j) * (size_t)w + i] = (uint8_t)(c->mode ? 3 : 15);
        p->w = (uint16_t)w; p->h = 10;
        full_clip(p->clip, 8, 10);
        ++p->gen;
    }
    return BLIT_NRES - 1;
}

void blit_cursor_poll(blit_ctx * c)
{
    uint8_t b[7];
    if (!c->active) return;
    kd_read(c, c->page, (uint16_t)(c->base + BLIT_H_CURX), 7, b);   /* байты 7..13 */
    c->cur_x = (uint16_t)(c->mode ? (b[0] << 1 | (b[6] & 1)) : b[0]);
    c->cur_y = b[1]; c->cur_s = b[2];
    if (c->cur_s == BLIT_CUR_BUILTIN) c->cur_s = builtin_cursor(c);   /* ред. 3.10: встроенная стрелка */
}

static int cur_valid(const blit_ctx * c)
{
    return c->active && c->cur_s < BLIT_NRES && c->res[c->cur_s].px;
}

static void mark_rows(uint8_t * map, int y, int h)
{
    int j;
    for (j = 0; j < h; ++j) { int r = (y - j) & 255; map[r >> 3] |= (uint8_t)(1u << (r & 7)); }
}

void blit_page_dirty(blit_ctx * c, int k, uint8_t map[32])
{
    int v = cur_valid(c);
    const blit_res * r = v ? &c->res[c->cur_s] : 0;
    k &= 1;
    if (v != c->cur_last[k].valid ||
        (v && (c->cur_last[k].x != c->cur_x || c->cur_last[k].y != c->cur_y || c->cur_last[k].s != c->cur_s ||
               c->cur_last[k].gen != r->gen || c->cur_last[k].w != r->w || c->cur_last[k].h != r->h))) {
        if (c->cur_last[k].valid) mark_rows(c->odirty[k], c->cur_last[k].y, c->cur_last[k].h);
        if (v) mark_rows(c->odirty[k], c->cur_y, r->h);
        c->cur_last[k].valid = (uint8_t)v;
        c->cur_last[k].x = c->cur_x; c->cur_last[k].y = c->cur_y; c->cur_last[k].s = c->cur_s;
        c->cur_last[k].gen = v ? r->gen : 0; c->cur_last[k].w = v ? r->w : 0; c->cur_last[k].h = v ? r->h : 0;
    }
    memcpy(map, c->odirty[k], 32);
    memset(c->odirty[k], 0, 32);
}

void blit_row(blit_ctx * c, int k, int r, uint8_t out[BLIT_ROW_BYTES])
{
    k &= 1; r &= 255;
    memcpy(out, c->page_out[k] + r * BLIT_ROW_BYTES, BLIT_ROW_BYTES);
    if (cur_valid(c)) {     /* курсор: ресурс целиком, верхняя строка ресурса (h-1) -- в строке памяти cur_y */
        const blit_res * cr = &c->res[c->cur_s];
        int j = (c->cur_y - r) & 255, i;
        if (j < cr->h) {
            const uint8_t * row = cr->px + (size_t)(cr->h - 1 - j) * cr->w;
            for (i = 0; i < cr->w; ++i) {
                int x = c->cur_x + i, col, b, odd;
                uint8_t v = row[i];
                if (x >= c->cw) break;
                if (v & T_BIT) continue;
                px_pos(c->mode, x, &col, &b, &odd);
                put_px(out, col, b, c->mode, odd, v);
            }
        }
    }
}

/* ------------------------------------------------------------------ ресурсы */

static void res_free(blit_ctx * c, int r)
{
    blit_res * p = &c->res[r];
    if (p->px) xfree(c, p->px, (uint32_t)p->w * p->h);
    memset(p, 0, sizeof *p);
    if (c->dst == r) c->dst = 0xff;      /* выбор: цель освобождена -- рисуем в холст */
}

static void full_clip(uint8_t * cl, int w, int h)
{
    cl[0] = 0; cl[1] = 0; cl[2] = (uint8_t)(w - 1); cl[3] = (uint8_t)(h - 1);
}

/* картинку (точки wpx x h сверху вниз) -- в ресурс r с точки (x, y) вниз, байт как есть */
static int res_store(blit_ctx * c, int r, const uint8_t * pix, int wpx, int h, int x, int y)
{
    blit_res * p;
    int j;
    if (r >= BLIT_NRES || !c->res[r].px) return BLIT_E_RES;
    p = &c->res[r];
    if (!res_rect_ok(p->w, p->h, x, y, wpx, h)) return BLIT_E_SIZE;
    for (j = 0; j < h; ++j) memcpy(p->px + (size_t)ymod(y - j, p->h) * p->w + x, pix + (size_t)j * wpx, (size_t)wpx);
    ++p->gen;
    c->st.px += (uint64_t)wpx * h;
    c->cost_ns += (uint64_t)c->cost.px * wpx * h;
    return 0;
}

/* карта глубины: 1 разряд маски на точку 256 (в 512 -- на пару), байт глубины на колонку */
static void zmap_apply(blit_ctx * c, const uint8_t * b)
{
    int r0 = b[0], nr = b[1], k, x;
    memset(c->z, 0, (size_t)c->cw * 256);
    for (k = 0; k < nr; ++k) {
        int row = (r0 - k) & 255;
        const uint8_t * m = b + 2 + k * 32, * d = b + 2 + nr * 32 + k * 32;
        for (x = 0; x < c->cw; ++x) {
            int bx = c->mode ? x >> 1 : x;
            c->z[row * c->cw + x] = ((m[bx >> 3] >> (7 - (bx & 7))) & 1) ? d[bx >> 3] : 0;
        }
    }
    c->cost_ns += (uint64_t)c->cost.px * c->cw * (uint32_t)nr;
}

/* ------------------------------------------------------------------ команды */

/* длина заголовка команды (с полезной нагрузкой -- без неё); 0 -- мало байт, чтобы решить; -1 -- неизвестна */
static int hdr_len(const uint8_t * b, int n)
{
    int f, l;
    switch (b[0]) {
    case BLIT_C_BLIT:  if (n < 9) return 0;  f = b[8]; l = 9; goto opt;
    case BLIT_C_BLITK: if (n < 10) return 0; f = b[9]; l = 10;
    opt:
        if (f & (BLIT_F_ZTEST | BLIT_F_ZWRITE)) ++l;
        if (f & BLIT_F_MASK) ++l;
        return l;
    case BLIT_C_TEXT:  return 11;
    case BLIT_C_FILL:  return 6;
    case BLIT_C_COPY:  return 7;
    case BLIT_C_PUT:   return 8;
    case BLIT_C_CLIP:  return 5;
    case BLIT_C_DST:   return 2;
    case BLIT_C_RES:   return 4;
    case BLIT_C_LOADK: return 10;
    case BLIT_C_PUTR:  return 9;
    case BLIT_C_FREE:  return 2;
    case BLIT_C_ZLOAD: return 5;
    case BLIT_C_ZFILL: return 6;
    case BLIT_C_ZPUT:  return 3;
    case BLIT_C_SHOW: case BLIT_C_RESET: return 1;
    case BLIT_C_FENCE: return 2;
    }
    return -1;
}

static uint32_t pay_len_of(const uint8_t * b)
{
    switch (b[0]) {
    case BLIT_C_TEXT: return b[10];
    case BLIT_C_PUT:  return (uint32_t)(b[6] | b[7] << 8);
    case BLIT_C_PUTR: return (uint32_t)(b[7] | b[8] << 8);
    case BLIT_C_ZPUT: return (uint32_t)(b[1] | b[2] << 8);
    }
    return 0;
}

static int cols_ok(int w) { return w >= 1 && w <= 32; }

/* BLIT и BLITK: общая часть после того, как источник известен */
static int do_blit(blit_ctx * c, const sview * s, int wpx, int h, int dx, int dy, int f, int d, int m, int m_kd)
{
    tgt_t t;
    sview mv, * mp = 0;
    int e = tgt_get(c, &t);
    if (e) return e;
    if (f & BLIT_F_MASK) {
        const blit_res * mr;
        if (m >= BLIT_NRES || !c->res[m].px) return BLIT_E_RES;
        mr = &c->res[m];
        mv.px = mr->px; mv.stride = mr->w; mv.down = 1; mv.rows = mr->h;
        if (m_kd) {   /* выбор: маска BLITK -- ресурс m с его левой верхней точки (0, h-1) */
            if (mr->w < wpx || mr->h < h) return BLIT_E_SIZE;
            mv.x0 = 0; mv.y0 = mr->h - 1;
        } else {      /* маска BLIT -- тот же прямоугольник (sx, sy), что у источника */
            mv.x0 = s->x0; mv.y0 = s->y0;
            if (!res_rect_ok(mr->w, mr->h, s->x0, s->y0, wpx, h)) return BLIT_E_SIZE;
        }
        mp = &mv;
    }
    draw(c, &t, s, mp, wpx, h, dx, dy, f, d);
    return 0;
}

static int exec(blit_ctx * c)
{
    const uint8_t * b = c->cmd;
    int e = 0;
    c->cost_ns += c->cost.cmd;
    win_reset(c);                        /* квазидиск мог измениться с прошлой команды */
    switch (b[0]) {
    case BLIT_C_BLIT: {
        int r = b[1], sx = xu(c, b[2]), sy = b[3], w = b[4], h = (int)rows_of(b[5]), dx = b[6], dy = b[7], f = b[8];
        int k = 9, d = 0, m = 0, W = b[4] * cpx(c);
        sview s;
        const blit_res * sr;
        if (f & (BLIT_F_ZTEST | BLIT_F_ZWRITE)) d = b[k++];
        if (f & BLIT_F_MASK) m = b[k++];
        if (f & BLIT_F_XNEG) dx -= 256;
        if (f & BLIT_F_XHI) dx += 256;
        if (r >= BLIT_NRES || !c->res[r].px) return BLIT_E_RES;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        sr = &c->res[r];
        if (!res_rect_ok(sr->w, sr->h, sx, sy, W, h)) return BLIT_E_SIZE;
        s.px = sr->px; s.stride = sr->w; s.x0 = sx; s.y0 = sy; s.down = 1; s.rows = sr->h;
        if (c->dst == r) {               /* ресурс в себя: источник через scratch */
            int j;
            for (j = 0; j < h; ++j) memcpy(c->scratch + j * W, srow(&s, j), (size_t)W);
            s.px = c->scratch; s.stride = W; s.x0 = 0; s.y0 = 0; s.down = 0;
            if (f & BLIT_F_MASK) return BLIT_E_SIZE;   /* выбор: маска при BLIT ресурса в себя не поддержана */
        }
        return do_blit(c, &s, W, h, dx, dy, f, d, m, 0);
    }
    case BLIT_C_BLITK: {
        int p = b[1] & 7, fmt = b[4], w = b[5], hb = b[6], dx = b[7], dy = b[8], f = b[9], k = 10, d = 0, m = 0;
        uint16_t a = (uint16_t)(b[2] | b[3] << 8);
        const uint8_t * pix;
        sview s;
        if (f & (BLIT_F_ZTEST | BLIT_F_ZWRITE)) d = b[k++];
        if (f & BLIT_F_MASK) m = b[k++];
        if (f & BLIT_F_XNEG) dx -= 256;
        if (f & BLIT_F_XHI) dx += 256;
        if (b[1] > 7) return BLIT_E_SIZE;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        if (!fmt_ok(fmt, 0)) return BLIT_E_FMT;
        pix = kd_image(c, p, a, fmt, w, hb, &e);
        if (!pix) return e;
        s.px = pix; s.stride = w * cpx(c); s.x0 = 0; s.y0 = 0; s.down = 0;
        return do_blit(c, &s, w * cpx(c), (int)rows_of((uint8_t)hb), dx, dy, f, d, m, 1);
    }
    case BLIT_C_TEXT: {                  /* r, x, y, cw, adv, h, fg, bg, f, n + n кодов (ред. 3.10) */
        int r = b[1], x = b[2], y = b[3], cw = b[4], adv = b[5], h = (int)rows_of(b[6]), fg = b[7], bg = b[8], f = b[9];
        int n = b[10], k, i, j;
        const blit_res * sr;
        tgt_t t;
        uint64_t np = 0;
        uint8_t cf, ce, co, bf, be, bo;
        if (f & BLIT_F_XNEG) x -= 256;
        if (f & BLIT_F_XHI) x += 256;
        if ((e = tgt_get(c, &t))) return e;
        if (r == 0xff) sr = 0;               /* встроенный шрифт 6 x 10 (blit_font.h): атлас не нужен */
        else if (r >= BLIT_NRES || !c->res[r].px) return BLIT_E_RES;
        else sr = &c->res[r];
        if (sr ? (cw < 1 || cw > cpx(c) || h > sr->h) : (cw < 1 || cw > 6)) return BLIT_E_SIZE;
        /* цвет как у FILL: в 512 делится на чётную (c & 3) и нечётную (c >> 2 & 3) точки; FFh -- прозрачный */
        cf = fg == 0xff ? T_BIT : (uint8_t)(fg & 15); bf = bg == 0xff ? T_BIT : (uint8_t)(bg & 15);
        ce = co = cf; be = bo = bf;
        if (c->mode) {
            if (fg != 0xff) { ce = (uint8_t)(fg & 3); co = (uint8_t)((fg >> 2) & 3); }
            if (bg != 0xff) { be = (uint8_t)(bg & 3); bo = (uint8_t)((bg >> 2) & 3); }
        }
        for (k = 0; k < n; ++k) {
            int code = c->pay[k], dx = x + k * adv, gx = 0, gy = 0;
            sview s;
            if (sr) {
                gx = (code & 31) * cpx(c); gy = sr->h - 1 - (code >> 5) * h;
                if (gy - h + 1 < 0 || gx + cw > sr->w) { e = BLIT_E_SIZE; continue; }   /* знака в атласе нет: пропустить */
                s.px = sr->px; s.stride = sr->w; s.x0 = gx; s.y0 = gy; s.down = 1; s.rows = sr->h;
            }
            for (j = 0; j < h; ++j) {
                int ty = ymod(y - j, t.h), touched = 0;
                const uint8_t * sp = sr ? srow(&s, j) : 0;
                uint8_t * tr = t.px + (size_t)ty * (size_t)t.w;
                for (i = 0; i < cw; ++i) {
                    int tx = dx + i, ink = sp ? (sp[i] && !(sp[i] & T_BIT))
                                              : (j < 10 && ((g_blit_font[j + (i & 1) * 10][code] >> (7 - (i >> 1))) & 1));
                    uint8_t v;
                    if (tx < 0) continue;
                    if (tx >= t.w) break;
                    if (!clip_ok(c, t.clip, tx, ty)) continue;
                    v = ink ? ((tx & 1) ? co : ce) : ((tx & 1) ? bo : be);
                    if (v == T_BIT && !ink && bg == 0xff) continue;   /* фон прозрачный: точку не трогать */
                    if (ink && fg == 0xff) continue;
                    tr[tx] = v; touched = 1; ++np;
                }
                if (touched) tgt_touch(c, &t, ty);
            }
        }
        c->st.px += np; c->cost_ns += (uint64_t)c->cost.px * np;
        return e;
    }
    case BLIT_C_FILL: {
        int x = xu(c, b[1]), y = b[2], w = b[3], h = (int)rows_of(b[4]), col = b[5], i, j;
        tgt_t t;
        uint64_t n = 0;
        /* 512: цвет c делится, как точка 256: чётная точка c & 3, нечётная c >> 2 & 3 */
        uint8_t v = col == 0xff ? T_BIT : (uint8_t)(col & 15), ve = v, vo = v;
        if (c->mode && col != 0xff) { ve = (uint8_t)(col & 3); vo = (uint8_t)((col >> 2) & 3); }
        if ((e = tgt_get(c, &t))) return e;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        for (j = 0; j < h; ++j) {
            int ty = ymod(y - j, t.h), touched = 0;
            for (i = 0; i < w * cpx(c); ++i) {
                int tx = x + i;
                if (tx >= t.w) break;
                if (!clip_ok(c, t.clip, tx, ty)) continue;
                t.px[ty * t.w + tx] = (tx & 1) ? vo : ve; touched = 1; ++n;
            }
            if (touched) tgt_touch(c, &t, ty);
        }
        c->st.px += n; c->cost_ns += (uint64_t)c->cost.px * n;
        return 0;
    }
    case BLIT_C_COPY: {
        int sx = xu(c, b[1]), sy = b[2], w = b[3], h = (int)rows_of(b[4]), dx = xu(c, b[5]), dy = b[6], j;
        int W = b[3] * cpx(c);
        tgt_t t;
        sview s;
        if ((e = tgt_get(c, &t))) return e;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        if (!res_rect_ok(t.w, t.h, sx, sy, W, h)) return BLIT_E_SIZE;
        s.px = t.px; s.stride = t.w; s.x0 = sx; s.y0 = sy; s.down = 1; s.rows = t.h;
        for (j = 0; j < h; ++j) memcpy(c->scratch + j * W, srow(&s, j), (size_t)W);
        s.px = c->scratch; s.stride = W; s.x0 = 0; s.y0 = 0; s.down = 0;
        draw(c, &t, &s, 0, W, h, dx, dy, F_RAW, 0);
        return 0;
    }
    case BLIT_C_PUT: {
        int x = xu(c, b[1]), y = b[2], w = b[3], hb = b[4], fmt = b[5], W = b[3] * cpx(c);
        uint8_t * pix;
        src_t src;
        sview s;
        tgt_t t;
        if ((e = tgt_get(c, &t))) return e;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        memset(&src, 0, sizeof src);
        src.c = c; src.mem = c->pay; src.len = c->pay_len;
        if ((e = load_image(c, &src, fmt, (uint32_t)w, rows_of((uint8_t)hb), &pix))) return e;
        s.px = pix; s.stride = W; s.x0 = 0; s.y0 = 0; s.down = 0;
        /* выбор: PUT рисует с прозрачностью формата (как BLIT с f = 1) */
        draw(c, &t, &s, 0, W, (int)rows_of((uint8_t)hb), x, y, BLIT_F_TRANSP, 0);
        xfree(c, pix, (uint32_t)W * rows_of((uint8_t)hb));
        return 0;
    }
    case BLIT_C_CLIP: {
        tgt_t t;
        if ((e = tgt_get(c, &t))) return e;
        memcpy(t.canvas ? c->cv_clip : t.r->clip, b + 1, 4);
        return 0;
    }
    case BLIT_C_DST:
        if (b[1] != 0xff && (b[1] >= BLIT_NRES || !c->res[b[1]].px)) return BLIT_E_RES;
        c->dst = b[1];
        return 0;
    case BLIT_C_RES: {
        int r = b[1], w = b[2], h = (int)rows_of(b[3]);
        blit_res * p;
        if (r >= BLIT_NRES) return BLIT_E_RES;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        if (c->res[r].px) { uint8_t keep = c->dst; res_free(c, r); c->dst = keep; }
        p = &c->res[r];
        p->px = (uint8_t *)xalloc(c, (uint32_t)(w * cpx(c)) * (uint32_t)h);
        if (!p->px) { if (c->dst == r) c->dst = 0xff; return BLIT_E_MEM; }
        memset(p->px, T_BIT, (size_t)(w * cpx(c)) * (size_t)h);
        p->w = (uint16_t)(w * cpx(c)); p->h = (uint16_t)h;
        full_clip(p->clip, w * 8, p->h);
        ++p->gen;
        return 0;
    }
    case BLIT_C_LOADK: {
        int r = b[1], p = b[2] & 7, fmt = b[5], w = b[6], hb = b[7], x = xu(c, b[8]), y = b[9], W = b[6] * cpx(c);
        uint16_t a = (uint16_t)(b[3] | b[4] << 8);
        uint8_t * pix;
        src_t s;
        if (b[2] > 7) return BLIT_E_SIZE;
        if (r >= BLIT_NRES || !c->res[r].px) return BLIT_E_RES;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        if (!res_rect_ok(c->res[r].w, c->res[r].h, x, y, W, (int)rows_of((uint8_t)hb))) return BLIT_E_SIZE;
        memset(&s, 0, sizeof s);
        s.c = c; s.kd = 1; s.page = p; s.base = a;
        if ((e = load_image(c, &s, fmt, (uint32_t)w, rows_of((uint8_t)hb), &pix))) return e;
        e = res_store(c, r, pix, W, (int)rows_of((uint8_t)hb), x, y);
        xfree(c, pix, (uint32_t)W * rows_of((uint8_t)hb));
        return e;
    }
    case BLIT_C_PUTR: {
        int r = b[1], fmt = b[2], w = b[3], hb = b[4], x = xu(c, b[5]), y = b[6], W = b[3] * cpx(c);
        uint8_t * pix;
        src_t s;
        if (r >= BLIT_NRES || !c->res[r].px) return BLIT_E_RES;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        if (!res_rect_ok(c->res[r].w, c->res[r].h, x, y, W, (int)rows_of((uint8_t)hb))) return BLIT_E_SIZE;
        memset(&s, 0, sizeof s);
        s.c = c; s.mem = c->pay; s.len = c->pay_len;
        if ((e = load_image(c, &s, fmt, (uint32_t)w, rows_of((uint8_t)hb), &pix))) return e;
        e = res_store(c, r, pix, W, (int)rows_of((uint8_t)hb), x, y);
        xfree(c, pix, (uint32_t)W * rows_of((uint8_t)hb));
        return e;
    }
    case BLIT_C_FREE:
        if (b[1] == 0xff) { int r; for (r = 0; r < BLIT_NRES; ++r) res_free(c, r); return 0; }
        if (b[1] >= BLIT_NRES || !c->res[b[1]].px) return BLIT_E_RES;
        res_free(c, b[1]);
        return 0;
    case BLIT_C_ZLOAD: {                 /* p, адрес, fmt: 8 или 58h (ZX0), ред. 3.2 */
        int p = b[1] & 7, fmt = b[4];
        uint16_t a = (uint16_t)(b[2] | b[3] << 8);
        blit_cache_ent * ce;
        if (b[1] > 7) return BLIT_E_SIZE;
        if (fmt != 8 && fmt != (BLIT_FMT_ZX0 | 8)) return BLIT_E_FMT;
        ce = cache_find(c, p, a, fmt, 0, 0);
        if (!ce) {
            uint8_t * buf;
            uint32_t size;
            src_t s;
            ++c->st.cache_miss;
            memset(&s, 0, sizeof s);
            s.c = c; s.kd = 1; s.page = p; s.base = a;
            c->rd_blocks = 0;
            if ((e = load_zmap(c, &s, fmt != 8, &buf, &size))) return e;
            ce = cache_put(c, p, a, fmt, 0, 0, buf, size, c->rd_blocks);
            if (!ce) { xfree(c, buf, size); return BLIT_E_MEM; }
        }
        zmap_apply(c, ce->data);
        return 0;
    }
    case BLIT_C_ZFILL: {
        int x = xu(c, b[1]), y = b[2], w = b[3], h = (int)rows_of(b[4]), v = b[5], i, j;
        if (!cols_ok(w)) return BLIT_E_SIZE;
        for (j = 0; j < h; ++j) {
            int ty = (y - j) & 255;
            for (i = 0; i < w * cpx(c) && x + i < c->cw; ++i) c->z[ty * c->cw + x + i] = (uint8_t)v;
        }
        c->cost_ns += (uint64_t)c->cost.px * (uint64_t)(w * cpx(c) * h);
        return 0;
    }
    case BLIT_C_ZPUT:
        if (c->pay_len < 2 || c->pay_len < 2u + c->pay[1] * 64u) return BLIT_E_FMT;
        zmap_apply(c, c->pay);
        return 0;
    case BLIT_C_SHOW:
        do_show(c);
        return 0;
    case BLIT_C_FENCE: {
        uint8_t n = b[1];
        hdr_write(c, BLIT_H_FENCE, &n, 1);
        return 0;
    }
    case BLIT_C_RESET: {
        int r, i;
        uint32_t k;
        for (r = 0; r < BLIT_NRES; ++r) res_free(c, r);
        for (k = 0; k < c->cache_slots; ++k) cache_drop(c, &c->cache[k]);
        memset(c->cv, T_BIT, (size_t)c->cw * 256);
        memset(c->z, 0, (size_t)c->cw * 256);
        for (i = 0; i < 32; ++i) c->cv_dirty[i] = 0xff;
        c->dst = 0xff;
        full_clip(c->cv_clip, 256, 256);
        return 0;
    }
    }
    return BLIT_E_CMD;
}

static void pay_release(blit_ctx * c)
{
    if (c->pay) xfree(c, c->pay, c->pay_cap);
    c->pay = 0; c->pay_cap = c->pay_len = c->pay_got = 0;
    c->in_payload = 0; c->pay_err = 0;
}

static void finish_cmd(blit_ctx * c)
{
    int e = c->pay_err ? c->pay_err : exec(c);
    if (c->pay_err) c->cost_ns += c->cost.cmd;
    if (e) set_err(c, e);
    pay_release(c);
    c->cmd_len = 0;
    ++c->st.cmds;
}

/* одна команда: 1 -- выполнена, 0 -- ждём байты, -1 -- разбор стоит */
static int step(blit_ctx * c)
{
    uint16_t av = ring_avail(c);
    if (!c->in_payload) {
        uint8_t tmp[16];
        int n = av < 16 ? av : 16, l;
        if (!n) return 0;
        ring_peek(c, tmp, (uint32_t)n);
        l = hdr_len(tmp, n);
        if (l < 0) { set_err(c, BLIT_E_CMD); c->halted = 1; return -1; }
        if (l == 0 || l > n) return 0;
        memcpy(c->cmd, tmp, (size_t)l);
        c->cmd_len = (uint8_t)l;
        ring_skip(c, (uint32_t)l);
        av = (uint16_t)(av - l);
        c->pay_len = pay_len_of(c->cmd);
        if (!c->pay_len) { finish_cmd(c); return 1; }
        c->in_payload = 1; c->pay_got = 0;
        c->pay = (uint8_t *)xalloc(c, c->pay_len);
        c->pay_cap = c->pay ? c->pay_len : 0;
        if (!c->pay) c->pay_err = BLIT_E_MEM;
    }
    {
        uint32_t need = c->pay_len - c->pay_got, k = av < need ? av : need;
        if (k) {
            if (c->pay) ring_peek(c, c->pay + c->pay_got, k);
            ring_skip(c, k);
            c->pay_got += k;
        }
        if (c->pay_got < c->pay_len) return 0;
    }
    finish_cmd(c);
    return 1;
}

/* ------------------------------------------------------------------ внешнее */

void blit_default_cost(blit_cost * k)
{
    k->cmd = 2000;          /* 2 мкс на разбор и диспетчер */
    k->ring_byte = 100;     /* байт блока SPI сверх цены вызова */
    k->kd_byte = 100;
    k->kd_call = 650000;    /* вызов kd_read: блок 512 байт по SPI ~ 0,7 мс вместе с байтами */
    k->px = 20;             /* 240 МГц, ~5 тактов на точку */
    k->zx0_byte = 40;
    k->row_out = 42000;     /* 160 байт по QSPI ~4 МБ/с (40 мкс) + сборка строки */
}

int blit_init(blit_ctx * c, const blit_io * io, const blit_cfg * cfg)
{
    int i;
    memset(c, 0, sizeof *c);
    c->io = *io;
    if (cfg && (cfg->cost.cmd | cfg->cost.ring_byte | cfg->cost.kd_byte | cfg->cost.px | cfg->cost.zx0_byte |
                cfg->cost.row_out | cfg->cost.kd_call)) c->cost = cfg->cost;
    else blit_default_cost(&c->cost);
    win_reset(c);
    c->ring_len = BLIT_RING_DATA;
    c->dst = 0xff;
    c->cur_s = 0xff;
    full_clip(c->cv_clip, 256, 256);
    c->cache_slots = (cfg && cfg->cache_slots) ? cfg->cache_slots : 512;
    c->cache = (blit_cache_ent *)xalloc(c, c->cache_slots * (uint32_t)sizeof(blit_cache_ent));
    c->cw = 256;
    c->cv = (uint8_t *)xalloc(c, 0x10000);
    c->z = (uint8_t *)xalloc(c, 0x10000);
    c->scratch = (uint8_t *)xalloc(c, 0x10000);
    c->page_out[0] = (uint8_t *)xalloc(c, 256 * BLIT_ROW_BYTES);
    c->page_out[1] = (uint8_t *)xalloc(c, 256 * BLIT_ROW_BYTES);
    c->win = (uint8_t *)xalloc(c, BLIT_NWIN * BLIT_WIN);
    if (!c->win || !c->cache || !c->cv || !c->z || !c->scratch || !c->page_out[0] || !c->page_out[1]) { blit_done(c); return BLIT_E_MEM; }
    memset(c->cv, T_BIT, 0x10000);
    for (i = 0; i < 32; ++i) c->odirty[0][i] = c->odirty[1][i] = 0xff;   /* первая выгрузка -- целиком */
    return 0;
}

void blit_done(blit_ctx * c)
{
    int r;
    uint32_t k;
    pay_release(c);
    for (r = 0; r < BLIT_NRES; ++r) res_free(c, r);
    if (c->cache) {
        for (k = 0; k < c->cache_slots; ++k) cache_drop(c, &c->cache[k]);
        xfree(c, c->cache, c->cache_slots * (uint32_t)sizeof(blit_cache_ent));
        c->cache = 0;
    }
    xfree(c, c->cv, (uint32_t)c->cw * 256); c->cv = 0;
    xfree(c, c->z, (uint32_t)c->cw * 256); c->z = 0;
    xfree(c, c->scratch, (uint32_t)c->cw * 256); c->scratch = 0;
    xfree(c, c->page_out[0], 256 * BLIT_ROW_BYTES); c->page_out[0] = 0;
    xfree(c, c->page_out[1], 256 * BLIT_ROW_BYTES); c->page_out[1] = 0;
    xfree(c, c->win, BLIT_NWIN * BLIT_WIN); c->win = 0;
}

/* режим холста по INIT (ред. 3.7): при смене холст, Z и scratch выделяются заново (256: 64 КБ каждый, 512: 128 КБ),
 * ресурсы и кэш забываются (их точки -- в единицах прежнего режима); 0 -- готово */
static int set_mode(blit_ctx * c, int mode)
{
    int r, i;
    uint32_t k, n = mode ? 0x20000u : 0x10000u;
    if (mode == c->mode && c->cv) return 0;
    for (r = 0; r < BLIT_NRES; ++r) res_free(c, r);
    for (k = 0; k < c->cache_slots; ++k) cache_drop(c, &c->cache[k]);
    xfree(c, c->cv, (uint32_t)c->cw * 256); xfree(c, c->z, (uint32_t)c->cw * 256);
    xfree(c, c->scratch, (uint32_t)c->cw * 256);
    c->cv = c->z = c->scratch = 0;
    c->mode = (uint8_t)mode; c->cw = (uint16_t)(mode ? 512 : 256);
    c->cv = (uint8_t *)xalloc(c, n); c->z = (uint8_t *)xalloc(c, n); c->scratch = (uint8_t *)xalloc(c, n);
    if (!c->cv || !c->z || !c->scratch) {
        xfree(c, c->cv, n); xfree(c, c->z, n); xfree(c, c->scratch, n);
        c->cv = c->z = c->scratch = 0;
        return BLIT_E_MEM;
    }
    memset(c->cv, T_BIT, n);
    c->dst = 0xff;
    full_clip(c->cv_clip, 256, 256);
    for (i = 0; i < 32; ++i) { c->cv_dirty[i] = 0xff; c->stale[0][i] = c->stale[1][i] = 0xff; }
    return 0;
}

void blit_mbox(blit_ctx * c, uint8_t v)
{
    if (v == 0xff) {                     /* STOP */
        pay_release(c);
        c->cmd_len = 0;
        c->active = 0;
        return;
    }
    if ((v & 0xf0) == 0x80) { c->pend_page = v & 7; return; }
    if ((v & 0xf0) == 0xa0) { c->pend_lo = (uint8_t)((c->pend_lo & 0x0f) | (v & 15) << 4); return; }   /* A11..A8 */
    if ((v & 0xf0) == 0xb0) { c->pend_lo = (uint8_t)((c->pend_lo & 0xf0) | (v & 15)); return; }        /* A7..A4 */
    if ((v & 0xf0) == 0x90) {            /* INIT */
        uint8_t h[5] = { 0, 0, 0, 0, BLIT_VERSION };
        pay_release(c);
        c->cmd_len = 0;
        c->page = c->pend_page;
        c->base = (uint16_t)((v & 15) << 12 | c->pend_lo << 4);
        c->pend_lo = 0;                  /* следующий INIT без A0h/B0h -- снова n * 1000h */
        c->rp = c->rp_hdr = c->wp = 0;
        {   /* кольцо в зеркале видеоОЗУ: r0 и n из заголовка (байты 10, 11), программа пишет их до INIT */
            uint8_t rv[3];
            kd_read(c, c->page, (uint16_t)(c->base + BLIT_H_VR0), 3, rv);
            c->vr0 = rv[0]; c->vn = rv[1];
            c->ring_len = (uint16_t)(c->vn ? 128u * c->vn : BLIT_RING_DATA);
            c->err = 0; c->halted = 0; c->active = 1;
            if (set_mode(c, rv[2] & 1)) {    /* памяти на холст режима нет: ошибка, кольцо не читается */
                c->active = 0;
                c->err = BLIT_E_MEM;
                { uint8_t e = BLIT_E_MEM; hdr_write(c, BLIT_H_ERR, &e, 1); }
                return;
            }
        }
        win_reset(c);
        hdr_write(c, BLIT_H_RP, h, 5);
        blit_cursor_poll(c);
    }
}

void blit_kd_dirty(blit_ctx * c, int block)
{
    uint32_t i;
    uint16_t bit = (uint16_t)(1u << (block & 15));
    win_reset(c);
    for (i = 0; i < c->cache_slots; ++i) if (c->cache[i].used && (c->cache[i].blocks & bit)) cache_drop(c, &c->cache[i]);
}

uint32_t blit_run(blit_ctx * c, uint32_t max_cmds, uint32_t budget_ns)
{
    uint32_t n = 0;
    uint64_t t0 = c->cost_ns;
    if (!c->active || c->halted) return 0;
    blit_cursor_poll(c);
    if (!read_wp(c)) return 0;
    if (c->io.kd_sync) c->io.kd_sync(c->io.user);   /* ESP: карта изменённых блоков -> blit_kd_dirty */
    for (;;) {
        int r;
        if (max_cmds && n >= max_cmds) break;
        if (budget_ns && c->cost_ns - t0 >= budget_ns) break;
        r = step(c);
        if (r <= 0) break;
        ++n;
    }
    rp_flush(c);
    return n;
}

int blit_idle(blit_ctx * c)
{
    if (!c->active || c->halted) return 1;
    if (!read_wp(c)) return 1;
    return ring_avail(c) == 0 && !c->in_payload;
}
