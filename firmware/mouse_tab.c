/* Счёт мыши KTSerg для rev5 — перенос hdl/mouse.v (до 02.12.2026) в ESP.
 * Числа, ограничения и знаки — как там; разбор — в шапке mouse_tab.h и в
 * hdl/mouse.v. */
#include "mouse_tab.h"

#include <string.h>

#define A_MAX 1023              /* накопитель: 11 разрядов со знаком */

static int16_t sat(int v, int lo, int hi) { return (int16_t)(v < lo ? lo : v > hi ? hi : v); }

void mtab_reset(mtab_t *m)
{
    memset(m, 0, sizeof *m);
    m->px = 1024; m->py = 1024;         /* 128/128 */
}

/* Y у USB — вниз плюс, у «Вектора» — вверх: Y вычитается. */
void mtab_report(mtab_t *m, uint8_t btn, int8_t dx, int8_t dy, int8_t wh)
{
    m->btn = btn & 7;
    m->acc[0] = sat(m->acc[0] + dx, -A_MAX, A_MAX);
    m->acc[1] = sat(m->acc[1] - dy, -A_MAX, A_MAX);
    m->acc[2] = sat(m->acc[2] + dx, -A_MAX, A_MAX);
    m->acc[3] = sat(m->acc[3] - dy, -A_MAX, A_MAX);
    m->acc[4] = sat(m->acc[4] + dx, -A_MAX, A_MAX);
    m->acc[5] = sat(m->acc[5] - dy, -A_MAX, A_MAX);
    m->acc[6] = sat(m->acc[6] + wh, -A_MAX, A_MAX);
    m->px = sat(m->px + dx, 0, 2047);
    m->py = sat(m->py - dy, 0, 2047);
}

/* Регистр смещения: какой накопитель, делится ли на 8, знак-модуль ли. */
static int reg_acc(int r, int *scaled, int *sgnmag, int *raw)
{
    *scaled = *sgnmag = *raw = 0;
    switch (r) {
    case 3:  return 6;
    case 4:  *scaled = 1; return 0;
    case 5:  *scaled = 1; return 1;
    case 6:  *scaled = 1; *sgnmag = 1; return 2;
    case 7:  *scaled = 1; *sgnmag = 1; return 3;
    case 9:  *raw = 1; return 4;
    case 10: *raw = 1; return 5;
    }
    return -1;
}

/* Байт регистра и вычитаемое, как в hdl/mouse.v: накопитель (у 4..7 —
 * сдвинутый на 3 со знаком), ограниченный до -128..127 (у 6, 7, 9, 10 —
 * -127..127); 6, 7 — знак и модуль. */
static uint8_t fmt(int r, int16_t a, int16_t *take)
{
    int scaled, sgnmag, raw, lo, c;
    (void)reg_acc(r, &scaled, &sgnmag, &raw);
    int v = scaled ? (a >> 3) : a;      /* >> на int со знаком — арифметический */
    lo = (raw || sgnmag) ? -127 : -128;
    c = v < lo ? lo : v > 127 ? 127 : v;
    *take = (int16_t)(scaled ? c * 8 : c);
    if (sgnmag) return (uint8_t)((c < 0 ? 0x80 : 0) | (c < 0 ? -c : c));
    return (uint8_t)c;
}

void mtab_build(mtab_t *m, int present, uint8_t regs[16], uint8_t *hdr)
{
    int r;
    memset(regs, 0, 16);
    regs[0]  = (uint8_t)((m->btn & 1) << 7 | (m->btn & 2) << 5 | (m->btn & 4) << 3);
    regs[1]  = (uint8_t)(m->px >> 3);
    regs[2]  = (uint8_t)(m->py >> 3);
    regs[8]  = m->btn & 7;
    regs[15] = 0x6D;
    for (r = 0; r < 16; r++) {
        int scaled, sgnmag, raw, i = reg_acc(r, &scaled, &sgnmag, &raw);
        int16_t take;
        if (i < 0) continue;
        regs[r] = fmt(r, m->acc[i], &take);
        m->acc[i] = (int16_t)(m->acc[i] - take);
        m->sent[r] = take;
    }
    *hdr = (uint8_t)((present ? 1 : 0) | ((m->px >> 2) & 1) << 1);
}

void mtab_log(mtab_t *m, uint16_t taken)
{
    int r;
    for (r = 0; r < 16; r++) {
        int scaled, sgnmag, raw, i = reg_acc(r, &scaled, &sgnmag, &raw);
        if (i < 0) continue;
        if (!(taken >> r & 1))          /* не легла: прошлая лежит непрочитанной */
            m->acc[i] = sat(m->acc[i] + m->sent[r], -A_MAX, A_MAX);
        m->sent[r] = 0;
    }
}
