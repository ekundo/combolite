/* Обновление из сети. Пояснения — в update.h. */
#include "srvwd.h"
#include "sdkconfig.h"

#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "hangwd.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/sha256.h"

#include "fpga.h"
#include "manifest.h"
#include "ota.h"
#include "pubkey.h"
#include "sha256.h"
#include "update.h"

static const char *TAG = "combo-upd";

/* Откуда читаем манифест. Стабильная ссылка в ветке, а не релиз: релиз
   заводится ради образов, а текстовый файл незачем перевыпускать.

   У rev4 СВОЙ МАНИФЕСТ. Прошивка ESP32-S3 на ESP32 не встанет, и наоборот, а
   общий манифест с одной строкой app= отдал бы плате чужую сборку: её
   отвергла бы лишь проверка образа в конце заливки, когда морда уже стёрта и
   переписана. Отдельный файл — и в нём же образ ПЛИС, которого у rev2 нет. */
#define MANIFEST_BASE "https://raw.githubusercontent.com/ekundo/combolite-firmware/main/"
#if CONFIG_COMBO_REV5
/* rev5 — свой манифест (16.12.2026). Раньше на rev5 стоял manifest-rev4.txt, и
 * установка по этой ссылке залила бы на плату прошивку и образ ПЛИС rev4; не
 * доходило до этого лишь потому, что проверке не хватало кучи под TLS. Пока
 * в раздаче нет manifest-rev5.txt, проверка отвечает ошибкой, и это верно. */
#define MANIFEST_URL MANIFEST_BASE "manifest-rev5.txt"
#elif CONFIG_IDF_TARGET_ESP32S3
#define MANIFEST_URL MANIFEST_BASE "manifest-rev4.txt"
#else
#define MANIFEST_URL MANIFEST_BASE "manifest.txt"
#endif

#define CHECK_EVERY_S  (24 * 60 * 60)
/* Первая проверка — через 5 минут, а не через минуту (17.11.2026): в первые
 * минуты после старта поднимаются винт с карты, проигрыватель PCM и морда в
 * браузере, а TLS поверх них опускал минимум кучи до 72 байт (плата №1,
 * «Вектор» в загрузчике, без нагрузки по сети). */
#define FIRST_AFTER_S  (5 * 60)
/* Не начали (играет PCM, мало кучи, нет стека) — снова через 10 минут. */
#define RETRY_S        (10 * 60)
#define MANIFEST_MAX   2048

/* ЗАПАС КУЧИ ПОД TLS (17.11.2026). Проверка манифеста по HTTPS опускала
 * свободную кучу до 16 и 72 байт, а когда куча кончается, у платы отваливается
 * всё сразу: сеть, копировщик PCM, звук. Теперь проверка сперва смотрит на
 * запас и при нехватке не начинается вовсе.
 *
 * Пик рукопожатия с raw.githubusercontent.com — оценка по коду ESP-IDF 5.3 и
 * по рукопожатию openssl (17.11.2026: TLS 1.2, ECDHE-RSA, цепочка из трёх
 * сертификатов RSA, сообщение Certificate 4146 байт одной записью): запись
 * Certificate в приёмном буфере mbedtls (динамические буферы) 4,2 КБ,
 * разобранная цепочка с копиями DER ~7,7 КБ, esp_tls_t с контекстами mbedtls
 * ~4 КБ, состояние рукопожатия ~2,5 КБ, проверка подписей RSA с корнем из
 * набора ~2,5 КБ, буферы esp_http_client 2 КБ, сегменты в буферах Wi-Fi до
 * 1,6 КБ — около 25 КБ. Сверх пика оставляем HEAP_KEEP остальным задачам.
 * Сколько заняла проверка на деле, печатается в журнал строкой «TLS took». */
#define TLS_PEAK      (25 * 1024)
#define HEAP_KEEP     (10 * 1024)
#define CHECK_BIG     (8 * 1024)        /* самый большой кусок: запись 4,2 КБ */
/* Установка: образы приходят записями TLS по 16 КБ, а приёмный буфер mbedtls
 * берётся одним куском под всю запись; сверху — кусок 2 КБ и буферы клиента
 * по 2 КБ (перенаправления, см. stream_in). */
