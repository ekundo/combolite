/* Образ квазидиска 10h с программой настройки платы (doc/SETUP.md): каталог
 * CP/M МикроДОС и один файл OS.COM — то, что ждет загрузчик boots
 * (hdl/vendor/boots3). Раскладка — tools/mksetupimg.py, там же разбор. Образ
 * строит ESP на время настройки (setup_enter в hdd_esp.c). Переносимый C99. */
#ifndef COMBO_SETUP_IMG_H
#define COMBO_SETUP_IMG_H

#include <stddef.h>
#include <stdint.h>

#define SETUP_KD_BYTES (256u * 1024)    /* квазидиск: страницы 0..3 по 64 КБ */
#define SETUP_MAX_COM  0x7F00u          /* файл ложится с 0100h и обязан кончиться ниже 8000h: выше — видеопамять,
                                           и полоса хода загрузки boots затирает загруженное */

/* img — SETUP_KD_BYTES байт: затирается целиком. 0 — готово, -1 — файл пуст
 * или больше SETUP_MAX_COM. */
int setup_image_build(uint8_t *img, const uint8_t *com, size_t len);

#endif
