/* rev5: квазидиск из образа. Разбор — в kvaz_img.h. */

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if !defined(ESP_PLATFORM) || defined(CONFIG_COMBO_REV5)

#include "kvaz_img.h"
#include "combo.h"
#include "link.h"

#include <string.h>

/* Указатель статики ставится один раз: после каждого слова ПЛИС прибавляет
 * его сама (hdl/esp_mem.v), страницы идут подряд за A15. Буферов два: пока
 * один уходит в статику, второй наполняется по SPI. Порядок байт — как в
 * файле: байт по указателю — первый байт пары в буфере. */
void (*kvaz_progress)(void);

int kvaz_fill(FILE *f, uint32_t base, uint32_t len, void (*tick)(void))
{
    static uint8_t blk[COMBO_SECTOR];
    uint32_t off, last = link_ms();
    int b = 0;

    combo_xaddr(base);
    for (off = 0; off < len; off += COMBO_SECTOR) {
        size_t n = fread(blk, 1, sizeof blk, f);
        if (n < sizeof blk) memset(blk + n, 0, sizeof blk - n);
        combo_buf_write_n(b, blk);
        if (combo_block_wait() < 0) return -1;
        combo_block_write_n(b);
        b ^= 1;
        if (kvaz_progress) kvaz_progress();
        if (tick && link_ms() - last >= 1000) { tick(); last = link_ms(); }
    }
    return combo_block_wait() < 0 ? -1 : 0;
}

/* Статика -> буфер по указателю; пока один буфер уходит по SPI, второй
 * наполняется из статики. */
int kvaz_dump(FILE *f, uint32_t base, uint32_t len)
{
    static uint8_t blk[COMBO_SECTOR];
    uint32_t off;
    int b = 0;

    if (len == 0) return 0;
    combo_xaddr(base);
    combo_block_read_n(b);
    for (off = 0; off < len; off += COMBO_SECTOR) {
        if (combo_block_wait() < 0) return -1;
        if (off + COMBO_SECTOR < len) combo_block_read_n(b ^ 1);
        combo_buf_read_n(b, blk);
        if (fwrite(blk, 1, sizeof blk, f) != sizeof blk) { combo_block_wait(); return -1; }
        if (kvaz_progress) kvaz_progress();
        b ^= 1;
    }
    return 0;
}

int kvaz_fill_mem(const uint8_t *src, uint32_t base, uint32_t len, void (*tick)(void))
{
    static uint8_t blk[COMBO_SECTOR];
    uint32_t off, last = link_ms();
    int b = 0;

    combo_xaddr(base);
    for (off = 0; off < len; off += COMBO_SECTOR) {
        memcpy(blk, src + off, sizeof blk);
        combo_buf_write_n(b, blk);
        if (combo_block_wait() < 0) return -1;
        combo_block_write_n(b);
        b ^= 1;
        if (kvaz_progress) kvaz_progress();
        if (tick && link_ms() - last >= 1000) { tick(); last = link_ms(); }
    }
    return combo_block_wait() < 0 ? -1 : 0;
}

int kvaz_dump_mem(uint8_t *dst, uint32_t base, uint32_t len)
{
    uint32_t off;
    int b = 0;

    if (len == 0) return 0;
    combo_xaddr(base);
    combo_block_read_n(b);
    for (off = 0; off < len; off += COMBO_SECTOR) {
        if (combo_block_wait() < 0) return -1;
        if (off + COMBO_SECTOR < len) combo_block_read_n(b ^ 1);
        combo_buf_read_n(b, dst + off);
        b ^= 1;
    }
    return 0;
}

int kvaz_save(FILE *f, int n, uint8_t mask)
{
    uint32_t base = n ? KVAZ2_BASE : KVAZ1_BASE;
    int k;

    for (k = 0; k < 8; k++) {
        if (!(mask & (1u << k))) continue;
        if (fseek(f, (long)(k * KVAZ_BLOCK), SEEK_SET) != 0) return -1;
        if (kvaz_dump(f, base + k * KVAZ_BLOCK, KVAZ_BLOCK) < 0) return -1;
    }
    return fflush(f) == 0 ? 0 : -1;
}

#endif
