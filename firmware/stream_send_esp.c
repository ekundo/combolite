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
static struct { uint8_t *buf; size_t cap, len; int fd; } q[QN];
static volatile unsigned qh, qt;          /* qh — куда кладёт цикл сервера, qt — откуда берёт задача отправки */
static volatile unsigned gen;             /* эпоха: сброс очереди (зритель ушёл или пришёл новый) её меняет */
static int sock = -1;
static volatile int failed, sending;
/* qt и gen меняются под этим замком: прежде сброс писал qt = qh прямо из цикла сервера, пока задача отправки сидела в
 * send() (SO_SNDTIMEO 5 с, а ждали её 100 мс), и её следующий qt++ уводил qt за qh. Тогда «qt != qh» держалось ещё
 * 4 млрд витков: задача крутилась без единого вызова планировщика (сторож IDLE) и слала старые кадры в чужой,
 * занятый заново дескриптор (18.12.2026, аудит падений). */
static portMUX_TYPE ql = portMUX_INITIALIZER_UNLOCKED;

static void send_task(void *arg)
{
    (void)arg;
    for (;;) {
        xSemaphoreTake(go, portMAX_DELAY);
        for (;;) {
            const uint8_t *p;
            size_t n;
            unsigned g;
            int fd;

            portENTER_CRITICAL(&ql);
            if (qt == qh) { portEXIT_CRITICAL(&ql); break; }
            g = gen;
            p = q[qt % QN].buf; n = q[qt % QN].len; fd = q[qt % QN].fd;
            sending = 1;
            portEXIT_CRITICAL(&ql);
            while (n && !failed && g == gen) {
                ssize_t k = send(fd, p, n, 0);
                if (k < 0) { if (errno == EINTR) continue; failed = 1; break; }
                p += k; n -= (size_t)k;
            }
            portENTER_CRITICAL(&ql);
            if (g == gen) qt++;               /* иначе очередь уже сброшена, qt не трогать */
            sending = 0;
            portEXIT_CRITICAL(&ql);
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
    q[i].len = n; q[i].fd = fd; sock = fd;
    portENTER_CRITICAL(&ql);
    qh++;
    portEXIT_CRITICAL(&ql);
    xSemaphoreGive(go);
    return 0;
}

/* Очередь выбросить и отправку, если она идёт, оборвать: sending и gen — под замком, qt трогает только задача
 * отправки (при смене эпохи — никто). */
static void flush(void)
{
    portENTER_CRITICAL(&ql);
    gen++;
    qt = qh;
    portEXIT_CRITICAL(&ql);
}

/* зритель ушёл (до закрытия сокета): отправку остановить, очередь выбросить. Иначе задача досылала бы кадр в уже
 * закрытый и, возможно, занятый заново дескриптор. send() в задаче может ждать до 5 с (SO_SNDTIMEO): shutdown будит
 * его ошибкой сразу, и сокет закрывается, когда задача уже из send вышла. */
void http_stream_quiesce(void)
{
    int i;
    failed = 1;
    flush();
    if (sending && sock >= 0) shutdown(sock, SHUT_RDWR);
    for (i = 0; i < 200 && sending; i++) vTaskDelay(1);
    if (sending) ESP_LOGW(TAG, "send task did not leave send() in 200 ms");
}

/* новый зритель: очередь пуста, отказ снят. Прошлый зритель мог уйти без quiesce (первый запуск), и тогда
 * отправка не идёт. */
void http_stream_reset(void)
{
    flush();
    failed = 0;
}
