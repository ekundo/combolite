/* Разговор с ide_remote.v. Перенесено один в один из tools/cosim.py. */

#include "combo.h"
#include "link.h"

/* Ответ отстаёт на байт: это устройство SPI, байт N выходит, пока входит
 * N+1. Поэтому первый возврат после команды — состояние ПРЕДЫДУЩЕЙ посылки,
 * и полезный ответ забирается со сдвигом. */

uint8_t combo_status(void)
{
    static const uint8_t out[2] = { C_STATUS, 0x00 };
    uint8_t in[2];
    link_select();
    link_xfer_block(out, in, 2);        /* одной транзакцией: две стоили ~50 мкс на опрос (16.12.2026) */
    link_deselect();
    return in[1];
}

/* Маска — по числу байт в блоке. Она уже один раз соврала: осталась `& 3` с
 * тех пор, когда байтов было три, а запрашивать стали восемь. Лишние номера
 * молча заворачивались на начало блока, и наверху это выглядело как настоящие
 * показания — счётчик записей читался как счётчик наблюдателя. Ошибка стоила
 * дня разбирательств, потому что подделка была правдоподобной. */
static uint8_t diag_byte(uint8_t base, uint8_t sel)
{
    uint8_t v;
    link_select();
    link_xfer((uint8_t)(base + (sel & 7)));
    v = link_xfer(0x00);
    link_deselect();
    return v;
}

uint8_t combo_diag(uint8_t sel)  { return diag_byte(C_DIAG,  sel); }
uint8_t combo_diag2(uint8_t sel) { return diag_byte(C_DIAG2, sel); }
uint8_t combo_diag3(uint8_t sel) { return diag_byte(C_DIAG3, sel); }
uint8_t combo_diag4(uint8_t sel) { return diag_byte(C_DIAG4, sel); }
uint8_t combo_diag5(uint8_t sel) { return diag_byte(C_DIAG5, sel); }
uint8_t combo_diag6(uint8_t sel) { return diag_byte(C_DIAG6, sel); }
uint8_t combo_diag7(uint8_t sel) { return diag_byte(C_DIAG7, sel); }

void combo_pal_read(uint8_t pal[17])
{
    int i;
    link_select();
    link_xfer(C_PALRD);
    for (i = 0; i < 17; i++) pal[i] = link_xfer(0x00);
    link_deselect();
}

void combo_pal_log(uint8_t buf[2048])
{
    int i;
    link_select();
    link_xfer(C_PALRD);
    for (i = 0; i < 2048; i++) buf[i] = link_xfer(0x00);
    link_deselect();
}

void combo_diag_clr(void)
{
    link_select();
    link_xfer(C_DIAG_CLR);
    link_deselect();
}

/* Заморозка защёлки адреса на время обращения — опыт, разбор в hdl/vu_bus.v.
 * Это УРОВЕНЬ в ПЛИС, а не импульс: держится до обратной команды. По сбросу
 * кристалла и по перезаливке битстрима возвращается в ноль, то есть плата
 * всегда поднимается в прежнем, проверенном поведении. */
void combo_latch(int on)
{
    link_select();
    link_xfer(on ? C_LATCH_ON : C_LATCH_OFF);
    link_deselect();
}

/* Гашение такта защёлки на ПРЕДСКАЗАННОМ видеоспаде ~RAS — опыт, разбор в
 * hdl/vid_phase.v. В отличие от заморозки выше защёлка продолжает тактоваться
 * от процессорных спадов, то есть строка остаётся верной, а не устаревшей.
 * Тоже уровень, тоже ноль по сбросу кристалла. */
void combo_vid(int on)
{
    link_select();
    link_xfer(on ? C_VID_ON : C_VID_OFF);
    link_deselect();
}

/* Кому принадлежит строб машины: предыдущему спаду ~RAS или этому. По времени
 * неопределимо — строб лежит посередине между спадами, — поэтому обе версии
 * переключаются вживую, а решает замер stb_after/stb_before. */
void combo_vid_pol(int b)
{
    link_select();
    link_xfer(b ? C_VID_POLB : C_VID_POLA);
    link_deselect();
}

/* Квалификация выбора кристалла ОЗУ стробом процессора — опыт, разбор в
 * hdl/kvaz_sram.v. Тоже уровень, тоже ноль по сбросу кристалла. */
void combo_cegate(int on)
{
    link_select();
    link_xfer(on ? C_CE_ON : C_CE_OFF);
    link_deselect();
}

