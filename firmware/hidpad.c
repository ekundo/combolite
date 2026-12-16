/* Разбор описателя отчётов USB-геймпада. Описание — hidpad.h, устройство
 * описателя — в шапке hidmouse.c. */

#include "hidpad.h"
#include "joy.h"

#include <string.h>

#define PAGE_DESKTOP 0x01
#define PAGE_BUTTON  0x09
#define U_JOYSTICK   0x04
#define U_GAMEPAD    0x05
#define U_X          0x30
#define U_Y          0x31
#define U_HAT        0x39

#define MAX_USAGE 16
#define MAX_IDS   16
#define MAX_STACK 4

typedef struct { uint16_t page; uint8_t id; uint32_t size, count; int32_t lmin, lmax; } glob_t;

static uint32_t item_u(const uint8_t *p, int len)
{
    uint32_t v = 0;
    int i;
    for (i = 0; i < len; i++) v |= (uint32_t)p[i] << (8 * i);
    return v;
}

static int32_t item_s(const uint8_t *p, int len)
{
    uint32_t v = item_u(p, len);
    if (len > 0 && len < 4 && (v >> (8 * len - 1) & 1)) v |= ~0u << (8 * len);
    return (int32_t)v;
}

int hidp_parse(const uint8_t *d, int n, hidp_t *p)
{
    glob_t g, stack[MAX_STACK];
    int sp = 0, nu = 0, nid = 0, i = 0, k, pad = 0, b_found = 0;
    uint32_t usage[MAX_USAGE], umin = 0, umax = 0;
    int have_range = 0;
    uint8_t ids[MAX_IDS], b_id = 0;
    uint16_t bits[MAX_IDS];
    int x_id = -1, y_id = -1, h_id = -1;

    memset(&g, 0, sizeof g);
    memset(p, 0, sizeof *p);
    while (i < n) {
        uint8_t pre = d[i];
        int len = pre & 3, type = (pre >> 2) & 3, tag = pre >> 4;
        uint32_t v;
        const uint8_t *data;
        if (len == 3) len = 4;
        if (pre == 0xFE) { if (i + 1 >= n) break; i += 3 + d[i + 1]; continue; }
        if (i + 1 + len > n) break;
        data = d + i + 1;
        v = item_u(data, len);
        i += 1 + len;

        if (type == 1) {
            switch (tag) {
            case 0x0: g.page = (uint16_t)v; break;
            case 0x1: g.lmin = item_s(data, len); break;
            case 0x2: g.lmax = item_s(data, len); break;
            case 0x7: g.size = v; break;
            case 0x8: g.id = (uint8_t)v; break;
            case 0x9: g.count = v; break;
            case 0xA: if (sp < MAX_STACK) stack[sp++] = g; break;
            case 0xB: if (sp > 0) g = stack[--sp]; break;
            default: break;
            }
        } else if (type == 2) {
            uint32_t u = len == 4 ? v : ((uint32_t)g.page << 16 | v);
            switch (tag) {
            case 0x0: if (nu < MAX_USAGE) usage[nu++] = u; break;
            case 0x1: umin = u; have_range = 1; break;
            case 0x2: umax = u; have_range = 1; break;
            default: break;
            }
        } else if (type == 0) {
            if (tag == 0xA && nu > 0 && (usage[0] >> 16) == PAGE_DESKTOP &&
                ((usage[0] & 0xFFFF) == U_GAMEPAD || (usage[0] & 0xFFFF) == U_JOYSTICK))
                pad = 1;                            /* Collection геймпада */
            if (tag == 0x8) {
                int slot;
                for (slot = 0; slot < nid && ids[slot] != g.id; slot++) ;
                if (slot == nid) {
                    if (nid == MAX_IDS) return -1;
                    ids[nid] = g.id; bits[nid] = 0; nid++;
                }
                if (!(v & 1) && g.size && g.size <= 16) {
                    for (k = 0; k < (int)g.count; k++) {
                        uint32_t u;
                        uint16_t off = (uint16_t)(bits[slot] + k * g.size);
                        if (k < nu) u = usage[k];
                        else if (have_range && umin + (uint32_t)(k - nu) <= umax) u = umin + (uint32_t)(k - nu);
                        else if (nu) u = usage[nu - 1];
                        else continue;
                        if ((u >> 16) == PAGE_BUTTON && g.size == 1) {
                            if (!b_found) { b_found = 1; b_id = g.id; p->btn_off = off; }
                            if (b_id == g.id && off == p->btn_off + p->btn_n && p->btn_n < 4) p->btn_n++;
                        } else if ((u >> 16) == PAGE_DESKTOP) {
                            switch (u & 0xFFFF) {
                            case U_X: if (x_id < 0) { x_id = g.id; p->x_off = off; p->x_size = (uint8_t)g.size;
                                                      p->x_min = g.lmin; p->x_max = g.lmax; } break;
                            case U_Y: if (y_id < 0) { y_id = g.id; p->y_off = off; p->y_size = (uint8_t)g.size;
                                                      p->y_min = g.lmin; p->y_max = g.lmax; } break;
                            case U_HAT: if (h_id < 0) { h_id = g.id; p->hat_off = off; p->hat_size = (uint8_t)g.size;
                                                        p->hat_min = g.lmin; p->hat_max = g.lmax; } break;
                            default: break;
                            }
                        }
                    }
                }
                bits[slot] = (uint16_t)(bits[slot] + g.count * g.size);
            }
            nu = 0; umin = umax = 0; have_range = 0;
        }
    }
    if (!pad) return -1;
    /* Всё — из одного отчёта: из чужого поле убираем. */
    p->id = (uint8_t)(h_id >= 0 ? h_id : x_id >= 0 ? x_id : 0);
    if (x_id != p->id || y_id != p->id || p->x_max <= p->x_min || p->y_max <= p->y_min) p->x_size = p->y_size = 0;
    if (h_id != p->id) p->hat_size = 0;
    if (!b_found || b_id != p->id) p->btn_n = 0;
    return (p->hat_size || p->x_size) ? 0 : -1;
}

