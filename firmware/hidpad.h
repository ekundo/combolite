/* Отчёт USB-геймпада в протоколе отчётов: где хат, оси X и Y и кнопки.
 *
 * Раскладка у каждого геймпада своя (DualShock 4: номер отчёта 1, оси по 8
 * разрядов 0..255, хат в 4 разряда, четырнадцать кнопок), поэтому, как у мыши
 * (hidmouse.c), читаем её из описателя отчётов (HID 1.11, 6.2.2). Геймпад
 * опознаётся по назначению коллекции: Game Pad (05h) или Joystick (04h)
 * страницы Generic Desktop.
 *
 * «Вектору» нужны четыре направления и две кнопки (joy.h): направления — с
 * хата и с левого стика, кнопка A — первая или вторая кнопка геймпада, B —
 * третья или четвёртая. У DualShock это квадрат или крест и круг или
 * треугольник, у геймпадов в раскладке Xbox — A или B и X или Y.
 *
 * Переносимо: test_hidpad.c. */
#ifndef COMBO_HIDPAD_H
#define COMBO_HIDPAD_H

#include <stdint.h>

typedef struct {
    uint8_t  id;                    /* номер отчёта, 0 — номеров нет */
    uint16_t x_off, y_off, hat_off, btn_off;
    uint8_t  x_size, y_size, hat_size, btn_n;   /* 0 — поля нет */
    int32_t  x_min, x_max, y_min, y_max;
    int32_t  hat_min, hat_max;
} hidp_t;

/* 0 — геймпад, нашлись хат или оси; -1 — нет. */
int hidp_parse(const uint8_t *d, int n, hidp_t *p);

/* Отчёт -> состояние PAD_* (joy.h). 0 — разобран, -1 — чужой или короткий. */
int hidp_decode(const hidp_t *p, const uint8_t *r, int n, uint8_t *pad);

#endif
