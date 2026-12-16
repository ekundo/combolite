/* Образ квазидиска с OS.COM для boots: разбор — tools/mksetupimg.py. */

#include "setup_img.h"

#include <string.h>

/* Верхний адрес блока b: блоки 0..3 — (251 - b) КБ, дальше — (235 - b) КБ. */
static uint32_t blk_base(unsigned b)
{
    unsigned a = ~b & 0xFF;

    if (a < 0xFC) a -= 0x10;
    return ((a - 4) & 0xFF) * 1024u;
}

/* Сектор s (1..8) блока b: 128 байт и сумма по модулю 256 дважды в 3F000h + 16 b + 2 (s - 1). */
static void put_sector(uint8_t *img, unsigned b, unsigned s, const uint8_t *data)
{
    uint32_t a = blk_base(b) + 0x400u - 0x80u * s;
    uint32_t o = 0x3F000u + 16u * b + 2u * (s - 1);
    unsigned i, sum = 0;

    memcpy(img + a, data, 128);
    for (i = 0; i < 128; i++) sum += data[i];
    img[o] = img[o + 1] = (uint8_t)sum;
}

int setup_image_build(uint8_t *img, const uint8_t *com, size_t len)
{
    static const uint8_t name[11] = { 'O', 'S', ' ', ' ', ' ', ' ', ' ', ' ', 'C', 'O', 'M' };
    uint8_t empty[128], dirsec[128], sec[128];
    size_t nblk = (len + 1023) / 1024, recs = (len + 127) / 128, k;
    unsigned b, s, e;

    if (len == 0 || len > SETUP_MAX_COM || 4 + nblk > 236) return -1;
    memset(img, 0, SETUP_KD_BYTES);
    memset(empty, 0xE5, sizeof empty);
    for (b = 0; b < 2; b++)
        for (s = 1; s <= 8; s++) put_sector(img, b, s, empty);
    memset(dirsec, 0xE5, sizeof dirsec);
    for (e = 0; e < (nblk + 15) / 16; e++) {
        uint8_t *d = dirsec + 32 * e;
        unsigned first = 4 + 16 * e, last = 4 + 16 * e + 16, i;
        size_t rc = recs - 128u * e;

        if (last > 4 + nblk) last = (unsigned)(4 + nblk);
        d[0] = 0;
        memcpy(d + 1, name, sizeof name);
        d[12] = (uint8_t)e;
        d[13] = d[14] = 0;
        d[15] = (uint8_t)(rc > 128 ? 128 : rc);
        memset(d + 16, 0, 16);
        for (i = first; i < last; i++) d[16 + (i - first)] = (uint8_t)i;
    }
    put_sector(img, 0, 1, dirsec);
    for (k = 0; k < nblk; k++)
        for (s = 1; s <= 8; s++) {
            size_t off = k * 1024 + (s - 1) * 128, n = off >= len ? 0 : len - off;

            if (n > 128) n = 128;
            memset(sec, 0, sizeof sec);
            memcpy(sec, com + off, n);
            put_sector(img, (unsigned)(4 + k), s, sec);
        }
    return 0;
}
