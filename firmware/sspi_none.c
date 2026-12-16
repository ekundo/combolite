/* SSPI нет: классический ESP32 платы №1 (rev2) прошивает ПЛИС по JTAG через
 * XVC, а сервер над образом (main_img.c) ПЛИС не видит вовсе. */

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
/* У S3 SSPI нет только на rev5; rev4 — sspi_esp.c. */
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_COMBO_REV5)
#include "fpga.h"

const sspi_io *fpga_io_claim(void)      { return 0; }
void           fpga_io_release(void)    { }
int            fpga_io_extra(char *out, int max) { (void)out; (void)max; return 0; }

#endif
