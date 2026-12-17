/* Скачивание для моста Gopher на плате (fetch.h): esp_http_client в своей
 * задаче, байты — через StreamBuffer к задаче модема.
 *
 * Своя задача, а не вызовы из modem_poll: открытие связи (DNS, TLS) идёт
 * секундами и блокирует, а модем в это время должен отвечать «Вектору» и
 * слушать +++. Сертификат проверяется набором корневых ESP-IDF, как у
 * проверки обновлений (update.c, там же — почему без проверки нельзя).
 * За перенаправлениями идём сами: в потоковом режиме esp_http_client их не
 * доводит (update.c, open_following).
 *
 * Gemini (fetch_gemini) — в такой же задаче, ниже. */

#include "fetch.h"

#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/sha256.h"
#include "mbedtls/ssl.h"
#include "nvs.h"

static const char *TAG = "fetch";

/* Запас стека задачи в журнал (байт, ни разу не тронуто): по нему видно, хватает ли FETCH_STACK. */
#define LOG_STACK() ESP_LOGI(TAG, "stack: %u bytes never used", (unsigned)uxTaskGetStackHighWaterMark(NULL))

#define SB_SIZE 4096

static StreamBufferHandle_t sb;
static char           url_buf[512];
static volatile int   state;            /* 0 — нет, 1 — идёт, 2 — кончилось, 3 — не вышло */
static volatile int   stop;             /* прервать: задача выходит при первой возможности */
static volatile int   running;          /* задача ещё жива */
static volatile int   status;

static void push(const uint8_t *buf, int n);

static int open_following(esp_http_client_handle_t c)
{
    int hop;

    for (hop = 0; hop < 5; hop++) {
        int code;

        if (esp_http_client_open(c, 0) != ESP_OK) return 0;
        esp_http_client_fetch_headers(c);
        code = esp_http_client_get_status_code(c);
        if (code != 301 && code != 302 && code != 303 && code != 307 && code != 308) return code;
        esp_http_client_close(c);
        if (esp_http_client_set_redirection(c) != ESP_OK) return 0;
    }
    return 0;
}

static void fetch_task(void *arg)
{
    esp_http_client_config_t cfg = { 0 };
    esp_http_client_handle_t c;
    static uint8_t buf[512];
    long total = 0;
    int code, n;

    (void)arg;
    cfg.url = url_buf;
    cfg.timeout_ms = 15000;
    cfg.buffer_size = 2048;             /* перенаправления GitHub длинные (update.c) */
    cfg.buffer_size_tx = 2048;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.disable_auto_redirect = false;
    cfg.max_redirection_count = 5;
    c = esp_http_client_init(&cfg);
    code = c ? open_following(c) : 0;
    ESP_LOGI(TAG, "%s: %d", url_buf, code);
    if (code != 200) {
        status = code;
        state = 3;
    } else {
        for (;;) {
            if (stop) break;
            n = esp_http_client_read(c, (char *)buf, sizeof buf);
            if (n < 0) { status = 0; state = 3; break; }
            if (n == 0) { state = 2; break; }
            total += n;
            if (total > FETCH_MAX) { state = 2; break; }   /* дальше «Вектору» всё равно не уместить */
            push(buf, n);
        }
    }
    if (c) esp_http_client_cleanup(c);
    LOG_STACK();
    running = 0;
    vTaskDelete(0);
}

/* Отдать байты модему; он забирает — место освободится. */
static void push(const uint8_t *buf, int n)
{
    int off = 0;
    while (off < n && !stop)
        off += (int)xStreamBufferSend(sb, buf + off, (size_t)(n - off), pdMS_TO_TICKS(100));
}

/* ---------------------------------------------------------- Gemini
 * Своё TLS на mbedtls, без esp_tls: капсулы Gemini почти все с
 * самоподписанными сертификатами, и цепочку проверять не по чему. Вместо неё
 * — «доверие с первого раза» (TOFU, как у клиентов Gemini): SHA-256
 * сертификата хоста лежит в NVS (пространство gemtofu, ключ — от имени
 * хоста), другой — отказ до trust_new. Запрос уходит только после сверки. */
static char gem_host[64];
static int  gem_port, gem_trust;

