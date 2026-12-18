/* rev5: квазидиск из образа .edd и обратно — через статику платы (hdl/esp_mem.v).
 * Переносимый C99: на маке гоняется против RTL (test_hdd_emu.c). */
#ifndef COMBO_KVAZ_IMG_H
#define COMBO_KVAZ_IMG_H

#include <stdint.h>
#include <stdio.h>

#define KVAZ_BYTES (256u * 1024)        /* .edd: страницы 0..3 по 64 КБ */
#define KVAZ1_BASE 0x00000u             /* DD6, страницы 0..3 — порт 10h */
#define KVAZ2_BASE 0x40000u             /* DD6, страницы 4..7 — порт 11h */

/* Залить len байт из f в статику с адреса base ({микросхема, страница,
 * A15..A0}, как у процессора). tick зовётся раз в секунду (продлить ВВОД),
 * может быть нулём. Короткий файл добивается нулями. 0 — залито. */
int kvaz_fill(FILE *f, uint32_t base, uint32_t len, void (*tick)(void));

/* Обратно: len байт статики с адреса base — в f с его текущего места. 0 —
 * прочитано и записано. */
int kvaz_dump(FILE *f, uint32_t base, uint32_t len);

/* Зовётся после каждого сектора kvaz_fill и kvaz_dump (может быть нулём): на
 * плате это отметка сторожа сервера (srvwd.h) — образ на медленной карте
 * пишется десятки секунд, а сервер за это время не молчит. */
extern void (*kvaz_progress)(void);

/* Зовётся между кусками по 8 КБ в kvaz_fill и kvaz_dump (может быть нулём): на плате отпускает на миг замок
 * буферов ПЛИС (hdd_esp.c) и берёт обратно. Данных и состояния ПЛИС вызов не хранит: после него указатель статики
 * и буферы заново ставит сама функция. */
extern void (*kvaz_yield)(void);

/* То же через память: настройка платы с «Вектора» (setup_enter в hdd_esp.c)
 * прячет квазидиск в PSRAM и возвращает. len кратна COMBO_SECTOR (512). */
int kvaz_fill_mem(const uint8_t *src, uint32_t base, uint32_t len, void (*tick)(void));
int kvaz_dump_mem(uint8_t *dst, uint32_t base, uint32_t len);

/* Запись изменений обратно на карту. ПЛИС отмечает блоки по 32 КБ, в которые
 * писал процессор (5Bh, hdl/esp_mem.v): разряды 0..7 — квазидиск 10h,
 * 8..15 — 11h, блок k — адреса k * 32 КБ от начала квазидиска, и с того же
 * места в образе. kvaz_save пишет отмеченные в mask блоки квазидиска n (0 или
 * 1) в файл f. 0 — всё записано. */
#define KVAZ_BLOCK (32u * 1024)
int kvaz_save(FILE *f, int n, uint8_t mask);

#endif
