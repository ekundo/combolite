/* Заглушка JTAG для сборок на маке.
 *
 * Автомат TAP переносим и проверяется стендом `test_jtag`, а вот ноги есть
 * только у платы. Здесь честный отказ вместо выдумывания правдоподобного
 * ответа: стенд, который отдаёт «всё хорошо» там, где железа нет, уже однажды
 * стоил шести багов подряд (`tools/ui_harness.mjs`, разбор в `doc/ESP.md`).
 */
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
/* rev5: JTAG к ПЛИС настоящий — jtag_esp.c (doc/NEXT.md, 14). */
#if !defined(CONFIG_COMBO_REV5)
#include "jtag.h"
#include "xvc.h"
#include "fpga.h"

int jtag_probe(uint32_t *id)
{
    if (id) *id = 0;
    return JTAG_ENOHW;
}

int jtag_check_pins(jtag_pins *p)
{
    (void)p;
    return JTAG_ENOHW;
}

int jtag_scan(int *pin, int *up, int *down, int *n)
{
    (void)pin; (void)up; (void)down;
    if (n) *n = 0;
    return JTAG_ENOHW;
}

int jtag_hold(int tck, int tms, int tdi, int secs)
{
    (void)tck; (void)tms; (void)tdi; (void)secs;
    return JTAG_ENOHW;
}

int jtag_step(int tms, int tdi, int clocks, int secs)
{
    (void)tms; (void)tdi; (void)clocks; (void)secs;
    return JTAG_ENOHW;
}

void jtag_speed(int half_us)
{
    (void)half_us;
}

int jtag_bridges(int m[4][4])
{
    (void)m;
    return JTAG_ENOHW;
}

int jtag_xvc_open(uint32_t peer, int secs)
{
    (void)peer; (void)secs;
    return JTAG_ENOHW;
}

/* JTAG к ПЛИС нет: прошивка — по SSPI (rev4) или никак (сервер на маке). */
const jtag_prog_io *fpga_jtag_claim(void) { return 0; }
void                fpga_jtag_release(void) { }

#endif
