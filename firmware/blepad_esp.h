/* rev5: Bluetooth-геймпад (blepad_esp.c), только с CONFIG_COMBO_BLE_PAD. */
#ifndef COMBO_BLEPAD_ESP_H
#define COMBO_BLEPAD_ESP_H

void blepad_start(void);
/* 0 нет, 1 ищу, 2 подключаюсь, 3 подключён; в n — имя из объявления. */
int  blepad_state(char *n, int len);

#endif
