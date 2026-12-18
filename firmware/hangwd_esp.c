/* Сторож зависаний на плате: задача, сводка в NVS, мягкий перезапуск. См. hangwd.h. */
#include "hangwd.h"
#include "crashlog.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_private/freertos_debug.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

static const char *TAG = "hangwd";

#define NS        "health"        /* тот же раздел NVS, что у счётчика падений: его чистит crash_clear */
#define BOOT_S    180             /* до srv_run: сеть до 30 с, сброс привода до 31 с, карта, винт из папки */
#define DIAG_MAX  1000
#define SCAN_WORDS 256            /* сколько слов стека подвисшей задачи просматривать */
#define SCAN_ADDRS 10

volatile uint32_t hangwd_beats[HW_N];

static portMUX_TYPE mx = portMUX_INITIALIZER_UNLOCKED;
static uint32_t busy_until;       /* мс, предельный срок самой долгой из законных операций */
static int      busy_depth;

static char     req[56];
static volatile uint8_t  in_req;
static volatile uint32_t req_ms;

static struct { const char *name; SemaphoreHandle_t m; } lk[6];
static int nlk;

static TaskHandle_t wd_task;
static volatile int fired;
static volatile int boot_done;
static volatile const char *stuck_name;     /* замок, на котором кто-то ждёт дольше предела */

static char     hang_info[DIAG_MAX + 1];
static uint32_t recoveries;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* ------------------------------------------------------------ состояние */

void hangwd_busy(uint32_t max_s)
{
    uint32_t until = now_ms() + max_s * 1000u;
    portENTER_CRITICAL(&mx);
    if (!busy_depth || (int32_t)(until - busy_until) > 0) busy_until = until;
    busy_depth++;
    portEXIT_CRITICAL(&mx);
}

void hangwd_idle(void)
{
    portENTER_CRITICAL(&mx);
    if (busy_depth > 0) busy_depth--;
    portEXIT_CRITICAL(&mx);
}

static int busy_now(uint32_t t)
{
    int d;
    uint32_t u;
    portENTER_CRITICAL(&mx);
    d = busy_depth; u = busy_until;
    portEXIT_CRITICAL(&mx);
    return hw_busy_active(d > 0, u, t);
}

void hangwd_in_request(int on)
{
    in_req = (uint8_t)on;
    if (on) { req_ms = now_ms(); req[0] = 0; }
    else if (now_ms() - req_ms > 1000)      /* 18.12.2026: под нагрузкой ответы шли минутами; кто держит однопоточный сервер */
        ESP_LOGW(TAG, "slow request %u ms [%s]", (unsigned)(now_ms() - req_ms), req);
}

void hangwd_note(const char *what, int a, int b)
{
    ESP_LOGW(TAG, "net: %s %d %d [%s]", what, a, b, req);
}

void hangwd_request(const char *method, const char *path)
{
    snprintf(req, sizeof req, "%.7s %.46s", method ? method : "", path ? path : "");
}

void hangwd_lock_register(const char *name, void *mutex)
{
    int i;
    for (i = 0; i < nlk; i++) if (lk[i].m == mutex) return;
    if (nlk < (int)(sizeof lk / sizeof lk[0])) { lk[nlk].name = name; lk[nlk].m = mutex; nlk++; }
}

/* ------------------------------------------------------------ сводка */

static char   diag[DIAG_MAX + 1];
static size_t dn;

static void dput(const char *fmt, ...)
{
    va_list ap;
    int k;
    if (dn >= DIAG_MAX) return;
    va_start(ap, fmt);
    k = vsnprintf(diag + dn, DIAG_MAX + 1 - dn, fmt, ap);
    va_end(ap);
    if (k > 0) dn += (size_t)k < DIAG_MAX + 1 - dn ? (size_t)k : DIAG_MAX - dn;
}

/* Что лежит в стеке вставшей задачи и похоже на адрес возврата. Это не обратная
 * трасса, а выборка слов стека (шум неизбежен: в стеке остаются и прежние
 * вызовы): ближние к вершине идут первыми, адрес — для
 * xtensa-esp32s3-elf-addr2line -e build-rev5/combolite.elf. Работающую в этот
 * миг на другом ядре задачу не читаем: вершина её стека устарела. */