#define APPLY_BIG     (18 * 1024)
#define APPLY_MORE    (8 * 1024)
/* Стеки задач проверки и установки: внутренняя память, и на rev5 они единственное, что TLS берёт оттуда. Проверка по
 * расписанию шла на 6 КБ, а по запросу на 8 КБ (с 8 КБ у main рукопожатие mbedtls падало, 16.12.2026): через 5 минут
 * после загрузки плата падала в IDLE1 и esp_timer при очистке задачи update (аудит 18.12.2026). Стек выбран один. */
#ifdef CONFIG_COMBO_REV5
#define INT_KEEP      (12 * 1024)       /* внутренней кучи свободно после создания задачи */
#define INT_BIG       (4 * 1024)        /* и самый большой её кусок */
#endif
#define CHECK_STACK   8192
#define APPLY_STACK   10240

static update_state_t state;

static void say_error(const char *why)
{
    snprintf(state.error, sizeof state.error, "%s", why);
    state.checked = 1;
    state.available = state.app = state.fpga = 0;
    ESP_LOGW(TAG, "update check failed: %s", why);
}

/* Открыть и дойти до тела, следуя за перенаправлениями.
 *
 * esp_http_client идёт за ними САМ только в esp_http_client_perform, который
 * читает ответ целиком в память. Нам нужен поток — мегабайт в память не
 * положить, — а в ручном режиме open/fetch_headers перенаправление приходится
 * доводить руками. GitHub без этого не отдаёт ничего: ссылка на образ в релизе
 * всегда уводит на objects.githubusercontent.com.
 *
 * Стоило это одного разбирательства: скачивание падало за четыре секунды, в
 * журнале ни одной ошибки, а причина была в честном ответе 302, который код
 * считал отказом. Возвращает 0, когда добрались до 200. */
static int open_following(esp_http_client_handle_t c)
{
    int hop;

    for (hop = 0; hop < 5; hop++) {
        int code;

        if (esp_http_client_open(c, 0) != ESP_OK) return -1;
        esp_http_client_fetch_headers(c);
        code = esp_http_client_get_status_code(c);

        ESP_LOGI(TAG, "hop %d: status %d", hop, code);
        if (code == 200) return 0;
        if (code != 301 && code != 302 && code != 303 &&
            code != 307 && code != 308)
            return code == 404 ? -2 : -1;

        /* set_redirection берёт Location из последнего ответа; соединение перед
           этим надо закрыть, иначе следующий open откроет его поверх старого. */
        esp_http_client_close(c);
        if (esp_http_client_set_redirection(c) != ESP_OK) return -1;
    }
    return -1;
}

/* Скачать в память. Возвращает длину или отрицательное.
 *
 * Сертификат ПРОВЕРЯЕТСЯ — набором корневых из ESP-IDF. Сперва я собирался его
 * пропустить, рассудив, что доверие всё равно даёт подпись, а набор со
 * временем протухает. Оказалось, что пропустить проверку в esp_http_client
 * нечем: он принимает либо свой сертификат, либо набор, либо общее хранилище,
 * а без всякого отвечает «No server verification option set» и связь не
 * открывает — проверено на плате.
 *
 * Возражение про протухание при этом снялось само: если набор устареет,
 * перестанет работать только САМОПРОВЕРКА обновлений, а плата продолжит
 * работать, и обновить её по-прежнему можно через combo.py. Кирпичом она не
 * станет — а именно этого я и опасался.
 *
 * Подпись остаётся вторым рубежом и главным: она отвечает за то, ЧТО именно
 * приехало, а сертификат — только за то, с кем мы говорили.
 *
 * Ограничение по длине обязательно: на том конце может оказаться что угодно,
 * включая бесконечный поток.
 *
 * *out — из кучи и после рукопожатия: на пике TLS его ещё нет. Освобождает
 * вызывающий. */
