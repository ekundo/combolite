/* Прошивка флеша ПЛИС по JTAG, см. jtag_prog.h. */

#include "jtag_prog.h"

#include <string.h>

/* Регистр состояния, FPGA-TN-02155, табл. 9.4 — как в sspi.c. */
#define ST_PWD_PROT (1u << 5)
#define ST_OTP      (1u << 6)
#define ST_DONE     (1u << 8)
#define ST_ISC      (1u << 9)
#define ST_WREN     (1u << 10)
#define ST_BUSY     (1u << 12)
#define ST_FAIL     (1u << 13)

#define ERASE_MS    60000u
#define PAGE_MS     20u
#define REFRESH_MS  5000u
/* Тактов Run-Test/Idle после команды. openFPGALoader даёт тысячу, но готовность
 * всё равно ждёт по флагу занятости; здесь — немного тактов и тот же флаг, иначе
 * 7000 страниц ушли бы на одни паузы. */
#define IDLE        16

static uint8_t rev8(uint8_t b)
{
    b = (uint8_t)((b & 0xF0) >> 4 | (b & 0x0F) << 4);
    b = (uint8_t)((b & 0xCC) >> 2 | (b & 0x33) << 2);
    return (uint8_t)((b & 0xAA) >> 1 | (b & 0x55) << 1);
}

static void idle(const jtag_prog_io *io, int n)
{
    while (n--) io->jtag->pulse(io->jtag->ctx, 0, 0);    /* TMS=0: стоим в Run-Test/Idle */
}

static void cmd(const jtag_prog_io *io, uint8_t op)
{
    jtag_ir(io->jtag, op);
    idle(io, IDLE);
}

/* Команда с операндом в восемь разрядов (0x74, 0xC6, 0x0E): по SSPI это
 * первый байт трёхбайтового операнда, по JTAG — весь DR. */
static void cmd8(const jtag_prog_io *io, uint8_t op, uint8_t v)
{
    jtag_ir(io->jtag, op);
    jtag_dr(io->jtag, &v, 0, 8);
    idle(io, IDLE);
}

