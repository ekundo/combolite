/* Привод, подменённый файлом образа. Пояснения — в ata_file.h.
 *
 * На плате rev5 (CONFIG_COMBO_REV5) это и есть привод: образ винта лежит на
 * SD-карте, «Вектору» его отдаёт hdd_emu.c, морде и NBD — этот файл. Тогда
 * обращения идут из двух задач, и файл запирается (ниже, LOCK). На прочих
 * платах ESP файл не собирается: там привод настоящий (ata.c). */
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if !defined(ESP_PLATFORM) || defined(CONFIG_COMBO_REV5)
#include "ata.h"
#include "ata_file.h"
#include "hdd_fold.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include <unistd.h>
#endif

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "hangwd.h"
static SemaphoreHandle_t mtx;           /* создаётся в ataf_open, до задач */
#define LOCK()   HANGWD_TAKE_R(mtx, "ataf")
#define UNLOCK() xSemaphoreGiveRecursive(mtx)
#else
#define LOCK()   do { } while (0)
#define UNLOCK() do { } while (0)
#endif

static FILE *img;
static int      fold;                   /* 1 — винт из папки .fdd (hdd_fold.c) */
static uint32_t img_sectors;
static int      img_ro;
static char     img_name[41];           /* имя образа: оно уходит «серийником» */
static unsigned slow_sck;               /* 0 — без задержек, см. ataf_slow */

/* Числа из замеров, пояснения в ata_file.h. */
#define BUS_NS        740u              /* цикл шины привода */
#define SEC_CYCLES    256u              /* слов в секторе */
#define CMD_CYCLES      7u              /* опрос + шесть регистров */
#define SPI_SEC_BYTES 524u              /* 513 данных плюс служебные */
#define SPI_CMD_BYTES  60u              /* регистры и опросы вокруг команды */

void ataf_slow(unsigned sck_hz) { slow_sck = sck_hz; }

static double owed_us;                  /* сколько ещё должны отстоять */

static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1000.0;
}

/* Сколько бы это заняло на плате. Только СЧИТАЕМ; спит потом settle(), один раз
 * на весь запрос. Раздельно потому, что пачку из 64 секторов плата берёт
 * восьмёрками, и сон на каждую восьмёрку — это восемь промахов таймера вместо
 * одного. */
static void owe(uint32_t sectors, int write)
{
    double drive_us, spi_us, per_us;

    if (!slow_sck || !sectors) return;

    drive_us = SEC_CYCLES * BUS_NS / 1000.0;
    spi_us   = SPI_SEC_BYTES * 8.0 * 1e6 / slow_sck;
    /* Чтение идёт конвейером: пока ПЛИС тянет следующий сектор, ESP забирает
     * предыдущий. Запись конвейера не знает — там сумма. */
    per_us   = write ? drive_us + spi_us
                     : (drive_us > spi_us ? drive_us : spi_us);

    owed_us += CMD_CYCLES * BUS_NS / 1000.0
             + SPI_CMD_BYTES * 8.0 * 1e6 / slow_sck
             + sectors * per_us
             + (write ? 0.0 : drive_us);        /* первому перекрыться нечем */
}

/* Отстоять начисленное.
 *
 * Не просто nanosleep на всю сумму: он промахивается НЕ на постоянную величину,
 * а пропорционально — на этой машине от 12 до 32 процентов, тем хуже, чем
 * короче сон. Задержки вышли бы на треть длиннее правды, и оценивать по ним
 * темп было бы нельзя. Поэтому спим с запасом поменьше, а последние доли
 * миллисекунды дожидаемся вхолостую: точность выходит лучше сотни микросекунд
 * ценой микроскопической доли такта.
 *
 * Что мы при этом запираем весь цикл обслуживания — не изъян, а как раз то, что
 * происходит на плате: перенос идёт при захваченной шине и никого не пускает.
 */
#define SETTLE_GUARD_US 700.0           /* с таким запасом nanosheep не перелетит */