/* Чем квалифицировать выбор кристалла. Строб для этого не годится: его фаза
 * относительно ~RAS плавает в 14 раз, и квалификация по нему ухудшила стековые
 * пары вдвое. ~CAS метит строго подмножество циклов и приходит раньше. */
void combo_ceby(int by_cas)
{
    link_select();
    link_xfer(by_cas ? C_CE_CAS : C_CE_STB);
    link_deselect();
}

int combo_alive(void)
{
    return (combo_status() & ST_ALIVE) != 0;
}

int combo_wait(uint8_t mask, int want, uint32_t timeout_us, uint8_t *last)
{
    uint32_t waited = 0;
    for (;;) {
        uint8_t s = combo_status();
        if (last) *last = s;
        if (!!(s & mask) == !!want) return 0;
        if (waited >= timeout_us) return -1;
        link_delay_us(10);
        waited += 10;
    }
}

int combo_request(void)
{
    link_select();
    link_xfer(C_REQ);
    link_deselect();
    /* Арбитр ждёт тишины на шине «Вектора»; боевой порог 50 мс, поэтому
     * ждём с запасом — процессор может как раз молотить по приводу. */
    return combo_wait(ST_GRANT, 1, 500000, 0);
}

int combo_request_long(void)
{
    link_select();
    link_xfer(C_REQ_LONG);
    link_deselect();
    return combo_wait(ST_GRANT, 1, 500000, 0);
}

void combo_release(void)
{
    link_select();
    link_xfer(C_REL);
    link_deselect();
}

void combo_reset_drive(void)
{
    link_select();
    link_xfer(C_RESET);
    link_deselect();
    /* Линию держит счётчик в ПЛИС, 2500 тактов при 50 МГц. Ждём с запасом,
     * чтобы следующая команда не пришла в перезапускающийся привод. */
    link_delay_us(100);
}

int combo_reg_write(uint8_t reg, uint16_t value)
{
    link_select();
    link_xfer(C_REG_WR | (reg & 7));
    link_xfer((uint8_t)(value & 0xFF));
    link_xfer((uint8_t)(value >> 8));
    link_deselect();
    return combo_wait(ST_CYC, 0, 10000, 0);
}

int combo_reg_read(uint8_t reg, uint16_t *out)
{
    uint8_t lo, hi;

    link_select();
    link_xfer(C_REG_RD | (reg & 7));
    link_deselect();
    if (combo_wait(ST_CYC, 0, 10000, 0) < 0) return -1;

    link_select();
    link_xfer(C_RES);
    lo = link_xfer(0x00);
    hi = link_xfer(0x00);
    link_deselect();

    if (out) *out = (uint16_t)(lo | (hi << 8));
    return 0;
}

void combo_buf_read(uint8_t *dst)
{
    link_select();
    link_xfer(C_BUF_RD);
    link_xfer_block(0, dst, COMBO_SECTOR);
    link_deselect();
}

/* Буфер назван ЯВНО, а не взят из владения. Владение меняется по концу
   переноса, то есть в момент, которого прошивка не выбирает; номер же приезжает
   в самой команде и смениться под ней не может. */
static int quad;

void combo_buf_read_n(int buf, uint8_t *dst)
{
    if (quad) {
        link_qread((uint8_t)(C_BUF_RD_N | C_QUAD | (buf & 1)), dst, COMBO_SECTOR);
        return;
    }
    link_select();
    link_xfer((uint8_t)(C_BUF_RD_N | (buf & 1)));
    link_xfer_block(0, dst, COMBO_SECTOR);
    link_deselect();
}

void combo_buf_write(const uint8_t *src)
{
    link_select();
    link_xfer(C_BUF_WR);
    link_xfer_block(src, 0, COMBO_SECTOR);
    link_deselect();
}

/* Пустить перенос и НЕ ждать. Разделено надвое ради конвейера: пока ПЛИС
 * тянет сектор с привода в свободный буфер, ESP успевает выбрать по SPI
 * предыдущий из второго. Кто из буферов какой — распоряжается ПЛИС, здесь об
 * этом знать нечего (см. шапку hdl/ide_remote.v). */
void combo_block_start(int write)
{
    link_select();
    link_xfer(write ? C_SEC_WR : C_SEC_RD);
    link_deselect();
}

void combo_block_start_n(int buf)
{
    link_select();
    link_xfer((uint8_t)(C_SEC_RD_N | (buf & 1)));
    link_deselect();
}