static void tofu_key(const char *host, char key[16])
{
    uint64_t h = 0xcbf29ce484222325ull;             /* FNV-1a: ключ NVS — до 15 знаков */
    static const char hex[] = "0123456789abcdef";
    int i;

    for (; *host; host++) {
        char c = *host;
        if (c >= 'A' && c <= 'Z') c += 32;
        h = (h ^ (uint8_t)c) * 0x100000001b3ull;
    }
    key[0] = 'g';
    for (i = 1; i < 15; i++) { key[i] = hex[h & 15]; h >>= 4; }
    key[15] = 0;
}

/* 0 — пускать (свой или первый раз), -1 — сертификат сменился. */
static int tofu_check(const char *host, const uint8_t fp[32], int trust_new)
{
    nvs_handle_t h;
    uint8_t old[32];
    size_t n = sizeof old;
    char key[16];
    esp_err_t rc;

    tofu_key(host, key);
    if (nvs_open("gemtofu", NVS_READWRITE, &h) != ESP_OK) return 0;   /* без NVS — как в первый раз */
    rc = nvs_get_blob(h, key, old, &n);
    if (rc == ESP_OK && n == sizeof old && !memcmp(old, fp, sizeof old)) { nvs_close(h); return 0; }
    if (rc == ESP_OK && !trust_new) { nvs_close(h); return -1; }
    nvs_set_blob(h, key, fp, 32);
    nvs_commit(h);
    nvs_close(h);
    return 0;
}

static void gemini_task(void *arg)
{
    /* контексты — не на стеке: задача одна за раз, стек — 8 КБ */
    static mbedtls_net_context      net;
    static mbedtls_ssl_context      ssl;
    static mbedtls_ssl_config       conf;
    static mbedtls_ctr_drbg_context drbg;
    static mbedtls_entropy_context  ent;
    static uint8_t buf[512];
    const mbedtls_x509_crt *crt;
    uint8_t fp[32];
    char port_s[8];
    long total = 0;
    size_t off;
    int n;

    (void)arg;
    mbedtls_net_init(&net);
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_entropy_init(&ent);
    snprintf(port_s, sizeof port_s, "%d", gem_port);
    status = 0;
    state = 3;
    if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &ent, (const uint8_t *)"gemini", 6)) goto out;
    if (mbedtls_net_connect(&net, gem_host, port_s, MBEDTLS_NET_PROTO_TCP)) goto out;
    if (mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT)) goto out;
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);   /* проверка — отпечатком, ниже */
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ssl_conf_read_timeout(&conf, 15000);
    if (mbedtls_ssl_setup(&ssl, &conf) || mbedtls_ssl_set_hostname(&ssl, gem_host)) goto out;
    mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, 0, mbedtls_net_recv_timeout);
    while ((n = mbedtls_ssl_handshake(&ssl)) != 0)
        if ((n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE) || stop) goto out;
    crt = mbedtls_ssl_get_peer_cert(&ssl);
    if (!crt) goto out;
    mbedtls_sha256(crt->raw.p, crt->raw.len, fp, 0);
    if (tofu_check(gem_host, fp, gem_trust)) { status = FETCH_CERT; goto out; }
    strcat(url_buf, "\r\n");
    for (off = 0; off < strlen(url_buf); ) {
        n = mbedtls_ssl_write(&ssl, (const uint8_t *)url_buf + off, strlen(url_buf) - off);
        if (n > 0) off += (size_t)n;
        else if (n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE) goto out;
    }
    for (;;) {
        if (stop) break;
        n = mbedtls_ssl_read(&ssl, buf, sizeof buf);
        if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (n <= 0) break;              /* конец: close_notify, просто закрыли или оборвалось */
        total += n;
        push(buf, n);
        if (total > FETCH_MAX) break;
    }
    if (total > 0) state = 2;           /* сервер закрывает и без close_notify: ответ целый */
    mbedtls_ssl_close_notify(&ssl);
out:
    ESP_LOGI(TAG, "gemini %s: %ld bytes, state %d", url_buf, total, state);
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&ent);
    mbedtls_net_free(&net);
    LOG_STACK();
    running = 0;
    vTaskDelete(0);
}

