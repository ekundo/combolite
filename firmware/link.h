/* Транспорт: единственное, что меняется между симуляцией и железом.
 *
 * Всё, что выше (combo.c, ata.c, net.c), переносится без единой правки.
 * Реализации: link_cosim.c — каналы до iverilog, link_espidf.c — настоящий SPI.
 */
#ifndef COMBO_LINK_H
#define COMBO_LINK_H

#include <stddef.h>
#include <stdint.h>

int     link_open(void);              /* 0 — успех, иначе отрицательный код */
void    link_close(void);

void    link_select(void);            /* CS активен */
void    link_deselect(void);
/* Шина за задачей на несколько посылок подряд, CS не трогает; вложенный. */
void    link_hold(void);
void    link_release(void);
uint8_t link_xfer(uint8_t out);       /* отдать байт, получить байт */

/* Пачкой, полным дуплексом. out == 0 — слать нули, in == 0 — ответ выбросить.
 * Ради этого и заведено: на ESP-IDF каждая транзакция SPI стоит около
 * микросекунды накладных, и 512 отдельных транзакций на сектор съели бы
 * полмиллисекунды впустую. */
void    link_xfer_block(const uint8_t *out, uint8_t *in, size_t n);

/* QSPI (rev5): посылка целиком — выбор, байт команды по одной линии, дальше
 * n байт по четырём (hdl/spi_slave.v: выдача после 8 пустых тактов, приём
 * сразу), снятие выбора. link_quad() — умеет ли транспорт; если нет, combo.c
 * обходится одной линией. */
int     link_quad(void);
void    link_qread(uint8_t cmd, uint8_t *in, size_t n);
void    link_qwrite(uint8_t cmd, const uint8_t *out, size_t n);
void    link_delay_us(uint32_t us);

/* Монотонные миллисекунды от какого-то момента в прошлом. Нужны там, где
 * ждать нельзя, а срок соблюсти надо: фоновые дела меряют время сами. */
uint32_t link_ms(void);

#endif
