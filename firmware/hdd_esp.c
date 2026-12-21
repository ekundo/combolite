/* rev5 на плате: SD-карта, винт и квазидиск. Разбор — в hdd_esp.h. */

#include "sdkconfig.h"
#ifdef CONFIG_COMBO_REV5
#include "hdd_esp.h"
#include "hangwd.h"
#include "srvwd.h"
#include "hdd_emu.h"
#include "hdd_fold.h"
#include "kvaz_img.h"
#include "setup_img.h"
#include "ata.h"
#include "ata_file.h"
#include "board.h"
#include "combo.h"
#include "fdd_snap.h"
#include "vfd_esp.h"
#include "dav.h"
#include "sha256.h"
#include "http.h"
#include "link.h"
#include "pcm_play.h"
#include "pcm_src.h"
#include "music.h"
#include "cpy.h"
#include "netcfg.h"
#include "espsec.h"

#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_wifi.h"
#include "esp_system.h"
#include "esp_random.h"
#include "nvs.h"
#include "esp_vfs_fat.h"
#include "diskio_sdmmc.h"
#include "diskio_impl.h"
#include "esp_memory_utils.h"
#include "ff.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "sdmmc_cmd.h"

#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *TAG = "combo-sd";

#define MOUNT    "/sd"
#define HDD_PATH MOUNT "/vector.hdd"
#define FDD_DIR  MOUNT "/fdd"           /* папка дискет: винт на лету и снятые дискеты */
#define MUSIC_DIR MOUNT "/music"        /* дорожки проигрывателя PCM, по алфавиту */

/* Карта — SDMMC в четыре разряда через матрицу GPIO, IO35..IO41
 * (scripts/netlist.py, A1). Выключатель карты — IO41 с внутренней подтяжкой. */
#define SD_CLK 35
#define SD_CMD 36
#define SD_D0  37
#define SD_D1  38
#define SD_D2  39
#define SD_D3  40
#define SD_CD  41

static sdmmc_card_t *card;
static volatile unsigned db_retry, db_nomem;      /* диск-слой карты (db_xfer ниже) */
static volatile unsigned wd_probe_fail, wd_reinit_ok, wd_reinit_fail;
static volatile int wd_down;                    /* карта не ответила на два опроса подряд */
static volatile uint32_t wd_probe_ms, wd_ok_ms;   /* когда начат последний опрос; когда последний раз ответила */
static volatile int wd_probing;     /* неответов; не используется; случаев «замолчала» */
/* Метка тома, если она есть и вся в ASCII: FatFs отдаёт её в кодовой странице
 * 437, и русскую метку в JSON не передать. Пусто — морды пишут «SD-карта». */
static char sd_label[12];               /* метка FAT — до 11 знаков */

/* Буферы ПЛИС делят винт, заливка и запись квазидиска: кто ими пользуется, тот
 * держит замок (задача rev5 и вызовы морды). */
static SemaphoreHandle_t buf_lock;
/* Ожидание замка с пределом (hangwd.h): виснуть на нём вечно значило бы молчащий
 * сервер до выключения питания (17.12.2026). */
static volatile int ps_wait;            /* сколько задач ждут замок через ps_lock (передача замка, ниже у ps_lock) */
static int lock_depth;                  /* сколько раз замок взят держателем; меняет только держатель */
static void lock(void)   { if (!buf_lock) { buf_lock = xSemaphoreCreateRecursiveMutex(); hangwd_lock_register("buf", buf_lock); }
                           HANGWD_TAKE_R(buf_lock, "buf"); lock_depth++; }
static void unlock(void) { lock_depth--; xSemaphoreGiveRecursive(buf_lock); }

/* Между кусками заливки и выгрузки квазидиска (kvaz_img.c) замок отпускается целиком, сколько бы раз он ни был взят
 * вызывающими, и берётся обратно: образ на встающей карте пишется десятки секунд, и ждущие замок блиттер, опрос и
 * HTTP упёрлись бы в 45-секундный предел сторожа (hangwd.h) и перезагрузили плату посреди записи. Пока замка нет,
 * чужой обмен вправе сдвинуть указатель статики и буферы, поэтому kvaz_img.c ставит их заново в начале каждого куска.
 * Взаимное исключение самих долгих операций над квазидисками (kd_begin) от этого не страдает. */
static void kd_yield(void)
{
    int d = lock_depth, i;
    if (d <= 0 || !buf_lock || xSemaphoreGetMutexHolder(buf_lock) != xTaskGetCurrentTaskHandle()) return;   /* чужой замок не трогаем */
    for (i = 0; i < d; i++) unlock();
    vTaskDelay(1);                      /* дать ждущим взять замок: освободивший не должен тут же взять его снова */
    for (i = 0; i < d; i++) lock();
}

/* Долгая операция над квазидисками (заливка, выгрузка, настройка с «Вектора»). Замок buf во время неё отпускается
 * (kd_yield), поэтому «кто занят» хранится отдельно: вторая такая операция из другой задачи отказывает, а не
 * вклинивается между кусками. Свои вложенные вызовы (настройка зовёт сброс) проходят. Звать под замком buf. */
static int kd_busy_cnt;
static TaskHandle_t kd_owner;
static int kd_begin(void)
{
    TaskHandle_t me = xTaskGetCurrentTaskHandle();
    if (kd_busy_cnt && kd_owner != me) return 0;
    kd_owner = me;
    kd_busy_cnt++;
    return 1;
}
static void kd_end(void) { if (--kd_busy_cnt == 0) kd_owner = 0; }

/* Тот же замок, но с сроком: для вызовов из задачи HTTP-сервера (17.12.2026).
 * Сервер однопоточный (serve.c), и ожидание без срока здесь — это мёртвый HTTP
 * на всё время, пока другая задача держит замок и пишет на встающую карту
 * (каждая команда SDMMC до 5 с, а замок держат на целый образ квазидиска).
 * 0 — не взяли за LOCK_SRV_MS: вызывающий отвечает 503 и ничего не трогает. */
#define LOCK_SRV_MS 15000
static int lock_to(unsigned ms)
{
    if (!buf_lock) buf_lock = xSemaphoreCreateRecursiveMutex();
    if (xSemaphoreTakeRecursive(buf_lock, pdMS_TO_TICKS(ms)) == pdTRUE) { lock_depth++; return 1; }
    ESP_LOGW(TAG, "buffer lock not taken in %u ms (holder %s)", ms,
             xSemaphoreGetMutexHolder(buf_lock) ? pcTaskGetName(xSemaphoreGetMutexHolder(buf_lock)) : "-");
    return 0;
}

/* ------------------------------------------------------------ настройки */

#define NS  "rev5"
#define KEY "cfg"
#define VER 7

static rev5_cfg_t cfg = { 0, 0, "", "", "", 0, "", 0, "", { 0 }, 0, 0, 0 };

/* Файлы для клавиш загрузки (keymap: BD_FILE + слот), папка /sd/rom. Слот 0 по умолчанию — TEST.COM
 * (sw/test.asm), его плата сама кладёт в папку. Хранятся отдельным блобом, cfg не трогают. */
#define ROM_DIR  MOUNT "/rom"
#define KF_KEY   "kfile"
static char kfile[BD_FILES][REV5_NAME_MAX] = { "TEST.COM" };

static int rom_name_ok(const char *n, size_t max)
{
    size_t l = strnlen(n, max);
    if (l == max) return 0;
    if (l == 0) return 1;                                   /* слот пуст */
    return l > 4 && !strchr(n, '/') && !strchr(n, '\\') && n[0] != '.'
        && (strcasecmp(n + l - 4, ".com") == 0 || strcasecmp(n + l - 4, ".rom") == 0);
}

static int name_ok_ext(const char *n, const char *ext)
{
    size_t l = strnlen(n, REV5_NAME_MAX);
    if (l == REV5_NAME_MAX) return 0;
    if (l == 0) return 1;                                   /* «нет» */
    if (strchr(n, '/') || strchr(n, '\\') || n[0] == '.') return 0;
    return l > 4 && strcasecmp(n + l - 4, ext) == 0;
}
static int name_ok(const char *n) { return name_ok_ext(n, ".edd"); }
static int cfg_ok(const rev5_cfg_t *c)
{
    return c->kd_vvod <= 3 && c->kd_save <= 3 && name_ok(c->kd1) && name_ok(c->kd2)
        && name_ok_ext(c->sys, ".fdd") && c->vfd_letter <= 2 && name_ok_ext(c->vfd, ".fdd")
        && c->dav_on <= 1 && c->mouse_off <= 1 && c->lang <= 1 && c->pcm_off <= 1 && memchr(c->dav_user, 0, sizeof c->dav_user);
}

static void cfg_load(void)
{
    nvs_handle_t h;
    uint8_t b[1 + sizeof cfg];
    size_t n = sizeof b;
    rev5_cfg_t c;

    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, KEY, b, &n) == ESP_OK && n == sizeof b && b[0] == VER) {
        memcpy(&c, b + 1, sizeof c);
        if (cfg_ok(&c)) cfg = c;
    } else if ((n == sizeof b - 1 && b[0] == 6) || (n == sizeof b - 2 && b[0] == 5) || (n == sizeof b - 3 && b[0] == 4)) {   /* версии 6, 5 и 4: без pcm_off; без lang; без mouse_off */
        memset(&c, 0, sizeof c);
        memcpy(&c, b + 1, n - 1);
        if (cfg_ok(&c)) cfg = c;
    }
    {
        char kf[BD_FILES][REV5_NAME_MAX];
        size_t kn = sizeof kf;
        int i, ok = 1;

        if (nvs_get_blob(h, KF_KEY, kf, &kn) == ESP_OK && kn == sizeof kf) {
            for (i = 0; i < BD_FILES; i++) ok &= rom_name_ok(kf[i], sizeof kf[i]);
            if (ok) memcpy(kfile, kf, sizeof kfile);
        }
    }
    nvs_close(h);
}

void rev5_cfg_get(rev5_cfg_t *out) { *out = cfg; }
int  rev5_mouse_off(void) { return cfg.mouse_off; }
int  rev5_pcm_off(void) { return cfg.pcm_off; }

static void kd_vvod_apply(void);
static void vfd_apply(void);
static void dav_apply(void);
static int kvaz_flush_mask(int disks);

int rev5_cfg_set(const rev5_cfg_t *c)
{
    nvs_handle_t h;
    uint8_t b[1 + sizeof cfg];

    if (!cfg_ok(c)) return -1;
    if (cfg.kd_save & ~c->kd_save) kvaz_flush_mask(cfg.kd_save & ~c->kd_save);   /* выключают — досохранить */
    cfg = *c;
    kd_vvod_apply();
    vfd_apply();
    dav_apply();
    b[0] = VER;
    memcpy(b + 1, &cfg, sizeof cfg);
    if (nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_set_blob(h, KEY, b, sizeof b) == ESP_OK) nvs_commit(h);
        nvs_close(h);
    }
    return 0;
}

int sd_mounted(void) { return card != 0; }

/* TEST.COM из прошивки — в /sd/rom: клавиша F5 по умолчанию берёт его оттуда. Свой файл с тем же именем и другим
 * размером заменяется (так программа обновляется вместе с прошивкой). */
extern const uint8_t _binary_TEST_COM_start[];
extern const uint8_t _binary_TEST_COM_end[];
static void rom_provision(void)
{
    size_t n = (size_t)(_binary_TEST_COM_end - _binary_TEST_COM_start);
    struct stat st;
    FILE *f;

    mkdir(ROM_DIR, 0777);
    if (stat(ROM_DIR "/TEST.COM", &st) == 0 && (size_t)st.st_size == n) return;
    f = fopen(ROM_DIR "/TEST.COM", "wb");
    if (!f) return;
    if (fwrite(_binary_TEST_COM_start, 1, n, f) != n) ESP_LOGW(TAG, "TEST.COM not written to %s", ROM_DIR);
    fclose(f);
}

/* СТОРОЖ КАРТЫ (только наблюдение). 16.12.2026 карта перестала писать (sdmmc_write_blocks 0x107, потом не читались
 * и каталоги) и ожила только после компьютера. Автоматическое лечение не получилось: повторная инициализация
 * (sdmmc_card_init) на исправной карте падает на чтении SCR (0xffffffff) и роняет её в то же состояние с 0x107 до
 * перезагрузки ESP, а отмонтировать и смонтировать заново под открытыми файлами (винт, проигрыватель, WebDAV)
 * нельзя. Поэтому сторож раз в секунду спрашивает состояние (CMD13), считает неответы и пишет в журнал один раз,
 * когда карта замолчала и когда ответила снова; счётчик виден в /api/info и combo.py info. */
static void sd_wd_task(void *arg)
{
    int bad = 0, down = 0;
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (!card) continue;
        wd_probe_ms = link_ms(); wd_probing = 1;
        if (sdmmc_get_status(card) == ESP_OK) {
            wd_probing = 0; wd_ok_ms = link_ms();
            if (down) { ESP_LOGW(TAG, "SD watchdog: card answers again"); down = 0; wd_down = 0; }
            bad = 0;
            continue;
        }
        wd_probing = 0;
        wd_probe_fail++;
        if (++bad >= 2 && !down) { down = 1; wd_down = 1; wd_reinit_fail++; ESP_LOGE(TAG, "SD watchdog: card does not answer (status)"); }
    }
}

static void sd_wd_start(void)
{
    static int started;
    if (started) return;
    started = 1;
    xTaskCreate(sd_wd_task, "sdwd", 3072, 0, 1, 0);
}

static SemaphoreHandle_t mus_mx;                /* ниже: замок папок music */

/* Для http.c: не начинать запись на карту, что не отвечает (503 сразу). */
int sd_wd_down(void) { return wd_down; }

/* Для сторожа сервера (srvwd_esp.c): кто держит замки, жив ли опрос карты. Ничего
 * не берёт: зовётся, когда сервер уже стоит. Опрос, начатый давно и не
 * вернувшийся, значит, что драйвер SDMMC держит мьютекс запросов (его ждут все,
 * в том числе сервер в f_write). */
void sd_diag(char *out, size_t max)
{
    TaskHandle_t h1 = buf_lock ? xSemaphoreGetMutexHolder(buf_lock) : 0;
    TaskHandle_t h2 = mus_mx ? xSemaphoreGetMutexHolder(mus_mx) : 0;
    uint32_t now = link_ms();
    snprintf(out, max, "bufl=%s musl=%s sdwd=%s%us down=%d sdretry=%u sdnomem=%u",
             h1 ? pcTaskGetName(h1) : "-", h2 ? pcTaskGetName(h2) : "-",
             wd_probing ? "stuck " : "ok ", (unsigned)((wd_probing ? now - wd_probe_ms : now - wd_ok_ms) / 1000),
             wd_down, db_retry, db_nomem);
}

