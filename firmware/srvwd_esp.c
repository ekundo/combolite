/* Задача-сторож сервера на плате — см. srvwd.h. */
#include "srvwd.h"
#include "crashlog.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "srvwd";
static TaskHandle_t srv_th;
static volatile unsigned stall_seen;

/* Кто держит замки и что с картой — hdd_esp.c (без неё, на rev4, пусто). */
__attribute__((weak)) void sd_diag(char *out, size_t max) { if (max) out[0] = 0; }

static const char *state_name(eTaskState s)
{
    static const char *const n[] = { "run", "ready", "blocked", "suspended", "deleted", "invalid" };
    return (unsigned)s < sizeof n / sizeof n[0] ? n[s] : "?";
}

static void srvwd_task(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t idle;
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (!srvwd_stalled(srvwd_ms(), SRVWD_STALL_MS, &idle)) continue;
        {
            char dg[120], why[48];
            dg[0] = 0;
            sd_diag(dg, sizeof dg);
            stall_seen++;
            ESP_LOGE(TAG, "server task silent for %u s in '%s', state %s, stack left %u B; %s",
                     (unsigned)(idle / 1000), srvwd_what_get(),
                     srv_th ? state_name(eTaskGetState(srv_th)) : "?",
                     srv_th ? (unsigned)uxTaskGetStackHighWaterMark(srv_th) : 0u, dg);
            /* В crashlog причина — 47 знаков: запрос и первый замок. Остальное
             * (держатели замков) — в журнале выше, он ещё в кольце. */
            snprintf(why, sizeof why, "server stalled %us: %s", (unsigned)(idle / 1000), srvwd_what_get());
            crashlog_mark(why);
            vTaskDelay(pdMS_TO_TICKS(300));     /* журнал успеет уйти */
            esp_restart();
        }
    }
}

void srvwd_start(void *server_task)
{
    static int started;
    if (started) return;
    started = 1;
    srv_th = (TaskHandle_t)server_task;
    xTaskCreate(srvwd_task, "srvwd", 3072, 0, 6, 0);
}