static int fetch(const char *url, char **out, size_t max)
{
    esp_http_client_config_t cfg = { 0 };
    esp_http_client_handle_t c;
    int got = 0, n;

    *out = 0;
    cfg.url = url;
    cfg.timeout_ms = 15000;
    /* Буферы по 1 КБ, а не по 2 (17.11.2026), — 2 КБ на пике TLS. Большие
       нужны образам в релизе (stream_in): там строка запроса после
       перенаправления под тысячу знаков. Манифест лежит в ветке и отдаётся
       без перенаправления, а заголовки ответа клиент разбирает кусками. */
    cfg.buffer_size = 1024;
    cfg.buffer_size_tx = 1024;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    /* GitHub уводит на другой хост, за файлом надо идти следом. */
    cfg.disable_auto_redirect = false;
    cfg.max_redirection_count = 5;

    c = esp_http_client_init(&cfg);
    if (!c) return -1;
    {
        int rc = open_following(c);
        if (rc < 0) { esp_http_client_cleanup(c); return rc; }
    }
    if (!(*out = malloc(max))) { esp_http_client_cleanup(c); return -1; }
    while ((size_t)got < max) {
        n = esp_http_client_read(c, *out + got, (int)(max - (size_t)got));
        if (n <= 0) break;
        srvwd_beat();           /* скачивание идёт в задаче сервера: он не завис, srvwd.h */
        got += n;
    }
    esp_http_client_cleanup(c);
    return got;
}

/* Проверить подпись манифеста нашим открытым ключом. 0 — сошлась. */
static int signature_ok(const char *text, const manifest_t *m)
{
    mbedtls_ecdsa_context ctx;
    uint8_t hash[32];
    int rc;

    mbedtls_ecdsa_init(&ctx);

    /* Ключ — точка кривой в несжатом виде, прямо из pubkey.h: возиться на
       плате с разбором PEM ради шестидесяти пяти байт незачем. */
    rc = mbedtls_ecp_group_load(&ctx.MBEDTLS_PRIVATE(grp), MBEDTLS_ECP_DP_SECP256R1);
    if (rc == 0)
        rc = mbedtls_ecp_point_read_binary(&ctx.MBEDTLS_PRIVATE(grp),
                                           &ctx.MBEDTLS_PRIVATE(Q),
                                           COMBO_PUBKEY, sizeof COMBO_PUBKEY);
    if (rc == 0) {
        /* Хешируем ровно то, что подписано: от начала манифеста до строки
           «sig=». Границу посчитал разбор — см. manifest.c, там же объяснено,
           почему её нельзя считать на этой стороне. */
        combo_sha256(text, m->signed_len, hash);
        rc = mbedtls_ecdsa_read_signature(&ctx, hash, sizeof hash,
                                          m->sig, m->sig_len);
    }

    mbedtls_ecdsa_free(&ctx);
    return rc == 0 ? 0 : -1;
}

/* Прочитать манифест и разобрать его. 0 — годен, поля в *m (копии: текст
 * после разбора не нужен). Подпись проверяется после закрытия TLS, и её
 * числа не ложатся на пик рукопожатия. */
static int read_manifest(manifest_t *m)
{
    char *buf;
    int n = fetch(MANIFEST_URL, &buf, MANIFEST_MAX), rc = -1;

    if (n == -2) say_error("manifest not published yet");
    else if (n <= 0) say_error("cannot reach the manifest");
    else if ((size_t)n >= MANIFEST_MAX) say_error("manifest too large");
    else if (manifest_parse(buf, (size_t)n, m) < 0) say_error(manifest_error());
    else if (signature_ok(buf, m) < 0) say_error("manifest signature does not match");
    else rc = 0;
    free(buf);
    return rc;
}

/* Образ ПЛИС из манифеста не тот, что прошит. Не знаем, что прошито, —
   тоже «не тот»: лишний раз предложить безвредно, промолчать — нет. */
static int fpga_differs(const man_part_t *p)
{
    uint8_t sha[32];
    return fpga_flashed(sha) < 0 || memcmp(sha, p->sha, sizeof sha) != 0;
}

static int update_check_in(void)
{
    manifest_t m;
    const esp_app_desc_t *me = esp_app_get_description();

    if (read_manifest(&m) < 0) return -1;

    state.error[0] = '\0';
    state.checked = 1;
    snprintf(state.version, sizeof state.version, "%s", m.version);
    state.app  = manifest_differs(&m, me ? me->version : "");
    {
        const man_part_t *fp = manifest_fpga(&m, fpga_chip_id());
        state.fpga = fp->have && fpga_can_flash() && fpga_differs(fp);
    }
    state.available = state.app || state.fpga;
    ESP_LOGI(TAG, "manifest says %s, we run %s%s%s", m.version,
             me ? me->version : "?", state.app ? " — firmware update available" : "",
             state.fpga ? " — FPGA update available" : "");
    return 0;
}