static void scan_stack(TaskHandle_t t, const char *name)
{
    TaskSnapshot_t s;
    const uint32_t *p, *end;
    int n = 0;

    if (!t || eTaskGetState(t) == eRunning) return;
    vTaskGetSnapshot(t, &s);
    p = (const uint32_t *)s.pxTopOfStack;
    end = (const uint32_t *)s.pxEndOfStack;
    if (!p || !end || end <= p) return;
    if ((size_t)(end - p) > SCAN_WORDS) end = p + SCAN_WORDS;
    dput(" %s@", name);
    for (; p < end && n < SCAN_ADDRS; p++) {
        uint32_t v = *p, pc;
        if (v < 0x40000000u) continue;          /* данные, малые числа: не адрес возврата */
        pc = (v & 0x3fffffffu) | 0x40000000u;   /* старшие два разряда — окно вызова */
        if (!((pc >= 0x42000000u && pc < 0x44000000u) || (pc >= 0x40370000u && pc < 0x403e0000u))) continue;
        dput("%s%08x", n ? "," : "", (unsigned)pc);
        n++;
    }
}

static char state_ch(eTaskState s)
{
    switch (s) {
    case eRunning: return 'X';
    case eReady: return 'R';
    case eBlocked: return 'B';
    case eSuspended: return 'S';
    default: return 'D';
    }
}

static void collect(const char *what, int src)
{
    TaskHandle_t scan[4];
    const char *scan_n[4];
    int ns = 0, i;
    UBaseType_t nt = uxTaskGetNumberOfTasks(), k;
    TaskStatus_t *st = malloc((nt + 4) * sizeof *st);

    dn = 0;
    dput("%s up=%us", what, (unsigned)(esp_timer_get_time() / 1000000));
    if (in_req) dput(" req=[%s] %us", req, (unsigned)((now_ms() - req_ms) / 1000));
    else dput(" no request");
    for (i = 0; i < nlk; i++) {
        TaskHandle_t h = xSemaphoreGetMutexHolder(lk[i].m);
        dput(" %s=%s", lk[i].name, h ? pcTaskGetName(h) : "-");
        if (h && ns < 4) {
            int j, dup = 0;
            for (j = 0; j < ns; j++) dup |= scan[j] == h;
            if (!dup) { scan[ns] = h; scan_n[ns] = pcTaskGetName(h); ns++; }
        }
    }
    if (src >= 0 && ns < 4) {
        TaskHandle_t h = xTaskGetHandle(src == HW_SERVE ? "main" : hw_name[src]);
        int j, dup = 0;
        for (j = 0; j < ns; j++) dup |= scan[j] == h;
        if (h && !dup) { scan[ns] = h; scan_n[ns] = pcTaskGetName(h); ns++; }
    }
    if (st) {
        nt = uxTaskGetSystemState(st, nt + 4, NULL);
        dput(" |");
        for (k = 0; k < nt; k++)
            dput(" %s:%c%u/%u", st[k].pcTaskName, state_ch(st[k].eCurrentState),
                 (unsigned)st[k].uxCurrentPriority, (unsigned)st[k].usStackHighWaterMark);
        free(st);
    }
    dput(" |");
    for (i = 0; i < ns; i++) scan_stack(scan[i], scan_n[i]);
}

static void nvs_save(void)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, "hang", hang_info);
    nvs_set_u32(h, "rec", recoveries);
    nvs_set_u8(h, "hf", 1);
    nvs_commit(h);
    nvs_close(h);
}

/* Записать и перезапустить. Если esp_restart сам завис (его обработчики берут замки),
 * TWDT: задача сторожа перестаёт отмечаться (fired), и через 10 с паника
 * перезагрузит плату. */
