/* Модель MachXO2 за JTAG — для проверки jtag_prog.c на маке.
 *
 * Автомат TAP настоящий (шестнадцать состояний), а логика конфигурации — та же
 * модель, что за SSPI (sspi_model.c): посылки JTAG переводятся в посылки SSPI по
 * правилам из jtag_prog.h. Значит, модель проверяет порядок команд, длины
 * регистров, опросы и отказы, но не то, верны ли сами правила перевода; их
 * правильность — из openFPGALoader, который на этом кристалле работает. */
#ifndef COMBO_JTAG_MODEL_H
#define COMBO_JTAG_MODEL_H

#include "jtag.h"
#include "sspi_model.h"

typedef struct {
    sspi_model *m;
    int bad_len;                        /* DR не той длины для команды */
    int first_row_bit;                  /* первый разряд, ушедший в DR первой страницы; -1 — не было */
    int tdo_first_id;                   /* первый разряд IDCODE на TDO; -1 — не читали */
} jtag_model;

void jtag_model_init(jtag_model *j, sspi_model *m, jtag_io *io);

#endif