/* Запас внутренней кучи под задачу (8 КБ стека) и TLS (~25 КБ на пике, оценка
 * — update.c) плюс 10 КБ остальным (17.11.2026, как rev4 9125b7a): без
 * проверки скачивание опускало бы кучу до нуля, а с ней отваливались бы сеть и
 * звук. Куча — ВНУТРЕННЯЯ: стек задачи и mbedtls берут только её, а общий счёт
 * на rev5 включает 2 МБ PSRAM. Здесь — для всех трёх: мост Gopher, Gemini и
 * TLS-туннель. */
#define FETCH_CAPS (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
#ifdef CONFIG_COMBO_REV5
/* 8 КБ, как у проверки обновлений: рукопожатие mbedtls с цепочкой из набора корневых берёт ~4,5 КБ (update.c), а с
 * esp_http_client или esp_tls и журналом выше 5,6 КБ. 16.12.2026 стек урезали до 5632, чтобы он нашёлся в дроблёной
 * внутренней куче; нехватка стека хуже отказа: переполнение портило соседний блок кучи (аудит падений 18.12.2026).
 * Нет куска в 8 КБ -- start() отказывает, и это видно в журнале. */
#define FETCH_STACK 8192
#define FETCH_NEED (FETCH_STACK + 10 * 1024)       /* rev5: mbedtls в PSRAM, внутри только стек задачи и сокеты */
#else
#define FETCH_STACK 8192
#define FETCH_NEED (8 * 1024 + 25 * 1024 + 10 * 1024)
#endif

/* Задача скачивания: одна за раз. */
static int start(TaskFunction_t fn, const char *url)
{
    if (running) return -1;
    if (heap_caps_get_free_size(FETCH_CAPS) < FETCH_NEED ||
        heap_caps_get_largest_free_block(FETCH_CAPS) < FETCH_STACK) {
        ESP_LOGW(TAG, "not enough memory for %s: %u free, largest %u", *url ? url : gem_host,
                 (unsigned)heap_caps_get_free_size(FETCH_CAPS),
                 (unsigned)heap_caps_get_largest_free_block(FETCH_CAPS));
        return -1;
    }
    if (!sb) sb = xStreamBufferCreate(SB_SIZE, 1);
    if (!sb) return -1;
    if (strlen(url) + 2 >= sizeof url_buf) return -1;
    xStreamBufferReset(sb);
    strcpy(url_buf, url);
    stop = 0;
    status = 0;
    state = 1;
    running = 1;
    /* TLS и разбор ответа берут стек: 8 КБ, как у задачи модема со списком BBS */
    if (xTaskCreate(fn, "fetch", FETCH_STACK, 0, 2, 0) != pdPASS) {
        ESP_LOGW(TAG, "fetch task: no %u-byte stack (largest internal block %u)", (unsigned)FETCH_STACK,
                 (unsigned)heap_caps_get_largest_free_block(FETCH_CAPS));
        running = 0;
        state = 0;
        return -1;
    }
    return 0;
}

int fetch_open(const char *url) { return start(fetch_task, url); }

/* ---------------------------------------------------------- TLS-туннель
 * Та же задача и тот же входной буфер, что у скачивания, плюс буфер к сети.
 * Сертификат — по набору корневых ESP-IDF, как у обновлений. Чтение ждёт
 * не дольше 20 мс: в той же задаче надо успевать отправлять. */
static StreamBufferHandle_t sb_out;