void sd_wd_stats(unsigned *probe_fail, unsigned *reinit_ok, unsigned *reinit_fail)
{
    *probe_fail = wd_probe_fail; *reinit_ok = wd_reinit_ok; *reinit_fail = wd_reinit_fail;
}

/* ДИСКОВЫЙ СЛОЙ КАРТЫ С СОБСТВЕННЫМ DMA-БУФЕРОМ. 18.12.2026 sdstress.py: под нагрузкой sdmmc_read_blocks и
 * sdmmc_write_blocks падали с 0x101 (ESP_ERR_NO_MEM), и FatFs отдавал клиентам 404, «cannot open» и «write
 * failed»; две такие записи пришлись и на ночной прогон. Причина: FatFs на rev5 держит окно и буферы в PSRAM,
 * драйвер SDMMC не берёт DMA из PSRAM и на КАЖДЫЙ вызов заказывает у внутренней кучи временный буфер сектора
 * (heap_caps_malloc(512, MALLOC_CAP_DMA), esp-idf sdmmc_cmd.c). Внутренней кучи при нагрузке остаётся 0,5-9 КБ,
 * заказ не удаётся. Здесь буфер заказан один раз при монтировании, передача идёт кусками по 8 секторов
 * (CMD18/CMD25 вместо одиночных), а прочие ошибки драйвера отдаются как раньше. Если же 0x101 всё-таки пришёл
 * (DMA-буфер нашего вызова), повторяем: куча освобождается за миллисекунды. */
#define DB_SECT 8
static uint8_t *db_buf;
static SemaphoreHandle_t db_mx;

static inline int db_direct(const void *p) { return esp_ptr_dma_capable(p) && ((uintptr_t)p & 3) == 0; }

static esp_err_t db_xfer(int wr, uint8_t *buf, DWORD sec, UINT n)
{
    esp_err_t e = ESP_OK;
    for (int t = 0; t < 50; t++) {
        e = wr ? sdmmc_write_sectors(card, buf, sec, n) : sdmmc_read_sectors(card, buf, sec, n);
        if (e != ESP_ERR_NO_MEM) break;
        db_retry++;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (e == ESP_ERR_NO_MEM) db_nomem++;
    return e;
}

static DRESULT db_io(int wr, BYTE *buf, DWORD sec, UINT n)
{
    size_t ss = card->csd.sector_size;
    esp_err_t e = ESP_OK;
    if (db_direct(buf) || !db_buf) {
        e = db_xfer(wr, buf, sec, n);
    } else {
        xSemaphoreTake(db_mx, portMAX_DELAY);
        while (n && e == ESP_OK) {
            UINT k = n > DB_SECT ? DB_SECT : n;
            if (wr) memcpy(db_buf, buf, (size_t)k * ss);
            e = db_xfer(wr, db_buf, sec, k);
            if (!wr && e == ESP_OK) memcpy(buf, db_buf, (size_t)k * ss);
            buf += (size_t)k * ss; sec += k; n -= k;
        }
        xSemaphoreGive(db_mx);
    }
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "sdmmc_%s_blocks failed (0x%x)", wr ? "write" : "read", (unsigned)e);
        return RES_ERROR;
    }
    return RES_OK;
}

static DSTATUS db_init(BYTE pdrv) { (void)pdrv; return 0; }
static DSTATUS db_status(BYTE pdrv) { (void)pdrv; return 0; }
static DRESULT db_read(BYTE pdrv, BYTE *b, DWORD s, UINT n) { (void)pdrv; return db_io(0, b, s, n); }
static DRESULT db_write(BYTE pdrv, const BYTE *b, DWORD s, UINT n) { (void)pdrv; return db_io(1, (BYTE *)b, s, n); }
static DRESULT db_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)pdrv;
    switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(DWORD *)buff = (DWORD)card->csd.capacity; return RES_OK;
    case GET_SECTOR_SIZE:  *(WORD *)buff = (WORD)card->csd.sector_size; return RES_OK;
    case GET_BLOCK_SIZE:   return RES_ERROR;
    case CTRL_TRIM: {
        DWORD *r = buff;
        return sdmmc_erase_sectors(card, r[0], r[1] - r[0] + 1, SDMMC_ERASE_ARG) == ESP_OK ? RES_OK : RES_ERROR;
    }
    }
    return RES_ERROR;
}

static void db_install(void)
{
    static const ff_diskio_impl_t impl = { .init = db_init, .status = db_status, .read = db_read,
                                           .write = db_write, .ioctl = db_ioctl };
    if (!db_buf) db_buf = heap_caps_malloc((size_t)DB_SECT * 512, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!db_mx) db_mx = xSemaphoreCreateMutex();
    if (!db_buf || !db_mx) { ESP_LOGW(TAG, "SD: no DMA buffer, stock driver stays"); return; }
    ff_diskio_register(ff_diskio_get_pdrv_card(card), &impl);
    ESP_LOGI(TAG, "SD: own DMA buffer %d bytes, retry on 0x101", DB_SECT * 512);
}

int sd_mount(void)
{
    esp_vfs_fat_sdmmc_mount_config_t mc = {
        .format_if_mount_failed = false,      /* чужую карту не трём */
        .max_files = 6,
        .allocation_unit_size = 16 * 1024,
    };
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    esp_err_t e;

    cfg_load();
    /* Шина SD: частота и ширина из NVS (/api/rev5/sdcfg), по умолчанию 20 МГц и 4 линии. Для разбора сбоев записи
     * (карта «отваливалась» с sdmmc_write_blocks 0x107, 16.12.2026). */
    {
        nvs_handle_t h; uint32_t khz = 0; uint8_t w = 0;
        if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
            nvs_get_u32(h, "sdkhz", &khz); nvs_get_u8(h, "sdw", &w);
            nvs_close(h);
        }
        if (khz >= 400 && khz <= 40000) host.max_freq_khz = (int)khz;
        slot.width = (w == 1 || w == 4) ? w : 4;
        ESP_LOGI(TAG, "SD bus: %d kHz, %d bit", host.max_freq_khz, (int)slot.width);
    }
    slot.clk = SD_CLK; slot.cmd = SD_CMD;
    slot.d0 = SD_D0; slot.d1 = SD_D1; slot.d2 = SD_D2; slot.d3 = SD_D3;
    slot.cd = SD_CD;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    e = esp_vfs_fat_sdmmc_mount(MOUNT, &host, &slot, &mc, &card);
    if (e != ESP_OK) {
        ESP_LOGW(TAG, "no SD card (%s)", esp_err_to_name(e));
        card = 0;
        return -1;
    }
    db_install();
    sd_label[0] = 0;
#if CONFIG_FATFS_USE_LABEL
    {
        char drv[3] = { (char)('0' + ff_diskio_get_pdrv_card(card)), ':', 0 };
        if (f_getlabel(drv, sd_label, NULL) != FR_OK) sd_label[0] = 0;
        for (const char *c = sd_label; *c; c++)
            if (*c < 0x20 || *c > 0x7E) { sd_label[0] = 0; break; }
    }
#endif
    sd_wd_start();
    rom_provision();
    ESP_LOGI(TAG, "SD card: %s, %llu MB, label '%s'", card->cid.name,
             (unsigned long long)card->csd.capacity * card->csd.sector_size / (1024 * 1024), sd_label);
    return 0;
}

/* ------------------------------------------------------------ квазидиск */

static void vvod_tick(void) { board_vvod_extend(); }

static int kd_path(int n, char *p, size_t len)
{
    const char *name = n ? cfg.kd2 : cfg.kd1;
    if (!name[0]) return -1;
    snprintf(p, len, MOUNT "/%s", name);
    return 0;
}

static void fill_one(int n)
{
    char path[sizeof MOUNT + REV5_NAME_MAX + 1];
    FILE *f;
    uint32_t t0 = link_ms();
    int rc;

    if (kd_path(n, path, sizeof path) < 0) return;
    f = fopen(path, "rb");
    if (!f) { ESP_LOGW(TAG, "%s: no such image, quasi-disk %d left as is", path, n + 1); return; }
    rc = kvaz_fill(f, n ? KVAZ2_BASE : KVAZ1_BASE, KVAZ_BYTES, vvod_tick);
    fclose(f);
    if (rc == 0)
        ESP_LOGI(TAG, "%s -> quasi-disk %d in %u ms", path, n + 1, (unsigned)(link_ms() - t0));
    else
        ESP_LOGE(TAG, "%s: FPGA did not take the image", path);
}

/* Изменённые блоки, ещё не сброшенные на карту (5Bh гасит карту ПЛИС при
 * чтении, так что копятся здесь). */
static uint16_t kd_pend;
static uint8_t *setup_saved;            /* квазидиск 10h до настройки; не 0 — настройка идёт (ниже, «настройка с Вектора») */
static uint32_t kd_first_ms, kd_last_ms;

/* Карту читает только этот файл (чтение её гасит); блиттер узнаёт о
 * переписанных блоках отсюда (blit_esp.c). */
__attribute__((weak)) void blit_kd_blocks(uint16_t v) { (void)v; }

static void kd_poll_map(void)
{
    uint8_t m[2];
    uint16_t v;

    combo_kd_dirty(m);
    v = (uint16_t)(m[0] | (m[1] << 8));
    if (!v) return;
    blit_kd_blocks(v);
    if (!kd_pend) kd_first_ms = link_ms();
    kd_last_ms = link_ms();
    kd_pend |= v;
}

/* Опрос карты чаще раза в секунду (блиттер, раз в 2 мс). */
void kvaz_poll_dirty(void)
{
    lock();
    kd_poll_map();
    unlock();
}

/* Залить квазидиски по маске (разряд 0 — 10h, 1 — 11h). */
static int kvaz_fill_mask(int disks)
{
    if (!card) return -1;
    lock();
    if (!kd_begin()) { unlock(); ESP_LOGW(TAG, "quasi-disk fill skipped: another quasi-disk operation is running"); return -1; }
    if (disks & 1) fill_one(0);
    if (disks & 2) fill_one(1);
    kd_poll_map();                      /* залитое — не изменения «Вектора» */
    if (disks & 1) kd_pend &= 0xFF00;   /* чужой диск, не залитый сейчас, свои несохранённые блоки сохраняет */
    if (disks & 2) kd_pend &= 0x00FF;
    kd_end();
    unlock();
    return 0;
}

void kvaz_fill_all(void) { kvaz_fill_mask(3); }

/* Сбросить на карту изменения дисков по маске. */
static int kvaz_flush_mask(int disks)
{
    int n, bad = 0;

    if (!card || !lock_to(LOCK_SRV_MS)) return -1;   /* изменения остаются в kd_pend: следующая попытка их возьмёт */
    if (setup_saved) { unlock(); return -1; }       /* в квазидиске образ настройки или файл с /sd/rom: в образ его нельзя */
    if (!kd_begin()) { unlock(); return -1; }       /* идёт заливка или выгрузка: недозалитый диск в образ не пишем */
    kd_poll_map();
    for (n = 0; n < 2; n++) {
        char path[sizeof MOUNT + REV5_NAME_MAX + 1];
        uint8_t mask = (uint8_t)(kd_pend >> (8 * n));
        uint16_t bits = (uint16_t)((uint16_t)mask << (8 * n));
        FILE *f;
        uint32_t t0 = link_ms();

        if (!(disks & (1 << n)) || !mask || kd_path(n, path, sizeof path) < 0) continue;
        f = fopen(path, "r+b");
        if (!f && errno == ENOENT) f = fopen(path, "w+b");   /* образа ещё нет — заводим; при другой ошибке (ENFILE, карта) не трогаем */
        if (!f) { ESP_LOGE(TAG, "%s: quasi-disk %d not saved", path, n + 1); bad = 1; continue; }
        /* Биты сбрасываются ДО выгрузки: kvaz_dump отпускает замок между кусками, блиттер за это время опрашивает
         * карту и добавляет в kd_pend записи «Вектора» в уже выгруженные блоки. Сбрось мы биты после, эти записи
         * потерялись бы. Не вышло записать, возвращаем биты. */
        kd_pend &= (uint16_t)~bits;
        if (kvaz_save(f, n, mask) < 0) {
            kd_pend |= bits;
            ESP_LOGE(TAG, "%s: quasi-disk %d not saved", path, n + 1);
            bad = 1;
        } else {
            ESP_LOGI(TAG, "%s: quasi-disk %d blocks %02x saved in %u ms", path, n + 1, mask,
                     (unsigned)(link_ms() - t0));
        }
        fclose(f);
    }
    kd_end();
    unlock();
    return bad ? -1 : 0;
}

int kvaz_flush(void) { return kvaz_flush_mask(3); }

/* ------------------------------------------------------------ настройка с «Вектора» */
/* doc/SETUP.md. АР2 при включении: BOOTQ зовёт setup_enter — квазидиск 10h
 * прячется в PSRAM, на его место встаёт образ с SETUP.COM как OS.COM
 * (setup_img.c), boots грузит его. Выход (SETUPX) — setup_leave: квазидиск
 * возвращается, машина перезагружается. Загрузка без АР2 при образе настройки в
 * квазидиске (прошлая настройка не дошла до выхода) — setup_abort: только
 * вернуть. SETUP.COM вшит EMBED_FILES (esp32/main/CMakeLists.txt). Не проверено
 * на плате: порядок и время заливки 256 КБ дважды (~?). */
extern const uint8_t _binary_SETUP_COM_start[];
extern const uint8_t _binary_SETUP_COM_end[];
extern const uint8_t _binary_TEST_COM_start[];   /* кладётся в /sd/rom, пока там нет файла того же размера (rom_provision) */
extern const uint8_t _binary_TEST_COM_end[];

static uint16_t setup_pend;             /* kd_pend до настройки: образ настройки его не трогает */
static int      setup_forced;           /* квазидиск 10h выключен настройкой: на время включали мы */
static uint8_t  setup_dev_orig;
static int      setup_prog;             /* что стоит в квазидиске: 0 настройка, 1 TEST.COM */

