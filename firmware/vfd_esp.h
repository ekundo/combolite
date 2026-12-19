/* rev5: виртуальный дисковод на ESP (vfd_esp.c). Какую букву он подменяет —
 * дело ПЛИС (разряды 4..3 команды 4Ah, board_set_vfd). */
#ifndef COMBO_VFD_ESP_H
#define COMBO_VFD_ESP_H

/* Образ .fdd -> привод. 0 — пошёл. Повторный вызов меняет образ на ходу. */
int  vfd_start(const char *path, int read_only);
/* Образа нет: привод «не готов». */
void vfd_stop(void);
/* Файл образа правили снаружи (запись с винта): собрать дорожку в потоке заново из файла. */
void vfd_invalidate(void);
/* Этот файл сейчас смонтирован? (путь как в vfd_start) */
int  vfd_is_path(const char *path);
/* Вызывается после записи сектора виртуальным дисководом в файл (задача vfd): винту забыть открытые файлы. */
void vfd_set_write_hook(void (*cb)(void));

#endif
