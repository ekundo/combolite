/* rev5: винт без привода, команды ATA над образом. Разбор — в hdd_emu.h. */

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if !defined(ESP_PLATFORM) || defined(CONFIG_COMBO_REV5)
#include "hdd_emu.h"
#include "combo.h"
#include "link.h"

#include <string.h>

/* ATA: состояние и ошибки */
#define S_DRDY 0x40
#define S_DSC  0x10
#define S_DRQ  0x08
#define S_ERR  0x01
#define S_OK   (S_DRDY | S_DSC)
#define E_ABRT 0x04
#define E_IDNF 0x10

/* Сколько ждать машину посреди обмена. Драйвер, бросивший сектор, обычно
 * сбрасывает машину или пишет новую команду — это видно по флагам сразу;
 * срок — на случай, если не делает ни того, ни другого. */
#define WAIT_MS 5000

hdd_emu_stat_t hdd_emu_stat;
hdd_vdiff_t hdd_vlog[HDD_VLOG];
uint32_t hdd_vlog_n;
int hdd_emu_prefetch = 1;
hdd_abort_t hdd_alog[HDD_ALOG];
uint32_t hdd_alog_n;
static uint8_t  cur_cmd;                /* что исполняется и какой сектор ждём: для журнала выходов */
static uint32_t cur_lba;
static uint32_t cur_idx;

static void alog(uint8_t why, uint8_t f)
{
    hdd_abort_t *a = &hdd_alog[hdd_alog_n++ % HDD_ALOG];
    a->ms = link_ms();
    a->lba = cur_lba + cur_idx;
    a->why = why;
    a->cmd = cur_cmd;
    a->flags = f;
    a->idx = (uint8_t)cur_idx;
}

static const hdd_disk_t *disk;
static uint16_t cur_heads, cur_spt;     /* после INITIALIZE DEVICE PARAMETERS */
static uint8_t  sec[COMBO_SECTOR], wire_[COMBO_SECTOR];

/* Сектор <-> буфер ПЛИС: буфер идёт по SPI старшим байтом слова вперёд
 * (combo.h, combo_buf_read), а на диске и у машины первым младший. */
static void swap_into(uint8_t *dst, const uint8_t *src)
{
    int i;
    for (i = 0; i < COMBO_SECTOR; i += 2) { dst[i] = src[i + 1]; dst[i + 1] = src[i]; }
}

static int post(uint8_t status, uint8_t act)
{
    return combo_emu_post(status, (uint8_t)(act | EMU_ACK | EMU_MASTER));
}

static int finish_err(uint8_t err)
{
    hdd_emu_stat.err++;
    combo_emu_error(err);
    return post(S_OK | S_ERR, 0);
}

/* Ждать, пока машина дочитает или допишет выложенный буфер. 0 — дождались,
 * -1 — машина ушла (сброс, новая команда) или молчит дольше WAIT_MS. */
static int wait_done(void)
{
    uint32_t t0 = link_ms();
    uint8_t f = 0;
    for (;;) {
        uint8_t st = combo_status();
        if (!(st & ST_ALIVE)) { alog(4, f); return -1; }
        if (st & ST_EMU) {
            if (combo_emu_flags(&f) < 0) { alog(4, f); return -1; }
            if (f & EF_RESET) { hdd_emu_stat.aborted++; alog(1, f); return -1; }
            if (f & EF_PEND)  { hdd_emu_stat.aborted++; alog(2, f); return -1; }
            if (f & EF_DONE) return 0;
        }
        if (link_ms() - t0 > WAIT_MS) { hdd_emu_stat.aborted++; alog(3, f); return -1; }
        link_delay_us(20);
    }
}

/* ------------------------------------------------------------ IDENTIFY */

static void put_w(uint8_t *b, int w, uint16_t v)
{
    b[2 * w] = (uint8_t)v; b[2 * w + 1] = (uint8_t)(v >> 8);
}

/* Строки ATA: в слове первый знак — старший байт, хвост — пробелы. */
static void put_s(uint8_t *b, int w, int words, const char *s)
{
    int i, n = (int)strlen(s);
    for (i = 0; i < 2 * words; i++) {
        char c = i < n ? s[i] : ' ';
        b[2 * w + (i ^ 1)] = (uint8_t)c;
    }
}

