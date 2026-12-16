/* Дорожка «Вектора» потоком MFM. Разбор — в vfd_mfm.h. */

#include "vfd_mfm.h"

#include <string.h>

/* Отсчёт начала поля данных сектора s, считается тем же порядком, что
 * mfm_track: 80 байт 4E, на сектор — 12 + 3 + 5 + 2 + 22 = 44 байта до
 * нулей поля данных, 12 нулей, дальше A1; шаг сектора — 44 + 12 + 4 + 1024 +
 * 2 + 54 = 1140 байт. Байт — 32 отсчёта. */
uint32_t mfm_data_at(int s)
{
    return (uint32_t)(80 + (s - 1) * 1140 + 44 + 12) * 32u;
}

typedef struct {
    uint8_t *out;
    uint32_t pos;               /* отсчётов выдано */
    int      prev;              /* прошлый разряд данных: для тактовой ячейки */
    int      over;
} mfm_t;

uint16_t mfm_crc(uint16_t crc, uint8_t b)
{
    int k;
    crc ^= (uint16_t)b << 8;
    for (k = 0; k < 8; k++) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    return crc;
}

/* Ячейка: v = 1 — импульс во втором отсчёте. Перепад — в середине ячейки:
 * иначе ФАПЧ ядра соскальзывает (hdl/tb_fdc_vector.v, emit_cell; разбор в
 * tb_fdc1793.v). */
static void cell(mfm_t *m, int v)
{
    if (m->pos + 2 > MFM_SAMPLES) { m->over = 1; return; }
    if (v) m->out[(m->pos + 1) >> 3] |= (uint8_t)(0x80 >> ((m->pos + 1) & 7));
    m->pos += 2;
}

static void byte(mfm_t *m, uint8_t b)
{
    int k;
    for (k = 7; k >= 0; k--) {
        int d = (b >> k) & 1;
        cell(m, !(m->prev | d));            /* такт: оба соседних разряда нули */
        cell(m, d);
        m->prev = d;
    }
}

static void bytes(mfm_t *m, uint8_t b, int n) { while (n--) byte(m, b); }

/* A1 с выбитым тактом: 4489, сразу ячейками. */
static void sync_a1(mfm_t *m)
{
    int k;
    for (k = 15; k >= 0; k--) cell(m, (0x4489 >> k) & 1);
    m->prev = 1;
}

int mfm_track(const uint8_t *data, int cyl, int side, uint8_t *out)
{
    mfm_t m;
    int s, k;

    memset(out, 0, MFM_BYTES);
    m.out = out; m.pos = 0; m.prev = 0; m.over = 0;
    bytes(&m, 0x4E, 80);
    for (s = 1; s <= MFM_SECTORS; s++) {
        uint16_t c = 0xFFFF;
        const uint8_t *d = data + (s - 1) * MFM_SECLEN;
        uint8_t id[5] = { 0xFE, (uint8_t)cyl, (uint8_t)side, (uint8_t)s, 0x03 };

        bytes(&m, 0x00, 12);
        for (k = 0; k < 3; k++) { sync_a1(&m); c = mfm_crc(c, 0xA1); }
        for (k = 0; k < 5; k++) { byte(&m, id[k]); c = mfm_crc(c, id[k]); }
        byte(&m, (uint8_t)(c >> 8)); byte(&m, (uint8_t)c);
        bytes(&m, 0x4E, 22);
        bytes(&m, 0x00, 12);
        c = 0xFFFF;
        for (k = 0; k < 3; k++) { sync_a1(&m); c = mfm_crc(c, 0xA1); }
        byte(&m, 0xFB); c = mfm_crc(c, 0xFB);
        for (k = 0; k < MFM_SECLEN; k++) { byte(&m, d[k]); c = mfm_crc(c, d[k]); }
        byte(&m, (uint8_t)(c >> 8)); byte(&m, (uint8_t)c);
        bytes(&m, 0x4E, 54);
    }
    while (!m.over && m.pos + 32 <= MFM_SAMPLES) byte(&m, 0x4E);    /* байт — 32 отсчёта */
    return m.over ? -1 : 0;
}

/* Промежутки -> ячейки по 2 мкс: промежуток n ячеек — (n - 1) нулей и
 * единица. Округление к ближайшему: 4, 6, 8 мкс — 2, 3, 4 ячейки; дрожание
 * в полмикросекунды разбор переживает. Дальше — поиск 4489 трижды и FB. */
int mfm_decode_data(const uint16_t *gap_us, int n, uint8_t *data)
{
    uint32_t sh = 0;                    /* последние 32 ячейки */
    int i, synced = 0, a1 = 0, nb = 0, cells = 0;
    uint8_t cur = 0;
    uint16_t crc = 0xFFFF;
    int k;

    for (i = 0; i < n; i++) {
        int c = (gap_us[i] + 1) / 2;    /* ячеек в промежутке */
        if (c < 1) c = 1;
        if (c > 8) { synced = 0; a1 = 0; sh = 0; continue; }   /* обрыв: искать заново */
        for (k = 0; k < c; k++) {
            int bit = (k == c - 1);
            sh = (sh << 1) | (uint32_t)bit;
            if (!synced) {
                if ((sh & 0xFFFF) == 0x4489) {
                    a1++;
                    if (a1 == 3) { synced = 1; cells = 0; nb = -1; cur = 0; crc = 0xFFFF;
                                   crc = mfm_crc(crc, 0xA1); crc = mfm_crc(crc, 0xA1); crc = mfm_crc(crc, 0xA1); }
                    sh = 0;
                }
                continue;
            }
            /* после синхро: чётная ячейка — такт, нечётная — данные */
            if (cells & 1) {
                cur = (uint8_t)((cur << 1) | bit);
                if (((cells + 1) & 15) == 0) {
                    if (nb == -1) {
                        if (cur != 0xFB && cur != 0xF8) { synced = 0; a1 = 0; sh = 0; }
                        else crc = mfm_crc(crc, cur);
                        nb = 0;
                    } else if (nb < MFM_SECLEN) {
                        data[nb++] = cur; crc = mfm_crc(crc, cur);
                    } else if (nb < MFM_SECLEN + 2) {
                        crc = mfm_crc(crc, cur); nb++;
                        if (nb == MFM_SECLEN + 2) return crc == 0 ? 0 : -2;
                    }
                    cur = 0;
                }
            }
            cells++;
        }
    }
    return -1;
}