static void setup_restore(void)
{
    board_settings_t s;

    if (!setup_saved) return;
    if (kvaz_fill_mem(setup_saved, KVAZ1_BASE, SETUP_KD_BYTES, vvod_tick) != 0)
        ESP_LOGE(TAG, "setup: quasi-disk 1 not restored");
    heap_caps_free(setup_saved);
    setup_saved = 0;
    kd_poll_map();                      /* залитое — не изменения «Вектора» */
    kd_pend = (uint16_t)((kd_pend & 0xFF00) | (setup_pend & 0x00FF));   /* 11h настройка не трогала: его блоки, в том числе новые, остаются */
    if (setup_forced) {                 /* выбор хозяина в настройке (SET) главнее */
        setup_forced = 0;
        board_get(&s);
        if (s.dev_off == (setup_dev_orig & ~DEV_KVAZ1)) { s.dev_off = setup_dev_orig; board_set(&s); }
    }
}

static int enter_prog(int prog, const uint8_t *com, size_t com_len)
{
    uint8_t *img;
    board_settings_t s;
    int ok;

    lock();
    if (!kd_begin()) { unlock(); return -1; }      /* идёт заливка или выгрузка: настройка подождёт, нажать ещё раз */
    if (setup_saved && setup_prog == prog) { kd_end(); unlock(); return 0; }   /* уже идёт: сохранённое не затирать образом */
    if (setup_saved) setup_restore();               /* стоит другая программа: вернуть квазидиск, поставить эту */
    if (cfg.kd_save) kvaz_flush_mask(cfg.kd_save);  /* изменения — на карту, пока они есть */
    setup_saved = heap_caps_malloc(SETUP_KD_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    img = heap_caps_malloc(SETUP_KD_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ok = setup_saved && img
      && setup_image_build(img, com, com_len) == 0
      && kvaz_dump_mem(setup_saved, KVAZ1_BASE, SETUP_KD_BYTES) == 0;
    if (!ok) {
        ESP_LOGE(TAG, "setup: not entered (no PSRAM, bad image or FPGA)");
        heap_caps_free(setup_saved);
        setup_saved = 0;
        heap_caps_free(img);
        kd_end();
        unlock();
        return -1;
    }
    setup_pend = kd_pend;
    setup_prog = prog;
    if (kvaz_fill_mem(img, KVAZ1_BASE, SETUP_KD_BYTES, vvod_tick) != 0) {
        ESP_LOGE(TAG, "setup: image not loaded");
        setup_restore();
    } else {
        kd_poll_map();
        kd_pend = setup_pend;
        board_get(&s);
        if (s.dev_off & DEV_KVAZ1) {                /* выключен — boots не прочёл бы образ */
            setup_dev_orig = s.dev_off;
            s.dev_off &= (uint8_t)~DEV_KVAZ1;
            setup_forced = board_set(&s) == 0;
        }
        ESP_LOGI(TAG, "setup: image in quasi-disk 1, previous content saved");
    }
    heap_caps_free(img);
    ok = setup_saved != 0;
    kd_end();
    unlock();
    return ok ? 0 : -1;
}

void setup_enter(void)
{
    enter_prog(0, _binary_SETUP_COM_start, (size_t)(_binary_SETUP_COM_end - _binary_SETUP_COM_start));
}

/* Клавиша загрузки с файлом: /sd/rom/<имя слота>. Форматы: .com и .rom — двоичный образ, грузится и стартует с 0100h. */
int setup_enter_file(int slot)
{
    char path[sizeof ROM_DIR + REV5_NAME_MAX + 1];
    uint8_t *buf;
    size_t n;
    FILE *f;
    int rc;

    if (!card || slot < 0 || slot >= BD_FILES || !kfile[slot][0]) return -1;
    snprintf(path, sizeof path, ROM_DIR "/%s", kfile[slot]);
    f = fopen(path, "rb");
    if (!f) { ESP_LOGW(TAG, "%s: no such file", path); return -1; }
    buf = heap_caps_malloc(SETUP_MAX_COM + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    n = buf ? fread(buf, 1, SETUP_MAX_COM + 1, f) : 0;
    fclose(f);
    if (n == 0 || n > SETUP_MAX_COM) { ESP_LOGW(TAG, "%s: empty or over %u bytes", path, (unsigned)SETUP_MAX_COM); heap_caps_free(buf); return -1; }
    rc = enter_prog(1 + slot, buf, n);
    heap_caps_free(buf);
    return rc;
}

void setup_abort(void)
{
    lock();
    if (setup_saved) { ESP_LOGW(TAG, "setup: boot without АР2, quasi-disk restored"); setup_restore(); }
    unlock();
}

static int  wf_have, wf_plen, wf_pending;       /* Wi-Fi из настройки: ниже, у rev5_wifi_apply */
static uint32_t wf_restart_at;
/* WebDAV и ключ морды из настройки (STRSET 7..11, DAV и KEY): ниже, у rev5_dav_apply */
static char dav_u[32], dav_p[64], key_h[33], key_salt[17];
static int  dav_plen, dav_uset, dav_pset, key_len;

void setup_leave(void)
{
    board_settings_t s;

    lock();
    if (setup_saved) setup_restore();   /* вход по АР2: квазидиск — на место */
    unlock();                           /* иначе SETUP.COM запущена с диска, как обычная программа */
    board_get(&s);                                  /* как после включения (board_release) */
    if (wf_pending) wf_restart_at = link_ms() + 3000;   /* Wi-Fi сменили: плата перезапустится (wf_tick) */
    if (s.boot != BOOT_ROM && board_loader(LOADER_BOOT) == 0) return;
    board_keys(KEY_VVOD);
}

/* Раз в секунду: «Вектор» две секунды не писал — сбросить; пишет без
 * перерыва — всё равно раз в минуту. */
static void kd_save_tick(void)
{
    if (wf_pending && link_ms() >= wf_restart_at && wf_restart_at) esp_restart();
    if (!cfg.kd_save || setup_saved) return;   /* в настройке в квазидиске — её образ */
    kd_poll_map();
    if (!kd_pend) return;
    if (link_ms() - kd_last_ms >= 2000 || link_ms() - kd_first_ms >= 60000) kvaz_flush_mask(cfg.kd_save);
}

static void kd_vvod_apply(void)
{
    board_boot_kd(card && cfg.kd_vvod && (cfg.kd1[0] || cfg.kd2[0]));
}

/* ВВОД+БЛК с клавиатуры: ПЛИС уже держит ВВОД (hdl/top.v, kd_req). */
static void kd_vvod_reload(void)
{
    uint32_t t0 = link_ms();
    int loader;

    setup_abort();                      /* сброс из настройки: квазидиск — на место */
    if (cfg.kd_save) kvaz_flush_mask(cfg.kd_save);   /* сперва не потерять изменения */
    kvaz_fill_mask(cfg.kd_vvod);
    loader = board_release_vvod() == 1;
    ESP_LOGI(TAG, "keyboard ВВОД: quasi-disk reloaded in %u ms, %s", (unsigned)(link_ms() - t0),
             loader ? "booting the substitute loader" : "booting from ROM");
}

/* ------------------------------------------------------------ винт */

static uint32_t last_cmd_ms, seen_cmds;
static volatile int touched;

static int cpu_touched(void) { return touched; }
static int cpu_quiet(void)   { return link_ms() - last_cmd_ms > 2000; }
static void cpu_forget(void) { touched = 0; }

static int rd(void *ctx, uint32_t lba, uint8_t *buf) { (void)ctx; return ata_read(lba, buf); }
static int wr(void *ctx, uint32_t lba, const uint8_t *buf) { (void)ctx; return ata_write(lba, buf); }

static hdd_disk_t disk;
static int hdd_mode;                    /* 0 — нет винта, 1 — vector.hdd, 2 — папка fdd */

/* Опрос раз в такт FreeRTOS (1 мс в rev5, sdkconfig.defaults.rev5): это и
 * есть задержка ответа на команду «Вектора»; внутри команды hdd_emu.c ждёт
 * машину сам. Раз в секунду — проверка, что ПЛИС помнит привод (после
 * перезаливки по XVC она его забывает), и запись изменений квазидиска.
 * Буферы ПЛИС делят винт и квазидиск, поэтому всё — в одной задаче. */
static int has_disk;

static void rev5_task(void *arg)
{
    uint32_t last = link_ms();
    (void)arg;
    for (;;) {
        int r;
        hangwd_beat(HW_RTASK);
        lock();
        r = hdd_emu_poll();
        if (hdd_emu_stat.cmds != seen_cmds) {
            seen_cmds = hdd_emu_stat.cmds;
            last_cmd_ms = link_ms();
            touched = 1;
        }
        if (r == 2 && (combo_vfd_state() & VFD_KDREQ)) kd_vvod_reload();
        if (link_ms() - last >= 1000) {
            uint8_t f;
            last = link_ms();
            if (has_disk && combo_emu_flags(&f) == 0 && !(f & EF_MASTER)) {
                ESP_LOGW(TAG, "FPGA forgot the drive, announcing it again");
                hdd_emu_start(&disk);
            }
            kd_save_tick();
        }
        unlock();
        if (ps_wait) {                  /* ждущий берёт замок первым: не дольше 4 мс, на этом ядре отдаём процессор */
            int w;
            for (w = 0; ps_wait && w < 4; w++) { esp_rom_delay_us(100); if (ps_wait) vTaskDelay(1); }
        }
        if (r != 1) vTaskDelay(1);
    }
}

static int disk_open(void)
{
    static uint8_t s0[ATA_SECTOR];
    ata_dev_t dev;
    int e;

    /* Один образ винта — если он есть; иначе винт из папки дискет. */
    e = ataf_open(HDD_PATH, 0);
    if (e) {
        e = ataf_open_folder(FDD_DIR, cfg.sys);
        if (e) { ESP_LOGW(TAG, "no %s and no disks in %s: the Vector sees no hard disk", HDD_PATH, FDD_DIR); return -1; }
        hdd_mode = 2;
        ESP_LOGI(TAG, "hard disk from %s: %d disks, system tracks from %s", FDD_DIR, hfold_disks(),
                 cfg.sys[0] ? cfg.sys : "nowhere (E5)");
    } else hdd_mode = 1;
    ata_init(&dev);

    /* Геометрия — из заголовка винта (doc/HDD.md: 80h секторов на дорожке,
     * 81h головок): по ней МикроДОС считает CHS. Нет заголовка — 16 x 63. */
    disk.sectors = dev.sectors;
    disk.heads = 16; disk.spt = 63;
    if (ata_read(0, s0) == ATA_OK && s0[0x80] && s0[0x81] && s0[0x81] <= 16) {
        disk.spt = s0[0x80];
        disk.heads = s0[0x81];
    }
    disk.read = rd; disk.write = wr; disk.ctx = 0;
    disk.model = "ComboLite rev5 SD image";
    ataf_set_cpu(cpu_touched, cpu_quiet, cpu_forget);

    if (hdd_emu_start(&disk) < 0) { ESP_LOGE(TAG, "FPGA did not answer"); return -1; }
    ESP_LOGI(TAG, "hard disk %s: %u sectors, %u heads x %u sectors",
             hdd_mode == 1 ? HDD_PATH : FDD_DIR, (unsigned)disk.sectors, disk.heads, disk.spt);
    return 0;
}

/* WebDAV к карте: только с картой, включённым и с заданным паролем. */
static int dav_ready(void)
{
    static const uint8_t zero[32];
    return card && cfg.dav_on && memcmp(cfg.dav_hash, zero, sizeof zero);
}

/* Правка через WebDAV: открытые файлы винта из папки — забыть. */
static void dav_changed(const char *rel)
{
    if (!strncmp(rel, "/fdd/", 5)) { ataf_forget(); hdd_emu_invalidate(); }
    ESP_LOGI(TAG, "WebDAV changed %s", rel);
}

static void dav_apply(void)
{
    dav_on_change(dav_changed);
    dav_config(dav_ready() ? MOUNT : 0, dav_ready(), cfg.dav_hash);
}

/* Один и тот же .fdd живёт и дискетой винта, и образом виртуального дисковода, у каждого свой FILE и свои буферы
 * (19.12.2026). Приоритет у дисковода: пока образ в нём смонтирован, запись в него по пути винта отклоняется (у машины
 * ошибка диска, как на дискете с защитой от записи), читать с винта можно. Правку файла через дисковод винт забывает:
 * закрывает открытые файлы и упреждённый сектор. */
static void fdd_changed(void) { ataf_forget(); hdd_emu_invalidate(); }
static int hfold_guard(int n)
{
    const char *nm = hfold_name(n);
    char p[sizeof FDD_DIR + REV5_NAME_MAX + 1];
    if (!nm) return 0;
    snprintf(p, sizeof p, FDD_DIR "/%s", nm);
    return vfd_is_path(p);
}

/* Виртуальный дисковод: образ из папки fdd, буква — в ПЛИС. */
static void vfd_apply(void)
{
    vfd_set_write_hook(fdd_changed);
    hfold_set_write_guard(hfold_guard);
    char p[sizeof FDD_DIR + REV5_NAME_MAX + 1];
    int on = card && cfg.vfd_letter && cfg.vfd[0];
    if (on) {
        snprintf(p, sizeof p, FDD_DIR "/%s", cfg.vfd);
        on = vfd_start(p, 0) == 0;
    } else vfd_stop();
    board_set_vfd(on ? cfg.vfd_letter : 0);
    fdd_changed();
}

/* Статика по указателю для зеркала экрана (fw/board.h: бордюр, номер кадра,
 * звук) — переносом блока по 512 байт, буфер 0 под замком. */
static int sram_read(uint32_t xaddr, uint8_t *dst, int len)
{
    uint8_t blk[COMBO_SECTOR];
    int rc = 0, off;

    lock();
    combo_xaddr(xaddr);
    for (off = 0; off < len && rc >= 0; off += COMBO_SECTOR) {
        int n = len - off < COMBO_SECTOR ? len - off : COMBO_SECTOR;
        combo_block_read_n(0);
        rc = combo_block_wait();
        if (rc >= 0) { combo_buf_read_n(0, blk); memcpy(dst + off, blk, (size_t)n); }
    }
    unlock();
    return rc < 0 ? -1 : 0;
}

/* Блоки по 512 байт по списку адресов — снимок кадра из PSRAM (board.c,
 * screen_ps). Конвейером на двух буферах ПЛИС: пока она тянет блок k в один,
 * ESP по четырём линиям забирает блок k - 1 из другого. Указатель ставим,
 * только когда перенос стоит: esp_mem.v берёт его между словами, и посреди
 * блока он сбил бы перенос. */
static int ps_blocks(const uint32_t *xa, int n, uint8_t *dst)
{
    int k, rc = 0;

    if (n <= 0) return 0;
    lock();
    combo_xaddr(xa[0]);
    combo_block_read_n(0);
    rc = combo_block_wait();
    for (k = 1; k <= n && rc >= 0; k++) {
        if (k < n) { combo_xaddr(xa[k]); combo_block_read_n(k & 1); }
        combo_buf_read_n((k - 1) & 1, dst + (size_t)(k - 1) * COMBO_SECTOR);
        if (k < n) rc = combo_block_wait();
    }
    unlock();
    return rc < 0 ? -1 : 0;
}

/* Передача замка (19.12.2026). Задача винта держит замок всю команду, а между командами отпускает на мгновение, и ожидающий
 * (блиттер: курсор, выгрузка) его не успевал взять: при чтении списка дискет блиттер ждал замок 80% времени. ps_wait —
 * сколько задач ждут через ps_lock; rev5_task после команды не берёт замок снова, пока ждущий его не получил. */
static void ps_lock(int on) { if (on) { ps_wait++; lock(); ps_wait--; } else unlock(); }

/* Слежение за изменёнными строками снимка (board.c, board_snap_track): пока
 * экран смотрят дельтой (board_screen_delta не дольше 2 с назад), берём карту
 * и отметки каждого кадра машины — иначе между запросами браузера кадр
 * пропадёт и следующий ответ будет целым. Опрос — раз в 4 мс: снимок живёт
 * 22 мс после конца кадра. Блок отметок — 512 байт под замком, ~0,3 мс. */
static void snap_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (link_ms() - board_snap_used() > 2000) { vTaskDelay(pdMS_TO_TICKS(50)); continue; }
        lock();
        board_snap_track();
        unlock();
        vTaskDelay(pdMS_TO_TICKS(4));
    }
}

/* Статика по указателю — запись: шрифт текстового режима (board_text_font).
 * Хвост короче блока дописывается нулями: пишется всегда целый блок. */
static int sram_write(uint32_t xaddr, const uint8_t *src, int len)
{
    uint8_t blk[COMBO_SECTOR];
    int rc = 0, off;

    lock();
    combo_xaddr(xaddr);
    for (off = 0; off < len && rc >= 0; off += COMBO_SECTOR) {
        int n = len - off < COMBO_SECTOR ? len - off : COMBO_SECTOR;
        memset(blk, 0, sizeof blk);
        memcpy(blk, src + off, (size_t)n);
        combo_buf_write_n(0, blk);
        combo_block_write_n(0);
        rc = combo_block_wait();
    }
    unlock();
    return rc < 0 ? -1 : 0;
}

/* ------------------------------------------------------ проигрыватель PCM
 * hdl/pcm.v, fw/pcm_play.h. Своя задача: раскладка MP3 и MOD в отсчёты —
 * миллисекунды процессора, винт их ждать не должен. Замок — только на обмен
 * с ПЛИС: буфер 0 тот же, что у винта и зеркала экрана. */
static int pcm_xchg(void *ctx, uint8_t ctl, uint16_t lim, uint16_t *rp, int *mail)
{
    int rc;
    (void)ctx;
    lock();
    rc = combo_pcm(ctl, lim, rp, mail);
    unlock();
    return rc;
}

static int pcm_ring_write(void *ctx, int b, const uint8_t *data)
{
    int rc;
    (void)ctx;
    lock();
    combo_xaddr(PCM_RING + (uint32_t)b * PCM_BLK);
    combo_buf_write_n(0, data);
    combo_block_write_n(0);
    rc = combo_block_wait();
    unlock();
    return rc < 0 ? -1 : 0;
}

/* ПАПКИ music (MP3.COM, rev4 b10584a): текущая папка проигрывателя, списки и
 * обход «подряд» — music.c. Её состояние делят задача канала (vchan_esp.c:
 * войти, список, играть) и задача проигрывателя (почта, открытие, очередь) —
 * под замком mus_mx. Задача проигрывателя на замке не висит, пока звучит:
 * очередь трогает только через xSemaphoreTake без ожидания. Функции pcm4_*
 * — те же, что даёт rev4 (pcm4.c): их зовёт vchan.c. */
static SemaphoreHandle_t mus_mx;
static TaskHandle_t pcm_th;
static int pcm_started;
static volatile int tone_req = -1;      /* тест звука с «Вектора» (настройка): 0 левый, 1 правый; -1 нет */
int rev5_pcm_tone(int right) { if (rev5_pcm_off()) return -1; tone_req = right & 1; return 0; }
static volatile int mus_req;            /* почта от канала: байт + 100h; 0 — нет */
static int  mus_lock(TickType_t t)
{
    if (!mus_mx) return 0;
    if (t == portMAX_DELAY) { HANGWD_TAKE(mus_mx, "mus"); return 1; }
    return xSemaphoreTake(mus_mx, t) == pdTRUE;
}
static void mus_unlock(void) { xSemaphoreGive(mus_mx); }

static void mus_init(void)
{
    static StaticSemaphore_t b;
    if (mus_mx) return;
    mus_mx = xSemaphoreCreateMutexStatic(&b);
    hangwd_lock_register("mus", mus_mx);
    music_root(MUSIC_DIR);
}

/* Дорожка n — n-я дорожка текущей папки (или той, что назвала очередь):
 * по алфавиту без учёта регистра, имена с точки (._x.mp3 мака) не видны.
 * Путь — на стеке задачи проигрывателя (24 КБ в PSRAM). */
static int pcm_open(void *ctx, int n, pcm_src_t *src)
{
    char path[sizeof MUSIC_DIR + MUSIC_PATH + MUSIC_NAME];
    int rc;
    (void)ctx;
    mus_init();
    if (!card || !mus_lock(pdMS_TO_TICKS(2000))) return -1;
    rc = music_track_path(n, path, sizeof path);
    mus_unlock();
    if (rc == 0) {
        rc = pcm_src_open(path, src);
        ESP_LOGI(TAG, "track %d: %s%s", n, path, rc ? " - cannot play" : "");
    }
    else ESP_LOGW(TAG, "track %d: no such track in the player's folder", n);
    return rc;
}

/* TRACKS и TNAME старого MP3.COM: дорожки текущей папки без подпапок,
 * 1..127, как у почты. -1 — карты или папки нет. */
typedef struct { void (*fn)(void *ctx, const char *name); void *ctx; } trk_cb_t;
static void trk_only(void *c, const char *name, int dir)
{
    trk_cb_t *t = c;
    if (!dir) t->fn(t->ctx, name);
}
int pcm4_tracks(void (*fn)(void *ctx, const char *name), void *ctx)
{
    trk_cb_t t = { fn, ctx };
    int nf, nt, rc;
    mus_init();
    if (!card || !mus_lock(pdMS_TO_TICKS(10000))) return -1;
    rc = music_list(trk_only, &t, &nf, &nt);
    mus_unlock();
    return rc < 0 ? -1 : nt;
}

/* pcm4_cd: 0 — остаться, 1 — в подпапку i, 2 — наверх, 3 — в корень;
 * >= 0 — удалось (наверх — номер папки, из которой вышли), -1 — нет такой,
 * -2 — глубже MUSIC_DEPTH или путь длинен. */
int pcm4_cd(int act, int i)
{
    int rc = 0;
    mus_init();
    if (act == 0) return 0;                     /* прочесть: карты нет — пустой список, не отказ */
    if (!card || !mus_lock(pdMS_TO_TICKS(10000))) return -1;
    if (act == 1) rc = music_enter(i);
    else if (act == 2) rc = music_up();
    else if (act == 3) music_home();
    mus_unlock();
    return rc;
}

int pcm4_list(void (*fn)(void *ctx, const char *name, int dir), void *ctx, int *nf, int *nt,
              int *depth, char *cwd, int max)
{
    int rc;
    mus_init();
    *nf = *nt = *depth = 0;
    if (max > 0) cwd[0] = 0;
    if (!card || !mus_lock(pdMS_TO_TICKS(10000))) return -1;
    rc = music_list(fn, ctx, nf, nt);
    *depth = music_depth();
    snprintf(cwd, (size_t)max, "%s", music_cwd());
    mus_unlock();
    return rc;
}

/* Играть дорожку n текущей папки в режиме m: почту отдаёт задача
 * проигрывателя. -1 — n или m вне пределов, -2 — проигрывателя нет. */
int pcm4_play(int n, int m)
{
    int c;
    mus_init();
    if (!pcm_started) return -2;
    if (!mus_lock(pdMS_TO_TICKS(10000))) return -1;
    c = music_play(n, m);
    mus_unlock();
    if (c < 0) return -1;
    mus_req = 0x100 | c;
    if (pcm_th) xTaskNotifyGive(pcm_th);
    return 0;
}

void pcm4_mode(int m)
{
    mus_init();
    if (!mus_lock(pdMS_TO_TICKS(10000))) return;
    music_mode(m);
    mus_unlock();
}

/* Что играет: N или 80h + N в своей папке (0 — ничего), here — она
 * текущая, chg — номер смены дорожки, seq — очередь «подряд» идёт. */
int pcm4_playing(int *here, unsigned *chg, int *mode, int *seq, int *vol, char *path, int max)
{
    int now = pcm_track_now();
    mus_init();
    *vol = pcm_volume_now();
    *here = 0; *chg = 0; *mode = 0; *seq = 0;
    if (max > 0) path[0] = 0;
    if (!mus_lock(pdMS_TO_TICKS(10000))) return now;
    *here = music_now_here();
    *chg = music_changes();
    *mode = music_get_mode();
    *seq = music_seq_on();
    music_now_path(path, max);
    mus_unlock();
    return now;
}

int pcm4_now(int *vol)
{
    *vol = pcm_volume_now();
    return pcm_track_now();
}

/* Виток очереди в задаче проигрывателя: почта от канала, потом — не пора
 * ли следующую дорожку. */
static void mus_step(void)
{
    int c = mus_req;
    if (c) {
        mus_req = 0;
        pcm_command(c & 0xFF);
        if (mus_lock(portMAX_DELAY)) { music_issued(pcm_cmd_serial()); mus_unlock(); }
    }
    if (!mus_lock(0)) return;                   /* канал читает папку — в другой раз */
    c = music_poll((pcm_state() & PCM_ST_PLAY) != 0, pcm_cmd_serial());
    mus_unlock();
    if (c > 0) {
        pcm_command(c);
        if (mus_lock(portMAX_DELAY)) { music_issued(pcm_cmd_serial()); mus_unlock(); }
    }
}

static int pcm_open_mem(void *ctx, uint8_t *const *d, const long *have, long size, pcm_src_t *src)
{
    (void)ctx;
    return pcm_src_open_mem(d, have, size, src);
}

/* ОЗУ «Вектора» — зеркало в DD6B, страница 0, в порядке адресов процессора.
 * Кусками по 2 КБ: замок между ними отпускается, винт ждёт не дольше. */
static int pcm_mem_read(void *ctx, uint16_t a, uint8_t *dst, int n)
{
    (void)ctx;
    while (n > 0) {
        int k = n > 2048 ? 2048 : n;
        if (sram_read(0x80000u | a, dst, k) < 0) return -1;
        a = (uint16_t)(a + k); dst += k; n -= k;
    }
    return 0;
}

/* Сон задачи — по таймеру ESP, а не vTaskDelay: тик FreeRTOS 10 мс, и
 * pdMS_TO_TICKS(1) и (5) дают 0 — задача крутилась без сна, и сторож задач
 * перезагружал ESP (так было на rev4 14.11.2026, fw/pcm4.c). */
static esp_timer_handle_t pcm_tmr;
static void pcm_wake(void *arg) { (void)arg; xTaskNotifyGive(pcm_th); }
static void pcm_sleep_ms(int ms)
{
    if (!pcm_tmr || esp_timer_start_once(pcm_tmr, (uint64_t)ms * 1000u) != ESP_OK) {
        vTaskDelay(1);
        return;
    }
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100) + 1);
}

