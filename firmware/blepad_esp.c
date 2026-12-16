/* rev5: Bluetooth-геймпад как джойстик «Вектора» (doc/IDEAS.md, «Bluetooth-
 * геймпад»). У S3 только BLE: годятся Xbox Series и One S, BLE-геймпады «для
 * телефона», 8BitDo в BLE-режимах; DualShock и Switch Pro — нет (BR/EDR).
 *
 * Стек — NimBLE и HID-хост ESP-IDF (esp_hidh), по образцу примера
 * examples/bluetooth/esp_hid_host. Поиск: устройство, объявляющее службу HID
 * (1812h) или внешний вид «геймпад» (03C4h) и «джойстик» (03C3h); первое такое
 * — подключаем. Привязка (bonding) хранится NimBLE в NVS: однажды
 * сопряжённый геймпад потом подключается сам. Раскладку отчёта разбирает
 * hidpad.c по описателю (report map) устройства, джойстики — joy.c (источник
 * 1; USB-геймпад — источник 0).
 *
 * Сборка — только с CONFIG_COMBO_BLE_PAD (sdkconfig.defaults.ble поверх rev5):
 * стек BLE — сотни КБ и общее с Wi-Fi радио, без нужды его не держим.
 *
 * НЕ ЗАПУСКАЛОСЬ: ни на плате, ни с живым геймпадом. Что мерить первым —
 * задержку нажатия при работающем Wi-Fi (радио одно, doc/REV5.md). */
#include "sdkconfig.h"
#if defined(CONFIG_COMBO_REV5) && defined(CONFIG_COMBO_BLE_PAD)
#include "blepad_esp.h"
#include "board.h"
#include "combo.h"
#include "hidpad.h"
#include "joy.h"

#include "esp_hidh.h"
#include "esp_hidh_nimble.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

#include <string.h>

static const char *TAG = "blepad";

#define UUID_HID       0x1812
#define APP_GAMEPAD    0x03C4
#define APP_JOYSTICK   0x03C3
#define SCAN_MS        10000

typedef struct { uint8_t addr[6]; uint8_t type; } found_t;

static QueueHandle_t found_q;
static esp_hidh_dev_t *dev;
static hidp_t layout;
static int have_layout;
static uint8_t last = 0xFF;
static volatile int state;              /* 0 нет, 1 ищу, 2 подключаюсь, 3 есть */
static char name[32];

static void scan(void);

static void send(int present, uint8_t pad)
{
    uint8_t o[3];
    if (!board_rev5()) return;
    if (joy_set(1, present, pad, o)) combo_joy(o[0], o[1], o[2]);
    else combo_joy_off();
}

static int gap_event(struct ble_gap_event *e, void *arg)
{
    (void)arg;
    if (e->type == BLE_GAP_EVENT_DISC) {
        struct ble_hs_adv_fields f;
        int i, hid = 0;
        if (ble_hs_adv_parse_fields(&f, e->disc.data, e->disc.length_data) != 0) return 0;
        for (i = 0; i < f.num_uuids16; i++)
            if (ble_uuid_u16(&f.uuids16[i].u) == UUID_HID) hid = 1;
        if (f.appearance_is_present && (f.appearance == APP_GAMEPAD || f.appearance == APP_JOYSTICK)) hid = 1;
        if (hid) {
            found_t x;
            memcpy(x.addr, e->disc.addr.val, 6);
            x.type = e->disc.addr.type;
            if (f.name && f.name_len) {
                size_t n = f.name_len < sizeof name - 1 ? f.name_len : sizeof name - 1;
                memcpy(name, f.name, n); name[n] = 0;
            } else name[0] = 0;
            ble_gap_disc_cancel();
            xQueueSend(found_q, &x, 0);
        }
    } else if (e->type == BLE_GAP_EVENT_DISC_COMPLETE) {
        if (state == 1) state = 0;      /* не нашли — задача поищет ещё */
    }
    return 0;
}