static void identify(uint8_t *b)
{
    uint32_t cyl = disk->sectors / ((uint32_t)disk->heads * disk->spt);
    uint32_t ccyl = disk->sectors / ((uint32_t)cur_heads * cur_spt);
    uint32_t ccap;

    if (cyl > 65535) cyl = 65535;
    if (ccyl > 65535) ccyl = 65535;
    ccap = ccyl * cur_heads * cur_spt;
    memset(b, 0, COMBO_SECTOR);
    put_w(b, 0, 0x0040);                        /* несъёмный */
    put_w(b, 1, (uint16_t)cyl);
    put_w(b, 3, disk->heads);
    put_w(b, 6, disk->spt);
    put_s(b, 10, 10, "COMBOLITE5");
    put_s(b, 23, 4, "rev5");
    put_s(b, 27, 20, disk->model ? disk->model : "ComboLite image");
    put_w(b, 47, 0x8001);                       /* READ MULTIPLE — по одному */
    put_w(b, 49, 0x0200);                       /* LBA */
    put_w(b, 53, 0x0001);                       /* слова 54..58 в силе */
    put_w(b, 54, (uint16_t)ccyl);
    put_w(b, 55, cur_heads);
    put_w(b, 56, cur_spt);
    put_w(b, 57, (uint16_t)ccap);
    put_w(b, 58, (uint16_t)(ccap >> 16));
    put_w(b, 60, (uint16_t)disk->sectors);
    put_w(b, 61, (uint16_t)(disk->sectors >> 16));
}

/* ------------------------------------------------------------ обмен */

/* Адрес по регистрам: LBA (разряд 6 привода/головки) или CHS по текущей
 * геометрии. 0 — в пределах диска. */
static int addr_of(const uint8_t *r, uint32_t *lba)
{
    if (r[6] & 0x40)
        *lba = ((uint32_t)(r[6] & 0x0F) << 24) | ((uint32_t)r[5] << 16)
             | ((uint32_t)r[4] << 8) | r[3];
    else {
        uint32_t cyl = ((uint32_t)r[5] << 8) | r[4], head = r[6] & 0x0F;
        if (r[3] == 0 || r[3] > cur_spt || head >= cur_heads) return -1;
        *lba = (cyl * cur_heads + head) * cur_spt + (r[3] - 1u);
    }
    return 0;
}

/* Машина читает n секторов: первый — в буфер 0 (или упреждённый), дальше по
 * очереди, следующий ложится, пока машина читает текущий. src == 0 — с
 * диска, иначе один готовый сектор (IDENTIFY). */
/* Упреждающее чтение: пока машина читает последний сектор команды, следующий
 * по порядку ложится во второй буфер ПЛИС. Загрузчик и ОС «Вектора» читают
 * по сектору подряд, и следующая команда тогда уходит без карты и без
 * перекладки в ПЛИС (rev4-fb: 2,4 мс карта + 1 мс буфер на сектор). */
static int      pre_ok, pre_buf;
static uint8_t  pre_copy[COMBO_SECTOR];    /* что ESP положила в буфер ПЛИС упреждением: сверка перед выдачей */
static uint32_t pre_lba;

void hdd_emu_invalidate(void) { pre_ok = 0; }

/* Сектор в буфер ПЛИС по SPI и сразу обратно: на 8 МГц одиночная ошибка бита в
 * обмене превращается у машины в мусор вместо программы, а проверки в обмене нет.
 * При расхождении буфер читается ещё раз: совпал со вторым чтением значит ошибка
 * была при чтении (vrd), иначе при записи (vfail) и запись повторяется до четырёх
 * раз. vgave — не удалось и за четыре. Счётчики — в /api/rev5, "emu". */