/* 256 циклов по 740 нс это меньше 200 мкс; берём вдесятеро. */
int combo_block_wait(void) { return combo_wait(ST_BLK, 0, 2000, 0); }

void combo_seen_clear(void)
{
    link_select();
    link_xfer(C_SEEN_CLR);
    link_deselect();
}

int combo_cpu_touched(void) { return (combo_status() & ST_CPU_SEEN) != 0; }

static int block(int write)
{
    combo_block_start(write);
    return combo_block_wait();
}

int combo_sector_from_drive(void) { return block(0); }
int combo_sector_to_drive(void)   { return block(1); }

void combo_cmd(uint8_t cmd)
{
    link_select();
    link_xfer(cmd);
    link_deselect();
}

/* Аргумент — в той же выборке. Поднятый между ними CS сбросил бы фазу
 * разбора в ПЛИС, и аргумент ушёл бы как новая команда. */
void combo_cmd_arg(uint8_t cmd, uint8_t arg)
{
    link_select();
    link_xfer(cmd);
    link_xfer(arg);
    link_deselect();
}

void combo_mouse(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel)
{
    link_select();
    link_xfer(C_MOUSE);
    link_xfer(buttons);
    link_xfer((uint8_t)dx);
    link_xfer((uint8_t)dy);
    link_xfer((uint8_t)wheel);
    link_deselect();
}

/* rev5 (02.12.2026): регистры мыши для hdl/mouse.v — заголовок {x8, есть
 * мышь} и 16 байт; в конце пакета ПЛИС переключает копии. */
void combo_mouse_tab(uint8_t hdr, const uint8_t regs[16])
{
    link_select();
    link_xfer(C_MOUSE);
    link_xfer(hdr);
    link_xfer_block(regs, 0, 16);
    link_deselect();
}

/* rev5 (02.12.2026): журнал ПЛИС выдачей C_SCRRD (строки экрана у rev5
 * нет): {сброс мыши}, посылки, легшие при последнем переключении (2 байта),
 * цели громкости источников 0..7, ящик порта 3Fh: слов (0..2), раньше
 * записанное, последнее. Чтение байта 0 сброс гасит, байта 11 — забирает
 * ящик (hdl/db_port.v). */
void combo_board_log(uint8_t out[14])
{
    link_select();
    link_xfer(C_SCRRD);
    link_xfer_block(0, out, 14);
    link_deselect();
}

/* Блиттер и ПЛИС (02.12.2026), команда 0x52 + байт:
 *   разряд 0 — признак «блиттер готов» (разряд 3 порта 3Fh): ПЛИС держит его,
 *   пока ESP жива; ставить — только прошивке, где блиттер есть;
 *   разряд 1 — показываемая страница слоя блиттера в PSRAM платы;
 *   разряд 2 — импульс «досчитала»: кадр, которого ждёт «кадр готов» в
 *   двойном буфере со слоем (журнал 53h, байт 0 разряд 1), можно снимать.
 * Байт с разрядом 7 — дальше до снятия CS номера строк памяти, изменённых в
 * слое: ПЛИС пересводит их (hdl/fb_snap.v). Слать после смены страницы. */
void combo_blit_ctl(int ready, int page, int go)
{
    combo_cmd_arg(C_SCRROW, (uint8_t)((ready ? 1 : 0) | (page ? 2 : 0) | (go ? 4 : 0)));
}

void combo_blit_marks(const uint8_t *rows, size_t n)
{
    if (!n) return;
    link_select();
    link_xfer(C_SCRROW);
    link_xfer(0x80);
    link_xfer_block(rows, 0, n);
    link_deselect();
}

/* Ответ отстаёт на байт: первый байт карты приходит за командой, как и у
 * диагностики. */
void combo_dirty(uint8_t map[32])
{
    link_select();
    link_xfer(C_DIRTY);
    link_xfer_block(0, map, 32);
    link_deselect();
}

/* rev5: по четырём линиям, если включены (combo_set_quad) и не отключены для
 * экрана (combo_scr_quad_off: строка по QSPI пришла кривой — board.c). */
static int scr_single;
void combo_scr_quad_off(void) { scr_single = 1; }
int  combo_scr_quad(void) { return quad && !scr_single; }

void combo_scr_read(uint8_t out[131])
{
    if (combo_scr_quad()) {
        link_qread((uint8_t)(C_SCRRD | C_QUAD), out, 131);
        return;
    }
    link_select();
    link_xfer(C_SCRRD);
    link_xfer_block(0, out, 131);
    link_deselect();
}