static void scan(void)
{
    struct ble_gap_disc_params p;
    uint8_t own;
    memset(&p, 0, sizeof p);
    p.filter_duplicates = 1;
    if (ble_hs_id_infer_auto(0, &own) != 0) return;
    state = 1;
    if (ble_gap_disc(own, SCAN_MS, &p, gap_event, 0) != 0) state = 0;
}

static void hidh_cb(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    esp_hidh_event_data_t *p = data;
    (void)arg; (void)base;
    switch ((esp_hidh_event_t)id) {
    case ESP_HIDH_OPEN_EVENT:
        if (p->open.status != ESP_OK) { state = 0; break; }
        {
            size_t n = 0;
            esp_hid_raw_report_map_t *maps = 0;
            have_layout = esp_hidh_dev_report_maps_get(p->open.dev, &n, &maps) == ESP_OK && n &&
                          hidp_parse(maps[0].data, maps[0].len, &layout) == 0;
        }
        dev = p->open.dev;
        state = have_layout ? 3 : 0;
        ESP_LOGI(TAG, "%s: %s", esp_hidh_dev_name_get(p->open.dev),
                 have_layout ? "gamepad connected" : "no gamepad layout in its report map, ignored");
        if (!have_layout) esp_hidh_dev_close(p->open.dev);
        break;
    case ESP_HIDH_INPUT_EVENT:
        if (have_layout && p->input.dev == dev) {
            uint8_t r[72], s;
            size_t n = p->input.length;
            /* В BLE номер отчёта идёт отдельно; hidpad.c ждёт его первым байтом. */
            int off = layout.id ? 1 : 0;
            if (n + (size_t)off > sizeof r) n = sizeof r - (size_t)off;
            if (off) r[0] = (uint8_t)p->input.report_id;
            memcpy(r + off, p->input.data, n);
            if (hidp_decode(&layout, r, (int)n + off, &s) == 0 && s != last) { last = s; send(1, s); }
        }
        break;
    case ESP_HIDH_CLOSE_EVENT:
        if (p->close.dev == dev) {
            dev = 0; last = 0xFF; state = 0;
            send(0, 0);
            ESP_LOGI(TAG, "gamepad gone");
        }
        esp_hidh_dev_free(p->close.dev);
        break;
    default:
        break;
    }
}

static void host_task(void *arg)
{
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void on_sync(void) { scan(); }

/* Найденное — открыть (не из обработчика GAP: открытие ждёт событий того же
 * стека). Нет геймпада — искать снова раз в полминуты; есть — раз в
 * секунду напоминать ПЛИС его состояние: после перезаливки она забывает. */
static void pad_task(void *arg)
{
    TickType_t idle = 0;
    (void)arg;
    for (;;) {
        found_t x;
        if (xQueueReceive(found_q, &x, pdMS_TO_TICKS(1000)) == pdTRUE && state != 3) {
            state = 2;
            ESP_LOGI(TAG, "opening %s", name[0] ? name : "a HID device");
            if (!esp_hidh_dev_open(x.addr, ESP_HID_TRANSPORT_BLE, x.type)) state = 0;
        }
        if (state == 3 && last != 0xFF) send(1, last);
        if (state == 0 && (TickType_t)(xTaskGetTickCount() - idle) > pdMS_TO_TICKS(30000)) {
            idle = xTaskGetTickCount();
            scan();
        }
    }
}

void ble_store_config_init(void);

void blepad_start(void)
{
    esp_hidh_config_t c = { .callback = hidh_cb, .event_stack_size = 4096, .callback_arg = 0 };

    found_q = xQueueCreate(2, sizeof(found_t));
    if (nimble_port_init() != ESP_OK) { ESP_LOGE(TAG, "NimBLE not started"); return; }
    if (esp_hidh_init(&c) != ESP_OK) { ESP_LOGE(TAG, "HID host not started"); return; }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
    xTaskCreate(pad_task, "blepad", 4096, 0, 2, 0);
}

int blepad_state(char *n, int len)
{
    if (n && len > 0) { strncpy(n, name, (size_t)len - 1); n[len - 1] = 0; }
    return state;
}

#endif
