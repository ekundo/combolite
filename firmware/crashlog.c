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
#include "esp_cpu.h"
#include "esp_cpu_utils.h"
#include "esp_debug_helpers.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "esp_log.h"
#include "esp_private/panic_internal.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "xtensa_context.h"

#include "crashlog.h"

/* Раскладка записи сменилась 18.12.2026 (добавлены ядро, стек и снимок кучи): новый признак, чтобы запись прошлой
 * прошивки после OTA не читалась по-новому. */
#define MAGIC 0xC0B0DF10u
#define BT_N  12

static __NOINIT_ATTR struct {
    uint32_t magic;
    uint32_t up_ms;          /* сколько плата проработала до падения */
    uint32_t pc, excvaddr;
    uint32_t bt[BT_N];
    char     reason[48];
    char     task[2][16];    /* что выполнялось на ядрах 0 и 1 */
    char     wdt[96];        /* задачи, не отметившиеся у сторожа */
    /* Где именно упало (пишет обёртка паники): ядро, задача на нём, указатель стека и начало её стека. task[] выше
     * показывает обе задачи, и по «main/IDLE1» не видно, на каком ядре случилось падение. */
    uint32_t core, sp, stk_lo, stk_free, cause;
    char     ctask[16];
    /* Снимок раз в 10 с (snap_cb): в панике кучу трогать нельзя, замок кучи может держать упавшая задача. */
    uint32_t snap_s;                      /* uptime снимка, с; 0 — снимка нет */
    uint32_t heap[7];                     /* внутр.: свободно, минимум, крупный; PSRAM: свободно, крупный; DMA: свободно; задач */
    char     low[72];                     /* три задачи с наименьшим запасом стека: «имя:байт» */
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

static volatile int wrap_depth;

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
    /* Сведения о упавшем ядре: сперва нули, чтобы повторная паника внутри этого блока (обёртка вызывается снова)
     * не оставила чужое. Второй заход блок пропускает: если TCB испорчен, он упал бы тут же. */
    C.core = (uint32_t)esp_cpu_get_core_id();
    C.sp = C.stk_lo = C.stk_free = C.cause = 0;
    C.ctask[0] = 0;
    if (info->frame) {
        const XtExcFrame *f = (const XtExcFrame *)info->frame;
        C.sp = f->a1;
        C.cause = f->exccause;
    }
    if (wrap_depth++ == 0) {
        TaskHandle_t t = xTaskGetCurrentTaskHandleForCore((BaseType_t)C.core);
        if (t && esp_ptr_in_dram(t)) {
            put_str(C.ctask, sizeof C.ctask, pcTaskGetName(t));
            C.stk_lo = (uint32_t)pxTaskGetStackStart(t);
            C.stk_free = (uint32_t)uxTaskGetStackHighWaterMark(t);
        }
    }
    __real_esp_panic_handler(info);
}

/* ------------------------------------------------------------ снимок и сведения о падении */

static char more[232];

/* Одна строка о прошлом падении: где (ядро, задача, стек) и что было в куче и в стеках 10 с назад. */
static void format_more(void)
{
    size_t n = 0;

    more[0] = 0;
    if (C.pc || C.excvaddr || C.sp) {
        n += (size_t)snprintf(more + n, sizeof more - n, "core %lu task %s cause %lu sp 0x%08lx",
                              (unsigned long)C.core, C.ctask[0] ? C.ctask : "?", (unsigned long)C.cause,
                              (unsigned long)C.sp);
        if (C.stk_lo)
            n += (size_t)snprintf(more + n, sizeof more - n, " stack from 0x%08lx, never used %lu%s",
                                  (unsigned long)C.stk_lo, (unsigned long)C.stk_free,
                                  C.sp < C.stk_lo ? ", sp BELOW the stack" : (C.stk_free < 64 ? ", nearly overflowed" : ""));
    }
    if (C.snap_s && n < sizeof more)
        n += (size_t)snprintf(more + n, sizeof more - n, "%ssnap@%lus int %lu/%lu/%lu psram %lu/%lu dma %lu tasks %lu low %s",
                              n ? "; " : "", (unsigned long)(C.snap_s - 1), (unsigned long)C.heap[0], (unsigned long)C.heap[1],
                              (unsigned long)C.heap[2], (unsigned long)C.heap[3], (unsigned long)C.heap[4],
                              (unsigned long)C.heap[5], (unsigned long)C.heap[6], C.low);
}

int crashlog_more(char *out, size_t max)
{
    if (!max) return 0;
    put_str(out, max, more);
    return out[0] != 0;
}

/* Три задачи с наименьшим запасом стека сейчас: «имя:байт имя:байт ...». Без TRACE_FACILITY (rev4/rev2 по умолчанию)
 * пусто. Память под список берётся из PSRAM один раз. */
#if configUSE_TRACE_FACILITY
#define TS_MAX 48
static TaskStatus_t *ts_buf;
static volatile int ts_busy;

