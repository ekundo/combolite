/* Ноги JTAG на ESP32: единственное место, где автомат TAP касается железа.
 *
 * Провода паяны навесом к хвостам `XS3`, разбор и таблица — в `doc/HW.md`.
 * `PROGRAMN` намеренно не заведён.
 *
 * ГЛАВНОЕ ПРАВИЛО ЭТОГО ФАЙЛА: ноги берутся на время работы и отпускаются
 * сразу после. Разъём `XS3` общий с внешним программатором, и пока прошивка
 * держит на нём уровни, Raspberry туда не пробиться — а выглядеть это будет
 * как оборванный провод, не как занятая линия.
 */
#include "sdkconfig.h"
/* У S3 JTAG к ПЛИС есть только на rev5 (IO4..IO7); rev4 — jtag_fake.c. */
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_COMBO_REV5)
#include "jtag.h"

#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "combo-jtag";

#define PIN_TCK CONFIG_COMBO_PIN_TCK
#define PIN_TMS CONFIG_COMBO_PIN_TMS
#define PIN_TDI CONFIG_COMBO_PIN_TDI
#define PIN_TDO CONFIG_COMBO_PIN_TDO

/* У S3 выводы 26..32 — флеш и PSRAM модуля: дёрнуть их — уронить ESP. Так и
 * вышло бы с sdkconfig, заведённым до rev5 (там выводы rev2). */
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define BAD_S3(p) ((p) >= 26 && (p) <= 32)
#if BAD_S3(PIN_TCK) || BAD_S3(PIN_TMS) || BAD_S3(PIN_TDI) || BAD_S3(PIN_TDO)
#error "JTAG pins on ESP32-S3 GPIO 26..32 (module flash): set CONFIG_COMBO_PIN_TCK..TDO to 4..7 (rev5)"
#endif
#endif

/* Полтакта. Кристаллу всё равно — MachXO2 держит TCK до 25 МГц, — а вот
 * навесным проводам без земляной пары быстрый фронт ни к чему. Микросекунда
 * даёт около 500 кГц: опознание занимает доли миллисекунды, и торопиться
 * некуда. Для прошивки этот шаг станет меньше, и тогда же понадобится мерить. */
static int half_us = 1;

void jtag_speed(int us)
{
    if (us < 1)      us = 1;
    if (us > 100000) us = 100000;
    half_us = us;
}

static void half(void)
{
    esp_rom_delay_us(half_us);
}

static int esp_pulse(void *ctx, int tms, int tdi)
{
    int tdo;
    (void)ctx;

    /* Порядок краёв: TMS и TDI выставляются при низком TCK, кристалл забирает
       их по ФРОНТУ. TDO он выкладывает по СПАДУ, поэтому читается он здесь —
       до того, как мы поднимем такт. Перепутать эти два края означает
       получить всё на разряд не туда. */
    gpio_set_level(PIN_TMS, tms ? 1 : 0);
    gpio_set_level(PIN_TDI, tdi ? 1 : 0);
    half();

    tdo = gpio_get_level(PIN_TDO);

    gpio_set_level(PIN_TCK, 1);
    half();
    gpio_set_level(PIN_TCK, 0);

    return tdo;
}

/* ПЛИС перешивается или JTAG у нас в руках: блиттер и такт (blit_esp.c, board_tick_esp.c) в это время ничего не
 * читают и не пишут. Кристалл в режиме конфигурации отвечает мусором, и блиттер принимал бы его за кольцо команд
 * (ошибка кольца, слой выключается), а такт слал бы мыши и громкости в пустоту. После отпускания ещё секунда:
 * кристалл перезагружается и поднимает шину не мгновенно. */
static volatile int jt_held;
static volatile int64_t jt_quiet_until;

int fpga_jtag_busy(void)
{
    return jt_held || esp_timer_get_time() < jt_quiet_until;
}

