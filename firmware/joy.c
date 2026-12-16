/* Геймпад -> джойстики «Вектора». Разбор — в joy.h. */

#include "joy.h"

uint8_t joy_from_stick(int x, int y)
{
    uint8_t s = 0;
    if (x >  32) s |= PAD_RIGHT;
    if (x < -32) s |= PAD_LEFT;
    if (y < -32) s |= PAD_UP;
    if (y >  32) s |= PAD_DOWN;
    return s;
}

uint8_t joy_from_hat(int hat)
{
    static const uint8_t h[8] = {
        PAD_UP, PAD_UP | PAD_RIGHT, PAD_RIGHT, PAD_DOWN | PAD_RIGHT,
        PAD_DOWN, PAD_DOWN | PAD_LEFT, PAD_LEFT, PAD_UP | PAD_LEFT
    };
    return (hat >= 0 && hat < 8) ? h[hat] : 0;
}

static uint8_t stick_c(uint8_t p)
{
    uint8_t v = 0;
    if (p & PAD_RIGHT) v |= 0x01;
    if (p & PAD_LEFT)  v |= 0x02;
    if (p & PAD_UP)    v |= 0x04;
    if (p & PAD_DOWN)  v |= 0x08;
    if (p & PAD_A)     v |= 0x40;
    if (p & PAD_B)     v |= 0x80;
    return (uint8_t)~v;                         /* активен нулём */
}

void joy_ports(uint8_t pad0, uint8_t pad1, uint8_t out[3])
{
    uint8_t u = 0;
    out[0] = stick_c(pad0);
    out[1] = stick_c(pad1);
    /* v06x: PA2 из инверсии байта 0Eh */
    if (pad0 & PAD_A)     u |= 0x08;
    if (pad0 & PAD_LEFT)  u |= 0x10;
    if (pad0 & PAD_DOWN)  u |= 0x20;
    if (pad0 & PAD_RIGHT) u |= 0x40;
    if (pad0 & PAD_UP)    u |= 0x80;
    out[2] = u;
}

static int     order[2] = { -1, -1 };      /* кто джойстик 1 и 2 */
static uint8_t state[2];

int joy_set(int src, int present, uint8_t pad, uint8_t out[3])
{
    int i;
    src &= 1;
    if (present) {
        state[src] = pad;
        if (order[0] != src && order[1] != src) {
            if (order[0] < 0) order[0] = src; else order[1] = src;
        }
    } else {
        if (order[0] == src) { order[0] = order[1]; order[1] = -1; }
        else if (order[1] == src) order[1] = -1;
        state[src] = 0;
    }
    i = order[0];
    joy_ports(i >= 0 ? state[i] : 0, order[1] >= 0 ? state[order[1]] : 0, out);
    return order[0] >= 0;
}
