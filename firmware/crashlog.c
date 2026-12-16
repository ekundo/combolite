/* Почему плата упала — после перезагрузки, без кабеля.
 *
 * ЗАЧЕМ (03.11.2026). Плата пропадала из сети, и что было перед этим, видно
 * только в UART, а UART внутри машины. Причина сброса (esp_reset_reason)
 * говорит «паника» или «сторож», но не где. Паника печатает адрес и обратную
 * трассу через esp_rom_printf, мимо журнала (eslog.c), и в кольцо они не
 * попадают.
 *
 * КАК. Обработчик паники ESP-IDF обёрнут (-Wl,--wrap=esp_panic_handler,
 * esp32/main/CMakeLists.txt): прежде чем отдать управление настоящему, обёртка
 * кладёт причину, адрес, задачу и до 12 адресов трассы в память без обнуления
 * при старте. Сторож задач перед паникой зовёт esp_task_wdt_isr_user_handler
 * — там записываются имена задач, что не отметились. При следующем старте
 * crashlog_report печатает всё это в журнал, и он виден по /api/log.
 * Адреса — в xtensa-esp32s3-elf-addr2line -e build-s3/combolite.elf.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_cpu_utils.h"
#include "esp_debug_helpers.h"
#include "esp_log.h"
#include "esp_private/panic_internal.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "xtensa_context.h"

#include "crashlog.h"

#define MAGIC 0xC0B0DEADu
#define BT_N  12

static __NOINIT_ATTR struct {
    uint32_t magic;
    uint32_t up_ms;          /* сколько плата проработала до падения */
    uint32_t pc, excvaddr;
    uint32_t bt[BT_N];
    char     reason[48];
    char     task[2][16];    /* что выполнялось на ядрах 0 и 1 */
    char     wdt[96];        /* задачи, не отметившиеся у сторожа */
} C;

static const char *TAG = "crash";

static void put_str(char *dst, size_t max, const char *src)
{
    size_t i = 0;
    if (src) for (; i < max - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
}

static void wdt_msg(void *opaque, const char *msg)
{
    size_t n = strlen(C.wdt);
    (void)opaque;
    put_str(C.wdt + n, sizeof C.wdt - n, msg);
}

/* Зовётся из прерывания сторожа задач перед паникой (task_wdt.c). */
void esp_task_wdt_isr_user_handler(void)
{
    C.wdt[0] = 0;
    esp_task_wdt_print_triggered_tasks(wdt_msg, NULL, NULL);
}

void __real_esp_panic_handler(panic_info_t *info);

void __wrap_esp_panic_handler(panic_info_t *info)
{
    int i;

    /* сторож пишет C.wdt до паники; от прошлой загрузки его не оставлять */
    if (C.magic != MAGIC + 1) C.wdt[0] = 0;
    C.magic = MAGIC;
    C.up_ms = (uint32_t)(esp_timer_get_time() / 1000);
    put_str(C.reason, sizeof C.reason, info->reason);
    C.pc = (uint32_t)info->addr;
    C.excvaddr = 0;
    memset(C.bt, 0, sizeof C.bt);
    if (info->frame) {
        const XtExcFrame *f = (const XtExcFrame *)info->frame;
        esp_backtrace_frame_t b = {
            .pc = f->pc, .sp = f->a1, .next_pc = f->a0,
            .exc_frame = (void *)f,
        };
        C.excvaddr = f->excvaddr;
        C.bt[0] = esp_cpu_process_stack_pc(b.pc);
        for (i = 1; i < BT_N && b.next_pc; i++) {
            if (!esp_backtrace_get_next_frame(&b)) break;
            C.bt[i] = esp_cpu_process_stack_pc(b.pc);
        }
    }
    for (i = 0; i < 2; i++) {
        TaskHandle_t t = xTaskGetCurrentTaskHandleForCore(i);
        put_str(C.task[i], sizeof C.task[i], t ? pcTaskGetName(t) : "-");
    }
    __real_esp_panic_handler(info);
}

void crashlog_mark(const char *why)
{
    C.magic = MAGIC;
    C.up_ms = (uint32_t)(esp_timer_get_time() / 1000);
    put_str(C.reason, sizeof C.reason, why);
    C.pc = C.excvaddr = 0;
    memset(C.bt, 0, sizeof C.bt);
    put_str(C.task[0], sizeof C.task[0], "-");
    put_str(C.task[1], sizeof C.task[1], "-");
    C.wdt[0] = 0;
}

int crashlog_report(char *why, size_t max)
{
    char bt[BT_N * 11 + 1];
    size_t n = 0;
    int i;

    if (C.magic != MAGIC) { C.magic = MAGIC + 1; C.wdt[0] = 0; return 0; }
    for (i = 0; i < BT_N && C.bt[i]; i++)
        n += (size_t)snprintf(bt + n, sizeof bt - n, " 0x%08lx", (unsigned long)C.bt[i]);
    bt[n] = 0;
    /* Причина — вместе с адресом и трассой: она ложится в NVS и видна в
     * /api/info, а строки журнала ниже за минуту вытесняет Wi-Fi (13.11.2026:
     * от двух паник StoreProhibited уцелел лишь хвост трассы). */
    if (why && max && !C.pc)
        put_str(why, max, C.reason);          /* crashlog_mark: адреса нет */
    else if (why && max)
        snprintf(why, max, "%s pc 0x%08lx va 0x%08lx %s/%s bt%s", C.reason,
                 (unsigned long)C.pc, (unsigned long)C.excvaddr, C.task[0], C.task[1], bt);
    ESP_LOGE(TAG, "previous boot crashed after %lu s: %s",
             (unsigned long)(C.up_ms / 1000), C.reason);
    ESP_LOGE(TAG, "pc 0x%08lx excvaddr 0x%08lx, running: %s / %s",
             (unsigned long)C.pc, (unsigned long)C.excvaddr, C.task[0], C.task[1]);
    if (n) ESP_LOGE(TAG, "backtrace:%s", bt);
    if (C.wdt[0]) ESP_LOGE(TAG, "watchdog: %s", C.wdt);
    /* сообщено — при следующем сбросе без паники не повторять */
    C.magic = MAGIC + 1;
    C.wdt[0] = 0;
    return 1;
}
