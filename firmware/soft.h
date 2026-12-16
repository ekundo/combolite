/* Программы «Вектора», вшитые в прошивку ESP (doc/NEXT.md, 12): морда кладёт
 * их на выбранную дискету (GET /api/soft — список, /api/soft/ИМЯ — байты).
 * На маке их нет: soft_count() — 0. */
#ifndef COMBO_SOFT_H
#define COMBO_SOFT_H

#include <stddef.h>
#include <stdint.h>

int            soft_count(void);
const char    *soft_name(int i);
const uint8_t *soft_data(int i, size_t *len);

#endif
