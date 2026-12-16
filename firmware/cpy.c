/* Копировщик винт -> ячейка проигрывателя: ядро. Разбор — cpy.h, протокол
 * — doc/COPY.md. Логика та же, что у rev4 (main, fw/pcm4.c, b0e45ae). */

#include "cpy.h"

#include <string.h>

static const cpy_ops_t *ops;
static cpy_sec_t *rq;
static unsigned   qn;

static struct {
    int      on;                        /* разряд 3 «Вектору» */
    uint8_t  ctl, sent;                 /* состояние и что из него ушло в ПЛИС */
    int      st;                        /* почта: 0 — ждём 80h, 1 — младший, 2 — старший */
    uint16_t a;
    volatile int      busy;
    volatile uint32_t gen;              /* номер задания: старые секторы очереди — долой */
    int      k, nr;
    uint32_t skip, total, left, lba[CPY_RUNS];
    uint8_t  cnt[CPY_RUNS];
    uint32_t t0;
    unsigned long n_ok, n_bad;
    int      why;
} cp;
/* Очередь: rq_w двигает cpy_read, rq_r — cpy_tick. */
static volatile unsigned rq_w, rq_r;
/* Состояние читателя (только cpy_read): задание rd_gen, прогон rd_ri, сектор
 * rd_si в нём, сколько пропустить и сколько осталось. */
static uint32_t rd_gen, rd_skip, rd_left;
static int      rd_ri, rd_si;

static uint32_t now_ms(void) { return ops->ms ? ops->ms(ops->ctx) : 0; }
static void wake(void) { if (ops->wake) ops->wake(ops->ctx); }
static void event(unsigned op, unsigned a, unsigned b) { if (ops->event) ops->event(ops->ctx, op, a, b); }

void cpy_init(const cpy_ops_t *o, cpy_sec_t *q, unsigned n)
{
    ops = o; rq = q; qn = n;
    memset(&cp, 0, sizeof cp);
    rq_w = rq_r = 0;
    rd_gen = rd_skip = rd_left = 0; rd_ri = rd_si = 0;
}

static void end(int ok, int why)
{
    cp.busy = 0;
    cp.ctl = (uint8_t)(((cp.ctl & ~(CPY_ST_BUSY | CPY_ST_ERR)) ^ CPY_ST_SEQ) | (ok ? 0 : CPY_ST_ERR));
    if (ok) cp.n_ok++; else { cp.n_bad++; cp.why = why; }
    event(ok ? 0x301 : 0x302, (unsigned)cp.k, ok ? (unsigned)((now_ms() - cp.t0) / 100) : (unsigned)why);
}

/* блок параметров с адреса a — в работу */
static void begin(uint16_t a)
{
    uint8_t h[9], r[5 * CPY_RUNS];
    int m, i;
    long room;
    if (cp.busy) end(0, CPY_WHY_NEW);           /* новая команда поверх старой */
    if (ops->mem_read(ops->ctx, a, h, 9) != 0) { end(0, CPY_WHY_MEM); return; }
    m = h[8];
    cp.k = h[2];
    cp.skip = h[3] | (uint32_t)h[4] << 8;
    cp.left = h[5] | (uint32_t)h[6] << 8 | (uint32_t)h[7] << 16;
    if (h[0] != 1 || h[1] != 1) { end(0, CPY_WHY_DEV); return; }        /* источник — винт, приёмник — ячейка */
    if (m < 1 || m > CPY_RUNS) { end(0, CPY_WHY_RUNS); return; }
    room = ops->slot_room(ops->ctx, cp.k);
    if (room < 0 || (long)cp.left > room) { end(0, CPY_WHY_ROOM); return; }
    if (ops->mem_read(ops->ctx, (uint16_t)(a + 9), r, 5 * m) != 0) { end(0, CPY_WHY_MEM); return; }
    for (i = 0; i < m; i++) {
        cp.lba[i] = r[5 * i] | (uint32_t)r[5 * i + 1] << 8 | (uint32_t)r[5 * i + 2] << 16 | (uint32_t)r[5 * i + 3] << 24;
        cp.cnt[i] = r[5 * i + 4];
        if (!cp.cnt[i]) { end(0, CPY_WHY_RUNS); return; }
    }
    cp.nr = m;
    cp.total = cp.left;
    cp.ctl |= CPY_ST_BUSY;
    cp.t0 = now_ms();
    event(0x300, (unsigned)cp.k, (unsigned)m);
    if (!cp.left) { end(1, 0); return; }
    __sync_synchronize();
    cp.gen++;                                   /* параметры выше — до номера задания */
    cp.busy = 1;
    wake();
}