static unsigned low_stacks(char *out, size_t max)
{
    UBaseType_t n, i;
    unsigned cnt = 0;
    size_t at = 0;
    int pick;

    out[0] = 0;
    /* список один, а зовут задача esp_timer (снимок) и задача HTTP (/api/info): занято -- пусто, не ждём */
    if (__sync_lock_test_and_set(&ts_busy, 1)) return 0;
    if (!ts_buf) ts_buf = heap_caps_malloc(TS_MAX * sizeof *ts_buf, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ts_buf) { __sync_lock_release(&ts_busy); return 0; }
    n = uxTaskGetSystemState(ts_buf, TS_MAX, NULL);
    cnt = (unsigned)n;
    for (pick = 0; pick < 3; pick++) {
        int best = -1;
        for (i = 0; i < n; i++)
            if (ts_buf[i].usStackHighWaterMark != (configSTACK_DEPTH_TYPE)-1 &&
                (best < 0 || ts_buf[i].usStackHighWaterMark < ts_buf[best].usStackHighWaterMark))
                best = (int)i;
        if (best < 0) break;
        at += (size_t)snprintf(out + at, max - at, "%s%s:%lu", at ? " " : "", ts_buf[best].pcTaskName,
                               (unsigned long)ts_buf[best].usStackHighWaterMark);
        ts_buf[best].usStackHighWaterMark = (configSTACK_DEPTH_TYPE)-1;     /* уже названа */
        if (at >= max) break;
    }
    __sync_lock_release(&ts_busy);
    return cnt;
}
#else
static unsigned low_stacks(char *out, size_t max) { (void)max; out[0] = 0; return 0; }
#endif

int crashlog_low_stacks(char *out, size_t max)
{
    if (!max) return 0;
    if (max > 1) low_stacks(out, max);
    else out[0] = 0;
    return (int)strlen(out);
}

static void snap_cb(void *arg)
{
    (void)arg;
    C.heap[0] = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    C.heap[1] = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    C.heap[2] = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    C.heap[3] = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    C.heap[4] = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    C.heap[5] = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_DMA);
    C.heap[6] = low_stacks(C.low, sizeof C.low);
    C.snap_s = (uint32_t)(esp_timer_get_time() / 1000000) + 1;
}

void crashlog_watch(void)
{
    static esp_timer_handle_t t;
    const esp_timer_create_args_t a = { .callback = snap_cb, .name = "crashsnap" };

    if (t || esp_timer_create(&a, &t) != ESP_OK) return;
    esp_timer_start_periodic(t, 10ULL * 1000000);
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
    C.core = C.sp = C.stk_lo = C.stk_free = C.cause = 0;
    C.ctask[0] = 0;
}

int crashlog_report(char *why, size_t max)
{
    char bt[BT_N * 11 + 1];
    size_t n = 0;
    int i;

    more[0] = 0;
    if (C.magic != MAGIC) { C.magic = MAGIC + 1; C.wdt[0] = 0; C.snap_s = 0; return 0; }
    for (i = 0; i < BT_N && C.bt[i]; i++)
        n += (size_t)snprintf(bt + n, sizeof bt - n, " 0x%08lx", (unsigned long)C.bt[i]);
    bt[n] = 0;
    /* Причина — вместе с адресом и трассой: она ложится в NVS и видна в
     * /api/info, а строки журнала ниже за минуту вытесняет Wi-Fi (13.11.2026:
     * от двух паник StoreProhibited уцелел лишь хвост трассы). */
    if (why && max && !C.pc)
        put_str(why, max, C.reason);          /* crashlog_mark: адреса нет */
    else if (why && max)
        snprintf(why, max, "%s pc 0x%08lx va 0x%08lx %s/%s%s%s bt%s", C.reason,
                 (unsigned long)C.pc, (unsigned long)C.excvaddr, C.task[0], C.task[1],
                 C.wdt[0] ? " wdt:" : "", C.wdt, bt);   /* сторож задач: кто не отметился */
    /* why уходит в JSON (/api/info, last_crash): строки сторожа задач с переводами строк не годятся */
    if (why) for (size_t k = 0; why[k]; k++)
        if ((unsigned char)why[k] < 0x20 || why[k] == '"' || why[k] == '\\') why[k] = ' ';
    format_more();
    ESP_LOGE(TAG, "previous boot crashed after %lu s: %s",
             (unsigned long)(C.up_ms / 1000), C.reason);
    ESP_LOGE(TAG, "pc 0x%08lx excvaddr 0x%08lx, running: %s / %s",
             (unsigned long)C.pc, (unsigned long)C.excvaddr, C.task[0], C.task[1]);
    if (n) ESP_LOGE(TAG, "backtrace:%s", bt);
    if (C.wdt[0]) ESP_LOGE(TAG, "watchdog: %s", C.wdt);
    if (more[0]) ESP_LOGE(TAG, "%s", more);
    C.snap_s = 0;                 /* снимок прошлой загрузки отдан; новый — через 10 с */
    /* сообщено — при следующем сбросе без паники не повторять */
    C.magic = MAGIC + 1;
    C.wdt[0] = 0;
    return 1;
}