void combo_scr_peek(uint8_t *ready, uint8_t *row)
{
    link_select();
    link_xfer(C_SCRRD);
    *ready = link_xfer(0x00);
    *row   = link_xfer(0x00);
    link_deselect();
}

combo_chan_stat_t combo_chan_stat;

int combo_chan_read(uint8_t *buf, int max, int *free, int *flushed)
{
    uint8_t first;
    int n = 0;

    link_select();
    link_xfer(C_CHRD);
    first = link_xfer(0x00);
    combo_chan_stat.polls++;
    combo_chan_stat.first = first;
    if ((first & 0x9F) != 0x15) { link_deselect(); combo_chan_stat.bad++; return -1; }
    while (n < max && link_xfer(0x00) == 0x01) buf[n++] = link_xfer(0x00);
    link_deselect();
    combo_chan_stat.in += (uint32_t)n;
    if (first & 0x40) combo_chan_stat.flushes++;
    *free = (first & 0x20) ? CHAN_DEPTH : 0;
    *flushed = (first & 0x40) != 0;
    return n;
}

void combo_chan_write(const uint8_t *buf, int n)
{
    int i;

    if (n <= 0) return;
    combo_chan_stat.out += (uint32_t)n;
    link_select();
    link_xfer(C_CHWR);
    for (i = 0; i < n; i++) link_xfer(buf[i]);
    link_deselect();
}

/* ---------------------------------------------------------------- rev5 */

int combo_rev5_probe(void)
{
    /* ПЛИС в сбросе по питанию отвечает нулями — это не rev5 */
    if (!(combo_status() & ST_ALIVE)) return 0;
    return (combo_vfd_state() & 0x80) == 0;
}

void combo_set_quad(int on) { quad = on && link_quad(); }

uint8_t combo_vfd_state(void)
{
    uint8_t v;
    link_select();
    link_xfer(C_VFDST);
    v = link_xfer(0x00);
    link_deselect();
    return v;
}

void combo_buf_write_n(int buf, const uint8_t *src)
{
    uint8_t c = (uint8_t)(C_BUF_WR_N | (buf & 1));
    if (quad) { link_qwrite((uint8_t)(c | C_QUAD), src, COMBO_SECTOR); return; }
    link_select();
    link_xfer(c);
    link_xfer_block(src, 0, COMBO_SECTOR);
    link_deselect();
}

void combo_block_write_n(int buf)
{
    link_select();
    link_xfer((uint8_t)(C_SEC_WR_N | (buf & 1)));
    link_deselect();
}

void combo_xaddr(uint32_t a)
{
    /* разряд 20 — окно на PSRAM как есть, 21 — перенос одного слова (rev5). Одной транзакцией: четыре отдельные стоили
     * ~100 мкс на блок снимка (16.12.2026). */
    uint8_t b[4] = { C_XADDR, (uint8_t)((a >> 16) & 0x3F), (uint8_t)(a >> 8), (uint8_t)a };
    link_select();
    link_xfer_block(b, 0, sizeof b);
    link_deselect();
}

void combo_block_read_n(int buf)
{
    link_select();
    link_xfer((uint8_t)(C_SEC_RD_N | (buf & 1)));
    link_deselect();
}

void combo_joy(uint8_t c1, uint8_t c2, uint8_t u)
{
    link_select();
    link_xfer(C_JOY);
    link_xfer(c1);
    link_xfer(c2);
    link_xfer(u);
    link_deselect();
}

void combo_joy_off(void) { combo_cmd(C_JOY_OFF); }

int combo_pcm(uint8_t ctl, uint16_t lim, uint16_t *rp, int *mail)
{
    uint8_t lo, hi, mb;
    link_select();
    link_xfer(C_PCM);
    hi = link_xfer(ctl);
    /* Без метки дальше не шлём: битстрим без проигрывателя принял бы байты
       границы за команды. */
    if ((hi & PCM_MARK_MASK) != PCM_MARK) { link_deselect(); return -1; }
    lo = link_xfer((uint8_t)lim);
    mb = link_xfer((uint8_t)((lim >> 8) & 1));
    link_deselect();
    if (rp) *rp = (uint16_t)(lo | (hi & 1) << 8);
    if (mail) *mail = (hi & 0x80) ? mb : -1;
    return 0;
}

