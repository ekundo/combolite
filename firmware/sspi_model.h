/* Модель логики конфигурации MachXO2 за SSPI — для проверки sspi.c на маке.
 *
 * Ведёт себя строже кристалла там, где ошибка программатора на живой плате
 * стоила бы дорого: запись в нестёртую страницу — отказ, любая попытка
 * тронуть строку настроек или войти в офлайн-режим — отметка, которую
 * проверка требует нулевой. Сроки — в виртуальном времени: задержки двигают
 * его, опросы занятости убавляют счётчик. */
#ifndef COMBO_SSPI_MODEL_H
#define COMBO_SSPI_MODEL_H

#include "sspi.h"

#define MODEL_PAGES 11260               /* 9212 конфигурации + 2048 UFM, 7000 */

typedef struct {
    uint32_t idcode;
    uint8_t  feature[8], feabits[2];
    int      otp;                       /* флеш защищён: Write Enable = 0 */
    int      fail_page;                 /* на этой странице запись падает, -1 — нет */
    int      flip_page;                 /* в этой странице запись портит бит, -1 — нет */
    int      erase_polls;               /* сколько опросов стирание занято */
    int      stuck;                     /* занятость не кончается никогда */

    /* что случилось — для проверок */
    uint8_t  flash[MODEL_PAGES][SSPI_ROW];
    uint32_t usercode;
    int      erases, programmed, refreshes, done;
    int      touched_feature;           /* стирание или запись строки настроек */
    int      offline;                   /* входили в офлайн-режим (0xC6) */
    int      enabled;                   /* сейчас в режиме прошивки */
    int      prog_outside;              /* запись вне режима прошивки */
} sspi_model;

/* Модель по умолчанию: 7000HE, строка настроек нулевая, без отказов. */
void sspi_model_init(sspi_model *m);
/* io над моделью: виртуальное время, задержки мгновенные. */
void sspi_model_io(sspi_model *m, sspi_io *io);

#endif