static void claim_ex(int tdo_pullup)
{
    jt_held = 1;
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << PIN_TCK) | (1ULL << PIN_TMS) | (1ULL << PIN_TDI),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    /* ПОДТЯЖКА НА TDO ВВЕРХ — не перестраховка, а признак.
     *
     * Кристалл ведёт TDO только в состояниях сдвига, в остальное время линия
     * висит. Без подтяжки висящая линия читается нулём — ровно тем же, что и
     * честный ноль данных, и отличить «TAP не дошёл до сдвига» от «кристалл
     * ответил нулями» нечем. С подтяжкой невыбранная линия даёт ЕДИНИЦЫ, и
     * ответ 0xFFFFFFFF прямо означает, что TDO никто не вёл.
     *
     * Данным подтяжка не мешает: когда кристалл линию ведёт, он сильнее. */
    gpio_config_t in = {
        .pin_bit_mask = (1ULL << PIN_TDO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = tdo_pullup ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&out);
    gpio_config(&in);

    /* Такт кладём в ноль ДО первого обращения: автомат TAP считает фронты, и
       начинать с неопределённого уровня значит подарить кристаллу лишний. */
    gpio_set_level(PIN_TCK, 0);
    gpio_set_level(PIN_TMS, 1);
    gpio_set_level(PIN_TDI, 0);
}

/* Обычный захват: с подтяжкой на TDO, чтобы невыбранная линия читалась
   единицами и признак 0xFFFFFFFF работал. */
static void claim(void) { claim_ex(1); }

static void release(void)
{
    jt_quiet_until = esp_timer_get_time() + 1000000;
    jt_held = 0;
    /* Всё обратно во входы без подтяжек — ровно то состояние, в котором ноги
       находятся после сброса ESP и в котором они никому не мешают. */
    gpio_config_t in = {
        .pin_bit_mask = (1ULL << PIN_TCK) | (1ULL << PIN_TMS)
                      | (1ULL << PIN_TDI) | (1ULL << PIN_TDO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&in);
}

/* Один замер: сделать ногу входом с заданной подтяжкой и прочитать. */
static int sense(int pin, int up)
{
    gpio_config_t c = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en   = up ? GPIO_PULLUP_ENABLE   : GPIO_PULLUP_DISABLE,
        .pull_down_en = up ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&c);
    /* Милисекунда — с запасом: сорок килоом на ёмкость навесного провода
       заряжаются за микросекунды, но торопиться здесь незачем. */
    esp_rom_delay_us(1000);
    return gpio_get_level(pin);
}

int jtag_check_pins(jtag_pins *p)
{
    static const int pins[4] = { PIN_TCK, PIN_TMS, PIN_TDI, PIN_TDO };
    int i;

    if (!p) return -1;
    for (i = 0; i < 4; i++) {
        p->up[i]   = sense(pins[i], 1);
        p->down[i] = sense(pins[i], 0);
    }
    release();

    ESP_LOGI(TAG, "pins up %d%d%d%d down %d%d%d%d (tck tms tdi tdo)",
             p->up[0], p->up[1], p->up[2], p->up[3],
             p->down[0], p->down[1], p->down[2], p->down[3]);
    return 0;
}

int jtag_scan(int *pin, int *up, int *down, int *n)
{
    /* Свободные ноги ESP32, у которых есть внутренние подтяжки. Страповые
       (0, 2, 12, 15) включены НАРОЧНО: если провод сел на такую, знать об этом
       нужно. В работе они безвредны — на режим загрузки влияет только их
       уровень в момент сброса. Флеш модуля (6…11) не трогаем никогда. */
    static const int cand[] = { 0, 2, 4, 12, 13, 14, 15, 21, 22, 32 };
    int i, cnt = (int)(sizeof cand / sizeof cand[0]);

    if (!pin || !up || !down || !n) return -1;
    if (cnt > *n) cnt = *n;

    for (i = 0; i < cnt; i++) {
        pin[i]  = cand[i];
        up[i]   = sense(cand[i], 1);
        down[i] = sense(cand[i], 0);
        /* Вернуть во вход без подтяжек, чтобы ничего за собой не оставить. */
        {
            gpio_config_t c = {
                .pin_bit_mask = 1ULL << cand[i],
                .mode = GPIO_MODE_INPUT,
                .pull_up_en = GPIO_PULLUP_DISABLE,
                .pull_down_en = GPIO_PULLDOWN_DISABLE,
                .intr_type = GPIO_INTR_DISABLE,
            };
            gpio_config(&c);
        }
    }
    *n = cnt;
    return 0;
}