static uint32_t rd32(const jtag_prog_io *io, uint8_t op)
{
    uint8_t b[4] = { 0, 0, 0, 0 };
    jtag_ir(io->jtag, op);
    jtag_dr(io->jtag, 0, b, 32);
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

static void wr32(const jtag_prog_io *io, uint8_t op, uint32_t v)
{
    const uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    jtag_ir(io->jtag, op);
    jtag_dr(io->jtag, b, 0, 32);
    idle(io, IDLE);
}

static uint32_t status(const jtag_prog_io *io) { return rd32(io, 0x3C); }

/* Данные в формате SSPI (строка флеша, строка настроек) — в DR и обратно. */
static void wr_data(const jtag_prog_io *io, uint8_t op, const uint8_t *spi, int n)
{
    uint8_t b[16];
    int i;
    for (i = 0; i < n; i++) b[i] = rev8(spi[i]);
    jtag_ir(io->jtag, op);
    jtag_dr(io->jtag, b, 0, 8 * n);
    idle(io, IDLE);
}

static void rd_data(const jtag_prog_io *io, uint8_t op, uint8_t *spi, int n)
{
    uint8_t b[16];
    int i;
    memset(b, 0, sizeof b);
    jtag_ir(io->jtag, op);
    idle(io, 2);
    jtag_dr(io->jtag, 0, b, 8 * n);
    for (i = 0; i < n; i++) spi[i] = rev8(b[i]);
}

/* Флаг занятости (0xF0). Как у openFPGALoader — занято, пока байт не ноль. */
static int wait_ready(const jtag_prog_io *io, uint32_t timeout_ms, uint32_t poll_us)
{
    uint32_t t0 = io->ms(io->ctx);
    uint8_t b;

    for (;;) {
        b = 0;
        jtag_ir(io->jtag, 0xF0);
        jtag_dr(io->jtag, 0, &b, 8);
        if (!b) return 0;
        if ((uint32_t)(io->ms(io->ctx) - t0) > timeout_ms) return -1;
        io->delay_us(io->ctx, poll_us);
    }
}

static void disable(const jtag_prog_io *io)
{
    cmd(io, 0x26);
    wait_ready(io, 1000, 50);
    cmd(io, 0xFF);                       /* BYPASS */
}

static int fail(const jtag_prog_io *io, sspi_report *rep, int rc, uint32_t row)
{
    rep->status = status(io);
    rep->row = row;
    disable(io);
    return rc;
}

/* Войти в режим прошивки флеша (операнд 0x08): 0x74 — прозрачный, 0xC6 —
 * офлайн. Проверки — как в sspi.c. */
static int enable(const jtag_prog_io *io, uint8_t op, sspi_report *rep)
{
    uint32_t st;

    cmd8(io, op, 0x08);
    io->delay_us(io->ctx, 5);
    if (wait_ready(io, 1000, 10) != 0) return fail(io, rep, SSPI_E_TIMEOUT, 0);
    st = status(io);
    if ((st & ST_FAIL) || !(st & ST_ISC)) return fail(io, rep, SSPI_E_ENABLE, 0);
    if ((st & (ST_PWD_PROT | ST_OTP)) || !(st & ST_WREN))
        return fail(io, rep, SSPI_E_LOCKED, 0);
    return SSPI_OK;
}

int jtag_program(const jtag_prog_io *io, const sspi_image *img, int flags, sspi_report *rep)
{
    sspi_report dummy;
    uint8_t page[SSPI_ROW], back[SSPI_ROW], fr[8], fb[2];
    uint32_t i, st, t;
    int rc, need_fr;

    if (!rep) rep = &dummy;
    memset(rep, 0, sizeof *rep);
    if (!img->rows || img->rows > 0x3FFF) return SSPI_E_IMAGE;

    /* 1. Тот ли кристалл. После Test-Logic-Reset IR и так стоит на IDCODE, но
     *    команду даём явно: та же дорога, что у остальных. */
    jtag_reset(io->jtag);
    rep->idcode = rd32(io, 0xE0);
    if (rep->idcode != img->idcode) return SSPI_E_ID;

    /* 2. Прозрачный режим — в нём и строку настроек прочитать. */
    if ((rc = enable(io, 0x74, rep)) != SSPI_OK) return rc;
    rd_data(io, 0xE7, rep->feature, 8);
    rd_data(io, 0xFB, rep->feabits, 2);
    need_fr = memcmp(rep->feature, img->feature, 8) || memcmp(rep->feabits, img->feabits, 2);

    /* 3. Строка другая (чистый кристалл, другие порты конфигурации) — писать
     *    её можно только офлайн. Прежний образ с этого места не работает. */
    if (need_fr) {
        disable(io);
        if ((rc = enable(io, 0xC6, rep)) != SSPI_OK) return rc;
        flags |= SSPI_REFRESH;
    }

    /* 4. Страницы образа берём заранее: отказ отдать страницу — до стирания. */
    for (i = 0; i < img->rows; i++)
        if (img->row(img->ctx, i, back) != 0) return fail(io, rep, SSPI_E_IMAGE, i);

    /* 5. Стереть флеш конфигурации (0x04), при новой строке — и её (0x02). */
    t = io->ms(io->ctx);
    cmd8(io, 0x0E, (uint8_t)(0x04 | (need_fr ? 0x02 : 0x00)));
    if (wait_ready(io, ERASE_MS, 10000) != 0) return fail(io, rep, SSPI_E_TIMEOUT, 0);
    if (status(io) & ST_FAIL) return fail(io, rep, SSPI_E_ERASE, 0);
    rep->erase_ms = io->ms(io->ctx) - t;

    /* 6. Страницы подряд от начала: адрес шагает сам. */
    t = io->ms(io->ctx);
    cmd(io, 0x46);
    for (i = 0; i < img->rows; i++) {
        img->row(img->ctx, i, page);
        wr_data(io, 0x70, page, SSPI_ROW);
        if (wait_ready(io, PAGE_MS, 50) != 0) return fail(io, rep, SSPI_E_TIMEOUT, i);
        if ((i & 255) == 255 && (status(io) & ST_FAIL))
            return fail(io, rep, SSPI_E_PROG, i);
    }
    if (status(io) & ST_FAIL) return fail(io, rep, SSPI_E_PROG, img->rows - 1);

    if (img->usercode) {
        wr32(io, 0xC2, img->usercode);
        if (wait_ready(io, PAGE_MS, 50) != 0 || (status(io) & ST_FAIL))
            return fail(io, rep, SSPI_E_PROG, 0);
    }
    rep->prog_ms = io->ms(io->ctx) - t;

    /* 7. Сверка постранично, адрес явно (0xB4), как в sspi.c: многостраничное
     *    чтение у MachXO2 с причудами, а цена — лишняя команда на страницу. */
    if (!(flags & SSPI_NOVERIFY)) {
        t = io->ms(io->ctx);
        for (i = 0; i < img->rows; i++) {
            wr32(io, 0xB4, ((i >> 8) & 0x3F) << 8 | (i & 0xFF));
            rd_data(io, 0x73, back, SSPI_ROW);
            img->row(img->ctx, i, page);
            if (memcmp(back, page, SSPI_ROW)) return fail(io, rep, SSPI_E_VERIFY, i);
        }
        rep->verify_ms = io->ms(io->ctx) - t;
    }

    /* 8. Строка настроек — после флеша, как у openFPGALoader, и со сверкой:
     *    испорченная строка решает, какие порты конфигурации живы. */
    if (need_fr) {
        cmd(io, 0x46);
        wr_data(io, 0xE4, img->feature, 8);
        if (wait_ready(io, PAGE_MS, 50) != 0) return fail(io, rep, SSPI_E_TIMEOUT, 0);
        wr_data(io, 0xF8, img->feabits, 2);
        if (wait_ready(io, PAGE_MS, 50) != 0) return fail(io, rep, SSPI_E_TIMEOUT, 0);
        rd_data(io, 0xE7, fr, 8);
        rd_data(io, 0xFB, fb, 2);
        if (memcmp(fr, img->feature, 8) || memcmp(fb, img->feabits, 2) || (status(io) & ST_FAIL))
            return fail(io, rep, SSPI_E_FEATURE, 0);
        memcpy(rep->feature, fr, 8);
        memcpy(rep->feabits, fb, 2);
    }

    /* 9. DONE: без него кристалл образ из флеша не возьмёт. */
    cmd(io, 0x5E);
    if (wait_ready(io, 1000, 50) != 0) return fail(io, rep, SSPI_E_TIMEOUT, 0);
    st = status(io);
    if ((st & ST_FAIL) || !(st & ST_DONE)) return fail(io, rep, SSPI_E_DONE, 0);

    disable(io);

    /* 10. Перезагрузка из флеша. Машина перезагрузится вместе с ПЛИС: новая ПЛИС
     *     с включения держит ВВОД (autostart.v). */
    if (flags & SSPI_REFRESH) {
        cmd(io, 0x79);
        t = io->ms(io->ctx);
        for (;;) {
            io->delay_us(io->ctx, 10000);
            st = status(io);
            if (!(st & ST_BUSY) && (st & ST_DONE)) break;
            if ((uint32_t)(io->ms(io->ctx) - t) > REFRESH_MS) {
                rep->status = st;
                return SSPI_E_DONE;
            }
        }
    }
    rep->status = status(io);
    return SSPI_OK;
}

uint32_t jtag_prog_status(const jtag_prog_io *io)
{
    jtag_reset(io->jtag);
    return status(io);
}