/* Журнал проигрывателя (события pcm_event, сторож) печатает своя задача:
 * ESP_LOGI из задачи pcm ждал бы UART на 115200 десятки миллисекунд, а запас
 * кольца в режиме игры — 46 мс (rev4, 14.11.2026, fw/pcm4.c). */
static TaskHandle_t pcm_log_th;
static char pcm_wd_txt[400];
static volatile int pcm_wd_new;
static void pcm_log_task(void *arg)
{
    (void)arg;
    for (;;) {
        long long t;
        unsigned op, a, b;
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (pcm_wd_new) { pcm_wd_new = 0; ESP_LOGW(TAG, "%s", pcm_wd_txt); }
        while (pcm_event(&t, &op, &a, &b))
            ESP_LOGI(TAG, "ev %lld.%03lld %s %02X %02X %02X", t / 1000000, t / 1000 % 1000,
                     op == 0x200 ? "reset" : op == 0x201 ? "watchdog" : op == 0x100 ? "mail"
                     : op == 0x300 ? "copy start" : op == 0x301 ? "copy done (0.1 s)"
                     : op == 0x302 ? "copy failed" : "op",
                     op & 0xFF, a, b);
    }
}

/* ------------------------------------------------------------ копировщик
 * doc/COPY.md, ядро — cpy.c. «Вектор» шлёт в 3Eh 80h и адрес блока
 * параметров (почта в ПЛИС, команда SPI 0x51); ESP читает секторы винта своей
 * задачей (cpy_rd_task) в очередь и дописывает их в ячейку проигрывателя из
 * задачи проигрывателя (pcm_play не делится между задачами). Ячейки у rev5
 * только в PSRAM (slot_file нет), поэтому всегда копия, ссылки на секторы, как
 * у ячеек-файлов rev4, нет. Почта есть в каждой ПЛИС rev5 с проигрывателем:
 * опознания нет. Выключатель — настройка платы cpy_off. */
#define CPY_Q    32                     /* секторов в очереди (16 КБ, PSRAM) */
/* Под звуком — по CPY_PLAY секторов за шаг. У rev4 (main) было 2 и только при
 * запасе кольца от 12 блоков: там ячейка — файл на карте через мост, ~3 мс на
 * сектор. У rev5 дописывание — memcpy в PSRAM, а запас кольца в режиме игры
 * — PCM_GAME_AHEAD (8): условие rev4 под игровой музыкой не пустило бы
 * копирование вовсе. */
#define CPY_PLAY 8
static TaskHandle_t cpy_th;
static volatile int cpy_want = 1;       /* настройка: копировщик включён */