int jtag_hold(int tck, int tms, int tdi, int secs)
{
    int i;

    if (secs < 1)  secs = 1;
    if (secs > 30) secs = 30;

    claim();
    gpio_set_level(PIN_TCK, tck ? 1 : 0);
    gpio_set_level(PIN_TMS, tms ? 1 : 0);
    gpio_set_level(PIN_TDI, tdi ? 1 : 0);

    ESP_LOGI(TAG, "holding tck %d tms %d tdi %d for %d s", tck, tms, tdi, secs);

    /* Ждём через планировщик, а не esp_rom_delay_us: тот крутит процессор без
       отдачи, и на секундах сторожевой таймер перезагрузил бы плату. */
    for (i = 0; i < secs; i++)
        vTaskDelay(pdMS_TO_TICKS(1000));

    release();
    return 0;
}

int jtag_step(int tms, int tdi, int clocks, int secs)
{
    int i;

    if (clocks < 0)   clocks = 0;
    if (clocks > 256) clocks = 256;
    if (secs < 1)  secs = 1;
    if (secs > 30) secs = 30;

    /* БЕЗ ПОДТЯЖКИ НА TDO, и это весь смысл шагового режима. Он существует,
       чтобы померить линию вольтметром, а различить «висит» и «ведут единицу»
       можно только пока висящая линия даёт свои полтора вольта. Подтяжка,
       поставленная ради признака в опознании, здесь стёрла бы ровно тот
       признак, ради которого затевался опыт. */
    claim_ex(0);
    for (i = 0; i < clocks; i++)
        esp_pulse(0, tms, tdi);

    /* Уровни после тактов оставляем как есть: TCK внизу, TMS и TDI такие, с
       какими шли. Так измеренное соответствует тому, что видел кристалл. */
    ESP_LOGI(TAG, "step: %d clocks tms %d tdi %d, holding %d s",
             clocks, tms, tdi, secs);
    for (i = 0; i < secs; i++)
        vTaskDelay(pdMS_TO_TICKS(1000));

    release();
    return 0;
}