/* Одна проверка или установка за раз: их зовут и таймер, и морда. */
static SemaphoreHandle_t busy;

/* Какую кучу мерить: ВНУТРЕННЮЮ. На rev5 рядом с ней 2 МБ PSRAM, и общий
 * счёт (MALLOC_CAP_8BIT) пропускал бы проверку всегда, а mbedtls берёт память
 * только внутри (MBEDTLS_INTERNAL_MEM_ALLOC), как и буферы Wi-Fi и стек задачи.
 * На rev4 без PSRAM это та же куча, что и прежде. */
#ifdef CONFIG_COMBO_REV5
#define TLS_CAPS (MALLOC_CAP_8BIT)      /* rev5: mbedtls в PSRAM (CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC), внутренней кучи под TLS не нужно */
#else
#define TLS_CAPS (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
#endif

/* Хватит ли кучи. Нет — 0 и причина в why. */
static int heap_ok(size_t need_free, size_t need_big, char *why, size_t max)
{
    size_t fr = heap_caps_get_free_size(TLS_CAPS);
    size_t big = heap_caps_get_largest_free_block(TLS_CAPS);

#ifdef CONFIG_COMBO_REV5
    /* TLS_CAPS на rev5 включает PSRAM, и счёт выше проходит всегда. Внутри остаются стек задачи (он уже выделен),
     * сокеты и буферы lwIP/Wi-Fi: без запаса внутренней кучи рукопожатие отнимало бы её у сети и звука
     * (16.12.2026: iheap_min 3187). */
    {
        size_t ifr = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        size_t ibig = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (ifr < INT_KEEP || ibig < INT_BIG) {
            snprintf(why, max, "not enough internal memory for TLS: %u free, largest %u (needs %u and %u)",
                     (unsigned)ifr, (unsigned)ibig, (unsigned)INT_KEEP, (unsigned)INT_BIG);
            return 0;
        }
    }
#endif
    if (fr >= need_free && big >= need_big) return 1;
    snprintf(why, max, "not enough memory for TLS: %u free, largest %u "
             "(needs %u and %u)", (unsigned)fr, (unsigned)big,
             (unsigned)need_free, (unsigned)need_big);
    return 0;
}

/* Сделать fn под замком и с замером кучи. -2 — не начинали: занято или мало
 * памяти; tell — сказать об этом в state.error (вызов из морды). Прежний
 * итог проверки при этом не стирается. */
