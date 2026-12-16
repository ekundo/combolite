/* Отправка кадров потока экрана отдельной задачей (http.c, api_screen_stream). Запись в сокет у lwIP идёт через
 * задачу tcpip и в среднем стоила 9 мс на кадр: пока она шла, цикл сервера не мог читать следующий кадр из
 * PSRAM. Здесь кадр копируется в свой буфер и уходит в фоне, а цикл сразу готовит следующий. В очереди до QN
 * кадров; когда полна, http_stream_busy() = 1 и новый кадр не строится (база прямоугольников сдвигается только
 * с построенным кадром, терять построенный нельзя). */
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <errno.h>

static const char *TAG = "stream";

#define QN 16                         /* кадров в очереди: рывок Wi-Fi до ~300 мс не теряет кадры (16.12.2026: с одним в полёте 31 из 50 к/с) */
static SemaphoreHandle_t go;
static struct { uint8_t *buf; size_t cap, len; } q[QN];
static volatile unsigned qh, qt;          /* qh — куда кладёт цикл сервера, qt — откуда берёт задача отправки */
static int sock = -1;
static volatile int failed, sending;

static void send_task(void *arg)
{
    (void)arg;
    for (;;) {
        xSemaphoreTake(go, portMAX_DELAY);
        while (qt != qh) {
            const uint8_t *p = q[qt % QN].buf;
            size_t n = q[qt % QN].len;
            sending = 1;
            while (n && !failed) {
                ssize_t k = send(sock, p, n, 0);
                if (k < 0) { if (errno == EINTR) continue; failed = 1; break; }
                p += k; n -= (size_t)k;
            }
            qt++;
            sending = 0;
        }
    }
}

/* очередь полна: новый кадр не строить, since остаётся прежним */
int http_stream_busy(void) { return qh - qt >= QN; }
int http_stream_failed(void) { return failed; }

/* 0 - взято в работу (копия), -1 - не вышло */
int http_stream_post(int fd, const uint8_t *data, size_t n)
{
    unsigned i = qh % QN;
    if (!go) {
        go = xSemaphoreCreateBinary();
        if (!go || xTaskCreate(send_task, "stream", 3072, 0, 2, 0) != pdPASS) { go = 0; return -1; }
    }
    if (qh - qt >= QN) return -1;
    if (n > q[i].cap) {
        uint8_t *nb = heap_caps_malloc(n + 1024, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!nb) { ESP_LOGW(TAG, "no memory for the send buffer"); return -1; }
        heap_caps_free(q[i].buf);
        q[i].buf = nb; q[i].cap = n + 1024;
    }
    memcpy(q[i].buf, data, n);
    q[i].len = n; sock = fd;
    qh++;
    xSemaphoreGive(go);
    return 0;
}

/* зритель ушёл (до закрытия сокета): отправку остановить, очередь выбросить. Иначе задача досылала бы кадр в уже
 * закрытый и, возможно, занятый заново дескриптор. */
void http_stream_quiesce(void)
{
    int i;
    failed = 1;
    for (i = 0; i < 100 && sending; i++) vTaskDelay(1);
    qt = qh;
}

/* новый зритель: очередь пуста, отказ снят */
void http_stream_reset(void) { qt = qh; failed = 0; }
