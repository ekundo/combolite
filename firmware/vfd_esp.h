/* rev5: виртуальный дисковод на ESP (vfd_esp.c). Какую букву он подменяет —
 * дело ПЛИС (разряды 4..3 команды 4Ah, board_set_vfd). */
#ifndef COMBO_VFD_ESP_H
#define COMBO_VFD_ESP_H

/* Образ .fdd -> привод. 0 — пошёл. Повторный вызов меняет образ на ходу. */
int  vfd_start(const char *path, int read_only);
/* Образа нет: привод «не готов». */
void vfd_stop(void);

#endif