int jtag_bridges(int m[4][4])
{
    static const int pins[4] = { PIN_TCK, PIN_TMS, PIN_TDI, PIN_TDO };
    int i, j;

    for (i = 0; i < 4; i++) {
        gpio_config_t drv = {
            .pin_bit_mask = 1ULL << pins[i],
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        gpio_config(&drv);
        gpio_set_level(pins[i], 0);

        for (j = 0; j < 4; j++) {
            if (i == j) { m[i][j] = 0; continue; }
            m[i][j] = sense(pins[j], 1);
        }
        release();
        /* Пауза, чтобы ёмкости разошлись и следующий замер не подхватил
           остаточный заряд предыдущего. */
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    release();
    ESP_LOGI(TAG, "bridges: %d%d%d%d %d%d%d%d %d%d%d%d %d%d%d%d",
             m[0][0],m[0][1],m[0][2],m[0][3], m[1][0],m[1][1],m[1][2],m[1][3],
             m[2][0],m[2][1],m[2][2],m[2][3], m[3][0],m[3][1],m[3][2],m[3][3]);
    return 0;
}

int jtag_probe(uint32_t *id)
{
    jtag_io io = { esp_pulse, 0 };
    uint32_t got;

    claim();
    got = jtag_idcode(&io);
    release();

    ESP_LOGI(TAG, "idcode %08X (pins tck %d, tms %d, tdi %d, tdo %d)",
             (unsigned)got, PIN_TCK, PIN_TMS, PIN_TDI, PIN_TDO);

    if (id) *id = got;
    return 0;
}

/* --- прошивка ПЛИС по JTAG (jtag_prog.c, fpga.c) ----------------------------
 *
 * Ноги — те же и по тому же правилу: берутся на время прошивки и отпускаются
 * после. Прошивка идёт в задаче цикла обслуживания секундами, поэтому раз в
 * пять миллисекунд уступаем процессор — иначе сработает сторож задач (как в
 * sspi_esp.c). */
#include "fpga.h"
#include "esp_timer.h"

static int64_t pr_yield;
static unsigned pr_n;

static void breathe(void)
{
    int64_t now = esp_timer_get_time();
    if (now - pr_yield > 5000) { vTaskDelay(1); pr_yield = esp_timer_get_time(); }
}

static int pr_pulse(void *ctx, int tms, int tdi)
{
    int tdo = esp_pulse(ctx, tms, tdi);
    if (!(++pr_n & 1023)) breathe();
    return tdo;
}

static void pr_delay_us(void *ctx, uint32_t us)
{
    (void)ctx;
    if (us >= 1000) vTaskDelay(pdMS_TO_TICKS(us / 1000) ? pdMS_TO_TICKS(us / 1000) : 1);
    else esp_rom_delay_us(us);
    breathe();
}

static uint32_t pr_ms(void *ctx)
{
    (void)ctx;
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static const jtag_io pr_jtag = { pr_pulse, 0 };
static const jtag_prog_io pr_io = { &pr_jtag, pr_delay_us, pr_ms, 0 };

const jtag_prog_io *fpga_jtag_claim(void)
{
    claim();
    pr_yield = esp_timer_get_time();
    return &pr_io;
}

void fpga_jtag_release(void)
{
    release();
}

/* --- XVC: JTAG по сети для openFPGALoader (xvc.h) ---------------------------
 *
 * Своя задача и свой сокет, мимо srv_run: сдвиг длинного вектора занимает
 * десятки миллисекунд, и в общем цикле он задерживал бы и морду, и NBD.
 *
 * ДВЕ ЗАЩИТЫ, обе обязательные. Порт открыт только на срок, заданный
 * подписанной командой, и пускает только адрес, с которого она пришла. XVC
 * подписи не знает вовсе: кто дошёл до порта, тот перепрошивает ПЛИС.
 */
#include "xvc.h"
#include "board.h"

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/poll.h>
#include <unistd.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include "esp_timer.h"

static volatile int64_t xvc_until;      /* мкс esp_timer; 0 — закрыто */
static volatile uint32_t xvc_peer;      /* кого пускаем, порядок сети */
static volatile int xvc_running;

static void xvc_task(void *arg)
{
    struct sockaddr_in a;
    int ls, one = 1;
    (void)arg;

    ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls >= 0) {
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = htons(XVC_PORT);
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(ls, (struct sockaddr *)&a, sizeof a) < 0 || listen(ls, 1) < 0) {
            ESP_LOGE(TAG, "xvc: port %d is busy", XVC_PORT);
            close(ls);
            ls = -1;
        }
    }
    if (ls >= 0) ESP_LOGI(TAG, "xvc: listening on %d", XVC_PORT);

    while (ls >= 0 && esp_timer_get_time() < xvc_until) {
        struct pollfd p = { .fd = ls, .events = POLLIN };
        struct sockaddr_in peer;
        socklen_t plen = sizeof peer;
        struct timeval tv = { 30, 0 };
        jtag_io io = { esp_pulse, 0 };
        long shifts = 0;
        int fd, rc;

        if (poll(&p, 1, 1000) <= 0) continue;
        fd = accept(ls, (struct sockaddr *)&peer, &plen);
        if (fd < 0) continue;
        if (peer.sin_addr.s_addr != xvc_peer) {
            ESP_LOGW(TAG, "xvc: refused %08X", (unsigned)peer.sin_addr.s_addr);
            close(fd);
            continue;
        }
        /* Тридцать секунд молчания — клиент пропал; ноги надо отпустить, а не
         * держать до конца срока. Нейгл выключен: каждый сдвиг — запрос и
         * ответ, и придержанный ответ стоил бы сотен миллисекунд на строку. */
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);

        claim();
        rc = xvc_session(fd, &io, &shifts);
        release();
        close(fd);
        /* После сеанса ПЛИС могла загрузиться заново — и с умолчательными
         * настройками. Заливает их цикл обслуживания: шина SPI его. */
        board_reapply_later();
        ESP_LOGI(TAG, "xvc: session %s, %ld shifts",
                 rc == 0 ? "closed" : "aborted", shifts);
    }
    if (ls >= 0) close(ls);
    ESP_LOGI(TAG, "xvc: closed");
    xvc_until = 0;
    xvc_running = 0;
    vTaskDelete(NULL);
}

int jtag_xvc_open(uint32_t peer, int secs)
{
    if (secs < 10)   secs = 10;
    if (secs > 1800) secs = 1800;
    xvc_peer = peer;
    xvc_until = esp_timer_get_time() + (int64_t)secs * 1000000;
    if (!xvc_running) {
        xvc_running = 1;
        /* Приоритет ниже сервера: сдвиг крутит процессор, и пусть уж лучше
         * подождёт он, чем морда и NBD. */
        if (xTaskCreate(xvc_task, "xvc", 4096, NULL, 2, NULL) != pdPASS) {
            xvc_running = 0;
            xvc_until = 0;
            return -1;
        }
    }
    return 0;
}

#endif