static void tls_task(void *arg)
{
    static mbedtls_net_context      net;
    static mbedtls_ssl_context      ssl;
    static mbedtls_ssl_config       conf;
    static mbedtls_ctr_drbg_context drbg;
    static mbedtls_entropy_context  ent;
    static uint8_t buf[512], out[256];
    char port_s[8];
    int n, why = 0;

    (void)arg;
    mbedtls_net_init(&net);
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_entropy_init(&ent);
    snprintf(port_s, sizeof port_s, "%d", gem_port);
    state = 3;
    if ((why = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &ent, (const uint8_t *)"tls", 3))) goto out;
    if ((why = mbedtls_net_connect(&net, gem_host, port_s, MBEDTLS_NET_PROTO_TCP))) goto out;
    if ((why = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                           MBEDTLS_SSL_PRESET_DEFAULT))) goto out;
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    if ((why = esp_crt_bundle_attach(&conf)) != ESP_OK) goto out;
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ssl_conf_read_timeout(&conf, 20);
    if ((why = mbedtls_ssl_setup(&ssl, &conf)) || (why = mbedtls_ssl_set_hostname(&ssl, gem_host))) goto out;
    mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, 0, mbedtls_net_recv_timeout);
    while ((n = mbedtls_ssl_handshake(&ssl)) != 0)
        if ((n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE && n != MBEDTLS_ERR_SSL_TIMEOUT)
            || stop) { why = n; goto out; }
    state = 1 + 4;                      /* на линии */
    while (!stop) {
        size_t k = xStreamBufferReceive(sb_out, out, sizeof out, 0), off = 0;
        while (off < k && !stop) {
            n = mbedtls_ssl_write(&ssl, out + off, k - off);
            if (n > 0) off += (size_t)n;
            else if (n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE) goto done;
        }
        if (xStreamBufferSpacesAvailable(sb) < sizeof buf) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
        n = mbedtls_ssl_read(&ssl, buf, sizeof buf);
        if (n > 0) { xStreamBufferSend(sb, buf, (size_t)n, 0); continue; }
        if (n == MBEDTLS_ERR_SSL_TIMEOUT || n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        break;                          /* сервер закрыл или оборвалось */
    }
done:
    state = 2;
    mbedtls_ssl_close_notify(&ssl);
out:
    ESP_LOGI(TAG, "tls %s:%d: state %d, error -0x%04x", gem_host, gem_port, state, (unsigned)(why < 0 ? -why : why));
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&ent);
    mbedtls_net_free(&net);
    LOG_STACK();
    running = 0;
    vTaskDelete(0);
}

int tls_open(const char *host, int port)
{
    ESP_LOGI(TAG, "tls_open %s:%d (running %d, state %d, free internal %u)", host, port, running, state,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (running || strlen(host) >= sizeof gem_host) return -1;
    if (!sb_out) sb_out = xStreamBufferCreate(1024, 1);
    if (!sb_out) { ESP_LOGW(TAG, "tls_open: no memory for the output buffer"); return -1; }
    xStreamBufferReset(sb_out);
    strcpy(gem_host, host);
    gem_port = port;
    return start(tls_task, "");
}

int tls_ready(void)
{
    if (state == 5) return 1;
    if (!running) return -1;
    return 0;
}

int tls_write(const uint8_t *buf, int n)
{
    if (state != 5 || !sb_out) return 0;
    return (int)xStreamBufferSend(sb_out, buf, (size_t)n, 0);
}

int tls_read(uint8_t *buf, int max)
{
    size_t n;

    if (!sb) return FETCH_FAIL;
    n = xStreamBufferReceive(sb, buf, (size_t)max, 0);
    if (n > 0) return (int)n;
    if (!running) return state == 2 ? FETCH_DONE : FETCH_FAIL;
    return 0;
}

void tls_close(void) { fetch_close(); }

int fetch_gemini(const char *host, int port, const char *url, int trust_new)
{
    if (running || strlen(host) >= sizeof gem_host) return -1;
    strcpy(gem_host, host);
    gem_port = port;
    gem_trust = trust_new;
    return start(gemini_task, url);
}

int fetch_read(uint8_t *buf, int max)
{
    size_t n;

    if (!sb) return FETCH_FAIL;
    n = xStreamBufferReceive(sb, buf, (size_t)max, 0);
    if (n > 0) return (int)n;
    if (state == 2 && !running) return FETCH_DONE;
    if (state == 3 && !running) return FETCH_FAIL;
    return 0;
}

int fetch_status(void) { return status; }

/* Прервать и дождаться задачи: она выходит, как только отдаст кусок или
 * дождётся ответа сервера (таймаут — 15 с). Пока ждём, буфер освобождаем,
 * чтобы задача не висела на отправке. */
void fetch_close(void)
{
    stop = 1;
    while (running) {
        if (sb) xStreamBufferReset(sb);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    state = 0;
}