static void settle(void)
{
    double deadline, left;

    if (!slow_sck || owed_us <= 0.0) { owed_us = 0.0; return; }

    deadline = now_us() + owed_us;
    owed_us  = 0.0;

    left = deadline - now_us() - SETTLE_GUARD_US;
    if (left > 0.0) {
#ifdef ESP_PLATFORM
        /* nanosleep в ESP-IDF нет; задержки здесь и не включаются (ataf_slow
         * зовёт только сервер на маке), но собираться обязано */
        usleep((unsigned)left);
#else
        struct timespec ts;
        ts.tv_sec  = (time_t)(left / 1e6);
        ts.tv_nsec = (long)((left - ts.tv_sec * 1e6) * 1000.0);
        nanosleep(&ts, 0);
#endif
    }
    while (now_us() < deadline) { }
}

int ataf_open(const char *path, int read_only)
{
    long size;

#ifdef ESP_PLATFORM
    if (!mtx) { mtx = xSemaphoreCreateRecursiveMutex(); hangwd_lock_register("ataf", mtx); }
#endif
    img = fopen(path, read_only ? "rb" : "r+b");
    if (!img) return errno ? errno : EIO;

    if (fseek(img, 0, SEEK_END) != 0) { ataf_close(); return EIO; }
    size = ftell(img);
    if (size < ATA_SECTOR) { ataf_close(); return EINVAL; }

    img_sectors = (uint32_t)(size / ATA_SECTOR);
    img_ro      = read_only;
    {
        const char *base = strrchr(path, '/');
        snprintf(img_name, sizeof img_name, "%s", base ? base + 1 : path);
    }
    return 0;
}

/* Винт из папки .fdd (hdd_fold.h) вместо одного файла. */
int ataf_open_folder(const char *dir, const char *sys)
{
#ifdef ESP_PLATFORM
    if (!mtx) { mtx = xSemaphoreCreateRecursiveMutex(); hangwd_lock_register("ataf", mtx); }
#endif
    ataf_close();
    if (hfold_open(dir, sys) != 0) return ENOENT;
    fold = 1;
    img_sectors = hfold_sectors();
    img_ro = 0;
    snprintf(img_name, sizeof img_name, "%s", "fdd folder");
    return 0;
}

/* Пересобрать список дискет: новые файлы, удалённые. «Вектор» увидит новое
 * число дискет после перезапуска. */
int ataf_rescan(void)
{
    int n;
    if (!fold) return -1;
    LOCK();
    n = hfold_rescan();
    img_sectors = hfold_sectors();
    UNLOCK();
    return n;
}

void ataf_forget(void)
{
#ifdef ESP_PLATFORM
    /* Без SD-карты ataf_open не вызывали, замка ещё нет: падение на старте платы без карты
     * (20.12.2026), assert в xQueueTakeMutexRecursive. Забывать нечего. */
    if (!mtx) return;
#endif
    LOCK();
    if (fold) hfold_forget();
    else if (img) fflush(img);
    UNLOCK();
}

void ataf_close(void)
{
    if (fold) hfold_close();
    fold = 0;
    if (img) fclose(img);
    img = 0;
    img_sectors = 0;
    img_name[0] = 0;
}

/* Сообщения — те же, что у настоящего привода: их читает морда, и она не
 * должна знать, какой бэкенд под ней. */
const char *ata_strerror(int err)
{
    switch (err) {
    case ATA_OK:        return "ok";
    case ATA_E_LINK:    return "no link to fpga";
    case ATA_E_BUS:     return "bus not granted";
    case ATA_E_PREEMPT: return "bus preempted";
    case ATA_E_TIMEOUT: return "drive busy timeout";
    case ATA_E_NODRQ:   return "drive did not request data";
    case ATA_E_DRIVE:   return "drive error";
    case ATA_E_RANGE:   return "sector out of range";
    case ATA_E_PROTO:   return "fpga protocol error";
    default:            return "unknown error";
    }
}

uint8_t ata_last_error(void) { return 0; }
uint8_t ata_last_status(void) { return 0; }
/* Объём — живой (пересборка папки меняет число дискет), геометрия — из
 * заголовка винта (сектор 0, 80h — секторов на дорожке, 81h — головок),
 * как её берёт МикроДОС. Нули морда показывала как «0 sectors». */