static int cpy_sec(void *ctx, uint32_t lba, uint8_t *buf)
{
    (void)ctx;
    /* ata_file.c держит свой замок: буферы ПЛИС (lock) чтению с карты не
     * нужны, и задача винта и кольцо проигрывателя его не ждут */
    return has_disk && ata_read(lba, buf) == ATA_OK ? 0 : -1;
}
static int cpy_mem(void *ctx, uint16_t a, uint8_t *dst, int n) { return pcm_mem_read(ctx, a, dst, n); }
static long cpy_room(void *ctx, int k) { (void)ctx; return pcm_slot_room(k); }
static int cpy_app(void *ctx, int k, const uint8_t *d, int n) { (void)ctx; return pcm_slot_append_buf(k, d, n); }
static int cpy_xchg(void *ctx, uint8_t ctl, int *mail)
{
    int rc;
    (void)ctx;
    lock();
    rc = combo_cpy(ctl, mail);
    unlock();
    return rc;
}
static void cpy_wake(void *ctx) { (void)ctx; if (cpy_th) xTaskNotifyGive(cpy_th); }
static void cpy_ev(void *ctx, unsigned op, unsigned a, unsigned b) { (void)ctx; pcm_event_add(op, a, b); }
static uint32_t cpy_ms(void *ctx) { (void)ctx; return link_ms(); }
static const cpy_ops_t cpy_ops = { cpy_sec, cpy_mem, cpy_room, cpy_app, cpy_xchg, cpy_wake, cpy_ev, cpy_ms, 0 };

/* Чтение секторов в очередь. Приоритет 2 — ниже задачи винта (3): машина
 * читает винт сама, и её команды важнее. */
static void cpy_rd_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
        cpy_read();
    }
}

static int cpy_start(void)
{
    cpy_sec_t *q = heap_caps_malloc(CPY_Q * sizeof *q, MALLOC_CAP_SPIRAM);
    if (!q) { ESP_LOGE(TAG, "copier: no memory for the queue"); return -1; }
    cpy_init(&cpy_ops, q, CPY_Q);
    if (xTaskCreate(cpy_rd_task, "cpy", 3584, 0, 2, &cpy_th) != pdPASS) {
        ESP_LOGE(TAG, "copier: no reader task");
        cpy_th = 0;
        return -1;
    }
    return 0;
}

/* Выключатель (настройка платы cpy_off, board_set): исполняет задача
 * проигрывателя — копировщик живёт только в ней. Выключенный пишет в ПЛИС
 * состояние 0: программа на «Векторе» видит плату без копировщика и льёт
 * ячейки сама. */
void hdd_esp_copier(int on)
{
    cpy_want = on != 0;
    if (pcm_th) xTaskNotifyGive(pcm_th);
}

int hdd_esp_cpy_state(int *hw, int *on)
{
    *hw = cpy_th != 0;
    *on = cpy_th != 0 && cpy_enabled();
    return 0;
}

/* Виток копировщика в задаче проигрывателя; 1 — копирует (спать мало). */
static int cpy_step(void)
{
    int rp, wb, st, gm, src, r;
    if (!cpy_th) return 0;
    if (cpy_want != cpy_enabled()) {
        cpy_enable(cpy_want);
        ESP_LOGI(TAG, "%s", cpy_want ? "copier: port 3Eh" : "copier off");
    }
    pcm_debug(&rp, &wb, &st, &gm, &src);
    r = cpy_tick(src ? CPY_PLAY : CPY_Q);
    /* копирует — значит, игра грузится, а не висит: пинок сторожу режима игры */
    if (cpy_busy()) pcm_kick();
    return r > 0;
}

static int pcm_was_off;

static void pcm_task(void *arg)
{
    uint32_t resets = hdd_emu_stat.resets;
    (void)arg;
    pcm_th = xTaskGetCurrentTaskHandle();
    for (;;) {
        int r, cp_run;
        /* сброс «Вектора» (винт видит EF_RESET): музыку и режим игры — сразу;
         * громкости смесителя — из настроек заново (программа могла
         * приглушить источник портом 3Dh), как main pcm4.c; копирование —
         * долой */
        if (hdd_emu_stat.resets != resets) {
            resets = hdd_emu_stat.resets; pcm_machine_reset(); board_mix_reapply(); cpy_reset();
        }
        /* выключен в настройке (rev5_cfg pcm_off): музыку и режим игры — долой, один раз, и больше не обслуживаем */
        if (rev5_pcm_off()) {
            if (!pcm_was_off) { pcm_was_off = 1; pcm_machine_reset(); ESP_LOGI(TAG, "pcm off"); }
            r = 0;
        } else {
            if (pcm_was_off) { pcm_was_off = 0; ESP_LOGI(TAG, "pcm on"); board_mix_reapply(); }
            r = pcm_tick(8);
            mus_step();
            if (tone_req >= 0) { int c = tone_req; tone_req = -1; pcm_test_tone(c); }
        }
        cp_run = cpy_step();
        {
            const char *w = pcm_wd_report();
            if (w) { snprintf(pcm_wd_txt, sizeof pcm_wd_txt, "%s", w); pcm_wd_new = 1; }
            if (pcm_log_th && (w || pcm_event_pending())) xTaskNotifyGive(pcm_log_th);
        }
        /* 2 — идёт почта («Вектор» ждёт каждого байта) или режим игры:
         * эффект должен зазвучать не позже 20 мс после OUT. Копировщик
         * включён — не реже раза в 5 мс: «Вектор» ждёт каждого байта
         * почты 3Eh. */
        pcm_sleep_ms(r == 2 || cp_run ? 1 : r == 1 ? 5 : cpy_enabled() ? 5 : 20);
    }
}

/* Играет или включён режим игры — проверка обновлений по расписанию
 * (update.c) ждёт, как на rev4 (pcm4_busy в pcm4.c): ячейки здесь в PSRAM, но
 * TLS берёт ~25 КБ внутренней кучи, а задача update старше задачи pcm, и
 * рукопожатие с проверкой RSA отнимало бы у неё процессор. */
int pcm4_busy(void)
{
    int rp, wblk, st, gm, src;
    pcm_debug(&rp, &wblk, &st, &gm, &src);
    return gm || (pcm_state() & PCM_ST_PLAY);
}

static void pcm_start(void)
{
    static const pcm_ops_t ops = { pcm_xchg, pcm_ring_write, pcm_open, pcm_open_mem, pcm_mem_read, 0,
                                   0, 0, 0, 0, 0 };   /* ячейки — в PSRAM */
    uint16_t rp;
    int mail;
    if (pcm_started || pcm_xchg(0, 0, 0, &rp, &mail) != 0) return;
    mus_init();
    pcm_init(&ops);
    pcm_started = 1;
    /* minimp3 кладёт рабочую область кадра (~16 КБ) на стек: стек — 24 КБ,
     * в PSRAM (SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY). Флеш задача не пишет. */
    {
        const esp_timer_create_args_t ta = { .callback = pcm_wake, .name = "pcm" };
        if (esp_timer_create(&ta, &pcm_tmr) != ESP_OK) pcm_tmr = 0;
    }
    xTaskCreate(pcm_log_task, "pcmlog", 3072, 0, 1, &pcm_log_th);
    {
        board_settings_t bs;
        board_get(&bs);
        cpy_want = !bs.cpy_off;
    }
    cpy_start();                        /* включит задача проигрывателя (cpy_step) */
    xTaskCreateWithCaps(pcm_task, "pcm", 24576, 0, 2, 0, MALLOC_CAP_SPIRAM);
    ESP_LOGI(TAG, "PCM player: port 3Ch, tracks in %s", MUSIC_DIR);
}

int hdd_esp_start(void)
{
    static int started;

    board_sram_fn = sram_read;
    board_sram_wr_fn = sram_write;
    board_ps_fn = ps_blocks;
    kvaz_yield = kd_yield;                      /* и замок буферов между кусками образа не держится */
    kvaz_progress = srvwd_beat;                 /* образ квазидиска на медленной карте: сервер не завис */
    board_ps_lock = ps_lock;
    /* шрифт текстового режима: при старте; после перезаливки ПЛИС — board_reapply */
    if (board_text_font() == 0) ESP_LOGI(TAG, "text mode font loaded");

    if (card) has_disk = disk_open() == 0;
    kd_vvod_apply();
    vfd_apply();
    dav_apply();
    if (!started) {
        started = 1;
        xTaskCreate(rev5_task, "rev5", 4096, 0, 3, 0);
        xTaskCreate(snap_task, "snap", 3072, 0, 3, 0);
    }
    pcm_start();
    return has_disk ? 0 : -1;
}

/* ------------------------------------------- файлы карты для морд (http.c)
 * /api/sd/... и /api/hdd/... — общие с rev4: морды правят набор дискет
 * винта-папки файлами. Здесь — корень карты, имена дискет и правка папки под
 * замком винта. */
const char *card_root(void) { return card ? MOUNT : 0; }
int fold_active(void) { return card && has_disk && hdd_mode == 2; }

int fold_names(int (*fn)(void *ctx, int n, const char *name), void *ctx)
{
    int n, k;
    if (!fold_active()) return -1;
    k = hfold_disks();
    for (n = 1; n <= k; n++) if (fn(ctx, n, hfold_name(n) ? hfold_name(n) : "")) break;
    return k;
}

static void rescan_locked(void)
{
    ataf_rescan();
    disk.sectors = hfold_sectors();
    hdd_emu_start(&disk);
}

int fold_rescan(void)
{
    if (!fold_active() || !lock_to(LOCK_SRV_MS)) return -1;
    rescan_locked();
    unlock();
    ESP_LOGI(TAG, "rescan of %s: %d disks", FDD_DIR, hfold_disks());
    return hfold_disks();
}

/* Переименовали образ системных дорожек или дисковода — настройки за ним,
 * иначе системная область винта стала бы E5h, а дисковод — пустым. */
static void follow(const char *from, const char *to)
{
    rev5_cfg_t c = cfg;
    const char *a, *b;
    int ch = 0;
    if (!from || !to || strncmp(from, "/fdd/", 5) || strncmp(to, "/fdd/", 5)) return;
    a = from + 5; b = to + 5;
    if (strchr(a, '/') || strchr(b, '/') || strlen(b) >= sizeof c.sys) return;
    if (c.sys[0] && !strcasecmp(c.sys, a)) { snprintf(c.sys, sizeof c.sys, "%s", b); ch = 1; }
    if (c.vfd[0] && !strcasecmp(c.vfd, a)) { snprintf(c.vfd, sizeof c.vfd, "%s", b); ch = 1; }
    if (!ch) return;
    if (rev5_cfg_set(&c) == 0) {
        hfold_set_sys(cfg.sys);
        ESP_LOGI(TAG, "renamed %s -> %s: settings follow", a, b);
    }
}

int fold_change(int (*fn)(void *ctx), void *ctx, const char *from, const char *to, int rescan)
{
    int r, vfd_hit;
    if (!lock_to(LOCK_SRV_MS)) return -1;       /* срок: сервер однопоточный; вызывающий отвечает 503 */
    /* Удаляют (from без to) образ, что держит виртуальный дисковод: его открытый файл после unlink писал бы
     * в освобождённые кластеры (FF_FS_LOCK = 0, FatFs открытый файл удалить даёт). Закрыть до, открыть после:
     * файла нет — дисковод выключится. */
    vfd_hit = from && !to && cfg.vfd[0] && !strncmp(from, "/fdd/", 5) && !strcasecmp(from + 5, cfg.vfd);
    if (vfd_hit) vfd_stop();
    ataf_forget();                              /* файлы дискет закрыты на время правки */
    r = fn(ctx);
    hdd_emu_invalidate();                       /* сектор, ушедший вперёд в буфер ПЛИС, мог смениться под правкой */
    if (!r) follow(from, to);
    if (vfd_hit) vfd_apply();
    if (rescan && fold_active()) rescan_locked();
    unlock();
    return r;
}

/* ------------------------------------------------------------ морда
 *
 *   GET  /api/rev5                 настройки, карта, образы на ней, задание
 *   POST /api/rev5?kd_vvod=&kd_save=&kd1=&kd2=     настройки (что не названо — как было)
 *   POST /api/rev5/kd/save         изменения квазидисков — в их образы сейчас же
 *   POST /api/rev5/kd/fill[?mask=1|2|3]   залить квазидиски из образов kd1/kd2 сейчас и перезапустить машину (как ВВОД+БЛК)
 *   POST /api/rev5/kd/saveas?n=1&name=x.edd        квазидиск n целиком — в новый образ
 *   POST /api/rev5/fdd/snap?drive=0&name=x.fdd     снять живую дискету (задание)
 *   POST /api/rev5/fdd/write?drive=0&name=x.fdd    записать образ на дискету (задание)
 * Задание одно на всю плату; его ход — в GET /api/rev5, поле job. */

