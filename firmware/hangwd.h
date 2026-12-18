/* Сторож зависаний: плата, которую пришлось выключить из розетки, недопустима.
 *
 * ПОЧЕМУ СВОЙ СТОРОЖ (17.12.2026). Сервер замолчал (порт 80 принимает
 * соединения, ответа нет, ping жив), паники не было, crashes не изменился:
 * сторож задач ESP-IDF (TWDT, 10 с, panic) следит только за задачами простоя
 * обоих ядер, то есть ловит задачу, которая крутится и не отдаёт процессор.
 * Задача, ЗАБЛОКИРОВАННАЯ на замке или на карте, процессор отдаёт, простой
 * отмечается, и сторож молчит сколько угодно. Здесь следим за ходом работы.
 *
 * КАК. Задачи, которым нельзя замирать, отмечаются счётчиком (hangwd_beat):
 * виток цикла сервера (и каждый кусок данных, ушедший или пришедший по сети:
 * долгая законная передача, WebDAV или OTA, замиранием не считается), такт
 * смесителя, виток задачи винта, виток канала с «Вектором». Отдельная задача
 * раз в секунду сверяет счётчики; не менялся дольше предела источника,
 * значит, он завис. Долгая законная операция без обмена (прошивка ПЛИС,
 * проверка образа OTA, TLS-обновление) ставит срок hangwd_busy(): пока он не
 * вышел, предел не отсчитывается. Срок конечный, так что и зависание ВНУТРИ
 * такой операции ловится.
 *
 * Замки, на которых задачи ждали вечно (portMAX_DELAY), теперь ждут с пределом
 * (HANGWD_TAKE*), а по его истечении зовут hangwd_lock_stuck: он знает, КТО
 * держит замок.
 *
 * ЧТО ПРИ СРАБАТЫВАНИИ: сводка (какой источник, какой запрос шёл, кто держит
 * замки, состояние и запас стека каждой задачи, адреса из стека подвисших) —
 * в NVS (поле hang_info в /api/info), причина — в crashlog (last_crash),
 * счётчик самовосстановлений растёт, затем esp_restart. Если сам перезапуск
 * завис, задача сторожа подписана на TWDT и через 10 с плату перезагрузит
 * он.
 *
 * ПЛИС и «Вектор» перезапуск ESP не трогает: ПЛИС не перешивается (PROGRAMN не
 * заведён, прошивка ПЛИС только по запросу), квазидиск при старте без ВВОДа
 * не заливается (main_esp.c rev5_boot). Теряются несброшенные на карту
 * изменения квазидиска и играющий звук PCM. */
#ifndef COMBO_HANGWD_H
#define COMBO_HANGWD_H

#include <stddef.h>
#include <stdint.h>

/* Кого сторожим. Источник вооружается первым же отсчётом: пока задача не
 * стартовала (нет такой платы, нет канала), её молчание не повод. */
enum { HW_SERVE, HW_TICK, HW_RTASK, HW_VCHAN, HW_N };

/* ---------------------------------------------------- переносимое ядро
 * Решение «завис ли» — без FreeRTOS и часов: счётчики и миллисекунды на
 * входе, индекс подвисшего (или -1) на выходе. Проверяется на маке
 * (test_hangwd.c). */
typedef struct {
    uint32_t seen[HW_N];        /* счётчик при прошлой проверке */
    uint32_t since_ms[HW_N];    /* с какого времени он не менялся */
    uint8_t  armed[HW_N];
} hw_state_t;

extern const uint32_t hw_limit_ms[HW_N];
extern const char *const hw_name[HW_N];

/* busy_until_ms — срок законной долгой операции, 0 — нет; busy — есть ли она.
 * Сравнение по разности, переполнение счётчика миллисекунд безвредно. */
int hw_busy_active(int busy, uint32_t busy_until_ms, uint32_t now_ms);

/* Сверить счётчики. Пока busy_active, отсчёт стоит (и начнётся заново с её
 * конца). Возврат: индекс источника, молчащего дольше предела, иначе -1;
 * *quiet_ms — сколько он молчит. */
int hw_check(hw_state_t *w, const uint32_t beats[HW_N], uint32_t now_ms,
             int busy_active, uint32_t *quiet_ms);

/* ---------------------------------------------------- платформа */
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

extern volatile uint32_t hangwd_beats[HW_N];
static inline void hangwd_beat(int src) { hangwd_beats[src]++; }

/* Данные ушли или пришли по сети: сервер жив, даже если запрос долгий. */
static inline void hangwd_progress(void) { hangwd_beats[HW_SERVE]++; }

void hangwd_boot(const char *kind, const char *why);   /* после nvs_flash_init */
void hangwd_start(void);                       /* сразу после NVS: на загрузку дано 180 с */
void hangwd_ready(void);                       /* загрузка кончилась, сервер запускается */
void hangwd_busy(uint32_t max_s);
void hangwd_idle(void);
void hangwd_in_request(int on);
void hangwd_request(const char *method, const char *path);
void hangwd_note(const char *what, int a, int b);   /* строка в журнал: сброс соединения, вытеснение (диагностика сервера) */
void hangwd_lock_register(const char *name, void *mutex);
void hangwd_lock_stuck(const char *name);   /* зовут по истечении предела; без busy — перезапуск */
int  hangwd_info(char *out, size_t max);    /* "recoveries":N,"hang_info":"...", */
void hangwd_clear(void);

/* Предел ожидания замка, мс: меньше предела сервера (hw_limit_ms[HW_SERVE]), чтобы
 * в сводке была причина «ждёт замок X, держит Y», а не безымянное молчание. */
#define HANGWD_LOCK_MS 45000

/* Замок с пределом. Пока идёт законная долгая операция (busy), ждём дальше. */
#define HANGWD_TAKE_R(m, name) \
    do { while (xSemaphoreTakeRecursive((m), pdMS_TO_TICKS(HANGWD_LOCK_MS)) != pdTRUE) \
             hangwd_lock_stuck(name); } while (0)
#define HANGWD_TAKE(m, name) \
    do { while (xSemaphoreTake((m), pdMS_TO_TICKS(HANGWD_LOCK_MS)) != pdTRUE) \
             hangwd_lock_stuck(name); } while (0)
#else
/* На маке (стенд, самопроверки) сторожа нет: заглушки. */
static inline void hangwd_beat(int src) { (void)src; }
static inline void hangwd_progress(void) { }
static inline void hangwd_busy(uint32_t max_s) { (void)max_s; }
static inline void hangwd_idle(void) { }
static inline void hangwd_in_request(int on) { (void)on; }
static inline void hangwd_request(const char *method, const char *path) { (void)method; (void)path; }
static inline void hangwd_note(const char *what, int a, int b) { (void)what; (void)a; (void)b; }
#endif

#endif
