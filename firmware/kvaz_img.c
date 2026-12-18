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

/* Длинные заливка и выгрузка идут кусками по KVAZ_CHUNK блоков, и между кусками зовётся kvaz_yield: на плате он
 * отпускает замок буферов ПЛИС (hdd_esp.c), чтобы блиттер, опрос и HTTP не ждали весь образ. Образ на встающей
 * карте пишется десятки секунд, а ждущий замок сторож принимает за зависание уже через 45 с и перезагружает плату.
 * Поэтому каждый кусок самодостаточен: указатель статики ставится заново (пока замка нет, его мог сдвинуть чужой
 * обмен), конвейер из двух буферов запускается и опустошается внутри куска. */
void (*kvaz_yield)(void);
#define KVAZ_CHUNK 16u                  /* блоков по 512 Б: 8 КБ */

int kvaz_fill(FILE *f, uint32_t base, uint32_t len, void (*tick)(void))
{
    static uint8_t blk[COMBO_SECTOR];
    uint32_t off, last = link_ms(), k = 0;
    int b = 0;

    for (off = 0; off < len; off += COMBO_SECTOR, k++) {
        if (k == KVAZ_CHUNK) {          /* кусок кончился: допишем, отпустим замок */
            if (combo_block_wait() < 0) return -1;
            k = 0;
            if (kvaz_yield) kvaz_yield();
        }
        if (k == 0) { combo_xaddr(base + off); b = 0; }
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
    uint32_t off, k = 0;
    int b = 0;

    if (len == 0) return 0;
    for (off = 0; off < len; off += COMBO_SECTOR, k++) {
        if (off == 0 || k == KVAZ_CHUNK) {       /* начало куска: конвейер пуст, замка могло не быть */
            if (off && kvaz_yield) kvaz_yield();
            k = 0;
            b = 0;
            combo_xaddr(base + off);
            combo_block_read_n(b);
        }
        if (combo_block_wait() < 0) return -1;
        if (k + 1 < KVAZ_CHUNK && off + COMBO_SECTOR < len) combo_block_read_n(b ^ 1);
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
