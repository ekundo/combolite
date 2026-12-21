/* Приём обновления. См. ota.h. */
#include "sdkconfig.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_attr.h"
#include "esp_partition.h"
#include "esp_spiffs.h"
#include "esp_timer.h"

#include "ota.h"
#include "http.h"
#include "crashlog.h"
#include "hangwd.h"

static const char *TAG = "ota";

/* ДОЛГИЕ ПРОВЕРКИ ОБРАЗА — НА ПРИОРИТЕТЕ ПРОСТОЯ (17.11.2026). OTA под игрой
 * с проигрывателем PCM кончилась сбросом по сторожу задач: esp_ota_end сверял
 * хеш 1,3 МБ прошивки (esp_image_verify: SHA по блокам прямо из флеша через
 * кэш, без отдачи ядра), и задача main 10 с не отпускала ядро 0 — IDLE0 не
 * отметился у сторожа. В загрузчике та же заливка целиком шла 9-10 с; под PCM
 * ядра и кэш делят pcm (5), hdd4 (4), cpy (3), и по одной выборке не понять,
 * медленно было или висло.
 *
 * Поэтому на время вызова задача опускается до приоритета простоя. IDLE того
 * же приоритета получает ядро по кванту (configUSE_TIME_SLICING 1 в
 * FreeRTOSConfig.h) и кормит сторожа из idle hook (idle_hook_cb в
 * task_wdt.c). Цена — до половины ядра: получив квант, простой спит в waiti
 * до следующего тика. Настоящее зависание сторож теперь не поймает, поэтому
 * свой таймер на SLOW_MAX_S: строка в журнал (кольцо пишется сразу и
 * переживает перезапуск — eslog.c), причина в crashlog (после старта видна в
 * /api/info) и перезапуск. Прошивка при этом прежняя: otadata переписывается
 * после проверки. Время каждого вызова — в журнал, чтобы на плате было видно,
 * сколько оно на деле.
 *
 * Проверка идёт дважды: esp_ota_set_boot_partition зовёт esp_image_verify
 * снова. Пути «объявить загрузочным без проверки» в ESP-IDF 5.3 нет
 * (esp_rewrite_ota_data — static), а писать otadata своим кодом — значит
 * повторять формат и состояние отката из IDF; вернуться к этому, если замер
 * покажет, что вторая проверка долгая. Прежний приоритет берётся uxTaskPriorityGet: он с
 * наследованием, но main и update зовут сюда, не держа мьютексов. */
#define SLOW_MAX_S 60

typedef struct {
    const char *what;
    UBaseType_t pri;
    int64_t t0;
} slow_t;

static esp_timer_handle_t slow_tmr;
static const char *slow_what;

static void slow_stuck(void *arg)
{
    static char why[48];
    (void)arg;
    ESP_LOGE(TAG, "%s stuck for %d s, restarting", slow_what, SLOW_MAX_S);
    snprintf(why, sizeof why, "ota: %s stuck %d s", slow_what, SLOW_MAX_S);
    crashlog_mark(why);
    esp_restart();
}

static void slow_begin(slow_t *s, const char *what)
{
    const esp_timer_create_args_t a = { .callback = slow_stuck, .name = "otaslow" };

    s->what = what;
    hangwd_busy(SLOW_MAX_S + 15);        /* пауза без обмена законна: сторож зависаний (hangwd.h) не считает */
    s->pri = uxTaskPriorityGet(NULL);
    slow_what = what;
    if (!slow_tmr && esp_timer_create(&a, &slow_tmr) != ESP_OK) slow_tmr = 0;
    if (!slow_tmr || esp_timer_start_once(slow_tmr, SLOW_MAX_S * 1000000ULL) != ESP_OK)
        ESP_LOGW(TAG, "%s: no stuck timer", what);
    s->t0 = esp_timer_get_time();
    vTaskPrioritySet(NULL, tskIDLE_PRIORITY);
}

static esp_err_t slow_end(slow_t *s, esp_err_t e)
{
    vTaskPrioritySet(NULL, s->pri);
    hangwd_idle();
    if (slow_tmr) esp_timer_stop(slow_tmr);
    ESP_LOGI(TAG, "%s: %lu ms, %s", s->what,
             (unsigned long)((esp_timer_get_time() - s->t0) / 1000), esp_err_to_name(e));
    return e;
}

void ota_www_tag(void)
{
    const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                        ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "www");
    uint8_t h[32];
    slow_t sl;
    int i;

    http_www_tag[0] = '\0';
    if (!part) return;
    /* 832 КБ тем же SHA из флеша, что и проверка прошивки: и после заливки
       морды под игрой, и при старте */
    slow_begin(&sl, "www hash");
    if (slow_end(&sl, esp_partition_get_sha256(part, h)) != ESP_OK) return;
    for (i = 0; i < 8; i++) {
        static const char hx[] = "0123456789abcdef";
        http_www_tag[2 * i]     = hx[h[i] >> 4];
        http_www_tag[2 * i + 1] = hx[h[i] & 15];
    }
    http_www_tag[16] = '\0';
}