int combo_cpy(uint8_t ctl, int *mail)
{
    uint8_t hi, mb;
    link_select();
    link_xfer(C_CPY);
    hi = link_xfer(ctl);
    mb = link_xfer(0);
    link_deselect();
    if (mail) *mail = (hi & 0x80) ? mb : -1;
    return 0;
}

void combo_fe_take(int on)
{
    link_select();
    link_xfer(C_FE_CTL);
    link_xfer((uint8_t)(on ? 1 : 0));
    link_deselect();
}

void combo_fe_write(int n, uint8_t v)
{
    link_select();
    link_xfer(C_FE_REG);
    link_xfer((uint8_t)(0x08 | (n & 7)));
    link_xfer(v);
    link_deselect();
}

/* Чтение отвечает четвёртым байтом: мост читает регистр циклом в полмикро-
 * секунды после второго байта (hdl/fdc_esp.v). */
uint8_t combo_fe_read(int n)
{
    uint8_t v;
    link_select();
    link_xfer(C_FE_REG);
    link_xfer((uint8_t)(n & 7));
    link_xfer(0x00);
    v = link_xfer(0x00);
    link_deselect();
    return v;
}

uint8_t combo_fe_state(void)
{
    uint8_t v;
    link_select();
    link_xfer(C_FE_RD);
    v = link_xfer(0x00);
    link_deselect();
    return v;
}

/* Число байт узнаётся заранее (combo_fe_state): ESP-IDF задаёт длину посылки
 * до начала, а в чтении с дискеты очередь только растёт. */
void combo_fe_qread(uint8_t *dst, int n)
{
    link_select();
    link_xfer(C_FE_RD);
    link_xfer(0x00);
    link_xfer_block(0, dst, (size_t)n);
    link_deselect();
}

void combo_fe_qwrite(const uint8_t *src, int n)
{
    link_select();
    link_xfer(C_FE_WR);
    link_xfer_block(src, 0, (size_t)n);
    link_deselect();
}

void combo_kd_dirty(uint8_t map[2])
{
    link_select();
    link_xfer(C_KDD);
    link_xfer_block(0, map, 2);
    link_deselect();
}

int combo_emu_flags(uint8_t *flags)
{
    uint16_t v;
    if (combo_reg_read(0, &v) < 0) return -1;
    *flags = (uint8_t)v;
    return 0;
}

int combo_emu_regs(uint8_t r[8])
{
    uint16_t v;
    int i;
    for (i = 0; i < 8; i++) {
        if (combo_reg_read((uint8_t)i, &v) < 0) return -1;
        r[i] = (uint8_t)v;
    }
    return 0;
}

/* Запись регистра rev5. Посреди переноса блока ПЛИС её не исполняет (цикл
 * регистра делит с переносом cyc_wdata, hdl/ide_remote.v), но больше и не
 * теряет молча: поднимает липкий ST_WOVF. Поэтому: ждём конца переноса до
 * записи (окно между проверкой и посылкой остаётся: другая задача может пустить
 * перенос в эти микросекунды), после записи смотрим флаг и, если он поднят,
 * снимаем его и повторяем запись, дождавшись конца переноса.
 *
 * Флаг мог поднять и чужой вызов; тогда наша запись уже исполнена, и повтор
 * дублирует её. Для combo_emu_error повтор безвреден, для combo_emu_post тоже,
 * кроме записи с EMU_GO (сбрасывает указатель буфера): она дублируется лишь
 * при двойном совпадении двух задач внутри одного переноса.
 * Возврат: 0, -1 — нет связи, -2 — запись отброшена и после трёх попыток. */
static int emu_reg_write(uint8_t reg, uint16_t value)
{
    int tries;

    for (tries = 0; tries < 3; tries++) {
        uint8_t s = 0;

        /* перенос блока 256 слов — не дольше 200 мкс, берём вдесятеро */
        if (combo_wait(ST_BLK, 0, 2000, 0) < 0) return -1;
        link_select();
        link_xfer(C_REG_WR | (reg & 7));
        link_xfer((uint8_t)(value & 0xFF));
        link_xfer((uint8_t)(value >> 8));
        link_deselect();
        if (combo_wait(ST_CYC, 0, 10000, &s) < 0) return -1;
        if (!(s & ST_WOVF)) return 0;
        combo_seen_clear();
    }
    return -2;
}

int combo_emu_post(uint8_t status, uint8_t act)
{
    return emu_reg_write(7, (uint16_t)(status | (act << 8)));
}

int combo_emu_error(uint8_t err)
{
    return emu_reg_write(1, err);
}
