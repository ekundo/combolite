/* Wi-Fi модем на плате: своя задача (modem.h).
 *
 * Своя задача, а не опрос канала: набор номера разрешает имя хоста
 * блокирующим getaddrinfo, и опрос канала на это время замер бы, а с ним и
 * признак «ESP жива» у «Вектора». Трубы модема — кольца с одним писателем и
 * одним читателем, так что замка между задачами не нужно. */

#include "modem.h"
#include "link.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "sdkconfig.h"

static void modem_task(void *arg)
{
    (void)arg;
    for (;;) {
        modem_poll(link_ms());
        vTaskDelay(1);
    }
}

void modem_start(void)
{
    modem_init();
    /* скачивание списка BBS держит буферы на стеке. Стек 8 КБ используется на ~1 КБ (запас 7 КБ по vTaskList), поэтому на
     * плате с PSRAM он лежит там: внутренняя память нужнее Wi-Fi и lwIP (16.12.2026: куча была рваной, кусок 215 Б). */
#ifdef CONFIG_SPIRAM
    if (xTaskCreateWithCaps(modem_task, "modem", 8192, 0, 2, 0, MALLOC_CAP_SPIRAM) == pdPASS) return;
#endif
    xTaskCreate(modem_task, "modem", 8192, 0, 2, 0);
}