static const char *TAG_ERR;          /* беда, о которой скажем наружу */
static esp_ota_handle_t app_h;       /* приём прошивки */
static const esp_partition_t *part;  /* куда пишем */
static size_t want, done;
static int kind = -1;

static int www_off;     /* раздел www отмонтирован ota_begin и ещё не возвращён */

/* Смонтировать www обратно. Звать в любом случае после ota_begin(OTA_WWW): при неудаче морда испорчена, но раздел
 * должен быть доступен, иначе и попытку повторить будет неоткуда. fail() тоже обязана вернуть его: отказ записи
 * (ota_write) сбрасывает kind, и ota_finish после этого уже не доходила до монтирования, морда исчезала до перезагрузки. */
static void www_mount(void)
{
    esp_vfs_spiffs_conf_t fs = { .base_path = "/www", .partition_label = "www",
                                 .max_files = 4, .format_if_mount_failed = false };
    if (!www_off) return;
    www_off = 0;
    esp_vfs_spiffs_register(&fs);
    ota_www_tag();              /* морда другая - и метка ETag другая */
}

static int fail(const char *why)
{
    TAG_ERR = why;
    if (kind == OTA_APP && app_h) { esp_ota_abort(app_h); app_h = 0; }
    kind = -1;
    www_mount();
    return -1;
}

int ota_begin(int what, size_t len)
{
    TAG_ERR = 0;
    if (kind >= 0) return fail("another update is already in progress");
    if (!len) return fail("empty body");

    if (what == OTA_APP) {
        part = esp_ota_get_next_update_partition(NULL);
        if (!part) return fail("no spare partition for firmware");
        if (len > part->size) return fail("firmware larger than the partition");
        if (esp_ota_begin(part, len, &app_h) != ESP_OK)
            return fail("cannot open the spare partition");
    } else {
        part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                        ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "www");
        if (!part) return fail("no www partition");
        if (len > part->size) return fail("image larger than the partition");
        /* Отмонтировать НАДО: SPIFFS держит свой кэш, и запись мимо него
           оставила бы файловую систему при старом представлении о диске.
           Морда на это время недоступна — она и лежит в этом разделе. */
        esp_vfs_spiffs_unregister("www");
        www_off = 1;
        if (esp_partition_erase_range(part, 0, part->size) != ESP_OK)
            return fail("cannot erase the www partition");
    }

    want = len;
    done = 0;
    kind = what;
    return 0;
}

int ota_write(const uint8_t *buf, size_t n)
{
    if (kind < 0) return -1;
    if (done + n > want) return fail("more data than promised");

    if (kind == OTA_APP) {
        if (esp_ota_write(app_h, buf, n) != ESP_OK) return fail("write failed");
    } else {
        if (esp_partition_write(part, done, buf, n) != ESP_OK)
            return fail("write failed");
    }
    done += n;
    return 0;
}

int ota_finish(int ok)
{
    int what = kind;

    if (what < 0) return -1;
    if (ok && done != want) ok = 0, TAG_ERR = "fewer bytes than promised";

    if (what == OTA_APP) {
        esp_err_t e = ESP_FAIL;
        slow_t sl;
        if (ok) {
            slow_begin(&sl, "image check");
            e = slow_end(&sl, esp_ota_end(app_h));
        }
        app_h = 0;
        kind = -1;
        if (!ok) { if (!TAG_ERR) TAG_ERR = "signature did not match"; return -1; }
        if (e != ESP_OK) return fail("the image did not pass its own checks");
        slow_begin(&sl, "boot switch");
        if (slow_end(&sl, esp_ota_set_boot_partition(part)) != ESP_OK)
            return fail("cannot switch to the new firmware");
        return 0;
    }

    kind = -1;
    www_mount();
    if (!ok) { if (!TAG_ERR) TAG_ERR = "signature did not match"; return -1; }
    return 0;
}

const char *ota_error(void)
{
    return TAG_ERR ? TAG_ERR : "no error";
}

const char *ota_version(void)
{
    const esp_app_desc_t *d = esp_app_get_description();
    return d ? d->version : "unknown";
}

const char *ota_running(void)
{
    const esp_partition_t *p = esp_ota_get_running_partition();
    return p ? p->label : "unknown";
}

void ota_mark_good(void)
{
    esp_ota_img_states_t st;
    const esp_partition_t *p = esp_ota_get_running_partition();

    if (!p || esp_ota_get_state_partition(p, &st) != ESP_OK) return;
    if (st != ESP_OTA_IMG_PENDING_VERIFY) return;   /* давно работает */
    esp_ota_mark_app_valid_cancel_rollback();
}

#define RESET_MARK 0x56454331u          /* «VEC1» */
static RTC_NOINIT_ATTR uint32_t reset_mark;

void ota_reboot_reset_machine(void)
{
    reset_mark = RESET_MARK;
    ota_reboot();
}

int ota_take_reset_mark(void)
{
    int r = esp_reset_reason() == ESP_RST_SW && reset_mark == RESET_MARK;
    reset_mark = 0;
    return r;
}

void ota_reboot(void)
{
    /* Полсекунды на то, чтобы ответ ушёл в сеть: он уже отдан ядру, но пакет
       ещё не подтверждён, а перезагрузка обрывает всё разом. */
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}