static uint32_t ufield(const uint8_t *r, int nbits, uint16_t off, uint8_t size)
{
    uint32_t v = 0;
    int i;
    if (off + size > nbits) return 0;
    for (i = 0; i < size; i++) {
        int bit = off + i;
        if (r[bit >> 3] >> (bit & 7) & 1) v |= 1u << i;
    }
    return v;
}

/* Ось в -128..127 по её логическим пределам. Знаковые пределы — поле со
 * знаком. */
static int axis(const uint8_t *r, int nbits, uint16_t off, uint8_t size, int32_t lo, int32_t hi)
{
    int32_t v = (int32_t)ufield(r, nbits, off, size);
    if (lo < 0 && (v >> (size - 1) & 1)) v -= (int32_t)1 << size;
    return (int)(((int64_t)(v - lo) * 255) / (hi - lo)) - 128;
}

int hidp_decode(const hidp_t *p, const uint8_t *r, int n, uint8_t *pad)
{
    int nbits, b = 0, i;
    uint8_t s = 0;

    if (p->id) {
        if (n < 1 || r[0] != p->id) return -1;
        r++; n--;
    }
    nbits = n * 8;
    if (p->hat_size) {
        int h = (int)ufield(r, nbits, p->hat_off, p->hat_size);
        if (h >= p->hat_min && h <= p->hat_max) s |= joy_from_hat(h - p->hat_min);
    }
    if (p->x_size)
        s |= joy_from_stick(axis(r, nbits, p->x_off, p->x_size, p->x_min, p->x_max),
                            axis(r, nbits, p->y_off, p->y_size, p->y_min, p->y_max));
    for (i = 0; i < p->btn_n; i++) {
        int bit = p->btn_off + i;
        if (bit < nbits && (r[bit >> 3] >> (bit & 7) & 1)) b |= 1 << i;
    }
    if (b & 3)  s |= PAD_A;
    if (b & 12) s |= PAD_B;
    *pad = s;
    return 0;
}