static int qstr(const char *q, const char *name, char *out, size_t max)
{
    size_t n = strlen(name), k = 0;
    const char *p = q;

    while (p && *p) {
        if (!strncmp(p, name, n) && p[n] == '=') {
            p += n + 1;
            while (*p && *p != '&' && k + 1 < max) {
                if (*p == '%' && p[1] && p[2]) {
                    char h[3] = { p[1], p[2], 0 };
                    out[k++] = (char)strtol(h, 0, 16);
                    p += 3;
                } else { out[k++] = *p == '+' ? ' ' : *p; p++; }
            }
            out[k] = '\0';
            return 1;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    return 0;
}

static int qnum(const char *q, const char *name, int dflt)
{
    char b[12];
    return qstr(q, name, b, sizeof b) ? atoi(b) : dflt;
}

static int img_name_ok(const char *n, const char *ext)
{
    size_t l = strnlen(n, REV5_NAME_MAX);
    return l > 4 && l < REV5_NAME_MAX && !strchr(n, '/') && !strchr(n, '\\') && n[0] != '.'
        && strcasecmp(n + l - 4, ext) == 0;
}

/* Задание с живой дискетой: своя задача, ход — здесь. */
static volatile int job_run, job_rc, job_cyl, job_of;
static char job_kind[8], job_name[REV5_NAME_MAX];
static int job_drive;
static fdd_report_t job_rep;

static void job_progress(int cyl, int of) { job_cyl = cyl; job_of = of; }

/* Готовый снимок встаёт на место образа: старый — прочь, новый — под его имя (fold_change забывает открытые
 * файлы винта на это время). Имя без .fdd: папку дискет оно не пополняет. */
#define SNAP_TMP FDD_DIR "/snap.tmp"
typedef struct { const char *tmp, *dst; } replace_t;
static int op_replace(void *c)
{
    const replace_t *r = c;
    remove(r->dst);                                     /* нет прежнего образа — не беда */
    return rename(r->tmp, r->dst);
}

static void job_task(void *arg)
{
    char path[sizeof FDD_DIR + REV5_NAME_MAX + 1];
    int wr = (int)(intptr_t)arg;
    FILE *f;

    mkdir(FDD_DIR, 0777);
    snprintf(path, sizeof path, FDD_DIR "/%s", job_name);
    /* Снимок пишется во временный файл: образ с тем же именем, снятый раньше, при отказе (дисковод занят, диска
     * нет, стук машины) прежде пропадал — wb обрезал его сразу, а недоснятое удалялось. */
    f = fopen(wr ? path : SNAP_TMP, wr ? "rb" : "wb");
    if (!f) job_rc = FDD_ERROR;
    else {
        job_rc = wr ? fdd_write(job_drive, f, job_progress, &job_rep)
                    : fdd_snap(job_drive, f, job_progress, &job_rep);
        if (fclose(f) != 0 && !wr && job_rc == FDD_OK) job_rc = FDD_ERROR;   /* последний блок не лёг на карту */
        if (!wr && job_rc != FDD_OK) remove(SNAP_TMP);   /* недоснятое не оставлять */
        if (!wr && job_rc == FDD_OK) {
            replace_t r = { SNAP_TMP, path };
            if (fold_change(op_replace, &r, 0, 0, 0) != 0 && fold_change(op_replace, &r, 0, 0, 0) != 0) {
                ESP_LOGE(TAG, "snapshot kept as %s: could not put it in place of %s", SNAP_TMP, path);
                job_rc = FDD_ERROR;
            }
        }
    }
    ESP_LOGI(TAG, "%s %s drive %d: %d, %d tracks", job_kind, path, job_drive, job_rc, job_rep.tracks);
    job_run = 0;
    vTaskDelete(0);
}

static int list_dir_in(char *o, int len, const char *dir, const char *ext)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0, first = 1;

    n += snprintf(o + n, (size_t)(len - n), "[");
    while (d && (e = readdir(d)) && n < len - 64) {
        if (!img_name_ok(e->d_name, ext)) continue;
        n += snprintf(o + n, (size_t)(len - n), "%s\"%s\"", first ? "" : ",", e->d_name);
        first = 0;
    }
    if (d) closedir(d);
    n += snprintf(o + n, (size_t)(len - n), "]");
    return n;
}

/* ---- настройка платы с «Вектора» (doc/SETUP.md): числа, имена, списки образов */

int rev5_num_get(int id)
{
    switch (id) {
    case 0:  return cfg.kd_vvod;
    case 1:  return cfg.kd_save;
    case 2:  return cfg.vfd_letter;
    case 3:  return cfg.dav_on;
    case 4:  return cfg.mouse_off;
    case 5:  return cfg.lang;
    case 6:  return cfg.pcm_off;
    default: return -1;
    }
}

int rev5_num_set(int id, int v)
{
    rev5_cfg_t c = cfg;

    if (v < 0 || v > 255) return -1;
    switch (id) {
    case 0:  c.kd_vvod    = (uint8_t)v; break;
    case 1:  c.kd_save    = (uint8_t)v; break;
    case 2:  c.vfd_letter = (uint8_t)v; break;
    case 3:  c.dav_on     = (uint8_t)v; break;
    case 4:  c.mouse_off  = (uint8_t)v; break;
    case 5:  c.lang       = (uint8_t)v; break;
    case 6:  c.pcm_off    = (uint8_t)v; break;
    default: return -1;
    }
    return rev5_cfg_set(&c);            /* диапазон проверяет cfg_ok */
}

/* Wi-Fi со страницы «Сеть» SETUP.COM (vchan 0Fh, 10h id 4..6, 11h kind 2, 14h).
 * Сеть и пароль копятся здесь до WIFI; применённые — в NVS (netcfg_save), как
 * после выбора сети в морде, а подключение — перезапуском платы после выхода из
 * настройки (setup_leave): на ходу переподключаться без проверки на живой плате
 * не берусь. Без радио (стенд) обзор и netcfg — слабые заглушки: пусто. */
__attribute__((weak)) int wifi_networks(combo_net_t *out, int max) { (void)out; (void)max; return -1; }
__attribute__((weak)) int netcfg_load(char *ssid, size_t ssid_max, char *pass, size_t pass_max)
{ (void)ssid; (void)ssid_max; (void)pass; (void)pass_max; return NETCFG_NONE; }
__attribute__((weak)) int netcfg_save(const char *ssid, const char *pass) { (void)ssid; (void)pass; return -1; }

#define WF_NETS 24
static combo_net_t wf_nets[WF_NETS];
static int  wf_n;
static char wf_ssid[33], wf_pass[64];

void rev5_file_rescan(int kind)
{
    combo_net_t all[WF_NETS];
    int n, i, j;

    if (kind != 2) return;
    wf_n = 0;
    n = wifi_networks(all, WF_NETS);
    for (i = 0; i < n; i++) {                   /* скрытые и повторы — мимо */
        if (!all[i].ssid[0]) continue;
        for (j = 0; j < wf_n && strcmp(wf_nets[j].ssid, all[i].ssid); j++) {}
        if (j == wf_n) wf_nets[wf_n++] = all[i];
    }
}

int rev5_wifi_apply(void)
{
    char cur[33] = "", curp[64] = "";

    if (!wf_have) return -1;
    netcfg_load(cur, sizeof cur, curp, sizeof curp);
    if (!wf_plen && !strcmp(cur, wf_ssid)) snprintf(wf_pass, sizeof wf_pass, "%s", curp);   /* пароль не трогали */
    if (netcfg_save(wf_ssid, wf_pass) != 0) return -1;
    wf_have = 0; wf_plen = 0; wf_pass[0] = 0;
    wf_pending = 1;
    ESP_LOGI(TAG, "Wi-Fi \"%s\" saved from SETUP.COM, the board restarts after leaving setup", wf_ssid);
    return 0;
}

/* WebDAV: имя и пароль приходят парой, на плате остаётся SHA-256 от «имя:пароль». */
int rev5_dav_apply(void)
{
    rev5_cfg_t c = cfg;
    char up[sizeof dav_u + sizeof dav_p + 1];

    if (!dav_uset || !dav_pset || !dav_u[0] || !dav_p[0]) return -1;
    snprintf(c.dav_user, sizeof c.dav_user, "%s", dav_u);
    snprintf(up, sizeof up, "%s:%s", dav_u, dav_p);
    combo_sha256(up, strlen(up), c.dav_hash);
    memset(up, 0, sizeof up);
    memset(dav_p, 0, sizeof dav_p);
    dav_plen = 0; dav_uset = dav_pset = 0;
    ESP_LOGI(TAG, "WebDAV user and password set from SETUP.COM");
    return rev5_cfg_set(&c);
}

/* Ключ морды, созданный на «Векторе»: записать и перезапуститься после выхода из настройки. */
int rev5_key_apply(void)
{
    int rc = key_len == 32 ? espsec_set(key_h) : -1;

    memset(key_h, 0, sizeof key_h);
    key_len = 0;
    key_salt[0] = 0;                            /* следующему ключу — другая соль */
    if (rc != 0) return -1;
    wf_pending = 1;
    ESP_LOGW(TAG, "board key replaced from SETUP.COM, the board restarts after leaving setup");
    return 0;
}

static char *str_field(rev5_cfg_t *c, int id)
{
    switch (id) {
    case 0:  return c->kd1;
    case 1:  return c->kd2;
    case 2:  return c->sys;
    case 3:  return c->vfd;
    default: return 0;
    }
}

int rev5_str_get(int id, char *out, int max)
{
    rev5_cfg_t c = cfg;
    char *p;
    int l;

    if (id == 7) {                              /* WebDAV: имя — заданное или сохранённое */
        const char *u = dav_uset ? dav_u : cfg.dav_user;
        l = (int)strnlen(u, 31);
        if (l > max) l = max;
        memcpy(out, u, (size_t)l);
        return l;
    }
    if (id == 8) {                              /* пароль WebDAV не читается; один знак '*' — он есть */
        static const uint8_t zero[32];
        int have = dav_pset ? dav_plen > 0 : memcmp(cfg.dav_hash, zero, sizeof zero) != 0;
        if (!have || max < 1) return 0;
        out[0] = '*';
        return 1;
    }
    if (id >= 8 && id <= 11) return 0;          /* остальное (дописать, ключ) не читается */
    if (id == 12) {                             /* открытая соль для ключа: 8 случайных байт, не секрет */
        if (!key_salt[0]) {
            uint8_t r[8];
            int i;
            esp_fill_random(r, sizeof r);
            for (i = 0; i < 8; i++) snprintf(key_salt + 2 * i, 3, "%02x", r[i]);
        }
        l = 16;
        if (l > max) l = max;
        memcpy(out, key_salt, (size_t)l);
        return l;
    }
    if (id >= 4 && id <= 6) {                   /* Wi-Fi: имя — заданное или сохранённое, пароль не читается */
        char cur[33] = "", curp[64];

        if (id == 5) {                          /* пароль не читается; один знак '*' — он есть */
            int have;
            if (wf_have) have = wf_plen > 0;
            else { netcfg_load(cur, sizeof cur, curp, sizeof curp); have = curp[0] != 0; }
            if (!have || max < 1) return 0;
            out[0] = '*';
            return 1;
        }
        if (id != 4) return 0;
        if (!wf_have) netcfg_load(cur, sizeof cur, curp, sizeof curp);
        l = (int)strlen(wf_have ? wf_ssid : cur);
        if (l > max) l = max;
        memcpy(out, wf_have ? wf_ssid : cur, (size_t)l);
        return l;
    }
    if (id >= 13 && id < 13 + BD_FILES) {       /* имя файла слота клавиш */
        l = (int)strnlen(kfile[id - 13], REV5_NAME_MAX);
        if (l > max) l = max;
        memcpy(out, kfile[id - 13], (size_t)l);
        return l;
    }
    p = str_field(&c, id);
    if (!p) return -1;
    l = (int)strnlen(p, REV5_NAME_MAX);
    if (l > max) l = max;
    memcpy(out, p, (size_t)l);
    return l;
}

int rev5_str_set(int id, const char *name, int len)
{
    rev5_cfg_t c = cfg;
    char *p;

    if (id == 7) {
        if (len < 1 || len > 31) return -1;
        memcpy(dav_u, name, (size_t)len); dav_u[len] = 0; dav_uset = 1;
        return 0;
    }
    if (id == 8 || id == 9) {                   /* пароль WebDAV: 8 — заменить, 9 — дописать (до 63) */
        if (len < 0) return -1;
        if (id == 8) dav_plen = 0;
        if (dav_plen + len > 63) return -1;
        memcpy(dav_p + dav_plen, name, (size_t)len);
        dav_plen += len; dav_p[dav_plen] = 0; dav_pset = 1;
        return 0;
    }
    if (id == 10 || id == 11) {                 /* ключ морды: 10 — заменить, 11 — дописать (32 знака) */
        if (len < 0) return -1;
        if (id == 10) key_len = 0;
        if (key_len + len > 32) return -1;
        memcpy(key_h + key_len, name, (size_t)len);
        key_len += len; key_h[key_len] = 0;
        return 0;
    }
    if (id >= 4 && id <= 6) {
        if (len < 0 || (id == 4 && (len < 1 || len > 32))) return -1;
        if (id == 4) { memcpy(wf_ssid, name, (size_t)len); wf_ssid[len] = 0; wf_have = 1; wf_plen = 0; wf_pass[0] = 0; return 0; }
        if (id == 5) wf_plen = 0;
        if (wf_plen + len > 63) return -1;
        memcpy(wf_pass + wf_plen, name, (size_t)len);
        wf_plen += len;
        wf_pass[wf_plen] = 0;
        return 0;
    }
    if (id >= 13 && id < 13 + BD_FILES) {
        char nm[REV5_NAME_MAX];
        nvs_handle_t h;

        if (len < 0 || len >= REV5_NAME_MAX) return -1;
        memcpy(nm, name, (size_t)len);
        nm[len] = 0;
        if (!rom_name_ok(nm, sizeof nm)) return -1;
        memcpy(kfile[id - 13], nm, (size_t)len + 1);
        if (nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
            if (nvs_set_blob(h, KF_KEY, kfile, sizeof kfile) == ESP_OK) nvs_commit(h);
            nvs_close(h);
        }
        return 0;
    }
    p = str_field(&c, id);
    if (!p || len < 0 || len >= REV5_NAME_MAX) return -1;
    memcpy(p, name, (size_t)len);
    p[len] = 0;
    return rev5_cfg_set(&c);            /* имя и расширение проверяет cfg_ok */
}

/* i >= 0 — i-й образ в out (длина), i < 0 — сколько образов. */
static int file_scan(int kind, int i, char *out, int max)
{
    DIR *d = opendir(kind == 3 ? ROM_DIR : kind ? FDD_DIR : MOUNT);
    struct dirent *e;
    const char *ext = kind ? ".fdd" : ".edd";
    int n = 0, rc = -1;

    while (d && (e = readdir(d))) {
        if (kind == 3 ? !rom_name_ok(e->d_name, sizeof e->d_name) || !e->d_name[0] : !img_name_ok(e->d_name, ext)) continue;
        if (i >= 0 && n == i) {
            rc = (int)strnlen(e->d_name, (size_t)max);
            memcpy(out, e->d_name, (size_t)rc);
            break;
        }
        n++;
    }
    if (d) closedir(d);
    return i < 0 ? n : rc;
}

int rev5_file_count(int kind) { return kind == 2 ? wf_n : file_scan(kind, -1, 0, 0); }
int rev5_file_name(int kind, int i, char *out, int max)
{
    if (kind == 2) {
        int l;
        if (i < 0 || i >= wf_n) return -1;
        l = (int)strnlen(wf_nets[i].ssid, (size_t)max);
        memcpy(out, wf_nets[i].ssid, (size_t)l);
        return l;
    }
    return i < 0 ? -1 : file_scan(kind, i, out, max);
}

static void rev5_json(char *o, int len)
{
    char vlog_json[HDD_VLOG * 36 + 8];
    {   int k, m = 0, cnt = hdd_vlog_n < HDD_VLOG ? (int)hdd_vlog_n : HDD_VLOG;
        m += snprintf(vlog_json + m, sizeof vlog_json - (size_t)m, "[");
        for (k = 0; k < cnt; k++)
            m += snprintf(vlog_json + m, sizeof vlog_json - (size_t)m, "%s[%u,%u,%u,%u]", k ? "," : "",
                          hdd_vlog[k].idx, hdd_vlog[k].n, hdd_vlog[k].w, hdd_vlog[k].r);
        snprintf(vlog_json + m, sizeof vlog_json - (size_t)m, "]");
    }
    char alog_json[HDD_ALOG * 44 + 8];
    {   int k, m = 0, cnt = hdd_alog_n < HDD_ALOG ? (int)hdd_alog_n : HDD_ALOG;
        uint32_t first = hdd_alog_n - (uint32_t)cnt;
        m += snprintf(alog_json + m, sizeof alog_json - (size_t)m, "[");
        for (k = 0; k < cnt; k++) {
            const hdd_abort_t *a = &hdd_alog[(first + (uint32_t)k) % HDD_ALOG];
            m += snprintf(alog_json + m, sizeof alog_json - (size_t)m, "%s[%u,%u,%u,%u,%u,%u]", k ? "," : "",
                          (unsigned)a->ms, (unsigned)a->lba, a->why, a->cmd, a->flags, a->idx);
        }
        snprintf(alog_json + m, sizeof alog_json - (size_t)m, "]");
    }
    static const char *st[] = { "ok", "error", "knocked", "busy" };
    int n = 0;

    n += snprintf(o + n, (size_t)(len - n),
                  "{\"sd\":%s,\"label\":\"%s\",\"hdd\":\"%s\",\"disks\":%d,\"sys\":\"%s\",\"kd_vvod\":%d,\"kd_save\":%d,"
                  "\"kd1\":\"%s\",\"kd2\":\"%s\",\"kd_pending\":%u,\"vfd_letter\":%d,\"vfd\":\"%s\","
                  "\"dav_on\":%d,\"dav_user\":\"%s\",\"dav_ready\":%s,\"edd\":",
                  card ? "true" : "false", card ? sd_label : "",
                  !has_disk ? "none" : hdd_mode == 1 ? "file" : "folder",
                  has_disk && hdd_mode == 2 ? hfold_disks() : 0, cfg.sys,
                  cfg.kd_vvod, cfg.kd_save, cfg.kd1, cfg.kd2, (unsigned)kd_pend,
                  cfg.vfd_letter, cfg.vfd, cfg.dav_on, cfg.dav_user, dav_ready() ? "true" : "false");
    n += list_dir_in(o + n, len - n, MOUNT, ".edd");
    n += snprintf(o + n, (size_t)(len - n), ",\"fdd\":");
    n += list_dir_in(o + n, len - n, FDD_DIR, ".fdd");
    n += snprintf(o + n, (size_t)(len - n),
                  ",\"job\":{\"kind\":\"%s\",\"name\":\"%s\",\"drive\":%d,\"state\":\"%s\","
                  "\"cyl\":%d,\"of\":%d,\"tracks\":%d,\"at\":[%d,%d,%d],\"status\":%u},"
                  "\"emu\":{\"cmds\":%u,\"rd\":%u,\"wr\":%u,\"err\":%u,\"aborted\":%u,\"pre_hit\":%u,\"pre_stale\":%u,\"resets\":%u,"
                  "\"vfail\":%u,\"vgave\":%u,\"vrd\":%u,\"last\":%u,\"vlog\":%s,\"prefetch\":%d,\"alog\":%s}}\n",
                  job_kind, job_name, job_drive,
                  job_run ? "run" : !job_kind[0] ? "none" : st[job_rc == 0 ? 0 : -job_rc],
                  job_cyl, job_of, job_rep.tracks, job_rep.cyl, job_rep.side, job_rep.sec,
                  job_rep.status,
                  (unsigned)hdd_emu_stat.cmds, (unsigned)hdd_emu_stat.rd, (unsigned)hdd_emu_stat.wr,
                  (unsigned)hdd_emu_stat.err, (unsigned)hdd_emu_stat.aborted, (unsigned)hdd_emu_stat.pre_hit, (unsigned)hdd_emu_stat.pre_stale,
                  (unsigned)hdd_emu_stat.resets, (unsigned)hdd_emu_stat.vfail, (unsigned)hdd_emu_stat.vgave, (unsigned)hdd_emu_stat.vrd,
                  (unsigned)hdd_emu_stat.last_cmd, vlog_json, hdd_emu_prefetch, alog_json);
}

int rev5_api(const char *method, const char *path, const char *query, char *out, int outlen)
{
    int post = !strcmp(method, "POST");

    if (!strcmp(path, "/api/rev5") && !post) { rev5_json(out, outlen); return 200; }
    if (!post) { snprintf(out, (size_t)outlen, "POST only"); return 400; }
    if (!strcmp(path, "/api/rev5")) {
        rev5_cfg_t c = cfg;
        hdd_emu_prefetch = (int)qnum(query, "prefetch", hdd_emu_prefetch) != 0;
        c.kd_vvod = (uint8_t)qnum(query, "kd_vvod", c.kd_vvod);
        c.kd_save = (uint8_t)qnum(query, "kd_save", c.kd_save);
        qstr(query, "kd1", c.kd1, sizeof c.kd1);
        qstr(query, "kd2", c.kd2, sizeof c.kd2);
        qstr(query, "sys", c.sys, sizeof c.sys);
        c.vfd_letter = (uint8_t)qnum(query, "vfd_letter", c.vfd_letter);
        qstr(query, "vfd", c.vfd, sizeof c.vfd);
        c.dav_on = (uint8_t)qnum(query, "dav_on", c.dav_on);
        {   /* пароль приходит только вместе с именем: хеш — от обоих */
            char u[sizeof c.dav_user], pw[64];
            if (qstr(query, "dav_user", u, sizeof u) && qstr(query, "dav_pass", pw, sizeof pw)) {
                char up[sizeof u + sizeof pw + 1];
                if (!u[0] || !pw[0]) {
                    snprintf(out, (size_t)outlen, "WebDAV needs both a user name and a password");
                    return 400;
                }
                snprintf(c.dav_user, sizeof c.dav_user, "%s", u);
                snprintf(up, sizeof up, "%s:%s", u, pw);
                combo_sha256(up, strlen(up), c.dav_hash);
                memset(pw, 0, sizeof pw); memset(up, 0, sizeof up);
            }
        }
        if (rev5_cfg_set(&c) != 0) {
            snprintf(out, (size_t)outlen, "kd_vvod and kd_save 0..3 (bit 0 - quasi-disk 10h, bit 1 - 11h), kd1 and kd2 an .edd name or empty, "
                                          "sys an .fdd name or empty");
            return 400;
        }
        rev5_json(out, outlen);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/wifi")) {          /* состояние радио и перебор настроек на ходу (диагностика 16.12.2026): ?tx=N ?proto=N ?ps=N ?bw=20|40 */
        wifi_ap_record_t ap;
        uint8_t proto = 0, prim = 0;
        wifi_second_chan_t sec = 0;
        wifi_bandwidth_t bw = 0;
        wifi_ps_type_t ps = 0;
        int8_t txp = 0;
        char v[16];
        if (qstr(query, "tx", v, sizeof v)) esp_wifi_set_max_tx_power((int8_t)atoi(v));
        if (qstr(query, "proto", v, sizeof v)) esp_wifi_set_protocol(WIFI_IF_STA, (uint8_t)atoi(v));
        if (qstr(query, "ps", v, sizeof v)) esp_wifi_set_ps((wifi_ps_type_t)atoi(v));
        if (qstr(query, "bw", v, sizeof v)) esp_wifi_set_bandwidth(WIFI_IF_STA, atoi(v) == 40 ? WIFI_BW_HT40 : WIFI_BW_HT20);
        if (qstr(query, "ch", v, sizeof v)) {          /* начать поиск точки с канала N (0 - без подсказки) и переподключиться */
            wifi_config_t wc;
            esp_wifi_get_config(WIFI_IF_STA, &wc);
            wc.sta.channel = (uint8_t)atoi(v);
            wc.sta.bssid_set = 0;
            esp_wifi_set_config(WIFI_IF_STA, &wc);
            esp_wifi_disconnect();
            esp_wifi_connect();
        }
        {
            char bs[32];
            wifi_config_t wc;
            unsigned m[6];
            if (qstr(query, "bssid", bs, sizeof bs)) {
            esp_wifi_get_config(WIFI_IF_STA, &wc);
            if (sscanf(bs, "%x:%x:%x:%x:%x:%x", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) == 6) {
                int i;
                for (i = 0; i < 6; i++) wc.sta.bssid[i] = (uint8_t)m[i];
                wc.sta.bssid_set = 1;
            } else wc.sta.bssid_set = 0;
            esp_wifi_set_config(WIFI_IF_STA, &wc);
            esp_wifi_disconnect();
            esp_wifi_connect();
            }
        }
        if (qstr(query, "dump", v, sizeof v)) esp_wifi_statis_dump(0xFFFFFFFF);          /* счётчики драйвера в журнал */
        esp_wifi_get_protocol(WIFI_IF_STA, &proto);
        esp_wifi_get_channel(&prim, &sec);
        esp_wifi_get_bandwidth(WIFI_IF_STA, &bw);
        esp_wifi_get_ps(&ps);
        esp_wifi_get_max_tx_power(&txp);
        if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) memset(&ap, 0, sizeof ap);
        snprintf(out, (size_t)outlen, "{\"rssi\":%d,\"ch\":%d,\"sec\":%d,\"bw\":%d,\"proto\":%d,\"ps\":%d,\"tx\":%d,"
                 "\"ap_b\":%d,\"ap_g\":%d,\"ap_n\":%d,\"ap_ax\":%d,\"ap_lr\":%d,\"ap_wps\":%d}",
                 ap.rssi, prim, (int)sec, (int)bw, proto, (int)ps, txp,
                 ap.phy_11b, ap.phy_11g, ap.phy_11n, ap.phy_11ax, ap.phy_lr, ap.wps);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/tasks")) {         /* загрузка ЦП по задачам с момента загрузки (FREERTOS_GENERATE_RUN_TIME_STATS), 16.12.2026 */
        char *tb = malloc(2048);
        if (!tb) { snprintf(out, (size_t)outlen, "no memory"); return 503; }
        if (qstr(query, "stack", tb, 8)) vTaskList(tb);          /* ?stack=1: состояние и запас стека (слов) по задачам */
        else vTaskGetRunTimeStats(tb);
        snprintf(out, (size_t)outlen, "%s", tb);
        free(tb);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/snapdbg")) {        /* диагностика снимков экрана: диагностический порт 6, 24 выборки */
        int i, n = 0;
        if (!lock_to(LOCK_SRV_MS)) { snprintf(out, (size_t)outlen, "busy: buffers are held by another task, try again"); return 503; }
        n += snprintf(out + n, (size_t)outlen - (size_t)n, "{\"present\":%d,\"samples\":[", board_snap_present());
        for (i = 0; i < 24; i++) {
            uint8_t a = combo_diag6(0), b = combo_diag6(1), c = combo_diag6(2), d = combo_diag6(3), e = combo_diag6(1);
            n += snprintf(out + n, (size_t)outlen - (size_t)n, "%s[%u,%u,%u,%u,%u]", i ? "," : "", a, b, c, d, e);
            link_delay_us(3000);
        }
        {
            uint32_t xa[64], t0, t1, t2;
            uint8_t *tmp = heap_caps_malloc(64 * COMBO_SECTOR, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            int r1 = -9, r64 = -9;
            for (i = 0; i < 64; i++) xa[i] = SNAP_XRAW | (uint32_t)i << 9;
            if (tmp) {
                t0 = (uint32_t)esp_timer_get_time();
                r1 = board_ps_fn(xa, 1, tmp);
                t1 = (uint32_t)esp_timer_get_time();
                r64 = board_ps_fn(xa, 64, tmp);
                t2 = (uint32_t)esp_timer_get_time();
                heap_caps_free(tmp);
                n += snprintf(out + n, (size_t)outlen - (size_t)n, "],\"us1\":%u,\"us64\":%u,\"r1\":%d,\"r64\":%d,", (unsigned)(t1 - t0), (unsigned)(t2 - t1), r1, r64);
            } else n += snprintf(out + n, (size_t)outlen - (size_t)n, "],\"nomem\":1,");
        }
        {
            uint32_t t0 = (uint32_t)esp_timer_get_time(), t1, t2, mx = 0, tk = 0;
            int j;
            for (j = 0; j < 20; j++) {          /* сколько стоит витки сервера: board_tick и замок */
                uint32_t a = (uint32_t)esp_timer_get_time(), b;
                board_tick();
                b = (uint32_t)esp_timer_get_time();
                tk += b - a; if (b - a > mx) mx = b - a;
            }
            t1 = (uint32_t)esp_timer_get_time();
            t2 = t1 - t0;
            n += snprintf(out + n, (size_t)outlen - (size_t)n, "\"tick_avg_us\":%u,\"tick_max_us\":%u,\"tick20_us\":%u,", (unsigned)(tk / 20), (unsigned)mx, (unsigned)t2);
        }
        { extern uint32_t board_delta_dbg[10], board_delta_prof[10]; n += snprintf(out + n, (size_t)outlen - (size_t)n, "\"delta_prof_ms\":[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u],", (unsigned)board_delta_prof[0], (unsigned)board_delta_prof[1], (unsigned)board_delta_prof[2], (unsigned)board_delta_prof[3], (unsigned)board_delta_prof[4], (unsigned)board_delta_prof[5], (unsigned)board_delta_prof[6], (unsigned)board_delta_prof[7], (unsigned)board_delta_prof[8], (unsigned)board_delta_prof[9]); n += snprintf(out + n, (size_t)outlen - (size_t)n, "\"delta_dbg\":[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u],", (unsigned)board_delta_dbg[0], (unsigned)board_delta_dbg[1], (unsigned)board_delta_dbg[2], (unsigned)board_delta_dbg[3], (unsigned)board_delta_dbg[4], (unsigned)board_delta_dbg[5], (unsigned)board_delta_dbg[6], (unsigned)board_delta_dbg[7], (unsigned)board_delta_dbg[8], (unsigned)board_delta_dbg[9]); }
        { extern uint32_t http_stream_dbg[8], http_stream_dbg_max, http_stream_hist[6]; n += snprintf(out + n, (size_t)outlen - (size_t)n, "\"stream_hist\":[%u,%u,%u,%u,%u,%u],", (unsigned)http_stream_hist[0], (unsigned)http_stream_hist[1], (unsigned)http_stream_hist[2], (unsigned)http_stream_hist[3], (unsigned)http_stream_hist[4], (unsigned)http_stream_hist[5]); n += snprintf(out + n, (size_t)outlen - (size_t)n, "\"stream_dbg_us\":[%u,%u,%u,%u,%u,%u,%u,%u,%u],", (unsigned)http_stream_dbg[0], (unsigned)http_stream_dbg[1], (unsigned)http_stream_dbg[2], (unsigned)http_stream_dbg[3], (unsigned)http_stream_dbg[4], (unsigned)http_stream_dbg[5], (unsigned)http_stream_dbg[6], (unsigned)http_stream_dbg[7], (unsigned)http_stream_dbg_max); }
        n += snprintf(out + n, (size_t)outlen - (size_t)n, "\"track\":%d}", board_snap_track());
        unlock();
        return 200;
    }
    if (!strcmp(path, "/api/rev5/sdcfg")) {
        /* ?khz=N&width=1|4: шина SD после перезагрузки (NVS); без параметров - показать. */
        nvs_handle_t h; uint32_t khz = 0; uint8_t w = 0;
        unsigned long qk = qnum(query, "khz", 0), qw = qnum(query, "width", 0);
        if ((qk || qw) && nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
            if (qk) nvs_set_u32(h, "sdkhz", (uint32_t)qk);
            if (qw) nvs_set_u8(h, "sdw", (uint8_t)qw);
            nvs_commit(h); nvs_close(h);
        }
        if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) { nvs_get_u32(h, "sdkhz", &khz); nvs_get_u8(h, "sdw", &w); nvs_close(h); }
        snprintf(out, (size_t)outlen, "{\"khz\":%u,\"width\":%u,\"note\":\"after reboot\"}\n", (unsigned)khz, (unsigned)w);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/sdtest")) {
        /* ?mb=N&chunk=K: записать файл N МБ кусками по K КБ в /sd/.sdtest и прочитать обратно с проверкой; считает
         * ошибки записи и чтения, время и скорость. Без сети и винта: чистая карта. */
        static uint8_t *tb;
        int mb = (int)qnum(query, "mb", 8), ck = (int)qnum(query, "chunk", 16), i, werr = 0, rerr = 0, bad = 0;
        size_t cs, total, done = 0;
        int64_t t0, tw, tr;
        FILE *f;
        if (mb < 1) mb = 1;
        if (mb > 200) mb = 200;
        if (ck < 1) ck = 1;
        if (ck > 128) ck = 128;
        cs = (size_t)ck * 1024; total = (size_t)mb * 1024 * 1024;
        if (!card) { snprintf(out, (size_t)outlen, "{\"error\":\"no card\"}\n"); return 503; }
        if (!tb && !(tb = heap_caps_malloc(131072, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))) return 500;
        t0 = esp_timer_get_time();
        f = fopen("/sd/.sdtest", "wb");
        if (!f) { snprintf(out, (size_t)outlen, "{\"error\":\"cannot open\"}\n"); return 500; }
        while (done < total) {
            for (i = 0; i < (int)cs; i++) tb[i] = (uint8_t)((done + (size_t)i) * 2654435761u >> 13);
            if (fwrite(tb, 1, cs, f) != cs) { werr++; break; }
            done += cs;
        }
        if (fclose(f) != 0) werr++;
        tw = esp_timer_get_time() - t0;
        t0 = esp_timer_get_time();
        f = fopen("/sd/.sdtest", "rb");
        if (f) {
            size_t at = 0;
            while (at < done) {
                size_t k = fread(tb, 1, cs, f);
                if (k == 0) { rerr++; break; }
                for (i = 0; i < (int)k; i++) if (tb[i] != (uint8_t)((at + (size_t)i) * 2654435761u >> 13)) { bad++; break; }
                at += k;
            }
            fclose(f);
        } else rerr++;
        tr = esp_timer_get_time() - t0;
        remove("/sd/.sdtest");
        snprintf(out, (size_t)outlen, "{\"mb\":%d,\"chunk_kb\":%d,\"write_errors\":%d,\"read_errors\":%d,\"bad_chunks\":%d,"
                 "\"write_kbs\":%.0f,\"read_kbs\":%.0f}\n", (int)(done >> 20), ck, werr, rerr, bad,
                 tw ? (double)done / 1.024 * 1000.0 / (double)tw : 0.0, tr ? (double)done / 1.024 * 1000.0 / (double)tr : 0.0);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/blkbench")) {
        /* Замер чтения блоков снимка: мкс на блок. mode 0 - как ps_blocks (адрес, чтение в буфер, ожидание, перенос),
         * 1 - без переноса (адрес, чтение в буфер, ожидание), 2 - только перенос буфера, 3 - только адрес и команда.
         * Читает 64 блока кадра (страница 0 снимка), n проходов; кадровые записи машины это не трогает. */
        static uint8_t bb[COMBO_SECTOR];
        int n = (int)qnum(query, "n", 20), mode = (int)qnum(query, "mode", 0), it, k;
        int64_t t0;
        if (n < 1) n = 1;
        if (n > 500) n = 500;
        if (!lock_to(LOCK_SRV_MS)) { snprintf(out, (size_t)outlen, "busy: buffers are held by another task, try again"); return 503; }
        t0 = esp_timer_get_time();
        for (it = 0; it < n; it++)
            for (k = 0; k < 64; k++) {
                if (mode != 2) { combo_xaddr(SNAP_XRAW | (uint32_t)k << 9); combo_block_read_n(k & 1); }
                if (mode == 0 || mode == 1) combo_block_wait();
                if (mode == 0 || mode == 2) combo_buf_read_n(k & 1, bb);
            }
        t0 = esp_timer_get_time() - t0;
        unlock();
        snprintf(out, (size_t)outlen, "{\"mode\":%d,\"blocks\":%d,\"us_per_block\":%.1f}\n", mode, n * 64, (double)t0 / (n * 64));
        return 200;
    }
    if (!strcmp(path, "/api/rev5/spitest")) {
        /* Диагностика SPI: образец (нечётные байты, ноль не встречается) в буфер ПЛИС и обратно, n раз.
         * wq и rq — по четырём линиям запись и чтение (1/0), по умолчанию как включено на плате.
         * Выдаёт число расхождений, где первое, сколько байт, что лежит на месте потерянных (нули,
         * данные прошлой итерации, данные этой). Идёт под замком винта, без участия машины. */
        static uint8_t w[COMBO_SECTOR], r[COMBO_SECTOR], pw[COMBO_SECTOR];
        int n = (int)qnum(query, "n", 200), b = (int)qnum(query, "buf", 0) & 1, it, i;
        int wq = (int)qnum(query, "wq", 0), rq = (int)qnum(query, "rq", 0), pad = (int)qnum(query, "pad", 0);
        int len = (int)qnum(query, "len", 0), lim;
        int bad = 0, maxn = 0, lenmax = 0, kzero = 0, kprev = 0, knew = 0, kother = 0;
        char smp[260]; int sm = 0;
        smp[0] = 0;
        if (n < 1) n = 1;
        if (n > 5000) n = 5000;
        if (len < 0 || len > COMBO_SECTOR) len = 0;
        lim = len ? len : COMBO_SECTOR;
        if (!lock_to(LOCK_SRV_MS)) { snprintf(out, (size_t)outlen, "busy: buffers are held by another task, try again"); return 503; }
        memset(pw, 0, sizeof pw);
        for (it = 0; it < n; it++) {
            int f = -1, c = 0, l = 0;
            for (i = 0; i < COMBO_SECTOR; i++) w[i] = (uint8_t)((i * 7 + it * 13 + 5) | 1);
            if (pad) link_delay_us((uint32_t)pad);
            combo_set_quad(wq);
            if (len && wq) link_qwrite((uint8_t)(C_BUF_WR_N | b | C_QUAD), w, (size_t)len);
            else combo_buf_write_n(b, w);
            combo_set_quad(rq);
            combo_buf_read_n(b, r);
            for (i = 0; i < lim; i++) if (r[i] != w[i]) { if (f < 0) f = i; c++; l = i + 1; }
            if (f >= 0) {
                bad++;
                if (c > maxn) maxn = c;
                if (l > lenmax) lenmax = l;
                for (i = 0; i < lim; i++) if (r[i] != w[i]) {
                    if (!r[i]) kzero++; else if (r[i] == pw[i]) kprev++; else kother++;
                }
                if (sm < 6 && (size_t)sm + 60 < sizeof smp)
                    sm += snprintf(smp + sm, sizeof smp - (size_t)sm, "%s[%d,%d,%02X%02X%02X%02X,%02X%02X%02X%02X,%02X%02X%02X%02X]",
                                   sm ? "," : "", f, c, r[f], r[f + 1], r[f + 2], r[f + 3],
                                   pw[f], pw[f + 1], pw[f + 2], pw[f + 3], w[f], w[f + 1], w[f + 2], w[f + 3]);
            }
            memcpy(pw, w, sizeof pw);
        }
        (void)knew;
        combo_set_quad(0);
        unlock();
        snprintf(out, (size_t)outlen,
                 "{\"n\":%d,\"buf\":%d,\"wq\":%d,\"rq\":%d,\"bad\":%d,\"max_bytes\":%d,\"last_idx\":%d,"
                 "\"bytes_zero\":%d,\"bytes_prev\":%d,\"bytes_other\":%d,\"samples\":\"%s\"}\n",
                 n, b, wq, rq, bad, maxn, lenmax, kzero, kprev, kother, smp);
        return 200;
    }
    if (!card) { snprintf(out, (size_t)outlen, "no SD card"); return 503; }
    if (!strcmp(path, "/api/rev5/hdd/rescan")) {
        if (hdd_mode != 2) { snprintf(out, (size_t)outlen, "the hard disk is not built from %s", FDD_DIR); return 409; }
        if (!lock_to(LOCK_SRV_MS)) { snprintf(out, (size_t)outlen, "busy: buffers are held by another task, try again"); return 503; }
        ataf_rescan();
        disk.sectors = hfold_sectors();
        hdd_emu_start(&disk);
        unlock();
        rev5_json(out, outlen);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/kd/save")) {       /* ?n=1|2 — только этот диск, без n — оба */
        int sn = qnum(query, "n", 0);
        if ((sn ? kvaz_flush_mask(sn & 3) : kvaz_flush()) != 0) { snprintf(out, (size_t)outlen, "quasi-disk not saved"); return 503; }
        rev5_json(out, outlen);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/kd/fill")) {       /* квазидиски из образов kd1/kd2 сейчас, как по ВВОД+БЛК: машина стартует заново */
        int mask = qnum(query, "mask", cfg.kd_vvod ? cfg.kd_vvod : 3), held = 0, i, loader, fill_rc;
        if (!card) { snprintf(out, (size_t)outlen, "no SD card"); return 503; }
        if (!lock_to(LOCK_SRV_MS)) { snprintf(out, (size_t)outlen, "busy: buffers are held by another task, try again"); return 503; }
        setup_abort();
        if (cfg.kd_save) kvaz_flush_mask(cfg.kd_save);
        board_keys(KEY_VVOD);                         /* свой ВВОД: ПЛИС держит машину в сбросе */
        for (i = 0; i < 40 && !held; i++) {
            held = board_vvod_extend() == 1;
            if (!held) vTaskDelay(1);
        }
        if (!held) { unlock(); snprintf(out, (size_t)outlen, "could not hold the machine in reset"); return 503; }
        fill_rc = kvaz_fill_mask(mask & 3);
        loader = board_release_vvod() == 1;
        unlock();
        if (fill_rc < 0) { snprintf(out, (size_t)outlen, "busy: another quasi-disk operation is running, try again"); return 503; }
        ESP_LOGI(TAG, "kd/fill mask %d: %s", mask & 3, loader ? "substitute loader" : "ROM");
        rev5_json(out, outlen);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/kd/saveas")) {
        char name[REV5_NAME_MAX], p[sizeof MOUNT + REV5_NAME_MAX + 1];
        int n = qnum(query, "n", 1);
        FILE *f;
        int rc;
        if (!qstr(query, "name", name, sizeof name) || !img_name_ok(name, ".edd") || (n != 1 && n != 2)) {
            snprintf(out, (size_t)outlen, "n 1 or 2, name an .edd file name");
            return 400;
        }
        snprintf(p, sizeof p, MOUNT "/%s", name);
        if (!lock_to(LOCK_SRV_MS)) { snprintf(out, (size_t)outlen, "busy: buffers are held by another task, try again"); return 503; }
        /* через временный файл: образ с этим именем уже мог быть, и неудачная выгрузка не должна его уносить */
        if (!kd_begin()) { unlock(); snprintf(out, (size_t)outlen, "busy: another quasi-disk operation is running, try again"); return 503; }
        f = fopen(MOUNT "/kd-save.tmp", "wb");
        if (!f) { kd_end(); unlock(); snprintf(out, (size_t)outlen, "cannot create %s", name); return 503; }
        rc = kvaz_dump(f, n == 2 ? KVAZ2_BASE : KVAZ1_BASE, KVAZ_BYTES);
        if (fclose(f) != 0) rc = -1;
        if (rc == 0) { remove(p); if (rename(MOUNT "/kd-save.tmp", p) != 0) rc = -2; }
        else remove(MOUNT "/kd-save.tmp");
        kd_end();
        unlock();
        if (rc == -2) { snprintf(out, (size_t)outlen, "cannot put the image in place of %s (kept as kd-save.tmp)", name); return 503; }
        if (rc != 0) { snprintf(out, (size_t)outlen, "FPGA did not give the quasi-disk"); return 503; }
        rev5_json(out, outlen);
        return 200;
    }
    if (!strcmp(path, "/api/rev5/fdd/snap") || !strcmp(path, "/api/rev5/fdd/write")) {
        int wr = path[14] == 'w';
        char name[REV5_NAME_MAX];
        if (!board_rev5()) { snprintf(out, (size_t)outlen, "the FPGA cannot lend its floppy controller"); return 503; }
        if (job_run) { snprintf(out, (size_t)outlen, "a floppy job is running"); return 409; }
        if (!qstr(query, "name", name, sizeof name) || !img_name_ok(name, ".fdd")) {
            snprintf(out, (size_t)outlen, "name an .fdd file name, drive 0 or 1");
            return 400;
        }
        job_drive = qnum(query, "drive", 0) & 1;
        snprintf(job_name, sizeof job_name, "%s", name);
        snprintf(job_kind, sizeof job_kind, "%s", wr ? "write" : "snap");
        memset(&job_rep, 0, sizeof job_rep);
        job_cyl = 0; job_of = 0; job_rc = 0; job_run = 1;
        if (xTaskCreate(job_task, "fddjob", 4096, (void *)(intptr_t)wr, 4, 0) != pdPASS) {
            job_run = 0;
            snprintf(out, (size_t)outlen, "no memory for the job");
            return 503;
        }
        rev5_json(out, outlen);
        return 200;
    }
    snprintf(out, (size_t)outlen, "no such rev5 call");
    return 404;
}

#endif