/* до max готовых секторов из очереди — в ячейку */
static void step(int max)
{
    int n = 0, seen = 0;
    while (n < max && cp.busy && rq_r != rq_w) {
        cpy_sec_t *s = &rq[rq_r % qn];
        __sync_synchronize();
        seen = 1;
        if (s->gen != cp.gen) { rq_r++; continue; }             /* от прерванного задания */
        if (s->len == 0xFFFF) { rq_r++; end(0, CPY_WHY_READ); break; }
        if (ops->slot_append(ops->ctx, cp.k, s->d + s->off, s->len) != 0) { rq_r++; end(0, CPY_WHY_SLOT); break; }
        cp.left -= s->len;
        rq_r++;
        n++;
        if (!cp.left) { end(1, 0); break; }
    }
    if (seen) wake();                           /* место в очереди — читать дальше */
}

int cpy_read(void)
{
    int got = 0;
    if (!cp.busy) return 0;
    if (cp.gen != rd_gen) {
        __sync_synchronize();
        rd_gen = cp.gen; rd_ri = 0; rd_si = 0; rd_skip = cp.skip; rd_left = cp.total;
    }
    while (rd_left && cp.busy && cp.gen == rd_gen && rq_w - rq_r < qn) {
        cpy_sec_t *s = &rq[rq_w % qn];
        if (rd_ri >= cp.nr) {                   /* прогоны кончились раньше длины */
            s->gen = rd_gen; s->len = 0xFFFF; __sync_synchronize(); rq_w++; rd_left = 0; got++;
            break;
        }
        if (rd_skip >= 512) rd_skip -= 512;     /* сектор целиком до начала — не читаем */
        else {
            uint32_t take = 512 - rd_skip;
            if (take > rd_left) take = rd_left;
            s->gen = rd_gen;
            if (ops->sec_read(ops->ctx, cp.lba[rd_ri] + (uint32_t)rd_si, s->d) != 0) {
                s->len = 0xFFFF; __sync_synchronize(); rq_w++; rd_left = 0; got++;
                break;
            }
            s->off = (uint16_t)rd_skip; s->len = (uint16_t)take;
            __sync_synchronize();
            rq_w++;
            got++;
            rd_skip = 0; rd_left -= take;
        }
        if (++rd_si >= cp.cnt[rd_ri]) { rd_si = 0; rd_ri++; }
    }
    return got;
}

void cpy_reset(void)
{
    if (cp.busy) end(0, CPY_WHY_RESET);
    cp.st = 0;
}

void cpy_enable(int on)
{
    int mail;
    on = on != 0;
    if (on == cp.on) return;
    if (!on) {
        if (cp.busy) end(0, CPY_WHY_OFF);
        cp.st = 0;
        cp.on = 0; cp.ctl = 0;
        ops->xchg(ops->ctx, 0, &mail);          /* «копировщика нет»; почта — долой */
        cp.sent = 0;
        return;
    }
    cp.st = 0;
    cp.on = 1; cp.ctl = CPY_ST_ON;
    ops->xchg(ops->ctx, cp.ctl, &mail);
    cp.sent = cp.ctl;
}

int cpy_enabled(void) { return cp.on; }

int cpy_tick(int max)
{
    int mail;
    if (!cp.on) return 0;
    if (ops->xchg(ops->ctx, cp.ctl, &mail) != 0) return -1;
    cp.sent = cp.ctl;
    if (mail >= 0) {
        switch (cp.st) {
        case 0:
            if (mail == 0x80) cp.st = 1;
            else if (mail == 0x00 && cp.busy) end(0, CPY_WHY_ABORT);
            break;
        case 1: cp.a = (uint16_t)mail; cp.st = 2; break;
        default:
            cp.a |= (uint16_t)(mail << 8); cp.st = 0;
            begin(cp.a);
            break;
        }
    }
    if (cp.busy && max > 0) step(max);
    /* конец (разряд 4) уйдёт в ПЛИС следующим обменом — звать скоро */
    return cp.busy || cp.st != 0 || cp.ctl != cp.sent;
}

int cpy_busy(void) { return cp.busy; }
uint8_t cpy_ctl(void) { return cp.ctl; }

void cpy_stats(unsigned long *ok, unsigned long *bad, int *why)
{
    *ok = cp.n_ok; *bad = cp.n_bad; *why = cp.why;
}
