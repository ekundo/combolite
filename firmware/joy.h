/* rev5: геймпад как джойстик «Вектора» (hdl/top.v, «джойстики»).
 *
 * РАСКЛАДКА — КАК У v06x (svofski/vector06sdl: src/emulator.cpp, перечень
 * v06c_stick_bv; src/vio.h, set_joysticks): байт джойстика «С» активен нулём,
 *   0 вправо, 1 влево, 2 вверх, 3 вниз, 6 кнопка A, 7 кнопка B;
 * УСПИД собирается из того же первого джойстика, активен единицей:
 *   3 кнопка, 4 влево, 5 вниз, 6 вправо, 7 вверх.
 * ПЛИС отдаёт «С» на 0Eh/0Fh (и 2Eh/2Fh, как у «Лешадок помпе»), УСПИД —
 * только на 27h: 07h — порт ВВ55 самой машины. На живой машине разряды не
 * сверены: сверить тестом joytest.asm (gist nzeemin) по нажатиям.
 *
 * Переносимо: проверяется на маке (test_joy.c). */
#ifndef COMBO_JOY_H
#define COMBO_JOY_H

#include <stdint.h>

/* Состояние геймпада, единица — нажато. */
#define PAD_RIGHT 0x01
#define PAD_LEFT  0x02
#define PAD_UP    0x04
#define PAD_DOWN  0x08
#define PAD_A     0x10
#define PAD_B     0x20

/* Аналоговый стик -> направления: порог в четверть хода. x, y — -128..127,
 * вниз — плюс (как у USB HID). */
uint8_t joy_from_stick(int x, int y);

/* Хат-переключатель HID: 0 вверх, 1 вверх-вправо, ... 7 вверх-влево, прочее
 * — отпущен. */
uint8_t joy_from_hat(int hat);

/* Два геймпада -> три байта портов 0Eh, 0Fh, 27h. */
void joy_ports(uint8_t pad0, uint8_t pad1, uint8_t out[3]);

/* Геймпадов два источника: USB (src 0) и Bluetooth (src 1). Первый
 * подключившийся — джойстик 1, второй — 2. joy_set — новое состояние
 * источника (present 0 — отключился); в out — три байта портов, ответ —
 * есть ли хоть один геймпад (иначе порты гасить: C_JOY_OFF). */
int joy_set(int src, int present, uint8_t pad, uint8_t out[3]);

#endif