static int put_checked(int b, const uint8_t *w)
{
    static uint8_t rb[COMBO_SECTOR];
    int t;
    for (t = 0; t < 4; t++) {
        combo_buf_write_n(b, w);
        combo_buf_read_n(b, rb);
        if (!memcmp(rb, w, COMBO_SECTOR)) return 0;
        combo_buf_read_n(b, rb);
        if (!memcmp(rb, w, COMBO_SECTOR)) { hdd_emu_stat.vrd++; return 0; }
        hdd_emu_stat.vfail++;
        {   hdd_vdiff_t *d = &hdd_vlog[hdd_vlog_n++ % HDD_VLOG];
            int i, n = 0, f = -1;
            for (i = 0; i < COMBO_SECTOR; i++) if (rb[i] != w[i]) { if (f < 0) f = i; n++; }
            d->idx = (uint16_t)f; d->n = (uint16_t)n; d->w = w[f]; d->r = rb[f];
        }
    }
    hdd_emu_stat.vgave++;
    return -1;
}

/* сектор lba — в буфер b; 0 — успех */
static int load(int b, uint32_t lba)
{
    if (pre_ok && b == pre_buf) pre_ok = 0;     /* затираем упреждённый */
    if (disk->read(disk->ctx, lba, sec) != 0) return -1;
    swap_into(wire_, sec);
    return put_checked(b, wire_);
}

static int data_in(uint32_t lba, uint32_t n, const uint8_t *src)
{
    uint32_t i;
    int b = 0;

    cur_lba = lba; cur_idx = 0;
    if (src) {
        if (pre_ok && pre_buf == 0) pre_ok = 0;
        swap_into(wire_, src);
        if (put_checked(b, wire_) != 0) return finish_err(E_IDNF);
    }
    else {
        int hit = 0;
        /* Между командами замок винта отпущен, и те же два буфера ПЛИС берут блиттер, снимки экрана и квазидиск
         * (blit_esp.c, hdd_esp.c, kvaz_img.c): лежащий в буфере упреждённый сектор могли затереть, а pre_ok остался.
         * Отдавать без сверки нельзя: машина получала чужие данные вместо сектора (FM, каталог 0008, 19.12.2026). */
        if (pre_ok && pre_lba == lba) {
            static uint8_t rb[COMBO_SECTOR];
            combo_buf_read_n(pre_buf, rb);
            if (!memcmp(rb, pre_copy, COMBO_SECTOR)) hit = 1;
            else { hdd_emu_stat.pre_stale++; alog(5, 0); pre_ok = 0; }
        }
        if (hit) {                              /* уже лежит */
            b = pre_buf;
            pre_ok = 0;
            hdd_emu_stat.pre_hit++;
        }
        else if (load(b, lba) != 0) return finish_err(E_IDNF);
    }
    post(S_OK | S_DRQ, (uint8_t)(EMU_GO | (b ? EMU_BUF1 : 0)));
    for (i = 1; i < n; i++) {
        int rc = load(b ^ 1, lba + i);
        cur_idx = i - 1;
        if (wait_done() < 0) return -1;
        if (rc != 0) return finish_err(E_IDNF);
        b ^= 1;
        post(S_OK | S_DRQ, (uint8_t)(EMU_GO | (b ? EMU_BUF1 : 0)));
        hdd_emu_stat.rd++;
    }
    /* машина читает буфер b — следующий сектор в соседний */
    if (hdd_emu_prefetch && !src && lba + n < disk->sectors && load(b ^ 1, lba + n) == 0) {
        pre_ok = 1; pre_buf = b ^ 1; pre_lba = lba + n;
        memcpy(pre_copy, wire_, COMBO_SECTOR);
    }
    cur_idx = n - 1;
    if (wait_done() < 0) return -1;
    hdd_emu_stat.rd++;
    return post(S_OK, 0);
}

/* Машина пишет n секторов: пока она пишет буфер b, ESP забирает соседний. */
static int data_out(uint32_t lba, uint32_t n)
{
    uint32_t i;
    int b = 0;

    pre_ok = 0;                                 /* буферы займёт машина, а сектор мог смениться */
    cur_lba = lba;
    post(S_OK | S_DRQ, EMU_GO | EMU_DIR);
    for (i = 0; i < n; i++) {
        cur_idx = i;
        if (wait_done() < 0) return -1;
        if (i + 1 < n)
            post(S_OK | S_DRQ, (uint8_t)(EMU_GO | EMU_DIR | (b ? 0 : EMU_BUF1)));
        combo_buf_read_n(b, wire_);
        swap_into(sec, wire_);
        if (disk->write(disk->ctx, lba + i, sec) != 0) return finish_err(E_IDNF);
        hdd_emu_stat.wr++;
        b ^= 1;
    }
    return post(S_OK, 0);
}