static int guarded(int (*fn)(void), size_t need_free, size_t need_big, int tell)
{
    char why[sizeof state.error];
    size_t before, low;
    int r;

    if (!busy || xSemaphoreTake(busy, 0) != pdTRUE) {
        if (tell) snprintf(state.error, sizeof state.error, "an update check is already running");
        return -2;
    }
    if (!heap_ok(need_free, need_big, why, sizeof why)) {
        xSemaphoreGive(busy);
        ESP_LOGW(TAG, "update postponed: %s", why);
        if (tell) snprintf(state.error, sizeof state.error, "%s", why);
        return -2;
    }
    before = heap_caps_get_free_size(TLS_CAPS);
    /* Местный минимум — сколько кучи заняла сама проверка. Замер просит у
     * кучи пару слов, а запас только что проверен. */
    heap_caps_monitor_local_minimum_free_size_start();
    r = fn();
    low = heap_caps_get_minimum_free_size(TLS_CAPS);
    heap_caps_monitor_local_minimum_free_size_stop();
    ESP_LOGI(TAG, "TLS took %u of heap: %u free before, %u at worst",
             (unsigned)(before > low ? before - low : 0), (unsigned)before,
             (unsigned)low);
    /* запас стека задачи, в которой шла проверка: по нему видно, хватает ли CHECK_STACK */
    ESP_LOGI(TAG, "stack of %s: %u bytes never used", pcTaskGetName(NULL),
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    xSemaphoreGive(busy);
    return r;
}

/* ПРОВЕРКА И УСТАНОВКА ПО ЗАПРОСУ ИДУТ В СВОЕЙ ЗАДАЧЕ (16.12.2026). Их зовёт
 * обработчик HTTP в задаче main (стек 8 КБ, из них часть занята самим
 * обработчиком), и рукопожатие mbedtls с цепочкой сертификатов GitHub
 * переполняло стек: `combo.py update --check` на rev5 ронял плату
 * (vApplicationStackOverflowHook, задача main). По расписанию проверка уже
 * шла в отдельной задаче; до этого дня на rev5 её просто не доходило до TLS
 * (не хватало кучи). Вызывающий ждёт конца, как и раньше. */
typedef struct {
    int (*fn)(void);
    size_t need_free, need_big;
    int r;
    SemaphoreHandle_t done;
} job_t;

static void job_task(void *arg)
{
    job_t *j = arg;
    j->r = guarded(j->fn, j->need_free, j->need_big, 1);
    xSemaphoreGive(j->done);
    vTaskDelete(NULL);
}

static int on_own_stack(int (*fn)(void), size_t need_free, size_t need_big, uint32_t stack)
{
    /* стек задачи берётся из той же внутренней кучи, и guarded меряет её уже
     * после создания задачи (как и у проверки по расписанию): запас сверх пика
     * TLS уменьшается на стек, требование остаётся прежним */
    job_t j = { fn, need_free, need_big, -1, xSemaphoreCreateBinary() };
    int r;

    if (!j.done) return -1;
    if (xTaskCreate(job_task, "updjob", stack, &j, 3, NULL) != pdPASS) {
        snprintf(state.error, sizeof state.error, "no memory for the update task");
        vSemaphoreDelete(j.done);
        return -1;
    }
    /* Ждём без предела: задача берёт стек вызывающего (j), бросить её нельзя. Зависание
     * здесь ловит сторож (hangwd.h): срок законной работы -- 20 минут (проверка
     * манифеста, скачивание образа через TLS). */
    hangwd_busy(1200);
    /* Запасной сторож сервера (srvwd, 90 с) о hangwd_busy не знает, а отметки из
     * задачи updjob он не принимает (srvwd_beat считает только задачу сервера):
     * скачивание образов по TLS, стирание www и запись ПЛИС дольше 90 с
     * перезагрузили бы плату на середине. Снимаем его на время работы; первая же
     * отметка сервера после возврата взведёт снова. Завис updjob -- сработает
     * hangwd через 1200 с. */
    srvwd_disarm();
    xSemaphoreTake(j.done, portMAX_DELAY);
    hangwd_idle();
    vSemaphoreDelete(j.done);
    r = j.r;
    return r;
}

int update_check(void)
{
    return on_own_stack(update_check_in, TLS_PEAK + HEAP_KEEP, CHECK_BIG, CHECK_STACK) == 0 ? 0 : -1;
}

/* Куда класть пришедшее: раздел флеша или память под образ ПЛИС. */
typedef int (*sink_fn)(uint32_t off, const uint8_t *p, size_t n);

static int sink_ota(uint32_t off, const uint8_t *p, size_t n)
{
    (void)off;
    return ota_write(p, n);
}

/* fpga_part хочет заголовок целиком в первой части, а сеть отдаёт куски как
   придётся — первый может оказаться короче сорока байт. Заголовок копим
   здесь. */
static int sink_fpga(uint32_t off, const uint8_t *p, size_t n)
{
    static uint8_t hdr[FPGA_HDR];
    const char *msg = "";
    size_t k;

    if (off < FPGA_HDR) {
        k = FPGA_HDR - off < n ? FPGA_HDR - off : n;
        memcpy(hdr + off, p, k);
        p += k; n -= k; off += (uint32_t)k;
        if (off < FPGA_HDR) return 0;
        if (fpga_part(0, hdr, FPGA_HDR, &msg) != 0) goto refused;
    }
    if (n && fpga_part(off, p, n, &msg) != 0) goto refused;
    return 0;
refused:
    ESP_LOGW(TAG, "FPGA image refused: %s", msg);
    return -1;
}

/* Скачать один образ, сверяя размер и хеш с манифестом. 0 — пришёл весь и
   хеш тот. */
static int stream_in(const man_part_t *p, sink_fn sink, uint8_t *chunk)
{
    esp_http_client_config_t cfg = { 0 };
    esp_http_client_handle_t c;
    sha256_t sum;
    uint8_t hash[32];
    uint32_t got = 0;
    int ok = 1, n;

    cfg.url = p->url;
    cfg.timeout_ms = 20000;
    /* БУФЕРЫ БОЛЬШЕ УМОЛЧАНИЯ, и это не запас на всякий случай. GitHub
       отвечает на ссылку в релизе перенаправлением на objects.githubusercontent.com
       с подписанным адресом — он длиной под тысячу знаков. В умолчательные 512
       байт такой заголовок не влезает, и клиент отвечает «Out of buffer»
       ровно там, где по коду всё правильно. Проверено на плате: скачивание
       падало за четыре секунды без единой понятной строки в журнале. */
    cfg.buffer_size = 2048;
    cfg.buffer_size_tx = 2048;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.disable_auto_redirect = false;
    cfg.max_redirection_count = 5;

    c = esp_http_client_init(&cfg);
    if (!c) return -1;
    if (open_following(c) < 0) {
        ESP_LOGW(TAG, "cannot open %s", p->url);
        esp_http_client_cleanup(c);
        return -1;
    }

    combo_sha256_init(&sum);
    while (got < p->size) {
        n = esp_http_client_read(c, (char *)chunk, (int)(2048));
        if (n <= 0) break;
        srvwd_beat();
        if (got + (uint32_t)n > p->size) { ok = 0; break; }
        combo_sha256_update(&sum, chunk, (size_t)n);
        if (sink(got, chunk, (size_t)n) < 0) { ok = 0; break; }
        got += (uint32_t)n;
    }
    esp_http_client_cleanup(c);
    combo_sha256_final(&sum, hash);

    /* ХЕШ СВЕРЯЕТСЯ ДО ТОГО, как раздел объявляется годным. Он взят из
       манифеста, а тот подписан, — значит подмена образа по дороге ловится
       здесь, даже если подпись самого манифеста была настоящей. */
    if (got != p->size || memcmp(hash, p->sha, sizeof hash)) {
        ESP_LOGW(TAG, "got %u of %u bytes, hash %s", (unsigned)got,
                 (unsigned)p->size,
                 memcmp(hash, p->sha, sizeof hash) ? "differs" : "matches");
        ok = 0;
    }
    return ok ? 0 : -1;
}

/* Буфер — из кучи на время вызова (14.11.2026): статикой он держал
 * внутреннюю память всегда, а на rev4 её не хватало проигрывателю PCM. */
static int stream(const man_part_t *p, sink_fn sink)
{
    uint8_t *chunk = malloc(2048);
    int r;
    if (!chunk) return -1;
    r = stream_in(p, sink, chunk);
    free(chunk);
    return r;
}

/* Скачать один образ прямо в раздел, сверяя хеш. */
static int pull(const man_part_t *p, int what)
{
    int ok;

    if (ota_begin(what, p->size) < 0) {
        ESP_LOGW(TAG, "cannot open the partition: %s", ota_error());
        return -1;
    }
    ok = stream(p, sink_ota) == 0;
    if (ota_finish(ok) < 0) return -1;
    return ok ? 0 : -1;
}

static int update_apply_in(void)
{
    manifest_t m;
    const esp_app_desc_t *me = esp_app_get_description();
    int app, fp;
    const man_part_t *fpp;

    state.reboot = 0;
    if (read_manifest(&m) < 0) return -1;
    fpp = manifest_fpga(&m, fpga_chip_id());      /* HE или HC: образ по IDCODE кристалла на плате */
    fp  = fpp->have && fpga_can_flash() && fpga_differs(fpp);
    /* Прошивку ESP ставим, если она другая — или если ставить больше нечего:
       так было и до ПЛИС, «переставить ту же» иногда и нужно. */
    app = manifest_differs(&m, me ? me->version : "") || !fp;

    /* ОБРАЗ ПЛИС — ПЕРВЫМ, В ПАМЯТЬ. Его хеш сверяется до того, как что-то
       тронуто: оборвись скачивание — не останется ни новой прошивки ESP при
       старой ПЛИС, ни стёртого флеша ПЛИС. А прошивается ПЛИС последней: это
       самое долгое, и это перезагружает «Вектор». */
    if (fp && stream(fpp, sink_fpga) < 0) {
        /* Хеш не тот — выбросить: иначе /api/fpga/flash прошил бы его. */
        fpga_drop();
        say_error("FPGA image did not download");
        return -1;
    }

    /* СНАЧАЛА МОРДА, ПОТОМ ПРОШИВКА, и порядок тут не безразличен. Морда
       обновляется без перезагрузки, прошивка — с ней. Сделай наоборот, и между
       перезагрузкой и второй заливкой плата поработала бы с новой прошивкой и
       старой мордой; а так несовпадение живёт лишь до перезагрузки, которую
       человек делает сам. */
    if (app && m.www.have && pull(&m.www, OTA_WWW) < 0) {
        say_error("web files did not download");
        return -1;
    }
    if (app && pull(&m.app, OTA_APP) < 0) {
        say_error("firmware did not download");
        return -1;
    }
    state.reboot = app;

    /* ПЛИС: строку настроек кристалла не трогаем никогда (без SSPI_FORCE) —
       другая в образе значит другая сборка, и это решает человек, а не
       раздача. После прошивки ПЛИС грузится заново, «Вектор» вместе с ней;
       настройки платы board.c зальёт сам. */
    if (fp) {
        sspi_report rep;
        const char *msg = "";
        int rc = fpga_flash(SSPI_REFRESH, &rep, &msg);
        if (rc != SSPI_OK) {
            snprintf(state.error, sizeof state.error, "FPGA not flashed: %s%s", msg,
                     app ? "; the new firmware runs after a reboot" : "");
            state.checked = 1;
            ESP_LOGW(TAG, "%s", state.error);
            return -1;
        }
        state.fpga = 0;
    }
    if (app) state.app = 0;
    state.available = state.app || state.fpga;
    ESP_LOGW(TAG, "update installed%s%s", fp ? ": FPGA flashed" : "",
             app ? ", reboot to run the new firmware" : "");
    return 0;
}

int update_apply(void)
{
    return on_own_stack(update_apply_in, TLS_PEAK + HEAP_KEEP + APPLY_MORE, APPLY_BIG, APPLY_STACK) == 0 ? 0 : -1;
}

const update_state_t *update_now(void)
{
    return &state;
}

/* Проигрыватель PCM (rev4 — pcm4.c, rev5 — hdd_esp.c); где его нет —
 * никогда не занят. Пока он звучит, TLS проверки отнял бы память у ячеек и
 * источника. */
__attribute__((weak)) int pcm4_busy(void) { return 0; }

/* ПРОВЕРКА ПО РАСПИСАНИЮ — ЗАДАЧЕЙ НА РАЗ (17.11.2026). Прежняя задача жила
 * всегда и почти всё время спала по суткам, держа в куче 6 КБ стека. Теперь
 * таймер заводит задачу, она проверяет и уходит, стек возвращается в кучу. */
static esp_timer_handle_t timer;
static volatile int task_alive;

static void again_in(unsigned secs)
{
    esp_timer_stop(timer);
    esp_timer_start_once(timer, (uint64_t)secs * 1000000u);
}

static void scheduled(void *arg)
{
    int r;

    (void)arg;
    r = pcm4_busy() ? -2 : guarded(update_check_in, TLS_PEAK + HEAP_KEEP, CHECK_BIG, 0);
    /* Не начинали — скоро снова; спросили (что бы ни узнали) — через сутки. */
    again_in(r == -2 ? RETRY_S : CHECK_EVERY_S);
    task_alive = 0;
    vTaskDelete(NULL);
}

static void on_timer(void *arg)
{
    (void)arg;
    if (task_alive) return;
    task_alive = 1;
    /* Само рукопожатие mbedtls с проверкой RSA берёт ~4,5 КБ стека, а с esp_http_client и журналом выше 6 КБ:
     * тот же стек, что у проверки по запросу (CHECK_STACK). */
    if (xTaskCreate(scheduled, "update", CHECK_STACK, NULL, 3, NULL) != pdPASS) {
        task_alive = 0;
        again_in(RETRY_S);
    }
}

void update_watch(void)
{
    const esp_timer_create_args_t a = { .callback = on_timer, .name = "update" };

    if (!busy) busy = xSemaphoreCreateMutex();
    if (!timer && esp_timer_create(&a, &timer) != ESP_OK) return;
    again_in(FIRST_AFTER_S);
}