uint32_t ata_sectors(void)    { return (img || fold) ? img_sectors : 0; }
void     ata_chs(uint16_t *c, uint8_t *h, uint8_t *s)
{
    uint8_t b[ATA_SECTOR];
    *c = 0; *h = 0; *s = 0;
    if ((!img && !fold) || ata_read(0, b) != ATA_OK || !b[0x80] || !b[0x81] || b[0x81] > 16) return;
    *s = b[0x80]; *h = b[0x81];
    *c = (uint16_t)(img_sectors / ((uint32_t)*h * *s));
}
int      ata_can_flush(void)  { return 1; }

int ata_init(ata_dev_t *dev)
{
    if (!img && !fold) return ATA_E_LINK;
    if (dev) {
        /* В «серийнике» — имя образа. Раньше здесь стоял режим записи, но
         * морда теперь подписывает это поле словом «serial», и режим в нём
         * читался как ерунда; сам режим она и так показывает отдельно. Имя
         * же отвечает на вопрос «а какой это образ» — единственный, который
         * про образ и возникает. */
        snprintf(dev->model,  sizeof dev->model,  "%s", "IMAGE FILE");
        snprintf(dev->serial, sizeof dev->serial, "%.20s", img_name);
        dev->sectors    = img_sectors;
        dev->last_error = 0;
    }
    return ATA_OK;
}

static int seek_to(uint32_t lba)
{
    /* Смещение у fseek — long, а образ бывает и больше 2 Гбайт: там, где long
     * 32-битный, произведение молча завернулось бы и чтение ушло не туда.
     * Поэтому умножаем заведомо широким типом и сверяемся с пределом. */
    unsigned long long off = (unsigned long long)lba * ATA_SECTOR;
    if (!img) return ATA_E_LINK;
    if (lba >= img_sectors) return ATA_E_RANGE;
    if (off > (unsigned long long)LONG_MAX) return ATA_E_RANGE;
    return fseek(img, (long)off, SEEK_SET) == 0 ? ATA_OK : ATA_E_DRIVE;
}

int ata_read(uint32_t lba, uint8_t *buf)
{
    int rc;
    if (fold) {
        LOCK();
        rc = hfold_read(lba, buf) == 0 ? ATA_OK : (lba >= img_sectors ? ATA_E_RANGE : ATA_E_DRIVE);
        UNLOCK();
        return rc;
    }
    LOCK();
    rc = seek_to(lba);
    if (rc == ATA_OK) {
        owe(1, 0);
        settle();
        rc = fread(buf, 1, ATA_SECTOR, img) == ATA_SECTOR ? ATA_OK : ATA_E_DRIVE;
    }
    UNLOCK();
    return rc;
}

/* Пачка здесь не даёт ничего — делить нечего, — но вызов обязан быть: наверху
 * один и тот же http.c. Подряд идущие секторы читаем одним fread. */
int ata_read_run(uint32_t lba, uint32_t count, uint8_t *buf, uint32_t *done)
{
    size_t got;
    int rc;

    if (done) *done = 0;
    if (count == 0) return ATA_OK;
    if (fold) {
        uint32_t i;
        if (lba >= img_sectors || count > img_sectors - lba) return ATA_E_RANGE;
        for (i = 0; i < count; i++) {
            if ((rc = ata_read(lba + i, buf + (size_t)i * ATA_SECTOR)) != ATA_OK) return rc;
            if (done) *done = i + 1;
        }
        return ATA_OK;
    }
    if (!img) return ATA_E_LINK;
    if (lba >= img_sectors || count > img_sectors - lba) return ATA_E_RANGE;
    LOCK();
    if ((rc = seek_to(lba)) != ATA_OK) { UNLOCK(); return rc; }
    /* Пачками плата читает так же, как настоящая: одна команда на всю пачку,
     * но ATA_RUN секторов за раз. Начисляем по кускам того же размера. */
    {
        uint32_t left = count;
        while (left) {
            uint32_t k = left > ATA_RUN ? ATA_RUN : left;
            owe(k, 0);
            left -= k;
        }
        settle();
    }
    got = fread(buf, 1, (size_t)count * ATA_SECTOR, img);
    UNLOCK();
    if (done) *done = (uint32_t)(got / ATA_SECTOR);
    return got == (size_t)count * ATA_SECTOR ? ATA_OK : ATA_E_DRIVE;
}