static int serve(const uint8_t *r)
{
    uint8_t c = r[7];
    uint32_t n = r[2] ? r[2] : 256, lba;

    /* Команду взяли: pend снимается здесь и только здесь. Остальные выкладки
     * его не трогают, иначе «готов» после дочитанного сектора съедал
     * следующую команду, если машина успевала её записать (загрузчик ПЗУ
     * пишет её сразу, не глядя на состояние). Машина при этом видит BSY. */
    combo_emu_post(0x80, EMU_TAKE | EMU_MASTER);
    hdd_emu_stat.cmds++;
    hdd_emu_stat.last_cmd = c;
    cur_cmd = c; cur_lba = 0; cur_idx = 0;
    switch (c) {
    case 0xEC: {                                /* IDENTIFY DEVICE */
        static uint8_t id[COMBO_SECTOR];
        identify(id);
        return data_in(0, 1, id);
    }
    case 0x20: case 0x21:                       /* READ SECTORS */
        if (addr_of(r, &lba) < 0 || lba + n > disk->sectors) return finish_err(E_IDNF);
        return data_in(lba, n, 0);
    case 0x30: case 0x31:                       /* WRITE SECTORS */
        if (addr_of(r, &lba) < 0 || lba + n > disk->sectors) return finish_err(E_IDNF);
        return data_out(lba, n);
    case 0x40: case 0x41:                       /* READ VERIFY */
        if (addr_of(r, &lba) < 0 || lba + n > disk->sectors) return finish_err(E_IDNF);
        return post(S_OK, 0);
    case 0x91:                                  /* INITIALIZE DEVICE PARAMETERS */
        if (r[2] == 0) return finish_err(E_ABRT);
        cur_heads = (uint16_t)((r[6] & 0x0F) + 1);
        cur_spt = r[2];
        return post(S_OK, 0);
    case 0x90:                                  /* EXECUTE DEVICE DIAGNOSTIC */
        combo_emu_error(0x01);
        return post(S_OK, 0);
    case 0xEF:                                  /* SET FEATURES */
    case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE5: case 0xE7:
    case 0x94: case 0x95: case 0x96: case 0x97: case 0x98: case 0x99:
        return post(S_OK, 0);
    default:
        if ((c & 0xF0) == 0x10 || (c & 0xF0) == 0x70)   /* RECALIBRATE, SEEK */
            return post(S_OK, 0);
        return finish_err(E_ABRT);
    }
}

int hdd_emu_start(const hdd_disk_t *d)
{
    disk = d;
    pre_ok = 0;                         /* образ мог смениться (пересборка папки дискет): упреждённый сектор — старый */
    cur_heads = d->heads;
    cur_spt = d->spt;
    if (!(combo_status() & ST_ALIVE)) return -1;
    return post(S_OK, 0) < 0 ? -1 : 0;
}

void hdd_emu_stop(void)
{
    combo_emu_post(0x00, EMU_ACK | EMU_TAKE);
    disk = 0;
}

int hdd_emu_poll(void)
{
    uint8_t st, f, r[8];

    st = combo_status();
    if (!(st & ST_ALIVE)) return -1;
    if (!(st & ST_EMU)) return 0;
    if (!disk) return 2;
    if (combo_emu_flags(&f) < 0) return -1;
    /* Разряд 6 состояния поднимает и квазидиск (VFD_KDREQ) — это не винту. */
    if (!(f & (EF_RESET | EF_PEND | EF_DONE))) return 2;
    if (f & EF_RESET) {
        hdd_emu_stat.resets++;                  /* и проигрыватель PCM: hdd_esp.c гасит музыку */
        /* как аппаратный сброс ATA: геометрия — исходная */
        cur_heads = disk->heads;
        cur_spt = disk->spt;
        post(S_OK, 0);
        return 1;
    }
    if (f & EF_PEND) {
        if (combo_emu_regs(r) < 0) return -1;
        serve(r);
        return 1;
    }
    post(S_OK, 0);                              /* done без обмена — снять */
    return 1;
}

#endif