static void fire(const char *what, int src, unsigned quiet_s)
{
    char mark[48];

    if (fired) return;
    fired = 1;
    collect(what, src);
    memcpy(hang_info, diag, dn + 1);
    recoveries++;
    nvs_save();
    snprintf(mark, sizeof mark, "watchdog_http: %.20s %us", what, quiet_s);
    crashlog_mark(mark);
    ESP_LOGE(TAG, "%s", diag);
    ESP_LOGE(TAG, "hang detected, restarting");
    vTaskDelay(pdMS_TO_TICKS(300));            /* журнал и NVS уходят до сброса */
    esp_restart();
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}

void hangwd_lock_stuck(const char *name)
{
    if (busy_now(now_ms())) return;             /* законная долгая операция: ждём дальше */
    if (!wd_task) {                             /* сторожа нет: хотя бы перезапуск */
        fire(name, -1, HANGWD_LOCK_MS / 1000);
        return;
    }
    stuck_name = name;
    vTaskDelay(pdMS_TO_TICKS(20000));           /* сторож перезапустит; не успел — ждём замок ещё круг */
}

/* ------------------------------------------------------------ задача */

static void wd_loop(void *arg)
{
    hw_state_t w;
    (void)arg;
    memset(&w, 0, sizeof w);
    esp_task_wdt_add(NULL);
    for (;;) {
        uint32_t t, quiet = 0, b[HW_N];
        int i, r;

        vTaskDelay(pdMS_TO_TICKS(1000));
        if (!fired) esp_task_wdt_reset();
        t = now_ms();
        if (stuck_name) {
            char what[32];
            snprintf(what, sizeof what, "lock %s", (const char *)stuck_name);
            fire(what, HW_SERVE, HANGWD_LOCK_MS / 1000);
        }
        /* app_main ушла по return (нет SPI, нет точки настройки) или застряла в загрузке:
         * сервера нет и не будет, а ESP жива -- та же недопустимая подвисшая плата */
        if (!boot_done && !busy_now(t)) fire("boot", -1, BOOT_S);
        for (i = 0; i < HW_N; i++) b[i] = hangwd_beats[i];
        r = hw_check(&w, b, t, busy_now(t), &quiet);
        if (r >= 0) fire(hw_name[r], r, quiet / 1000);
    }
}

void hangwd_ready(void)
{
    boot_done = 1;
    hangwd_idle();
}

void hangwd_start(void)
{
    if (wd_task) return;
    hangwd_busy(BOOT_S);                         /* до srv_run: main_esp.c снимает hangwd_idle() */
    xTaskCreate(wd_loop, "hangwd", 4096, NULL, 6, &wd_task);
}

/* ------------------------------------------------------------ NVS и /api/info */

void hangwd_boot(const char *kind, const char *why)
{
    nvs_handle_t h;
    uint8_t hf = 0;
    size_t len = sizeof hang_info;

    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_get_u32(h, "rec", &recoveries);
    if (nvs_get_str(h, "hang", hang_info, &len) != ESP_OK) hang_info[0] = 0;
    nvs_get_u8(h, "hf", &hf);
    if (hf) nvs_erase_key(h, "hf");
    else if (kind) {
        /* перезагрузка по сторожу задач или прерываний: сводки сторож зависаний не писал */
        recoveries++;
        snprintf(hang_info, sizeof hang_info, "%s: %s", kind, why ? why : "");
        nvs_set_u32(h, "rec", recoveries);
        nvs_set_str(h, "hang", hang_info);
    }
    nvs_commit(h);
    nvs_close(h);
}

void hangwd_clear(void) { recoveries = 0; hang_info[0] = 0; }

int hangwd_info(char *out, size_t max)
{
    char safe[DIAG_MAX + 1];
    size_t i;
    for (i = 0; hang_info[i] && i < DIAG_MAX; i++) {
        char c = hang_info[i];
        safe[i] = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  strchr(" _:/.,=@|#()[]-", c) ? c : '_';
    }
    safe[i] = 0;
    return snprintf(out, max, "\"recoveries\":%lu,\"hang_info\":\"%s\",",
                    (unsigned long)recoveries, safe);
}