int ata_write(uint32_t lba, const uint8_t *buf)
{
    int rc;
    if (img_ro) return ATA_E_DRIVE;
    if (fold) {
        LOCK();
        rc = hfold_write(lba, buf) == 0 ? ATA_OK : (lba >= img_sectors ? ATA_E_RANGE : ATA_E_DRIVE);
        UNLOCK();
        return rc;
    }
    LOCK();
    rc = seek_to(lba);
    if (rc == ATA_OK) {
        owe(1, 1);
        settle();
        rc = fwrite(buf, 1, ATA_SECTOR, img) == ATA_SECTOR ? ATA_OK : ATA_E_DRIVE;
    }
    UNLOCK();
    return rc;
}

int ata_flush(void)
{
    int rc;
    if (fold) { LOCK(); rc = hfold_flush() == 0 ? ATA_OK : ATA_E_DRIVE; UNLOCK(); return rc; }
    if (!img) return ATA_E_LINK;
    LOCK();
    rc = fflush(img) == 0 ? ATA_OK : ATA_E_DRIVE;
    UNLOCK();
    return rc;
}

/* Сбрасывать тут нечего, но морда зовёт — отвечаем сразу готовностью. */
int  ata_reset_start(void) { return (img || fold) ? ATA_OK : ATA_E_LINK; }
int  ata_drive_state(void) { return (img || fold) ? ATA_DRIVE_READY : ATA_DRIVE_DEAD; }

/* Над образом «Вектора» нет: никто, кроме нас, в файл не пишет. Отвечаем
 * постоянно — не трогал, молчит, — и морда ведёт себя ровно как на плате с
 * выключенной машиной. Заводить здесь притворство («иногда трогал») значило бы
 * проверять морду на выдумке. */
/* rev5: «Вектор» за образом есть — он ходит через hdd_emu.c, и о себе
 * говорит через ataf_set_cpu (hdd_esp.c). */
static int  (*cpu_touched)(void);
static int  (*cpu_quiet)(void);
static void (*cpu_forget)(void);
void ataf_set_cpu(int (*touched)(void), int (*quiet)(void), void (*forget)(void))
{
    cpu_touched = touched; cpu_quiet = quiet; cpu_forget = forget;
}
int  ata_cpu_touched(void) { return cpu_touched ? cpu_touched() : 0; }
int  ata_cpu_quiet(void)   { return cpu_quiet ? cpu_quiet() : 1; }
void ata_cpu_forget(void)  { if (cpu_forget) cpu_forget(); }
uint8_t ata_kvaz_diag(uint8_t sel) { (void)sel; return 0; }
uint8_t ata_kvaz_diag2(uint8_t sel) { (void)sel; return 0; }
uint8_t ata_kvaz_diag3(uint8_t sel) { (void)sel; return 0; }
void    ata_kvaz_diag_clr(void) { }
void    ata_kvaz_latch(int on) { (void)on; }
void    ata_kvaz_vid(int on) { (void)on; }
void    ata_kvaz_vid_pol(int b) { (void)b; }
void    ata_kvaz_cegate(int on) { (void)on; }
void    ata_kvaz_ceby(int by_cas) { (void)by_cas; }
void ata_tick(void)        { }
int  ata_reset(void)       { return ata_reset_start(); }

/* Шину делить не с кем. */
int  ata_lock(void)        { return ATA_OK; }
int  ata_lock_long(void)   { return ATA_OK; }
void ata_unlock(void)      { }

#endif /* !ESP_PLATFORM || CONFIG_COMBO_REV5 */
