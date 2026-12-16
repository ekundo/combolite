/* Шрифт текстового режима 80x25: CP866, 8x16, разряд 7 — левая точка
 * (doc/TEXT.md, «Шрифт»). Собирает tools/mkfont866.py из Terminus Font (OFL-1.1,
 * fw/vendor/terminus). Знак c — байты 16 x c .. 16 x c + 15, сверху вниз. */
#ifndef COMBO_FONT866_H
#define COMBO_FONT866_H

#include <stdint.h>

#define FONT866_BYTES 4096
extern const uint8_t font866[FONT866_BYTES];

#endif
