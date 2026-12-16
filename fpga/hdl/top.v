// Верхний уровень второй ревизии: квазидиск снаружи, IDE и AY внутри FPGA.
//
// ТАКТ. На вход подаётся 50 МГц прямо с генератора. ФАПЧ нет вовсе: AY получает
// свои ровно 1,75 МГц дробным делителем 7/200 внутри ay_iface.v, а 50,000 МГц —
// самая доступная частота из существующих. Это заодно избавляет проект от
// единственного блока, который приходилось бы генерировать средствами Diamond.
//
// ШИНА ДАННЫХ. И ШД «Вектора», и DD привода идут через двунаправленные
// трансляторы, поэтому наружу выведено направление (`shd_dir`, `ide_dd_dir`).
// Данные квазидиска через FPGA НЕ идут: микросхема ОЗУ сидит на пятивольтовой
// шине напрямую и отвечает сама.
//
// /CS1 ПРИВОДА ВЫВОДА НЕ ЗАНИМАЕТ — подтягивается на плате, как в rev1 и в
// оригинале 1999 года. Блок управления ATA нам не нужен.
//
// ~ЧТЗУ и ~ЗПЗУ заведены, но внутри не используются: /OE и /WE микросхема ОЗУ
// получает с шины напрямую. Оставлены запасом под эмулятор дисковода и отладку —
// канал транслятора под них всё равно есть, входная группа это 16 бит ровно.
//
// ~БЛК И /CE ОЗУ — ОДИН ВЫВОД. Как в rev1, где ПЛИС отдавала этот сигнал с
// одного вывода на разъём и на ОЗУ. Ложной записи это не создаёт: /OE и /WE
// микросхема получает прямо с ~ЧТЗУ и ~ЗПЗУ.

`default_nettype none

module top #(
    // Тишина процессора, после которой шину привода можно отдать удалённой
    // стороне, и предел владения. Выведены наружу, чтобы тестбенч мог их
    // укоротить: при боевых 50 мс проверка потребовала бы 2,5 млн тактов.
    parameter IDE_ARB_IDLE  = 2500000,
    parameter IDE_ARB_GRANT = 500000,
    parameter IDE_RESET_TICKS = 12'd2500,      // 50 мкс при 50 МГц
    parameter LED_TICKS       = 28'd2500000,   // 50 мс при 50 МГц
    // Автозапуск (autostart.v): удержание ВВОД с включения, нажатие, пауза
    // между клавишами. Наружу — ради тестбенча, как и прочие времена.
    parameter KEY_HOLD_TICKS  = 100_000_000,   // 2 с
    parameter KEY_PRESS_TICKS = 2_500_000,     // 50 мс
    parameter KEY_GAP_TICKS   = 1_000_000,     // 20 мс
    // Генератор кадра rev4 (vid_*.v). В rev3 выключен: читать зеркало ей нечем
    // (нет счётчиков адреса и управления /OE статики, doc/NEXT.md, раздел 6),
    // и кристалл rev3 полон и без него. Включает его оценочный верхний уровень
    // hdl/skel/board_top_skel.v — ради честного размера rev4.
    parameter VIDEO = 0,
    // ВЫКЛЮЧАТЕЛИ УЗЛОВ НА СБОРКУ. Выключенный узел в кристалл не попадает, его
    // выходы стоят в покое. Нужны rev2 (hdl/board_top_rev2.v): её 2000HC не
    // держит и собственную базу с новыми узлами, а части сигналов у неё нет
    // вовсе. rev3 и rev4 берут всё.
    parameter HAS_FDC    = 1,    // ВГ93 (выводы дисковода)
    parameter HAS_KVAZ2  = 1,    // второй квазидиск, порт 0x11 (A18 статики)
    parameter HAS_AY     = 1,
    parameter HAS_VI53   = 1,    // эмуляция ВИ53 и её такт от машины
    parameter HAS_MOUSE  = 1,
    parameter HAS_KEYS   = 1,    // автозапуск (ключи ВВОД и СБР)
    parameter HAS_LOADER = 1,    // подставной загрузчик (нужен ~ШАП)
    parameter HAS_MIRROR = 1,    // зеркало в DD6B
    parameter HAS_WATCH  = 1,    // наблюдатель шины bus_watch — оснастка отладки
    parameter HAS_CHAN   = 1,    // Wi-Fi модем: порты 28h-2Dh как у UART 16550 (vchan.v)
    parameter VID_STATS  = 1,    // замеры различителя по стробу (stb_* в info)
    parameter AY_PORTS   = 1,    // регистры портов ввода-вывода AY R14/R15
    // Диагностика для SPI — через регистр-снимок (1) или прямо (0). Источники
    // диагностики шли до сдвигового регистра SPI одним тактом через выбор байта
    // из сорока: Diamond 07.10.2026, rev4 шестислойная — худший путь clk50
    // no_mark -> сравнение -> бит блока 5 -> выбор -> spi_sh_out, 18,6 нс, 11
    // уровней. Снимок раз в такт: значения медленные, лишний такт ничего не
    // значит, а снимок целостный. Регистр — на ВХОДЕ выбора, не на выходе:
    // ответ обязан быть комбинацией от фазы (ide_remote.v). rev2 забита под
    // завязку (99 % SLICE) — там 0.
    parameter DIAG_PIPE  = 1,
    // Диагностика без отладочных счётчиков: блоки 6 (rom_sense.v) и 7 (ВГ93)
    // и счётчики блока 4 (байты 1..7) читаются нулями, их логика не
    // синтезируется. Набор узлов (0x6E, 0x6F) и состояние остаются. rev5 не
    // влезала в кристалл на 41 SLICE (Diamond, rev5-1, 30.10.2026); это
    // -280 LUT4 по yosys.
    parameter DIAG_LITE  = 0,
    // rev5: ESP берёт ВГ93 себе (fdc_esp.v) — снять или записать живую дискету.
    // ~200 LUT4 по yosys; 0 — моста нет, ESP-вызовы 03h..06h молчат.
    parameter HAS_FDC_ESP = 1,
    // Доработка rev4 под буфер кадра (doc/REV4-FB-MOD.md): адрес A0..A15 и /WE
    // статики ведёт ПЛИС через разъём IDE (sram_ctl.v), защёлки DD7, DD7B
    // погашены, счётчиков 590 нет; VGA читает снимок кадра (fb_copy.v,
    // fb_fetch.v). IDE на это время нет.
    parameter FB_MOD     = 0,
    // rev5 (doc/REV5.md, hdl/rev5_top.v): FB_MOD плюс то, чего у доработки
    // нет: винт изображает ПЛИС, сектора — от ESP (ide_emu.v); ESP читает и
    // пишет статику (esp_mem.v) — заливка квазидиска; виртуальный дисковод
    // на линиях vfd_*; четвёртая выборка дисковода fdd_ds2_n; /OE статики —
    // с ПЛИС (вентиля DD13 нет). Требует FB_MOD = 1.
    parameter REV5       = 0,
    // rev5: проигрыватель PCM (pcm.v) — кольцо отсчётов в DD6B, страницы 4..7,
    // почтовый порт PCM_PORT, команда SPI 0x7F. Требует REV5 = 1.
    parameter HAS_PCM    = 0,
    // rev5: текстовый режим 80x25 (txt_regs.v, txt_fetch.v, doc/TEXT.md).
    // 05.11.2026 rev5 собирается без него: PSRAM не влезала (решение владельца
    // «пока можно выбросить текстовый режим»).
    parameter HAS_TEXT   = 1,
    parameter [7:0] PCM_PORT = 8'h3C,
    // Звук раздельно: слева только бипер с контакта 42, справа только наш ВИ53.
    // Для сверки эмуляции с настоящим таймером на rev2, у которой вход есть.
    parameter AUDIO_SPLIT = 0
) (
    input  wire        clk,            // 50 МГц с генератора

    // шина «Вектора», через трансляторы
    input  wire [7:0]  shavv_n,        // ~ШАВВ: порт либо A15..A8
    input  wire [7:0]  shap,           // ~ШАП: MA0..MA7 динамической памяти (rev3)
    inout  wire [7:0]  shd,            // ШД0-7
    output wire        shd_dir,        // 1 = FPGA выдаёт наружу
    input  wire        ras_n,
    input  wire        cas_n,
    input  wire        chtzu_n,
    input  wire        zpzu_n,
    input  wire        chtvv_n,
    input  wire        zpvv_n,
    input  wire        stack,
    input  wire        sbros_n,
    input  wire        beep,           // ВИ53 «Вектора» с разъёма ВУ
    output wire        blk_n,          // на разъём и на /CE ОЗУ
    output wire        xlat_oe_n,      // разрешение всех трансляторов уровня

    // квазидиск на плате
    output wire [2:0]  sram_page,      // A16..A18; A18 — который из двух квазидисков
    output wire        latch_clk,      // такт защёлки 574 адреса строки
    output wire        latch_clk2,     // такт защёлки столбца DD7B (rev3)
    output wire        sram_ce0_n,     // /CE DD6: оба квазидиска (rev3)
    output wire        sram_ce1_n,     // /CE DD6B: зеркало ОЗУ машины (mirror.v)

    // IDE
    inout  wire [15:0] ide_dd,
    output wire        ide_dd_dir,
    output wire [2:0]  ide_da,
    output wire        ide_cs0_n,
    output wire        ide_dior_n,
    output wire        ide_diow_n,
    output wire        ide_reset_n,
    output wire        ide_cs1_n,
    output wire        ide_led_n,

    // звук
    output wire        audio_l,
    output wire        audio_r,

    // SPI к модулю ESP32, FPGA — ведомый. Протокол в spi_slave.v, поверх него
    // ide_remote.v, доступ к шине через ide_arb.v; разбор в doc/ESP.md.
    input  wire        esp_sck,
    // rev5: QSPI — esp_mosi и esp_miso становятся IO0 и IO1, плюс IO2 и IO3
    // (spi_slave.v); без REV5 IO0, IO2 и IO3 ПЛИС не ведёт никогда.
    inout  wire        esp_mosi,
    input  wire        esp_cs,
    inout  wire        esp_miso,
    inout  wire        esp_io2,
    inout  wire        esp_io3,
    output wire        esp_attn,

    // дисковод: ядро ВГ93 (fdc.v), такт 16 МГц с ФАПЧ платы (pll_fdc.v)
    input  wire        clk_fdc,
    input  wire        clk_fdc_lock,   // захват ФАПЧ; до него ядро ВГ93 в сбросе
    output wire        fdd_ds0_n,
    output wire        fdd_ds1_n,
    output wire        fdd_moton_n,
    output wire        fdd_dir_n,
    output wire        fdd_step_n,
    output wire        fdd_wdata_n,
    output wire        fdd_wgate_n,
    output wire        fdd_side1_n,
    input  wire        fdd_index_n,
    input  wire        fdd_trk00_n,
    input  wire        fdd_wpt_n,
    input  wire        fdd_rdata_n,
    input  wire        fdd_rdy_n,
    // rev5: выборка на контакт 14 XS10 и виртуальный дисковод (ESP, как Gotek)
    output wire        fdd_ds2_n,
    output wire        vfd_step,
    output wire        vfd_dir,
    output wire        vfd_side,
    output wire        vfd_wgate,
    output wire        vfd_wdata,
    input  wire        vfd_rdata,
    input  wire        vfd_index,
    input  wire        vfd_trk00,
    input  wire        vfd_wpt,
    input  wire        vfd_rdy,

    // клавиатура машины: ключи на контакты 39 (ВВОД) и 36 (СБР), 1 — нажата
    output wire        key_vvod,
    output wire        key_sbr,

    // генератор кадра (VIDEO = 1): такт 40 МГц, СТРОБ СОСТ., VGA 3-3-2 и
    // четыре сигнала счётчиков адреса rev4 (doc/REV4.md)
    input  wire        clk_vga,
    input  wire        strob,
    output wire [2:0]  vga_r,
    output wire [2:0]  vga_g,
    output wire [1:0]  vga_b,
    output wire        vga_hs,
    output wire        vga_vs,
    output wire        addr_cpc,
    output wire        addr_cpc_d0,    // такт 590-го половинами для ODDRXE (vid_fetch.v)
    output wire        addr_cpc_d1,
    output wire        addr_mrc,
    output wire        addr_src,
    output wire        sram_oe_n,
    // буфер данных rev4 SN74LVC8T245 (doc/REV4.md, «Буфер данных»): сторона A —
    // память (статика, транслятор DD3), B — ШД разъёма
    output wire        buf_dir,        // 1 — память -> разъём (A -> B)
    output wire        buf_oe_n,
    // rev5: QSPI PSRAM вместо DD6B (psram_arb.v, doc/NEXT.md 16). SCLK — снаружи,
    // через ODDRXE: D0 = 0, D1 = ps_sclk_en (rev5_top.v).
    output wire        ps_cs_n,
    output wire        ps_sclk_en,
    output wire [3:0]  ps_io_o,
    output wire [3:0]  ps_io_oe,
    input  wire [3:0]  ps_io_i
);

// ------------------------------------------------------------ сброс по питанию
// ~СБРОС с шины приходит через vu_bus, но до первого сброса «Вектора» логика
// тоже должна быть в известном состоянии.
reg [7:0] por_cnt = 8'h00;
always @(posedge clk)
    if (por_cnt != 8'hFF) por_cnt <= por_cnt + 1'b1;
// por и reset ниже — регистры, а не комбинация: оба расходятся на сотни
// нагрузок (reset — на 445), и сравнение счётчика вместе с ИЛИ перед ними
// стояло в худшем пути clk50 (Diamond, rev4, 10.10.2026: 18,0 нс из 20).
// Начальное значение — сброс поднят; снимается на такт позже, чем раньше.
reg por = 1'b1;
always @(posedge clk) por <= (por_cnt != 8'hFF);

// -------------------------------------------------- разрешение трансляторов
// Пока FPGA не сконфигурирована, её выводы в третьем состоянии со слабой
// подтяжкой вниз. Без этого сигнала трансляторы вытолкнули бы на «Вектор»
// произвольные уровни, в том числе ~БЛК в активный нуль — машина не загрузилась
// бы. На плате OE подтянут вверх, поэтому до конфигурации трансляторы закрыты
// сами собой, а открываем мы их только досчитав сброс по питанию.
// Даташит SN74LVC16T245 просит того же: «To ensure the high-impedance state
// during power up or power down, OE should be tied to VCC through a pull-up».
assign xlat_oe_n = por;

// ------------------------------------------------------------------- шина
wire [7:0] bus_addr;
wire       iord, iowr, memrd, memwr;
wire       clean_stack, sys_reset;
wire       iord_fall, iowr_fall, ras_fall;
wire       iord_end;                       // конец чтения для счетчиков (vu_bus.v)
wire       vid_win, vid_lock;         // различитель видеоцикла, для vid_raster.v
wire       vid_rd;                    // генератор кадра читает зеркало (vid_fetch.v)
wire       lclk_int, lclk2_int;       // такты защёлок строки и столбца, внутри
wire       iowr_reg;              // импульс записи в регистры платы, см. vu_bus.v


// Заморозка защёлки адреса на время обращения — переключаемый опыт, разбор
// в vu_bus.v. Объявлено до инстанса шины, потому что туда и уходит.
wire       latch_gate;
wire       vid_gate;               // гасить такт защёлки на видеоспаде
wire       vid_pol;               // различитель: 0 — видеоспад после длинного промежутка
wire       vi53_off;              // эмуляция ВИ53 выключена, команда 0x48 по SPI
wire       ms_stb, ms_present;    // мышь: отчёт от ESP пакетом 0x42 по SPI
wire       mt_we;                 // 02.12.2026: таблица мыши от ESP
wire [3:0] mt_wa;
wire [7:0] mt_wd;
wire [15:0] ml_tk;               // журнал мыши: посылки, забранные к переключению
wire       ml_rst, ml_ack;
wire [2:0] lv_ra;                 // цели громкости смесителя для ESP
wire [3:0] lv_rd;
// 02.12.2026: почтовый ящик к ESP в порту 3Fh (db_port.v) и признак «блиттер
// готов»: его ставит ESP командой 0x52 (разряд 0; строки экрана у rev5 нет,
// код свободен), а действует он, пока ESP жива (ch_alive: SPI не молчит
// дольше 0,34 с) — упавшая или перешиваемая ESP признак снимает сама.
wire       mb_take;
wire [1:0] mb_n;
wire [6:0] mb_old, mb_new;
reg        blt_g = 1'b0;
wire       db_g;
// Свод слоёв блиттера (fb_snap.v): слой включает программа (3Fh, разряд 2) —
// действует, пока g; страницу слоя и «досчитала» даёт ESP командой 0x52
// (разряд 1 — страница, разряд 2 — импульс «досчитала кадр»).
reg        bl_page = 1'b0, esp_go = 1'b0;
wire       db_lay, bl_on, bl_need;
wire       blm_stb;                // ESP пометила строку слоя (0x52 + поток строк)
wire [7:0] blm_row;
wire [7:0] dev_off;               // выключатели устройств, команда 0x49 по SPI
wire [1:0] fdc_rdy_sel;           // источник готовности ВГ93, команда 0x4A
wire       fdd_pc_cable;          // шлейф ПК с перекруткой, разряд 2 того же байта
wire       fdd_swap;              // Шугарт с A: на 12 и B: на 10, разряд 5 (ide_remote.v)
wire [63:0] fdc_dbg;              // диагностика ВГ93, блок 7 (0x78), fdc.v
wire [4:0] fdc_pc;                // предкомпенсация записи ВГ93, команда 0x4F
wire       key_stb;               // команда клавишам, 0x4B по SPI
wire [1:0] key_cmd;
wire       loader_stb;            // подставной загрузчик, 0x4C по SPI
wire [1:0] loader_cmd;
wire       fr_blk, fr_on;         // окно подставного загрузчика (fakerom.v)
wire       boot_kbd;              // загрузчик после ВВОД с клавиатуры, 0x56 по SPI
wire       boot_auto;             // автозапуск загруженного (BOOT26 и ПЗУ), 0x56 разряд 1
wire       kb_rom_live;           // после ВВОД работает ПЗУ (rom_sense.v)
wire       kb_boot;               // ВВОД с клавиатуры узнан: взвести и СБР
wire [7:0] joy_c1, joy_c2, joy_u;  // rev5: байты джойстиков от ESP (0x01)
wire       joy_on;                //   геймпад есть
wire       fe_ctl_stb, fe_reg_stb, fe_wr_stb, fe_pop, fe_push;   // rev5: ВГ93 у ESP
wire [7:0] fe_rdata, fe_qstate, fe_qhead;                        //   (fdc_esp.v)
wire       boot_kd;               // rev5: квазидиск заново после ВВОД, 0x56 разряд 2
reg        kd_req = 1'b0;         // rev5: ВВОД узнан, ВВОД держим, ESP льёт квазидиск
wire [63:0] kb_diag;              // блок диагностики 6 (rom_sense.v)
wire       kb_listen;             // rom_sense ждёт первых чтений: буфер ШД к ПЛИС
wire [10:0] pal_ra;               // палитра для снимка экрана: ячейка (0x57)
wire [7:0]  pal_rd;               //   и её байт (vid_rec.v), дальше журнал портов
wire        pal_busy;             // выдача идёт — журнал портов стоит
wire       dm_start, dm_next;     // карта блоков зеркала, 0x4D по SPI
wire [7:0] dm_byte;
wire       vga60;                 // режим VGA, 0x4E по SPI: 60 Гц
wire       vga54;                 //   и 5:4 (rev5, vid_play.v)
wire       scr_req_stb;           // заявка на строку экрана, 0x52 по SPI
wire [7:0] scr_req_row;
wire       sr_start, sr_next;     // выдача строки экрана, 0x53
wire [7:0] sr_byte;               // её байт (scr_buf.v)
wire [7:0] mir_miss;              // записей машины мимо зеркала (mirror.v)
wire       fr_armed;
wire [63:0] diag4, diag5;
wire        snap_par;           // чётность снимка, который снимается (fb_snap.v): для ESP в блоке 6
wire [7:0]  snap_seq;           // номер снятого целиком кадра (fb_snap.v, ok_seq)
wire [7:0]  snap_hs0, snap_hs1; // горизонтальная прокрутка снимков 0 и 1 (fb_snap.v)
wire        snap_okp, snap_bad; // его чётность; в нём терялось задание
wire [7:0] ms_btn, ms_dx, ms_dy, ms_wh;
wire       diag_clr;              // обнуление счётчиков, из ide_remote
wire [7:0] stb_after_min, stb_after_max, stb_before_min, stb_before_max;
wire [7:0] vid_lost, vid_state, stb_max;
wire       ce_gate;
wire       ce_by_cas;

vu_bus #(.VID_STATS(VID_STATS)) bus (
    .clk(clk), .reset(por),
    .shavv_n(shavv_n), .ras_n(ras_n), .cas_n(cas_n),
    .chtzu_n(chtzu_n), .zpzu_n(zpzu_n),
    .chtvv_n(chtvv_n), .zpvv_n(zpvv_n),
    .stack(stack), .sbros_n(sbros_n),
    .bus_addr(bus_addr), .iord(iord), .iowr(iowr),
    .memrd(memrd), .memwr(memwr),
    .clean_stack(clean_stack), .sys_reset(sys_reset),
    .iord_fall(iord_fall), .iowr_fall(iowr_fall), .ras_fall(ras_fall), .iord_end(iord_end),
    .iowr_reg(iowr_reg), .vid_win(vid_win), .vid_lock(vid_lock),
    .latch_gate(latch_gate), .vid_gate(vid_gate), .vid_clr(diag_clr), .vid_pol(vid_pol),
    .stb_after_min(stb_after_min), .stb_after_max(stb_after_max),
    .stb_before_min(stb_before_min), .stb_before_max(stb_before_max),
    .vid_lost(vid_lost), .vid_state(vid_state), .stb_max(stb_max),
    .latch_clk(lclk_int)
);
// Такты защёлок — наружу только без доработки: с ней защёлки погашены
// (addr_src = 1), а их строку и столбец берёт внутри sram_ctl.v.
assign latch_clk = (FB_MOD != 0) ? 1'b0 : lclk_int;

reg reset = 1'b1;
always @(posedge clk) reset <= sys_reset | por;

wire [7:0] shd_in = shd;

// -------------------------------------------------------------- квазидиск
// addr_hi и port — одна и та же шина: в цикле обращения к памяти ~ШАВВ несёт
// A15..A8, в цикле ввода-вывода — адрес порта. Подробнее в vu_bus.v.
wire [7:0] kvaz_control;   // объявлено до места использования
wire       kvaz_hit_std, kvaz_hit_bar, kvaz_hit_stack;

wire [1:0] kv1_page, kv2_page;
wire       kv1_blk_n, kv2_blk_n;
wire [7:0] kvaz2_control;
wire       kv2_hit_std, kv2_hit_bar, kv2_hit_stack;

// ВЫКЛЮЧАТЕЛИ (dev_off, команда 0x49): выключенному устройству не доходят
// стробы ввода-вывода, а квазидиск ещё и не опускает ~БЛК — для машины, где
// своё такое уже стоит.
wire kv1_off = dev_off[1], kv2_off = dev_off[2], ay_off = dev_off[4];
wire ide_off = dev_off[3] | (FB_MOD != 0);
wire emu_off = dev_off[3];               // rev5: винт ide_emu.v
wire mir_off = dev_off[5];

kvaz_sram #(.PORT_KVAZ(8'h10)) kvaz (
    .clk(clk), .reset(reset),
    .port(bus_addr), .addr_hi(bus_addr),
    .data_in(shd_in), .iowr_reg(iowr_reg & ~kv1_off), .stack(clean_stack),
    .chtzu_n(chtzu_n), .zpzu_n(zpzu_n), .cas_n(cas_n),
    .ce_gate(ce_gate), .ce_by_cas(ce_by_cas),
    .page(kv1_page), .blk_n(kv1_blk_n), .control(kvaz_control),
    .hit_std(kvaz_hit_std), .hit_bar(kvaz_hit_bar), .hit_stack(kvaz_hit_stack)
);

// Второй квазидиск, порт 0x11 — тот же модуль.
generate if (HAS_KVAZ2) begin : g_has_kvaz2
kvaz_sram #(.PORT_KVAZ(8'h11)) kvaz2 (
    .clk(clk), .reset(reset),
    .port(bus_addr), .addr_hi(bus_addr),
    .data_in(shd_in), .iowr_reg(iowr_reg & ~kv2_off), .stack(clean_stack),
    .chtzu_n(chtzu_n), .zpzu_n(zpzu_n), .cas_n(cas_n),
    .ce_gate(ce_gate), .ce_by_cas(ce_by_cas),
    .page(kv2_page), .blk_n(kv2_blk_n), .control(kvaz2_control),
    .hit_std(kv2_hit_std), .hit_bar(kv2_hit_bar), .hit_stack(kv2_hit_stack)
);

end else begin : g_no_kvaz2
    assign kv2_page = 2'd0; assign kv2_blk_n = 1'b1; assign kvaz2_control = 8'h00;
    assign kv2_hit_std = 1'b0; assign kv2_hit_bar = 1'b0; assign kv2_hit_stack = 1'b0;
end endgenerate
// ПАМЯТЬ. Оба диска — на DD6 (/CE0): первый в страницах 0..3 (A18 = 0), второй
// в 4..7 (A18 = 1). DD6B (/CE1) молчит: под зеркало rev4 (doc/REV4.md, «Память»).
// Спорить за один цикл два диска могут только по вине программы — у живой
// машины с двумя доработками это была бы драка на шине. Здесь главнее первый.
wire kv1_on = ~kv1_blk_n & ~kv1_off;
wire kv2_on = ~kv2_blk_n & ~kv2_off;
// ~БЛК ставит и подставной загрузчик (fakerom.v), но статику он не выбирает:
// его байты идут из блочной памяти ПЛИС через транслятор шины данных.
wire kv_on = kv1_on | kv2_on;
assign blk_n      = ~(kv_on | fr_blk);
// Зеркало (DD6B) — страница 0: в нём 64 КБ, и адрес целиком с защёлок.
wire mir_ce1, mir_col;
// Чтение зеркала генератором кадра (vid_rd, только VIDEO = 1): DD6B, страница
// 0, и DD6 обязана молчать — в тишине шины выбор квазидиска по ~ШАВВ может
// остаться от прошлого цикла, а /OE статики у нас общий. vid_rd снимается
// живыми сигналами машины (vid_fetch.v), так что её циклам не мешает.
// Один квазидиск, ни зеркала, ни кадра (rev2): нулевая страница не нужна
// никому — без квазидиска /CE0 и так снят, — и страница идёт прямо с него,
// как в сборке 12.09. Путь СТЕК -> страница короче на ~БЛК и выключатель:
// Diamond 05.10.2026 на rev2 дал 15,28 нс через них против 8,66 прямо, и
// сторож в pins_rev2.lpf (15 нс) сработал.
localparam PAGE_ZERO = (HAS_MIRROR != 0) || (HAS_KVAZ2 != 0) || (VIDEO != 0);
// Различитель сброса с клавиатуры: нужны свои клавиши (подпись ПЗУ — по
// своему ВВОД) и сам загрузчик.
localparam KBD_RST = (HAS_LOADER != 0) && (HAS_KEYS != 0);
// ЗАГРУЗКА СО ВТОРОГО КВАЗИДИСКА (dev_off[7], команда 0x49, ставит ESP на время запроса
// BOOTQ): пока открыто окно подставного загрузчика (fr_on), порты 10h и 11h меняются
// половинами статики — boots, читая «первый» квазидиск, читает второй. Окно гаснет с
// началом сброса (fakerom.v), и подмена пропадает сама: ОС видит свои диски как есть.
wire kd_swap = dev_off[7] & fr_on;
wire [2:0] kv_page_w = kv1_on ? {kd_swap, kv1_page} : {~kd_swap, kv2_page};
wire [2:0] fb_page;
wire       fb_ce0_n, fb_ce1_n;
assign sram_page  = (FB_MOD != 0) ? fb_page
                  : !PAGE_ZERO ? {1'b0, kv1_page}
                  : vid_rd ? 3'd0
                  : kv1_on ? {kd_swap, kv1_page}
                  : kv2_on ? {~kd_swap, kv2_page}
                  :          3'd0;
assign sram_ce0_n = (FB_MOD != 0) ? fb_ce0_n : ~kv_on | vid_rd;
assign sram_ce1_n = (FB_MOD != 0) ? fb_ce1_n : ~(mir_ce1 | vid_rd);
// ЗАЩЁЛКА СТОЛБЦА (DD7B, новое в rev3): берёт ~ШАП по спаду ~CAS, как строку
// DD7 берёт по спаду ~RAS (latch_clk в vu_bus.v). Заморозки ей не нужно:
// спадов ~CAS внутри процессорного чтения ровно один, свой (замер 5 сентября,
// kvaz_sram.v, «ЧЕМ КВАЛИФИЦИРОВАТЬ»); лишние внутри строба — только ~RAS.
// Но ~CAS приходит только при ~БЛК, а зеркалу нужны и обычные записи машины:
// для них такт столбца делает mirror.v по времени от ~RAS. Где ~CAS есть,
// такт столбца от mirror.v приходит, пока ~CAS уже низкий, и лишнего фронта
// не даёт.
assign lclk2_int  = ~cas_n | mir_col;
assign latch_clk2 = (FB_MOD != 0) ? 1'b0 : lclk2_int;

// ------------------------------------------------- диагностика квазидиска
// Регистр порта 0x10 был только для записи, и это слепило отладку: что именно
// пишет туда MicroDOS, узнать было нечем, а от этого зависит выбранная
// страница, стековый режим и окна Баркаря (разряды 6-7 открывают
// 0x8000-0x9FFF и 0xE000-0xFFFF, то есть область экрана и верхнюю память).
//
// Три байта наружу через SPI, команды 0x38..0x3A:
//   текущее значение — что стоит сейчас;
//   ЛИПКОЕ «какие разряды когда-либо выставлялись» — одиночную запись мусора
//     иначе не поймать вообще никак;
//   счётчик записей с насыщением — часто ли драйвер трогает регистр.
//
// Сброс только по питанию (por), а НЕ по reset: сброс с шины машины приходит
// на каждый Ввод+Блк и обнулил бы накопленное ровно тогда, когда оно нужно.
reg  [7:0] kvaz_seen;
reg  [7:0] kvaz_writes;
// Счётчики обращений по окнам. Считается ФРОНТ обращения: окно ответило и при
// этом идёт строб памяти. Насыщение на 255 — нам нужен не точный счёт, а ответ
// «ноль или не ноль» и порядок величины. Особенно про окна Баркаря: если там
// НЕ ноль, плата отвечает за область экрана и верхнюю память, где живёт сама
// система, — и тогда MicroDOS портит себя нашими руками.
reg  [7:0] kvaz_std, kvaz_bar, kvaz_stk;
wire       mem_acc = memrd | memwr;
reg        acc_std_r, acc_bar_r, acc_stk_r;
wire       acc_std = kvaz_hit_std   & mem_acc;
wire       acc_bar = kvaz_hit_bar   & mem_acc;
wire       acc_stk = kvaz_hit_stack & mem_acc;

always @(posedge clk) begin
    if (por) begin
        kvaz_seen   <= 8'h00;
        kvaz_writes <= 8'h00;
        kvaz_std    <= 8'h00;
        kvaz_bar    <= 8'h00;
        kvaz_stk    <= 8'h00;
        acc_std_r   <= 1'b0;
        acc_bar_r   <= 1'b0;
        acc_stk_r   <= 1'b0;
    end
    else begin
        kvaz_seen <= kvaz_seen | kvaz_control;
        // Счётчики — отладка порчи квазидиска на защёлках (rev2-rev4). В rev5
        // защёлок нет, а место нужно винту: -83 LUT4 по yosys. Читаются нулями.
        if (REV5 == 0) begin
        if (iowr_reg && bus_addr == 8'h10 && kvaz_writes != 8'hFF)
            kvaz_writes <= kvaz_writes + 1'b1;

        acc_std_r <= acc_std;
        acc_bar_r <= acc_bar;
        acc_stk_r <= acc_stk;
        if (acc_std & ~acc_std_r & (kvaz_std != 8'hFF)) kvaz_std <= kvaz_std + 1'b1;
        if (acc_bar & ~acc_bar_r & (kvaz_bar != 8'hFF)) kvaz_bar <= kvaz_bar + 1'b1;
        if (acc_stk & ~acc_stk_r & (kvaz_stk != 8'hFF)) kvaz_stk <= kvaz_stk + 1'b1;
        end
    end
end

// ------------------------------------------------ наблюдатель за шиной
// Считает аномалии на СТЕК и ~RAS теми же входами, какими их видит логика.
// Осциллограф смотрит меньше процента реального времени, здесь слепого времени
// нет вовсе. Разбор — в bus_watch.v.
wire [7:0] stk_unstable, ras_glitch, stk_late, ras_lo_min, ras_hi_min;
wire [7:0] adr_setup_min, adr_hold_min;   // считаются, но НЕ выводятся:
                                         // меряют ~ШАВВ, а не вход защёлки
wire [7:0] rd_len_min, rd_cas_min;
wire [7:0] rd_ras_max, wr_ras_max, rd_len_max;
wire [7:0] ras_to_rd_min, ras_to_rd_max;
wire [7:0] rd_cas_max;

generate if (HAS_WATCH) begin : g_has_watch
bus_watch watch (
    .clk(clk), .por(por), .clr(diag_clr),
    .ras_n(ras_n), .cas_n(cas_n), .stack(stack), .chtzu_n(chtzu_n), .zpzu_n(zpzu_n),
    // «обращение наше»: ровно `ram_sel | stack_sel` из kvaz_sram — три
    // попадания взаимно исключающи по построению, их ИЛИ и есть выбор.
    .sel(kvaz_hit_std | kvaz_hit_bar | kvaz_hit_stack | kv2_hit_std | kv2_hit_bar | kv2_hit_stack),
    .shavv_n(shavv_n),
    .stk_unstable(stk_unstable), .ras_glitch(ras_glitch),
    .stk_late(stk_late), .ras_lo_min(ras_lo_min), .ras_hi_min(ras_hi_min),
    .adr_setup_min(adr_setup_min), .adr_hold_min(adr_hold_min),
    .rd_ras_max(rd_ras_max), .wr_ras_max(wr_ras_max), .rd_len_max(rd_len_max),
    .ras_to_rd_min(ras_to_rd_min), .ras_to_rd_max(ras_to_rd_max),
    .rd_cas_max(rd_cas_max), .rd_cas_min(rd_cas_min), .rd_len_min(rd_len_min)
);

end else begin : g_no_watch
    assign stk_unstable = 8'd0; assign ras_glitch = 8'd0; assign stk_late = 8'd0;
    assign ras_lo_min = 8'd0; assign ras_hi_min = 8'd0;
    assign adr_setup_min = 8'd0; assign adr_hold_min = 8'd0;
    assign rd_ras_max = 8'd0; assign wr_ras_max = 8'd0; assign rd_len_max = 8'd0;
    assign ras_to_rd_min = 8'd0; assign ras_to_rd_max = 8'd0;
    assign rd_cas_max = 8'd0; assign rd_cas_min = 8'd0; assign rd_len_min = 8'd0;
end endgenerate
// -------------------------------------------------------------------- IDE
wire [7:0]  ide_cpu_dout;
wire        ide_cpu_dout_oe;
wire [15:0] ide_dd_out;
wire        ide_dd_out_oe;

// Выводы привода ведёт либо процессор через ide.v, либо удалённая сторона
// через ide_cycle.v. Кто именно — решает арбитр (ide_arb.v).
wire [2:0]  cpu_da, cyc_da;
wire        cpu_cs0_n, cpu_dior_n, cpu_diow_n;
wire        cyc_cs0_n, cyc_dior_n, cyc_diow_n;
wire [15:0] cyc_dout;
wire        cyc_dout_oe;
wire        sel_remote, cpu_hold;
wire        rem_reset;      // импульс сброса привода от удалённой стороны
wire        cpu_ide_acc;

// С доработкой под буфер кадра (FB_MOD) привода на XS2 нет: контроллер, циклы
// ESP и арбитр не ставим — заглушки ниже, место в кристалле нужно буферу кадра.
generate if (!FB_MOD) begin : g_ide
ide #(.RESET_TICKS(IDE_RESET_TICKS)) hdd (
    .clk(clk), .reset(reset),
    .port(bus_addr), .iord(iord & ~ide_off), .iowr(iowr & ~ide_off),
    .iowr_reg(iowr_reg & ~ide_off), .hold(cpu_hold),
    .rem_reset(rem_reset),
    .cpu_din(shd_in), .cpu_dout(ide_cpu_dout), .cpu_dout_oe(ide_cpu_dout_oe),
    .ide_da(cpu_da), .ide_cs0_n(cpu_cs0_n), .ide_cs1_n(ide_cs1_n),
    .ide_dior_n(cpu_dior_n), .ide_diow_n(cpu_diow_n),
    .ide_reset_n(ide_reset_n),
    .ide_din(ide_dd), .ide_dout(ide_dd_out), .ide_dout_oe(ide_dd_out_oe)
);
end else begin : g_no_ide
    assign ide_cpu_dout = 8'hFF; assign ide_cpu_dout_oe = 1'b0;
    assign cpu_da = 3'd0; assign cpu_cs0_n = 1'b1; assign ide_cs1_n = 1'b1;
    assign cpu_dior_n = 1'b1; assign cpu_diow_n = 1'b1; assign ide_reset_n = 1'b1;
    assign ide_dd_out = 16'hFFFF; assign ide_dd_out_oe = 1'b0;
end endgenerate

// Признак «процессор в обращении к приводу» для арбитра. Строб чтения или
// записи по адресам командного блока — этого достаточно: арбитр смотрит только
// на тишину, а не на смысл обращения.
assign cpu_ide_acc = (bus_addr[7:3] == 5'b01010) & (iord | iowr) & ~ide_off;

// ---------------------------------------------- удалённая сторона: ESP -> привод

wire [7:0]  spi_rx, spi_tx;
wire        spi_rx_valid, spi_cs_active, spi_tx_load;
wire        esp_miso_o, esp_miso_oe;
wire        rem_req, rem_long, rem_grant, rem_timeout;
wire        cpu_seen, cpu_quiet, cpu_seen_clr;
wire        cyc_start, cyc_wr, cyc_busy, cyc_done;
wire [2:0]  cyc_addr;
wire [15:0] cyc_wdata, cyc_rdata;

// SPI и разбор посылок — на сбросе по ПИТАНИЮ: машину в сбросе держит и ВВОД,
// и наш автозапуск, а ESP должна говорить с платой и тогда. См. ide_remote.v.
wire [3:0] esp_io_o, esp_io_oe;
spi_slave #(.QUAD(REV5 ? 1 : 0)) spi (
    .clk(clk), .reset(por),
    .sck(esp_sck), .mosi(esp_mosi), .cs_n(esp_cs),
    .miso(esp_miso_o), .miso_oe(esp_miso_oe),
    .io_i({esp_io3, esp_io2, esp_miso, esp_mosi}), .io_o(esp_io_o), .io_oe(esp_io_oe),
    .rx_data(spi_rx), .rx_valid(spi_rx_valid),
    .tx_data(spi_tx), .tx_load(spi_tx_load), .cs_active(spi_cs_active)
);

// Текстовый режим (txt_regs.v, doc/TEXT.md): регистры — проигрывателю и выборке.
wire [2:0]  txt_mode;
wire [15:0] txt_base;
wire [4:0]  txt_top, txt_crow;
wire [6:0]  txt_ccol;
wire [3:0]  txt_bord, txt_pal_wa;
wire        txt_pal_we, txt_dout_oe;
wire [5:0]  txt_pal_wd;
wire [7:0]  txt_dout;
wire [63:0] txt_diag;
// DIAG_LITE (rev5): из диагностики — только блок 5 и байт 0 блока 4. Замеры
// шины и квазидиска (блоки 1-3: строб, ~RAS, счётчики КД) — отладка защёлок
// rev2-rev4; прошивка rev5 их не читает (ata.c не собирается, морда берёт блоки
// 4 и 5), а логика замеров — десятки LUT4.
wire [191:0] diag_legacy = {stb_before_max, stb_before_min,
           vid_lost, vid_state, stb_max, stb_after_max,
           ras_to_rd_max, ras_to_rd_min,
           rd_len_max, wr_ras_max, rd_ras_max,
           stb_after_min, rd_len_min,  // байты 11 и 12: раньше тут были
                                     // adr_setup/adr_hold, мерившие не то
           ras_hi_min, ras_lo_min, stk_late,
           ras_glitch, stk_unstable,
           kvaz_stk, kvaz_bar, kvaz_std, kvaz_writes, kvaz_seen, kvaz_control};
// блок 6 при DIAG_LITE — состояние текстового режима для ESP (doc/TEXT.md);
// без текста, с PSRAM — снимки кадра для ESP (doc/NEXT.md 16.2): байт 6 —
// подпись C5h, байт 0 разряд 0 — чётность снимка, который снимается сейчас.
// С начала кадра машины до его строки 40 это чётность прошлого кадра, уже
// снятого целиком (fw/board.c, screen_ps).
// байты 2, 3 — горизонтальная прокрутка снимков 0 и 1 (порт 3Bh): ESP сдвигает
// снимок для морды и потока сама (fw/board.c)
wire [63:0] snap_diag = ((REV5 != 0) && (FB_MOD != 0)) ? {8'h00, 8'hC5, 16'd0, snap_hs1, snap_hs0, snap_seq, 5'd0, snap_bad, snap_okp, snap_par} : 64'd0;
wire [447:0] diag_all = {DIAG_LITE ? 64'd0 : fdc_dbg, DIAG_LITE ? (HAS_TEXT ? txt_diag : snap_diag) : kb_diag, diag5,
           DIAG_LITE ? {56'd0, diag4[7:0]} : diag4,
           DIAG_LITE ? 192'd0 : diag_legacy};
reg  [447:0] diag_q = 448'd0;
always @(posedge clk) diag_q <= diag_all;

// Канал «Вектор» <-> ESP (vchan.v): провода к ide_remote.
wire       ch_poll, ch_pop, ch_push, ch_flushed, ch_avail, ch_e2v_empty, ch_alive;
wire [7:0] ch_wdata, ch_head;

// rev5: провода к винту (ide_emu.v), статике (esp_mem.v) и дисководу
wire        cyc_blk;
wire        x_rd_req, x_wr_req, x_take, x_ack, kd_mark;
wire [19:0] x_addr;
wire [7:0]  x_wdata;
wire [3:0]  kd_idx;
wire [7:0]  fb_rdata;           // байт чтения буфера кадра: статика (rev4) или PSRAM (rev5)
// rev5: PSRAM вместо DD6B (psram_arb.v). Статика — только DD6, квазидиски.
localparam PSR = (REV5 != 0) && (FB_MOD != 0);
wire [7:0]  sr_rdata;           // байт чтения статики (sram_ctl.v)
wire [7:0]  ps_rdata;           // байт чтения PSRAM
wire        x_chip;             // ESP: 1 — «DD6B», в rev5 это PSRAM
wire [18:0] x_laddr;
wire        sr_x_take, sr_x_ack, px_go, px_done, px_rv;
wire        x_raw, x_pair;      // ESP: окно на PSRAM как есть, слово одним пакетом (esp_mem.v)
wire        sr_p_take, sr_p_ack, pp_go, pp_done, pp_rv;
wire        ps_m_stb;  wire [15:0] ps_m_a;  wire [7:0] ps_m_d;
wire        ps_w_mark; wire [7:0]  ps_w_row, ps_qfull;
wire        psc_req, psc_wr, psc_go, psc_wnext, psc_rvalid, psc_done, psc_lock;
wire        ps_m_pt, ps_m_pp;          // запись процессора — и в снимок (fb_snap.v, pt)
wire [22:0] psc_addr;  wire [6:0] psc_len;  wire [7:0] psc_wdata;
wire        psf_req, psf_go, psf_rvalid, psf_done;
wire [22:0] psf_addr;  wire [6:0] psf_len;
wire        ps_ready;
assign fb_rdata = PSR ? ps_rdata : sr_rdata;
assign x_take   = (PSR && x_chip) ? px_go   : sr_x_take;
assign x_ack    = (PSR && x_chip) ? (x_pair ? px_rv : px_done) : sr_x_ack;
wire        emu_own, emu_n, emu_we, emu_attn;
wire [7:0]  emu_addr;
wire [15:0] emu_din, emu_q;
wire        x_ld;
wire [20:0] x_val;
wire        kd_start, kd_load;
wire [7:0]  kd_byte;
wire [7:0]  vfd_st;
wire [15:0] emu_rdata;          // регистры винта для ESP (ide_emu.v)
wire [1:0]  fdd_vfd;            // какую букву изображает ESP (ide_remote.v)

// Проигрыватель PCM (pcm.v): провода к ide_remote и sram_ctl.
wire [7:0]  pcm_ctl, pcm_mb, pcm_l, pcm_r, pcm_dout;
// rev5: смеситель (mixer.v) и почта копировщика (pcm.v, mbox) — с
// проигрывателем, 21.11.2026. Порты 3Dh и 3Eh те же, что у текстового режима
// (txt_regs.v): с ним обоих нет — при включении текста нужны другие порты.
localparam  MIX_ON = (REV5 != 0) && (HAS_PCM != 0) && (HAS_TEXT == 0);
wire        mix_we;                 // громкость от ESP (0x50, ide_remote.v)
wire [7:0]  mix_wd;
wire [7:0]  mix_dout, cpy_ctl, cpy_mb, cpy_dout;
wire        mix_dout_oe, cpy_full, cpy_fl_load, cpy_mb_load, cpy_dout_oe;
wire [2:0]  pcm_ls, pcm_rs;                     // сдвиги отсчётов (pcm.v, audio.v)
wire [8:0]  pcm_lim, pcm_rp;
wire        pcm_full, pcm_fl_load, pcm_mb_load, pcm_dout_oe;
// двойная буферизация VGA, порт 3Fh (db_port.v, fb_snap.v)
wire [7:0]  db_dout;
wire        db_dout_oe, db_on, db_present, db_busy;
wire        pcm_rd_req, pcm_take, pcm_ack;
wire [18:0] pcm_raddr;
assign pcm_take = PSR ? pp_go   : sr_p_take;
assign pcm_ack  = PSR ? pp_rv   : sr_p_ack;     // PSRAM: каждый байт пары

ide_remote #(.KBD(KBD_RST ? 1 : 0), .PAL(VIDEO ? 1 : 0), .CHAN(HAS_CHAN ? 1 : 0),
             .EMU(REV5 ? 1 : 0), .PCM((REV5 && HAS_PCM) ? 1 : 0)) remote (
    .clk(clk), .reset(reset), .por(por),
    .rem_reset(rem_reset),
    .rx_data(spi_rx), .rx_valid(spi_rx_valid), .tx_data(spi_tx),
    .cs_active(spi_cs_active),
    .rem_req(rem_req), .rem_long(rem_long), .rem_grant(rem_grant), .rem_timeout(rem_timeout),
    .cpu_seen(cpu_seen), .cpu_quiet(cpu_quiet), .cpu_seen_clr(cpu_seen_clr),
    .cyc_start(cyc_start), .cyc_wr(cyc_wr), .cyc_addr(cyc_addr),
    .cyc_wdata(cyc_wdata), .cyc_rdata(cyc_rdata),
    .cyc_busy(cyc_busy), .cyc_done(cyc_done),
    .diag_clr(diag_clr),
    .latch_gate(latch_gate), .vid_gate(vid_gate), .vid_pol(vid_pol),
    .ce_gate(ce_gate),
    .ce_by_cas(ce_by_cas),
    .vi53_off(vi53_off),
    .mouse_stb(ms_stb), .mouse_btn(ms_btn), .mouse_dx(ms_dx), .mouse_dy(ms_dy),
    .mouse_wh(ms_wh), .mouse_present(ms_present),
    .mt_we(mt_we), .mt_wa(mt_wa), .mt_wd(mt_wd),
    .joy_c1(joy_c1), .joy_c2(joy_c2), .joy_u(joy_u), .joy_on(joy_on),
    .pcm_ctl(pcm_ctl), .pcm_lim(pcm_lim), .pcm_rp(pcm_rp), .pcm_mb(pcm_mb),
    .pcm_full(pcm_full), .pcm_fl_load(pcm_fl_load), .pcm_mb_load(pcm_mb_load),
    .mix_we(mix_we), .mix_wd(mix_wd),
    .cpy_ctl(cpy_ctl), .cpy_mb(cpy_mb), .cpy_full(cpy_full),
    .cpy_fl_load(cpy_fl_load), .cpy_mb_load(cpy_mb_load),
    .fe_ctl_stb(fe_ctl_stb), .fe_reg_stb(fe_reg_stb), .fe_wr_stb(fe_wr_stb),
    .fe_pop(fe_pop), .fe_push(fe_push),
    .fe_rdata(fe_rdata), .fe_qstate(fe_qstate), .fe_qhead(fe_qhead),
    .dev_off(dev_off), .fdc_rdy_sel(fdc_rdy_sel), .fdd_pc_cable(fdd_pc_cable), .fdd_swap(fdd_swap),
    .fdd_vfd(fdd_vfd),
    .fdc_pc(fdc_pc),
    .key_stb(key_stb), .key_cmd(key_cmd),
    .loader_stb(loader_stb), .loader_cmd(loader_cmd), .boot_kbd(boot_kbd), .boot_auto(boot_auto),
    .boot_kd(boot_kd),
    .dm_start(dm_start), .dm_next(dm_next), .dm_byte(dm_byte), .vga60(vga60), .vga54(vga54),
    .scr_req_stb(scr_req_stb), .scr_req_row(scr_req_row),
    .blm_stb(blm_stb), .blm_row(blm_row),
    .sr_start(sr_start), .sr_next(sr_next), .sr_byte(sr_byte),
    .pal_ra(pal_ra), .pal_rd(pal_rd), .pal_busy(pal_busy),
    .ch_poll(ch_poll), .ch_pop(ch_pop), .ch_push(ch_push), .ch_wdata(ch_wdata),
    .ch_head(ch_head), .ch_avail(ch_avail), .ch_e2v_empty(ch_e2v_empty),
    .ch_flushed(ch_flushed), .ch_alive(ch_alive),
    .tx_load(spi_tx_load), .cyc_blk(cyc_blk),
    .cpu_own(emu_own), .cpu_n(emu_n), .cpu_addr(emu_addr), .cpu_we(emu_we),
    .cpu_din(emu_din), .cpu_q(emu_q), .emu_attn(emu_attn | kd_req),
    .x_ld(x_ld), .x_val(x_val),
    .kd_start(kd_start), .kd_load(kd_load), .kd_byte(kd_byte), .vfd_st({vfd_st[7:6], kd_req, vfd_st[4:0]}),
    // Первый блок (0x38..0x3F) — как был; второй (0x20..0x27) — измерения
    // наблюдателя. Порядок внутри слова: младший байт первым.
    // Блок 5 (0x68..0x6F): растр, прокрутка, дисковод, набор узлов битстрима.
    // Блок 4 (0x60..0x67): состояние новых узлов и их счётчики.
    // Блок 6 (0x70..0x77): сброс с клавиатуры (rom_sense.v).
    .diag(DIAG_PIPE ? diag_q : diag_all)
);

generate if (!FB_MOD) begin : g_ide_rem
ide_cycle cyc (
    .clk(clk), .reset(reset),
    .start(cyc_start), .wr(cyc_wr), .addr(cyc_addr), .wdata(cyc_wdata),
    .rdata(cyc_rdata), .busy(cyc_busy), .done(cyc_done),
    .ide_da(cyc_da), .ide_cs0_n(cyc_cs0_n),
    .ide_dior_n(cyc_dior_n), .ide_diow_n(cyc_diow_n),
    .ide_dout(cyc_dout), .ide_dout_oe(cyc_dout_oe), .ide_din(ide_dd)
);

ide_arb #(.IDLE_TICKS(IDE_ARB_IDLE), .GRANT_TICKS(IDE_ARB_GRANT)) arb (
    .clk(clk), .reset(reset),
    .cpu_active(cpu_ide_acc), .cyc_busy(cyc_busy),
    .rem_req(rem_req), .rem_long(rem_long), .rem_grant(rem_grant), .rem_timeout(rem_timeout),
    .cpu_seen_clr(cpu_seen_clr), .cpu_seen(cpu_seen), .cpu_quiet(cpu_quiet),
    .sel_remote(sel_remote), .cpu_hold(cpu_hold)
);
assign x_rd_req = 1'b0; assign x_wr_req = 1'b0; assign x_addr = 20'd0; assign x_wdata = 8'd0;
assign x_chip = 1'b0; assign x_laddr = 19'd0; assign x_raw = 1'b0; assign x_pair = 1'b0;
assign kd_byte = 8'h00;
end else if (REV5) begin : g_rev5_cyc
    // Перенос блока — в статику по указателю (esp_mem.v); одиночные циклы —
    // в регистры винта (ide_emu.v), «готово» сразу.
    wire        xm_done, xm_busy;
    wire [15:0] xm_rdata;
    reg         e_done = 1'b0;
    always @(posedge clk) e_done <= cyc_start & ~cyc_blk;
    esp_mem #(.PAIR(PSR ? 1 : 0)) xmem (
        .clk(clk), .por(por),
        .ptr_ld(x_ld), .ptr_val(x_val),
        .start(cyc_start & cyc_blk), .wr(cyc_wr), .wdata(cyc_wdata),
        .rdata(xm_rdata), .busy(xm_busy), .done(xm_done),
        .x_rd_req(x_rd_req), .x_wr_req(x_wr_req), .x_addr(x_addr), .x_wdata(x_wdata),
        .x_chip(x_chip), .x_laddr(x_laddr), .x_raw(x_raw), .x_pair(x_pair),
        .x_take(x_take), .x_ack(x_ack), .x_rdata((PSR && x_chip) ? ps_rdata : sr_rdata),
        .kd_mark(kd_mark), .kd_idx(kd_idx),
        .kd_start(kd_start), .kd_load(kd_load), .kd_byte(kd_byte)
    );
    assign cyc_done  = cyc_blk ? xm_done : e_done;
    assign cyc_busy  = xm_busy;
    assign cyc_rdata = cyc_blk ? xm_rdata : emu_rdata;
    assign cyc_da = 3'd0; assign cyc_cs0_n = 1'b1; assign cyc_dior_n = 1'b1; assign cyc_diow_n = 1'b1;
    assign cyc_dout = 16'hFFFF; assign cyc_dout_oe = 1'b0;
    assign rem_grant = rem_req; assign rem_timeout = 1'b0;
    assign cpu_seen = 1'b0; assign cpu_quiet = 1'b1;
    assign sel_remote = 1'b0; assign cpu_hold = 1'b0;
end else begin : g_no_ide_rem
    // ESP просит цикл привода — сразу «готово», читается FFFFh
    reg cyc_done_r = 1'b0;
    always @(posedge clk) cyc_done_r <= cyc_start;
    assign cyc_done = cyc_done_r; assign cyc_busy = 1'b0; assign cyc_rdata = 16'hFFFF;
    assign cyc_da = 3'd0; assign cyc_cs0_n = 1'b1; assign cyc_dior_n = 1'b1; assign cyc_diow_n = 1'b1;
    assign cyc_dout = 16'hFFFF; assign cyc_dout_oe = 1'b0;
    assign rem_grant = rem_req; assign rem_timeout = 1'b0;
    assign cpu_seen = 1'b0; assign cpu_quiet = 1'b1;
    assign sel_remote = 1'b0; assign cpu_hold = 1'b0;
    assign x_rd_req = 1'b0; assign x_wr_req = 1'b0; assign x_addr = 20'd0; assign x_wdata = 8'd0;
    assign x_chip = 1'b0; assign x_laddr = 19'd0; assign x_raw = 1'b0; assign x_pair = 1'b0;
    assign kd_byte = 8'h00;
end endgenerate

// ------------------------------------------------------------ винт rev5
// Регистры IDE на 0x50..0x58, сектора — от ESP через буфер ide_remote.v.
wire [7:0]  emu_dout;
wire        emu_dout_oe;
generate if (REV5) begin : g_emu
ide_emu emu (
    .clk(clk), .por(por), .reset(reset), .off(emu_off),
    .port(bus_addr), .iord(iord), .iord_end(iord_end), .iowr_reg(iowr_reg), .din(shd_in),
    .dout(emu_dout), .dout_oe(emu_dout_oe),
    .buf_own(emu_own), .buf_n(emu_n), .buf_addr(emu_addr), .buf_we(emu_we),
    .buf_din(emu_din), .buf_q(emu_q),
    .e_stb(cyc_start & ~cyc_blk), .e_wr(cyc_wr), .e_addr(cyc_addr), .e_wdata(cyc_wdata),
    .e_rdata(emu_rdata), .attn(emu_attn)
);
end else begin : g_no_emu
    assign emu_dout = 8'h00; assign emu_dout_oe = 1'b0; assign emu_rdata = 16'hFFFF;
    assign emu_own = 1'b0; assign emu_n = 1'b0; assign emu_addr = 8'h00;
    assign emu_we = 1'b0; assign emu_din = 16'h0000; assign emu_attn = 1'b0;
end endgenerate

// ---------------------------------------------- мультиплексор выводов привода

// С доработкой под буфер кадра выводы IDE — адрес и /WE статики (sram_ctl.v):
// ide_dd[7:0] -> APL0..7, ide_dd[15:8] -> APH0..7, ide_diow_n -> /WE.
wire [15:0] fb_addr;
wire        fb_we_n;
wire        dd_oe  = sel_remote ? cyc_dout_oe : ide_dd_out_oe;
wire [15:0] dd_out = sel_remote ? cyc_dout    : ide_dd_out;
generate if (FB_MOD) begin : g_ide_fb
    assign ide_da     = 3'd0;
    assign ide_cs0_n  = 1'b1;
    assign ide_dior_n = 1'b1;
    assign ide_diow_n = fb_we_n;
    assign ide_dd     = fb_addr;
    assign ide_dd_dir = 1'b1;
end else begin : g_ide_pins
    assign ide_da     = sel_remote ? cyc_da     : cpu_da;
    assign ide_cs0_n  = sel_remote ? cyc_cs0_n  : cpu_cs0_n;
    assign ide_dior_n = sel_remote ? cyc_dior_n : cpu_dior_n;
    assign ide_diow_n = sel_remote ? cyc_diow_n : cpu_diow_n;
    assign ide_dd     = dd_oe ? dd_out : 16'hZZZZ;
    assign ide_dd_dir = dd_oe;
end endgenerate

// --------------------------------------------------------------------- AY
wire [7:0] ay_dout;
wire       ay_dout_oe;
wire [7:0] ch_a, ch_b, ch_c;

generate if (HAS_AY) begin : g_has_ay
ay_iface #(.CE_NUM(7), .CE_DEN(200), .AY_PORTS(AY_PORTS)) ay (   // 7/200 от 50 МГц = 1,75 МГц
    .clk(clk), .reset(reset),
    .port(bus_addr), .iord(iord & ~ay_off), .iowr(iowr & ~ay_off),
    .din(shd_in), .dout(ay_dout), .dout_oe(ay_dout_oe),
    .ch_a(ch_a), .ch_b(ch_b), .ch_c(ch_c)
);

end else begin : g_no_ay
    assign ay_dout = 8'h00; assign ay_dout_oe = 1'b0;
    assign ch_a = 8'd0; assign ch_b = 8'd0; assign ch_c = 8'd0;
end endgenerate
// -------------------------------------------------------------- автозапуск
// Сброс — только по питанию: нажатый ВВОД опускает ~СБРОС, и сброс машины
// сбросил бы сам автозапуск.
// Нажать СБР может попросить и подставной загрузчик — в конце загрузки.
//
// КВАЗИДИСК ЗАНОВО ПОСЛЕ ВВОД (rev5, 0x56 разряд 2). Узнанный ВВОД с
// клавиатуры (rom_sense.v, восемь чтений ПЗУ) сразу держит ВВОД — из покоя
// без паузы, процессор успевает исполнить из ПЗУ две команды настройки ВВ55 —
// и поднимает kd_req: разряд 6 состояния SPI и разряд 5 байта 07h (разряд 7
// там — опознание rev5 в прошивке, combo_rev5_probe). ESP льёт
// образ, продлевая удержание (0x4B, 3), и дальше делает то, что сделал бы сам
// ВВОД: отпускает его (загрузчик ПЗУ) или взводит BOOT26 (0x4C, 2). Поэтому при
// включённом разряде 2 узнанный ВВОД загрузчик сам не взводит. Флаг гаснет на
// любой команде клавишам. БЛК+СБР квазидиск не трогает: им запускают то, что
// уже лежит в памяти.
wire       fr_sbr_req;
wire       kd_hold = (REV5 != 0) & kb_boot & boot_kd;
wire       as_stb = key_stb | fr_sbr_req | kd_hold;
wire [1:0] as_cmd = fr_sbr_req ? 2'd2 : kd_hold ? 2'd3 : key_cmd;

always @(posedge clk)
    if (por | key_stb) kd_req <= 1'b0;
    else if (kd_hold)  kd_req <= 1'b1;

generate if (HAS_KEYS) begin : g_has_keys
autostart #(.HOLD_TICKS(KEY_HOLD_TICKS), .PRESS_TICKS(KEY_PRESS_TICKS),
            .GAP_TICKS(KEY_GAP_TICKS)) keys (
    .clk(clk), .por(por), .cmd_stb(as_stb), .cmd(as_cmd),
    .key_vvod(key_vvod), .key_sbr(key_sbr)
);

end else begin : g_no_keys
    assign key_vvod = 1'b0; assign key_sbr = 1'b0;
end endgenerate
// -------------------------------------------------------------- зеркало
generate if (HAS_MIRROR) begin : g_has_mirror
mirror #(.DIRTY(REV5 ? 0 : 1), .MISS(DIAG_LITE ? 0 : 1)) mir (
    .clk(clk), .por(por), .en(~mir_off),
    .ras_n(ras_n), .chtzu_n(chtzu_n), .zpzu_n(zpzu_n), .memrd(memrd), .memwr(memwr),
    .kv_on(kv_on), .a_hi(bus_addr),
    .col_pulse(mir_col), .ce1(mir_ce1),
    .dm_start(dm_start), .dm_next(dm_next), .dm_byte(dm_byte), .miss(mir_miss)
);

end else begin : g_no_mirror
    assign mir_col = 1'b0; assign mir_ce1 = 1'b0; assign dm_byte = 8'h00;
    assign mir_miss = 8'd0;
end endgenerate
// ------------------------------------------------ подставной загрузчик
// Младший байт адреса — с ~ШАП (shap_demux.v); перестановка разрядов
// выведена из схемы машины (doc/NEXT.md, 1.2).
wire [7:0] shap_lo;
wire       shap_stb;
wire [7:0] fr_dout;
wire       fr_dout_oe;
generate if (HAS_LOADER) begin : g_loader
shap_demux demux (
    .clk(clk), .shap(shap), .ras_n(ras_n), .cas_n(cas_n),
    .a_lo(shap_lo), .lo_stb(shap_stb)
);

fakerom loader (
    .clk(clk), .por(por), .sys_reset(sys_reset), .strob(strob),
    .a_hi(bus_addr), .a_lo(shap_lo),
    .memrd(memrd), .chtzu_n(chtzu_n), .memwr(memwr), .zpzu_n(zpzu_n),
    .iord(iord), .iowr(iowr),
    .iowr_reg(iowr_reg), .din(shd_in), .kv_on(kv_on),
    .cmd_stb(loader_stb), .cmd(loader_cmd), .key_sbr(key_sbr), .auto_boot(kb_boot & ~boot_kd),
    .autostart(boot_auto), .rom_go(boot_auto & kb_rom_live),
    .sbr_req(fr_sbr_req),
    .blk(fr_blk), .dout(fr_dout), .dout_oe(fr_dout_oe), .on(fr_on), .armed(fr_armed)
);

end else begin : g_no_loader
    assign shap_lo = 8'h00; assign shap_stb = 1'b0;
    assign fr_dout = 8'h00; assign fr_dout_oe = 1'b0; assign fr_blk = 1'b0;
    assign fr_on = 1'b0; assign fr_sbr_req = 1'b0; assign fr_armed = 1'b0;
end endgenerate
// ------------------------------------------------- сброс с клавиатуры
// ВВОД или БЛК+СБР — по первым чтениям после сброса: ПЗУ или ОЗУ; после ВВОД,
// если ESP включила режим (0x56), — подставной загрузчик (rom_sense.v).
// Чтение, на которое отвечает сама плата (квазидиск, окно загрузчика), —
// не машины.
generate if (KBD_RST) begin : g_kbd_rst
// DIAG_LITE: блок 6 читается нулями — подпись сверяется по байту, без 64
// разрядов снимка (rom_sense.v, DIAG; 01.11.2026, ужимка)
rom_sense #(.DIAG(DIAG_LITE ? 0 : 1)) rsense (
    .clk(clk), .por(por), .sys_reset(sys_reset),
    .key_vvod(key_vvod), .key_sbr(key_sbr),
    .memrd(memrd), .din(shd_in), .ours(kv_on | fr_blk), .en(boot_kbd | boot_kd),
    .vvod_boot(kb_boot), .listen(kb_listen), .rom_live(kb_rom_live), .diag(kb_diag)
);
end else begin : g_no_kbd_rst
    assign kb_boot = 1'b0; assign kb_diag = 64'd0; assign kb_listen = 1'b0;
    assign kb_rom_live = 1'b0;
end endgenerate
// -------------------------------------------------------------------- ВИ53
// Таймер машины, собранный прослушиванием записей в порты 08h..0Bh (и разряд
// PC0 ВВ55): вывода `beep` с контакта 42 на ПЛИС в rev3 нет. Чтения не
// обслуживаются — на них отвечает ВИ53 самой машины.
// GATE всех трёх каналов у машины — с контакта 41, «СБРОС» (REV3.md, раздел
// функций), он у нас `sbros_n`. Такт — от машины, два на видеоцикл
// (vi53_tick.v); без захвата различителя — свой, 3/100 от 50 МГц. Подтверждения
// vid_phase на живой машине привязка не ждёт: процессорные спады ~RAS идут с
// тем же периодом, что видеоспады (vid_phase.v, «ПОЧЕМУ НЕ ПО ПЕРИОДУ»), так
// что захват даже не того потока даёт ту же частоту машины. `vi53_off`
// (команда 0x48 по SPI) глушит и таймер, и PC0: на машине с проводом на
// контакт 42 оба уже звучат с гнезда.
wire [2:0] vi_out;
wire       vi_pc0;
wire       vi_tick, vi_tick_en;
generate if (HAS_VI53) begin : g_vi53
vi53_tick vtick (
    .clk(clk), .reset(por), .vid_fall(ras_fall & vid_win), .vid_lock(vid_lock),
    .tick(vi_tick), .en(vi_tick_en)
);
vi53 #(.CE_NUM(3), .CE_DEN(100)) timer (    // 3/100 от 50 МГц = 1,5 МГц
    .clk(clk), .reset(reset),
    .port(bus_addr), .wr(iowr_reg), .din(shd_in),
    .gate(sbros_n), .tick_ext_en(vi_tick_en), .tick_ext(vi_tick),
    .out(vi_out), .pc0(vi_pc0)
);

end else begin : g_no_vi53
    assign vi_out = 3'b111; assign vi_pc0 = 1'b0;          // покой — тишина
    assign vi_tick = 1'b0; assign vi_tick_en = 1'b0;
end endgenerate
// ------------------------------------------------------------------- звук
// rev5 с проигрывателем — смеситель с громкостью по источникам и равными
// весами (mixer.v, как rev4-fb-73 и main, 21.11.2026): порт 3Dh «Вектора» и
// команда ESP 0x50 (у rev4 — 0x03) пишут одни регистры. Иначе — audio_out.
generate if (MIX_ON) begin : g_mix
audio_mix #(.PORT(8'h3D)) sound (
    .clk(clk), .por(por), .reset(reset),
    .ch_a(ch_a), .ch_b(ch_b), .ch_c(ch_c),
    .vi(vi53_off ? 3'b111 : vi_out), .pc0(vi_pc0 & ~vi53_off), .beep(beep),
    .pcm_l(pcm_l), .pcm_r(pcm_r), .pcm_ls(pcm_ls), .pcm_rs(pcm_rs),
    .port(bus_addr), .iord(iord), .iowr_reg(iowr_reg), .din(shd_in),
    .dout(mix_dout), .dout_oe(mix_dout_oe),
    .esp_we(mix_we), .esp_wd(mix_wd),
    .lv_ra(lv_ra), .lv_rd(lv_rd),
    .pdm_l(audio_l), .pdm_r(audio_r)
);
end else begin : g_no_mix
assign lv_rd = 4'd0;
audio_out #(.SPLIT(AUDIO_SPLIT), .PCM((REV5 && HAS_PCM) ? 1 : 0)) sound (
    .clk(clk), .reset(reset),
    .ch_a(ch_a), .ch_b(ch_b), .ch_c(ch_c), .beep(beep),
    .vi(vi53_off ? 3'b111 : vi_out), .pc0(vi_pc0 & ~vi53_off),   // 111 — покой, тишина
    .pcm_l(pcm_l), .pcm_r(pcm_r), .pcm_ls(pcm_ls), .pcm_rs(pcm_rs),
    .pdm_l(audio_l), .pdm_r(audio_r)
);
    assign mix_dout = 8'h00; assign mix_dout_oe = 1'b0;
end endgenerate

// ------------------------------------------------------------------ ВГ93
// Ядро с платы (fdc.v, fdc_core.v, vendor/fdc1793) на портах 0x18..0x1C.
// Такт ядра — 16 МГц прямо с ФАПЧ, без деления (CORE_CLK_DIV = 0).
// Готовность — по индексу по умолчанию (fdc_rdy_sel, команда 0x4A),
// предкомпенсация записи — по команде 0x4F (по сбросу выключена),
// выключатель — разряд 0 dev_off.
//
// ШЛЕЙФ (fdd_pc_cable, разряд 2 байта 0x4A). XS10 разведён по Шугарту: DS0 на
// 10, DS1 на 12, мотор на 16, контакт 14 не подключён (doc/NEXT.md, 10.1). У
// шлейфа ПК линии 10..16 между разъёмами перевёрнуты. На средней колодке (до
// перекрутки) Gotek на S1 слушает 12, на крайней 3,5" с перемычкой DS0 слушает
// 16, а его мотор (свой контакт 16) приходит с 10. Поэтому в режиме «шлейф ПК»:
//     контакт 12 — выбор A:,  контакт 16 — выбор B:,  контакт 10 — мотор.
// Так у владельца 22.10.2026 Gotek — A:, 3,5" — B:, как на мультикарте и
// стенде DE1 (там B: шёл на 14, которого на rev4 нет). 3,5" с заводской DS1
// за перекруткой ждёт 14 и не выберется ни в каком режиме.
//
// rev5: контакт 14 — свой вывод fdd_ds2_n. В режиме «шлейф ПК» на нём тоже
// выбор B: — его слушает 3,5" с заводской DS1 за перекруткой (его мотор, свой
// контакт 16, приходит с 10). Остальное как в rev4, так что и привод с DS0 за
// перекруткой остаётся B:. На прямом шлейфе 14 не выбирает никого (doc/NEXT.md,
// 10.1: на «Векторе» DS2 не в ходу).
//
// ПЕРЕСТАВЛЕННЫЕ A:/B: (fdd_swap, разряд 5 байта 0x4A, 06.11.2026): прямой
// шлейф, но A: на 12, B: на 10, мотор на 16 — для 3,5" с DS1 намертво
// (Samsung SFD-321B поздних ревизий). Проверено на rev4: читает.
// Вместе со шлейфом ПК (оба разряда, 09.12.2026): буквы меняются местами и там —
// A: на 16 и 14, B: на 12, мотор на 10. На железе не проверено.
//
// ВИРТУАЛЬНЫЙ ДИСКОВОД (rev5): ESP изображает привод A: или B: (разряды 4..3
// байта 0x4A: 0 — нет, 1 — A:, 2 — B:). Пока ядро выбрало его, входы ядра
// идут с линий vfd_* (прямая полярность, подтяжки вниз), шаг и запись — к
// ESP, а настоящая выборка этой буквы на XS10 не опускается вовсе.
wire [7:0] fdc_dout;
wire       fdc_dout_oe;
generate if (HAS_FDC) begin : g_has_fdc
wire c_ds0_n, c_ds1_n, c_mot_n;           // выходы ядра: A:, B:, мотор
wire c_dir_n, c_step_n, c_wd_n, c_wg_n, c_side_n;
wire vA   = (REV5 != 0) & (fdd_vfd == 2'd1);
wire vB   = (REV5 != 0) & (fdd_vfd == 2'd2);
wire vsel = (vA & ~c_ds0_n) | (vB & ~c_ds1_n);
wire pa_n = c_ds0_n | vA;                 // выбор A: и B: на XS10
wire pb_n = c_ds1_n | vB;
// rev5: ESP может взять контроллер себе (fdc_esp.v) — снять образ с живой
// дискеты. Тогда шину ВГ93 ведёт мост, а процессору отвечает он же.
wire [7:0] f_port, f_din, f_dout, fe_cpu_dout;
wire       f_iord, f_iowr, f_oe, f_hide, f_drq, f_intrq, fe_cpu_oe;
if (REV5 && HAS_FDC_ESP) begin : g_fe
fdc_esp fe (
    .clk(clk), .por(por),
    .port(bus_addr), .iord(iord), .iowr(iowr), .din(shd_in),
    .cpu_dout(fe_cpu_dout), .cpu_dout_oe(fe_cpu_oe),
    .f_port(f_port), .f_iord(f_iord), .f_iowr(f_iowr), .f_din(f_din),
    .f_dout(f_dout), .f_drq(f_drq), .f_intrq(f_intrq), .f_bus_hide(f_hide),
    .ctl_stb(fe_ctl_stb), .ctl(spi_rx),
    .reg_stb(fe_reg_stb), .reg_sel(spi_rx[3:0]),
    .wr_stb(fe_wr_stb), .wr_data(spi_rx), .rd_data(fe_rdata),
    .q_pop(fe_pop), .q_push(fe_push), .q_wdata(spi_rx),
    .q_head(fe_qhead), .q_state(fe_qstate), .own()
);
end else begin : g_no_fe
    assign f_port = bus_addr; assign f_iord = iord; assign f_iowr = iowr;
    assign f_din = shd_in; assign f_hide = 1'b0;
    assign fe_cpu_dout = 8'h00; assign fe_cpu_oe = 1'b0;
    assign fe_rdata = 8'h00; assign fe_qstate = 8'h00; assign fe_qhead = 8'h00;
end
assign fdc_dout_oe = (f_oe & ~f_hide) | fe_cpu_oe;
assign fdc_dout    = fe_cpu_oe ? fe_cpu_dout : f_dout;
fdc #(.BUSY_MIN(2500), .CORE_CLK_DIV(0), .RDY_TIMEOUT(50000000)) floppy (
    .clk(clk), .clk_fdc(clk_fdc), .clk_fdc_lock(clk_fdc_lock), .reset(reset),
    .enable(~dev_off[0]), .rdy_sel(fdc_rdy_sel),
    .precomp(fdc_pc[3:0]), .precomp_tg43(fdc_pc[4]),
    .port(f_port), .iord(f_iord), .iowr(f_iowr), .din(f_din),
    .dout(f_dout), .dout_oe(f_oe),
    .fdd_ds0_n(c_ds0_n), .fdd_ds1_n(c_ds1_n), .fdd_moton_n(c_mot_n),
    .fdd_dir_n(c_dir_n), .fdd_step_n(c_step_n), .fdd_wdata_n(c_wd_n),
    .fdd_wgate_n(c_wg_n), .fdd_side1_n(c_side_n),
    .fdd_index_n(vsel ? ~vfd_index : fdd_index_n),
    .fdd_trk00_n(vsel ? ~vfd_trk00 : fdd_trk00_n),
    .fdd_wpt_n(vsel ? ~vfd_wpt : fdd_wpt_n),
    .fdd_rdata_n(vsel ? ~vfd_rdata : fdd_rdata_n),
    .fdd_rdy_n(vsel ? ~vfd_rdy : fdd_rdy_n),
    .drq(f_drq), .intrq(f_intrq), .dbg(fdc_dbg)
);
// Шлейф ПК с переставленными A:/B: (оба разряда): A: на 16 и 14, B: на 12.
assign fdd_ds0_n   = fdd_pc_cable ? c_mot_n : fdd_swap ? pb_n : pa_n;   // контакт 10
assign fdd_ds1_n   = (fdd_pc_cable ^ fdd_swap) ? pa_n : pb_n;           // контакт 12
assign fdd_moton_n = fdd_pc_cable ? (fdd_swap ? pa_n : pb_n) : c_mot_n; // контакт 16
assign fdd_ds2_n   = ((REV5 != 0) & fdd_pc_cable) ? (fdd_swap ? pa_n : pb_n) : 1'b1;   // контакт 14
assign fdd_dir_n   = c_dir_n;
assign fdd_side1_n = c_side_n;
assign fdd_step_n  = c_step_n | vsel;
assign fdd_wdata_n = c_wd_n | vsel;
assign fdd_wgate_n = c_wg_n | vsel;
assign vfd_step  = vsel & ~c_step_n;
assign vfd_dir   = ~c_dir_n;               // 1 — к центру
assign vfd_side  = ~c_side_n;
assign vfd_wgate = vsel & ~c_wg_n;
assign vfd_wdata = vsel & ~c_wd_n;
// ESP (0x07): {0, 0, 0, сторона 1, изображаем B:, изображаем A:, мотор, выбран};
// разряд 5 ставит kd_req уже у ide_remote
assign vfd_st    = {3'b000, ~c_side_n, vB, vA, ~c_mot_n, vsel};

end else begin : g_no_fdc
    assign fdc_dout = 8'h00; assign fdc_dout_oe = 1'b0;
    assign fdd_ds0_n = 1'b1; assign fdd_ds1_n = 1'b1; assign fdd_moton_n = 1'b1;
    assign fdd_dir_n = 1'b1; assign fdd_step_n = 1'b1; assign fdd_wdata_n = 1'b1;
    assign fdd_wgate_n = 1'b1; assign fdd_side1_n = 1'b1; assign fdd_ds2_n = 1'b1;
    assign vfd_step = 1'b0; assign vfd_dir = 1'b0; assign vfd_side = 1'b0;
    assign vfd_wgate = 1'b0; assign vfd_wdata = 1'b0; assign vfd_st = 8'h00;
    assign fdc_dbg = 64'd0;
    assign fe_rdata = 8'h00; assign fe_qstate = 8'h00; assign fe_qhead = 8'h00;
end endgenerate
// ------------------------------------------------------------------ мышь
// Интерфейс KTSerg на D4h, регистры в кристалле (mouse.v). Отчёты USB-мыши
// присылает ESP пакетом 0x42 по SPI, когда ему удобно; чтение с шины мгновенное.
wire [7:0] ms_dout;
wire       ms_dout_oe;
generate if (HAS_MOUSE) begin : g_has_mouse
mouse mouse (
    .clk(clk), .reset(reset),
    .port(bus_addr), .iord(iord), .iord_end(iord_end), .iowr_reg(iowr_reg), .din(shd_in),
    .dout(ms_dout), .dout_oe(ms_dout_oe),
    .t_we(mt_we), .t_wa(mt_wa), .t_wd(mt_wd), .t_commit(ms_stb),
    .t_present(ms_present), .t_x8(ms_btn[1]),
    .log_taken(ml_tk), .rst_seen(ml_rst), .rst_ack(ml_ack)
);

end else begin : g_no_mouse
    assign ms_dout = 8'h00; assign ms_dout_oe = 1'b0;
    assign ml_tk = 16'd0; assign ml_rst = 1'b0;
end endgenerate
// ------------------------------------------------------------- джойстики
// rev5: геймпад на ESP (Bluetooth или USB) как джойстик «Вектора». «С» — порты
// 0Eh и 0Fh, УСПИД — 07h на ВВ55 ПУ; у платы «Лешадок помпе» (Славинский)
// те же три на 2Eh, 2Fh и 27h (тест joytest.asm nzeemin). 06h и 07h — порты
// ВВ55 самой машины, на них плате отвечать нельзя: выйдет драка на ШД. Поэтому
// УСПИД — только на 27h, «С» — на обоих адресах. Отвечаем, только пока ESP
// говорит, что геймпад есть: иначе порты молчат и работает настоящий адаптер.
// Какой разряд что значит, ПЛИС не знает: байты собирает ESP по типу джойстика.
wire joy_rd_c1 = (bus_addr == 8'h0E) | (bus_addr == 8'h2E);
wire joy_rd_c2 = (bus_addr == 8'h0F) | (bus_addr == 8'h2F);
wire joy_rd_u  = (bus_addr == 8'h27);
wire       joy_dout_oe = (REV5 != 0) & joy_on & iord & (joy_rd_c1 | joy_rd_c2 | joy_rd_u);
wire [7:0] joy_dout    = joy_rd_c1 ? joy_c1 : joy_rd_c2 ? joy_c2 : joy_u;
// ---------------------------------------------------- проигрыватель PCM
// rev5: ESP раскладывает MP3 и MOD в отсчёты и кладёт их в кольцо в статике,
// ПЛИС играет их в звук; «Вектор» шлёт ESP команды через почтовый порт.
generate if (REV5 && HAS_PCM) begin : g_pcm
pcm #(.PORT(PCM_PORT), .PAIR(PSR ? 1 : 0)) player (
    .clk(clk), .por(por),
    .port(bus_addr), .iord(iord), .iowr_reg(iowr_reg), .din(shd_in),
    .dout(pcm_dout), .dout_oe(pcm_dout_oe),
    .ctl(pcm_ctl), .lim(pcm_lim), .mb_load(pcm_mb_load), .fl_load(pcm_fl_load),
    .rp_blk(pcm_rp), .mb(pcm_mb), .mb_full(pcm_full),
    .rd_req(pcm_rd_req), .raddr(pcm_raddr), .take(pcm_take), .ack(pcm_ack), .rdata(fb_rdata),
    .l(pcm_l), .r(pcm_r), .ls(pcm_ls), .rs(pcm_rs)
);
end else begin : g_no_pcm
    assign pcm_dout = 8'h00; assign pcm_dout_oe = 1'b0;
    assign pcm_rp = 9'd0; assign pcm_mb = 8'h00; assign pcm_full = 1'b0;
    assign pcm_rd_req = 1'b0; assign pcm_raddr = 19'd0;
    assign pcm_l = 8'h00; assign pcm_r = 8'h00; assign pcm_ls = 3'd0; assign pcm_rs = 3'd0;
end endgenerate
// Почта копировщика (doc/COPY.md): «Вектор» — порт 3Eh, ESP — команда 0x51
// (у rev4-fb-95c — 0x04), поведение то же.
generate if (MIX_ON) begin : g_cpy
mbox #(.PORT(8'h3E)) copier (
    .clk(clk), .por(por),
    .port(bus_addr), .iord(iord), .iowr_reg(iowr_reg), .din(shd_in),
    .dout(cpy_dout), .dout_oe(cpy_dout_oe),
    .ctl(cpy_ctl), .mb_load(cpy_mb_load), .fl_load(cpy_fl_load),
    .mb(cpy_mb), .mb_full(cpy_full)
);
end else begin : g_no_cpy
    assign cpy_dout = 8'h00; assign cpy_dout_oe = 1'b0;
    assign cpy_mb = 8'h00; assign cpy_full = 1'b0;
end endgenerate
// Горизонтальная прокрутка VGA (02.12.2026): OUT 3Bh — сдвиг картинки влево в
// точках режима 256 по кругу (в 512 — парами точек). Берётся в снимок, как
// вертикальная (fb_snap.v); телевизор её не видит. Сброс машины — 0.
reg [7:0] hscr = 8'd0;
always @(posedge clk)
    if (reset) hscr <= 8'd0;
    else if (iowr_reg && bus_addr == 8'h3B) hscr <= shd_in;
// Двойная буферизация VGA (doc/DBUF.md): порт 3Fh. Снимок и выборка — в PSRAM,
// поэтому только rev5 с видео.
generate if (PSR && VIDEO) begin : g_dbp
always @(posedge clk) begin
    esp_go <= 1'b0;
    if (por) begin blt_g <= 1'b0; bl_page <= 1'b0; end
    else if (scr_req_stb) begin
        blt_g <= scr_req_row[0]; bl_page <= scr_req_row[1]; esp_go <= scr_req_row[2];
    end
end
// Выключатель (dev_off[6], SETUP.COM «Блиттер»): порт 3Fh молчит (FFh), буфер и слой сброшены,
// признак g снят — программы видят плату без блиттера (стенды, где проверяют вывод «как есть»).
wire blt_off = dev_off[6];
assign db_g  = blt_g & ch_alive & ~blt_off;
assign bl_on = db_lay & db_g;
db_port #(.PORT(8'h3F)) dbp (
    .clk(clk), .reset(reset | blt_off),
    .port(bus_addr), .iord(iord & ~blt_off), .iowr_reg(iowr_reg & ~blt_off), .din(shd_in),
    .busy(db_busy), .g(db_g), .dout(db_dout), .dout_oe(db_dout_oe),
    .on(db_on), .present(db_present), .lay(db_lay),
    .take(mb_take), .snap_n(mb_n), .snap_old(mb_old), .snap_new(mb_new)
);
end else begin : g_no_dbp
    assign db_dout = 8'h00; assign db_dout_oe = 1'b0;
    assign db_on = 1'b0; assign db_present = 1'b0;
    assign db_g = 1'b0; assign mb_n = 2'd0; assign mb_old = 7'd0; assign mb_new = 7'd0;
    assign db_lay = 1'b0; assign bl_on = 1'b0;
end endgenerate
// ------------------------------------------------------------ канал
// Порты 28h-2Dh в раскладке UART 16550 для программ на «Векторе»: Wi-Fi
// модем ESP и настройки платы с самой машины (SETUP.COM). Выключателя в dev_off
// у канала нет: без ESP LSR читается 00h — ни байта, ни места.
wire [7:0] ch_dout;
wire       ch_dout_oe;
generate if (HAS_CHAN) begin : g_has_chan
vchan chan (
    .clk(clk), .por(por),
    .port(bus_addr), .iord(iord), .iord_end(iord_end), .iowr_reg(iowr_reg), .din(shd_in),
    .dout(ch_dout), .dout_oe(ch_dout_oe),
    .esp_alive(ch_alive), .esp_poll(ch_poll), .esp_push(ch_push), .esp_wdata(ch_wdata),
    .esp_pop(ch_pop), .v2e_head(ch_head), .v2e_avail(ch_avail), .e2v_empty(ch_e2v_empty),
    .flushed(ch_flushed)
);
end else begin : g_no_chan
    assign ch_dout = 8'h00; assign ch_dout_oe = 1'b0;
    assign ch_head = 8'h00; assign ch_avail = 1'b0; assign ch_e2v_empty = 1'b1;
    assign ch_flushed = 1'b0;
end endgenerate
// ------------------------------------------------------ генератор кадра
// Диагностика генератора кадра (блоки 4 и 5, см. ниже) — снаружи генерации,
// чтобы без видео читались нулями.
wire [7:0] vd_underrun, vd_aborts, vd_ovf, vd_lockerr, vd_slipv, vd_sliph;
wire       vd_lock_ok;                // привязка 50 Гц точна (vid_play.v, lock_ok_o)
wire [7:0] vd_scroll_hw, vd_last_s, vd_line, vd_fetched;
wire [4:0] vd_last_v;
wire       vd_rast_ok, vd_m60, vd_scroll_ok;

// Снимок кадра и выборка (FB_MOD) <-> статика (sram_ctl.v ниже)
wire        fbc_rd_req, fbc_rtake, fbc_rack, fbc_wr_req, fbc_wtake, fbc_wack, fbf_rd_req, fbf_take, fbf_ack;
wire [18:0] fbc_raddr, fbc_waddr, fbf_addr;
wire [7:0]  fbc_wdata;
wire        fb_w_mark;
wire [7:0]  fb_w_row, fb_aborts, fb_qfull;
wire        vf_oe_n, fb_oe_n;
// rev5: вентиля DD13 нет — /OE статики с ПЛИС и под ~ЧТЗУ, как давал он
// (sram_ctl.v: квазидиск читается в цикле процессора по /OE от ~ЧТЗУ).
assign sram_oe_n = (REV5 != 0)   ? (fb_oe_n & chtzu_n)
                 : (FB_MOD != 0) ? fb_oe_n : vf_oe_n;
generate if (VIDEO) begin : g_video
    wire [8:0]  r_line;  wire [7:0] r_pos;  wire r_lstb, r_fstb, r_ok;
    wire [7:0]  v_scroll, v_ovf, v_underrun, v_aborts, r_scroll_hw;
    wire [7:0]  v_porta;                 // порт A (vid_rec.v) -> растр: номер строки для карты
    wire        r_scroll_ok;
    wire        rd_stb;  wire [1:0] rd_kind; wire [7:0] rd_a, rd_b;  // растр -> журнал портов
    wire [12:0] ev_ra;   wire [17:0] ev_q;
    wire [12:0] sn_ra;   wire [8:0]  sn_q;
    wire [8:0]  j_line, j_fbl, j_fbp;  wire [15:0] j_vml, j_vmp;   // кольцо журнала
    wire        j_par, f_sel_par, r_sstb;   // чётность кадров (FB_MOD)
    wire        j_tog;                      // кольцо журнала сменилось (vid_rec.v, rec_tog)
    wire        f_tog;   wire [7:0] f_row;  wire [8:0] f_done;
    // rev5: кольцо журнала 384 строки ради 5:4 60 Гц, два блока EBR на него —
    // из строчного буфера, он 16 строк (vid_play.v, «РЕЖИМЫ 5:4»)
    localparam       VRB = (REV5 != 0) ? 4 : 5;
    localparam [8:0] VRL = (REV5 != 0) ? 9'd384 : 9'd352;
    wire        lb_we;   wire [VRB+6:0] lb_wa; wire [7:0] lb_wd;   // в проигрыватель
    wire [7:0]  vp_hs;               // горизонтальная прокрутка кадра VGA (fb_pfetch.v)
    wire        f_we;    wire [VRB+6:0] f_wa;  wire [7:0] f_wd;    // от выборки картинки
    wire [7:0]  f_lbrow, f_scr;
    wire        p_m60;   wire [7:0] p_lockerr;  wire p_lock_ok;
    wire        p_ce;                // разрешение такта проигрывателя (50 Гц — через такт)
    wire [9:0]  p_vrem;              // строк показа до frame_tog (vid_fetch.v)
    // строка 0 машины — в домен точки переключаемым признаком
    reg         mf_tog = 1'b0;
    always @(posedge clk) if (r_lstb && r_line == 9'd0) mf_tog <= ~mf_tog;
    // Прокрутка для выборки: какой её взяла машина (по адресу видеоцикла),
    // а без опоры по адресу — порт A, снятый в строке FRAME_LINE.
    wire [7:0]  f_scroll = r_scroll_ok ? r_scroll_hw : v_scroll;

    // INTA и столбец сняты на «Векторе» самописцем шины (rev4-dump, 06.11.2026):
    // INTA — 1093 из 1093 через 42-43 такта после перехода колонки 15 -> 0,
    // загрузка S через 39,99 строки, в счёте растра — строка 0, видеоцикл 8
    // (по схеме выходила строка 17). Столбец на ~ШАП встаёт на 5-7-м такте
    // после спада ~RAS (7 из 2700 — на 8-м), следующий адрес — с 12-14-го:
    // берём на 10-м (COL_DLY = 9, было 6). Маховик счёта строк (vid_raster.v)
    // проверен на rev4 с буфером кадра (rev4-fb-36..46).
    vid_raster #(.INT_LINE(9'd0), .INT_CYC(6'd8), .COL_DLY(4'd9)) raster (
        .clk(clk), .reset(por), .ras_n(ras_n), .shap(shap), .vid_win(vid_win),
        .vid_lock(vid_lock), .strob(strob), .shd(shd_in),
        .line(r_line), .pos(r_pos), .line_stb(r_lstb), .frame_stb(r_fstb), .ok(r_ok),
        .scroll_hw(r_scroll_hw), .scroll_hw_ok(r_scroll_ok),
        .slip_v(vd_slipv), .slip_h(vd_sliph), .last_v(vd_last_v), .last_s(vd_last_s), .s_stb(r_sstb),
        .dbg_stb(rd_stb), .dbg_kind(rd_kind), .dbg_a(rd_a), .dbg_b(rd_b),
        .clr(diag_clr), .port_a(v_porta), .sh_n(), .ia_n(), .ia_line(), .ia_cyc()
    );
    wire       v_brd_stb;  wire [8:0] v_brd_line;  wire [7:0] v_brd_val;
    // звук для зеркала экрана — по строкам растра, с номером кадра (snd_tap.v)
    wire       sn_stb, sn_fcstb;  wire [8:0] sn_line;  wire [5:0] sn_fc, sn_fcnt;  wire [7:0] sn_l, sn_r;
    snd_tap tap (
        .clk(clk), .rast_ok(r_ok), .line_stb(r_lstb), .line_no(r_line),
        .pdm_l(audio_l), .pdm_r(audio_r),
        .s_stb(sn_stb), .s_line(sn_line), .s_fc(sn_fc), .s_l(sn_l), .s_r(sn_r),
        .fc_stb(sn_fcstb), .fc(sn_fcnt)
    );
    vid_rec #(.RL(VRL)) rec (
        .clk(clk), .reset(por), .iowr_reg(iowr_reg), .port(bus_addr), .din(shd_in),
        .rast_ok(r_ok), .line_stb(r_lstb), .line_no(r_line), .pos(r_pos),
        .frame_stb(r_fstb), .scroll(v_scroll), .port_a(v_porta),
        .rec_line(j_line), .fb_last(j_fbl), .fb_prev(j_fbp), .vm_last(j_vml), .vm_prev(j_vmp),
        .par_last(j_par), .rec_tog(j_tog),
        .rclk(clk_vga), .rce(p_ce), .ev_raddr(ev_ra), .ev_q(ev_q), .sn_raddr(sn_ra), .sn_q(sn_q),
        .ovf(v_ovf), .pal_ra(pal_ra), .pal_rd(pal_rd), .lg_hold(pal_busy),
        .brd_stb(v_brd_stb), .brd_line(v_brd_line), .brd_val(v_brd_val),
        .rd_stb(rd_stb), .rd_kind(rd_kind), .rd_a(rd_a), .rd_b(rd_b)
    );
    if (FB_MOD && REV5) begin : g_fbps
        // rev5: снимок и выборка — в PSRAM (fb_snap.v, fb_pfetch.v, psram_arb.v);
        // своих циклов в статике у буфера кадра нет.
        wire        gf_req, gf_busy, gt_req, gt_busy;
        wire [22:0] gf_addr, gt_addr;
        wire [6:0]  gf_len, gt_len;
        wire        t_we, t_want;  wire [VRB+6:0] t_wa;  wire [7:0] t_wd;
        reg         t_own = 1'b0;           // PSRAM выборки — у выборки текста
        wire [8:0] c_done_y;  wire c_done_par;  wire [7:0] c_late;
        wire       c_fpar, c_dbshow, c_dbpar;   // двойная буферизация: выборка <-> снимок
        fb_snap copy (
            .clk(clk), .reset(por), .pause(t_want | t_own),
            .bl_on(bl_on), .bl_page(bl_page), .esp_go(esp_go), .bl_need(bl_need),
            .em_stb(blm_stb), .em_row(blm_row),
            .db_on(db_on), .db_present(db_present), .f_par(c_fpar), .db_busy(db_busy),
            .db_show(c_dbshow), .db_par(c_dbpar),
            .rast_ok(r_ok), .line(r_line), .s_stb(r_sstb), .s_row(vd_last_s), .par(j_par),
            .l_stb(r_lstb), .cyc(r_pos[7:2]), .port_a(v_porta),
            .hs_in(hscr), .hs0(snap_hs0), .hs1(snap_hs1),
            .m_stb(ps_m_stb), .m_a(ps_m_a), .pt(ps_m_pt), .pt_p(ps_m_pp),
            .w_mark(ps_w_mark), .w_row(ps_w_row),
            .brd_stb(v_brd_stb), .brd_line(v_brd_line), .brd_val(v_brd_val),
            .snd_stb(sn_stb), .snd_line(sn_line), .snd_fc(sn_fc), .snd_l(sn_l), .snd_r(sn_r),
            .fc_stb(sn_fcstb), .fc(sn_fcnt),
            .c_req(psc_req), .c_wr(psc_wr), .c_addr(psc_addr), .c_len(psc_len), .c_wdata(psc_wdata),
            .c_go(psc_go), .c_wnext(psc_wnext), .c_rvalid(psc_rvalid), .c_done(psc_done), .c_lock(psc_lock),
            .rdata(ps_rdata),
            .done_y(c_done_y), .done_par(c_done_par),
            .late(c_late),
            .ok_seq(snap_seq), .ok_par(snap_okp), .ok_bad(snap_bad)
        );
        assign snap_par = c_done_par;
        fb_pfetch #(.RING_BITS(VRB)) fetch (
            .clk(clk), .reset(por),
            .frame_tog(f_tog), .sel_par(f_sel_par), .cur_row(f_row), .fetched(f_done),
            .done_y(c_done_y), .done_par(c_done_par),
            .db_show(c_dbshow), .db_par(c_dbpar), .cur_p(c_fpar),
            .hs0(snap_hs0), .hs1(snap_hs1), .hs_now(vp_hs),
            .f_req(gf_req), .f_addr(gf_addr), .f_len(gf_len),
            .f_go(psf_go & ~t_own), .f_rvalid(psf_rvalid & ~t_own), .f_done(psf_done & ~t_own),
            .rdata(ps_rdata), .hold(t_want | t_own), .busy(gf_busy),
            .lb_we(f_we), .lb_waddr(f_wa), .lb_wdata(f_wd),
            .lb_row(f_lbrow), .scroll_now(f_scr)
        );
        // Текстовый режим: выборка текста (txt_fetch.v) берёт заявителя F
        // арбитра, когда выборка картинки не занята: владелец меняется только
        // между пакетами.
        if (HAS_TEXT) begin : g_tf
        txt_fetch tfetch (
            .clk(clk), .reset(por), .en(t_own),
            .frame_tog(f_tog), .cur_row(f_row),
            .base(txt_base), .top(txt_top), .ccol(txt_ccol), .crow(txt_crow),
            .cur_on(txt_mode[1]), .blink_on(txt_mode[2]),
            .f_req(gt_req), .f_addr(gt_addr), .f_len(gt_len),
            .f_go(psf_go & t_own), .f_rvalid(psf_rvalid & t_own), .f_done(psf_done & t_own),
            .rdata(ps_rdata), .busy(gt_busy),
            .lb_we(t_we), .lb_waddr(t_wa), .lb_wdata(t_wd)
        );
        end else begin : g_no_tf
            assign gt_req = 1'b0; assign gt_addr = 23'd0; assign gt_len = 7'd1; assign gt_busy = 1'b0;
            assign t_we = 1'b0; assign t_wa = 0; assign t_wd = 8'd0;
        end
        always @(posedge clk)
            if (por) t_own <= 1'b0;
            else if (t_own != t_want && !(t_own ? gt_busy : gf_busy)) t_own <= t_want;
        assign t_want   = txt_mode[0];
        assign psf_req  = t_own ? gt_req  : gf_req;
        assign psf_addr = t_own ? gt_addr : gf_addr;
        assign psf_len  = t_own ? gt_len  : gf_len;
        assign lb_we = t_own ? t_we : f_we;
        assign lb_wa = t_own ? t_wa : f_wa;
        assign lb_wd = t_own ? t_wd : f_wd;
        assign fbc_rd_req = 1'b0; assign fbc_wr_req = 1'b0; assign fbf_rd_req = 1'b0;
        assign fbc_raddr = 19'd0; assign fbc_waddr = 19'd0; assign fbc_wdata = 8'd0;
        assign fbf_addr = 19'd0;
        assign addr_cpc = 1'b0; assign addr_cpc_d0 = 1'b0; assign addr_cpc_d1 = 1'b0;
        assign addr_mrc = 1'b0; assign addr_src = 1'b1;     // защёлки погашены навсегда
        assign vid_rd = 1'b0;
        assign v_aborts = fb_aborts;
    end else if (FB_MOD) begin : g_fb
        assign bl_need = 1'b0; assign vp_hs = 8'd0; assign snap_hs0 = 8'd0; assign snap_hs1 = 8'd0;
        wire        gf_req, gf_take, gf_ack, gf_busy, gt_req, gt_take, gt_ack, gt_busy;
        wire [18:0] gf_addr, gt_addr;
        wire        t_we, t_want;  wire [VRB+6:0] t_wa;  wire [7:0] t_wd;
        reg         t_own = 1'b0;           // порт статики у выборки текста
        wire [8:0] c_done_y;  wire c_done_par;  wire [7:0] c_late;
        fb_copy copy (
            .clk(clk), .reset(por),
            .rast_ok(r_ok), .line(r_line), .s_stb(r_sstb), .s_row(vd_last_s), .par(j_par),
            .w_mark(fb_w_mark), .w_row(fb_w_row),
            .brd_stb(v_brd_stb), .brd_line(v_brd_line), .brd_val(v_brd_val),
            .snd_stb(sn_stb), .snd_line(sn_line), .snd_fc(sn_fc), .snd_l(sn_l), .snd_r(sn_r),
            .fc_stb(sn_fcstb), .fc(sn_fcnt),
            .rd_req(fbc_rd_req), .raddr(fbc_raddr), .rtake(fbc_rtake), .rack(fbc_rack), .rdata(fb_rdata),
            .wr_req(fbc_wr_req), .waddr(fbc_waddr), .wdata(fbc_wdata), .wtake(fbc_wtake), .wack(fbc_wack),
            .done_y(c_done_y), .done_par(c_done_par),
            .late(c_late)
        );
        fb_fetch #(.RING_BITS(VRB)) fetch (
            .clk(clk), .reset(por),
            .frame_tog(f_tog), .sel_par(f_sel_par), .cur_row(f_row), .fetched(f_done),
            .done_y(c_done_y), .done_par(c_done_par),
            .rd_req(gf_req), .addr(gf_addr), .take(gf_take), .ack(gf_ack), .rdata(fb_rdata),
            .hold(t_want | t_own), .busy(gf_busy),
            .lb_we(f_we), .lb_waddr(f_wa), .lb_wdata(f_wd),
            .lb_row(f_lbrow), .scroll_now(f_scr)
        );
        // текстового режима у rev4 нет (txt_fetch.v — только с PSRAM, g_fbps)
        assign gt_req = 1'b0; assign gt_addr = 19'd0; assign gt_busy = 1'b0;
        assign t_we = 1'b0; assign t_wa = 0; assign t_wd = 8'd0;
        always @(posedge clk)
            if (por) t_own <= 1'b0;
            else if (t_own != t_want && !(t_own ? gt_busy : gf_busy)) t_own <= t_want;
        assign t_want     = 1'b0;
        assign fbf_rd_req = t_own ? gt_req : gf_req;
        assign fbf_addr   = t_own ? gt_addr : gf_addr;
        assign gf_take = fbf_take & ~t_own;  assign gf_ack = fbf_ack & ~t_own;
        assign gt_take = fbf_take &  t_own;  assign gt_ack = fbf_ack &  t_own;
        assign lb_we = t_own ? t_we : f_we;
        assign lb_wa = t_own ? t_wa : f_wa;
        assign lb_wd = t_own ? t_wd : f_wd;
        assign addr_cpc = 1'b0; assign addr_cpc_d0 = 1'b0; assign addr_cpc_d1 = 1'b0;
        assign addr_mrc = 1'b0; assign addr_src = 1'b1;     // защёлки погашены навсегда
        assign vid_rd = 1'b0;
        assign v_aborts = fb_aborts;
        assign psc_req = 1'b0; assign psc_lock = 1'b0; assign ps_m_pt = 1'b0; assign ps_m_pp = 1'b0; assign snap_par = 1'b0; assign snap_seq = 8'd0; assign snap_okp = 1'b0; assign snap_bad = 1'b0; assign psc_wr = 1'b0; assign psc_addr = 23'd0; assign psc_len = 7'd1;
        assign psc_wdata = 8'd0; assign psf_req = 1'b0; assign psf_addr = 23'd0; assign psf_len = 7'd1;
     end else begin : g_vf
        assign bl_need = 1'b0; assign vp_hs = 8'd0; assign snap_hs0 = 8'd0; assign snap_hs1 = 8'd0;
        assign psc_req = 1'b0; assign psc_lock = 1'b0; assign ps_m_pt = 1'b0; assign ps_m_pp = 1'b0; assign snap_par = 1'b0; assign snap_seq = 8'd0; assign snap_okp = 1'b0; assign snap_bad = 1'b0; assign psc_wr = 1'b0; assign psc_addr = 23'd0; assign psc_len = 7'd1;
        assign psc_wdata = 8'd0; assign psf_req = 1'b0; assign psf_addr = 23'd0; assign psf_len = 7'd1;
        assign fbc_rd_req = 1'b0; assign fbc_wr_req = 1'b0; assign fbf_rd_req = 1'b0;
        assign fbc_raddr = 19'd0; assign fbc_waddr = 19'd0; assign fbc_wdata = 8'd0;
        assign fbf_addr = 19'd0;
        assign lb_we = f_we; assign lb_wa = f_wa; assign lb_wd = f_wd;
        vid_fetch fetch (
            .clk(clk), .reset(por),
            .ras_n(ras_n), .chtzu_n(chtzu_n), .zpzu_n(zpzu_n), .chtvv_n(chtvv_n),
            .zpvv_n(zpvv_n), .strob(strob), .shd(shd_in),
            .frame_tog(f_tog), .cur_row(f_row), .fetched(f_done), .scroll(f_scroll),
            .vrem(p_vrem), .m60(p_m60),
            .lb_we(f_we), .lb_waddr(f_wa), .lb_wdata(f_wd),
            .addr_cpc(addr_cpc), .cpc_d0(addr_cpc_d0), .cpc_d1(addr_cpc_d1),
            .addr_mrc(addr_mrc), .addr_src(addr_src),
            .sram_oe_n(vf_oe_n), .rd_active(vid_rd), .aborts(v_aborts),
            .lb_row(f_lbrow), .scroll_now(f_scr)
        );
    end
    vid_play #(.RING_BITS(VRB), .RL(VRL), .SQ(REV5 ? 1 : 0), .TXT((REV5 && HAS_TEXT) ? 1 : 0),
               .THR60(REV5 ? 9'd90 : 9'd74)) play (
        .clk(clk_vga), .mode60(vga60), .mode54(vga54), .mframe_tog(mf_tog),
        .ev_raddr(ev_ra), .ev_q(ev_q), .sn_raddr(sn_ra), .sn_q(sn_q),
        .rec_line(j_line), .fb_last(j_fbl), .fb_prev(j_fbp), .vm_last(j_vml), .vm_prev(j_vmp),
        .par_last(j_par), .rec_tog(j_tog), .fsel_par(f_sel_par),
        .wclk(clk), .lb_we(lb_we), .lb_waddr(lb_wa), .lb_wdata(lb_wd),
        .frame_tog(f_tog), .cur_row(f_row), .fetched(f_done), .hscroll(vp_hs),
        .vga_r(vga_r), .vga_g(vga_g), .vga_b(vga_b), .vga_hs(vga_hs), .vga_vs(vga_vs),
        .underrun(v_underrun), .m60_o(p_m60), .vrem_o(p_vrem), .ce_o(p_ce), .lock_err_o(p_lockerr),
        .lock_ok_o(p_lock_ok),
        .txt_on(txt_mode[0]), .txt_blink(txt_mode[2]), .txt_bord(txt_bord),
        .pal_we(txt_pal_we), .pal_wa(txt_pal_wa), .pal_wd(txt_pal_wd)
    );
    // Строка экрана для ESP (0x52/0x53) — только rev4. rev5 отдаёт кадр
    // снимками в PSRAM (fb_snap.v, fw/board.c screen_ps), и прошивка rev5
    // строку экрана не зовёт: узел снят ради смесителя и почты копировщика
    // (-38 SLICE и блок EBR, doc/REV5-SHRINK.md). Выдача 0x53 у rev5 — нули.
    if (REV5 == 0) begin : g_scr
    scr_buf scr (
        .clk(clk), .por(por),
        .req_stb(scr_req_stb), .req_row(scr_req_row),
        .rd_start(sr_start), .rd_next(sr_next), .rd_byte(sr_byte),
        .f_we(f_we), .f_row(f_lbrow), .f_addr(f_wa[6:0]), .f_data(f_wd), .f_scroll(f_scr)
    );
    assign ml_ack = 1'b0; assign mb_take = 1'b0; assign lv_ra = 3'd0;
    end else begin : g_no_scr
        // 02.12.2026: выдача 0x53 у rev5 — журнал мыши и цели громкости для
        // ESP: 0 {сброс}, 1-2 забранные посылки, 3-10 цель источника 0..7,
        // 11 слов в ящике 3Fh (0..2), 12 раньше записанное, 13 последнее —
        // снимок ящика берётся, когда выдача доходит до байта 11
        reg  [3:0] si = 4'd0;
        always @(posedge clk) if (sr_start) si <= 4'd0; else if (sr_next) si <= si + 4'd1;
        assign ml_ack = sr_next && si == 4'd0;
        assign mb_take = sr_next && si == 4'd10;
        assign lv_ra  = si[2:0] - 3'd3;
        assign sr_byte = (si == 4'd0) ? {6'd0, bl_need, ml_rst} : (si == 4'd1) ? ml_tk[7:0]
                       : (si == 4'd2) ? ml_tk[15:8] : (si == 4'd11) ? {6'd0, mb_n}
                       : (si == 4'd12) ? {1'b0, mb_old} : (si == 4'd13) ? {1'b0, mb_new}
                       : {4'd0, lv_rd};
    end

    // из домена точки — через два триггера: меняются редко, это показания
    reg [7:0] u1 = 8'd0, u2 = 8'd0, e1 = 8'd0, e2 = 8'd0;
    reg [1:0] m6 = 2'b00;
    reg [1:0] lk = 2'b11;
    always @(posedge clk) begin
        lk <= {lk[0], p_lock_ok};
        u1 <= v_underrun; u2 <= u1;
        e1 <= p_lockerr;  e2 <= e1;
        m6 <= {m6[0], p_m60};
    end
    assign vd_underrun = u2;
    assign vd_lockerr  = e2;
    assign vd_lock_ok  = lk[1];
    assign vd_m60      = m6[1];
    assign vd_aborts   = v_aborts;
    assign vd_ovf      = v_ovf;
    assign vd_rast_ok  = r_ok;
    assign vd_scroll_ok = r_scroll_ok;
    assign vd_scroll_hw = r_scroll_hw;
    assign vd_line     = r_line[7:0];
    assign vd_fetched  = f_done[7:0];
end else begin : g_novideo
    // Чёрный кадр и синхра в пассиве: монитор покажет «нет сигнала».
    assign vga_r = 3'd0; assign vga_g = 3'd0; assign vga_b = 2'd0;
    assign vga_hs = 1'b0; assign vga_vs = 1'b0;
    assign addr_cpc = 1'b0; assign addr_mrc = 1'b0; assign addr_src = (FB_MOD != 0);
    assign addr_cpc_d0 = 1'b0; assign addr_cpc_d1 = 1'b0;
    assign vf_oe_n = 1'b1; assign vid_rd = 1'b0;
    assign fbc_rd_req = 1'b0; assign fbc_wr_req = 1'b0; assign fbf_rd_req = 1'b0;
    assign fbc_raddr = 19'd0; assign fbc_waddr = 19'd0; assign fbc_wdata = 8'd0;
    assign fbf_addr = 19'd0;
    assign sr_byte = 8'h00;
    assign vd_underrun = 8'd0; assign vd_aborts = 8'd0; assign vd_ovf = 8'd0;
    assign vd_lockerr = 8'd0; assign vd_slipv = 8'd0; assign vd_sliph = 8'd0;
    assign vd_lock_ok = 1'b1;
    assign vd_scroll_hw = 8'd0; assign vd_last_s = 8'd0; assign vd_last_v = 5'd0;
    assign vd_line = 8'd0; assign vd_fetched = 8'd0;
    assign vd_rast_ok = 1'b0; assign vd_m60 = 1'b0; assign vd_scroll_ok = 1'b0;
    assign pal_rd = 8'h00;
end endgenerate

// rev5: текстовый режим 80x25 (doc/TEXT.md) — порты 3Dh/3Eh. Экран — в ОЗУ
// программы, плата берёт его из зеркала (txt_fetch.v в выборке видео).
generate if (REV5 && HAS_TEXT) begin : g_txt
txt_regs #(.PORT(8'h3D)) tregs (
    .clk(clk), .por(por), .reset(reset),
    .port(bus_addr), .iord(iord), .iowr_reg(iowr_reg), .din(shd_in),
    .dout(txt_dout), .dout_oe(txt_dout_oe),
    .mode(txt_mode), .base(txt_base), .top(txt_top), .ccol(txt_ccol), .crow(txt_crow),
    .bord(txt_bord), .pal_we(txt_pal_we), .pal_wa(txt_pal_wa), .pal_wd(txt_pal_wd),
    .diag(txt_diag)
);
end else begin : g_no_txt
    assign txt_mode = 3'd0; assign txt_base = 16'd0; assign txt_top = 5'd0;
    assign txt_ccol = 7'd0; assign txt_crow = 5'd0; assign txt_bord = 4'd0;
    assign txt_pal_we = 1'b0; assign txt_pal_wa = 4'd0; assign txt_pal_wd = 6'd0;
    assign txt_dout = 8'h00; assign txt_dout_oe = 1'b0; assign txt_diag = 64'd0;
end endgenerate

// -------------------------------------------------- арбитраж шины данных
// Одновременно претендовать не могут: порты IDE, AY, ВГ93, мыши, канала и джойстиков не пересекаются,
// а подставной загрузчик отвечает только на чтения памяти.
// Квазидиск здесь не участвует — ОЗУ отвечает на шину само.
wire       bus_oe   = ide_cpu_dout_oe | ay_dout_oe | ms_dout_oe | fdc_dout_oe | fr_dout_oe
                    | ch_dout_oe | emu_dout_oe | joy_dout_oe | pcm_dout_oe | txt_dout_oe
                    | cpy_dout_oe | mix_dout_oe | db_dout_oe;
wire [7:0] bus_dout = ide_cpu_dout_oe ? ide_cpu_dout
                    : emu_dout_oe     ? emu_dout
                    : ay_dout_oe      ? ay_dout
                    : fdc_dout_oe     ? fdc_dout
                    : fr_dout_oe      ? fr_dout
                    : ch_dout_oe      ? ch_dout
                    : joy_dout_oe     ? joy_dout
                    : pcm_dout_oe     ? pcm_dout
                    : txt_dout_oe     ? txt_dout
                    : cpy_dout_oe     ? cpy_dout
                    : mix_dout_oe     ? mix_dout
                    : db_dout_oe      ? db_dout
                    :                   ms_dout;

// Свой байт записи статики (sram_ctl.v) — на сторону памяти, когда ШД наша.
wire [7:0] fb_dq;
wire       fb_dq_oe;
assign shd     = bus_oe ? bus_dout : fb_dq_oe ? fb_dq : 8'hZZ;
assign shd_dir = bus_oe | fb_dq_oe;

// Статика целиком от ПЛИС (доработка под буфер кадра, sram_ctl.v).
generate if (FB_MOD) begin : g_sram
sram_ctl #(.PS(PSR ? 1 : 0)) ctl (
    .clk(clk), .reset(por),
    .ras_n(ras_n), .chtzu_n(chtzu_n), .zpzu_n(zpzu_n), .chtvv_n(chtvv_n),
    .zpvv_n(zpvv_n), .strob(strob), .shap(shap), .a_hi(bus_addr), .shd(shd_in),
    .latch_clk(lclk_int), .latch_clk2(lclk2_int),
    .kv_on(kv_on), .kv_page(kv_page_w), .mir_wr(mir_ce1), .port_rd(bus_oe), .blk(fr_blk),
    .c_rd_req(fbc_rd_req), .c_raddr(fbc_raddr), .c_rtake(fbc_rtake), .c_rack(fbc_rack),
    .c_wr_req(fbc_wr_req), .c_waddr(fbc_waddr), .c_wdata(fbc_wdata), .c_wtake(fbc_wtake), .c_wack(fbc_wack),
    .f_rd_req(fbf_rd_req), .f_addr(fbf_addr), .f_take(fbf_take), .f_ack(fbf_ack), .rdata(sr_rdata),
    .addr(fb_addr), .page(fb_page), .ce0_n(fb_ce0_n), .ce1_n(fb_ce1_n),
    .oe_n(fb_oe_n), .we_n(fb_we_n), .dq(fb_dq), .dq_oe(fb_dq_oe),
    .w_mark(fb_w_mark), .w_row(fb_w_row), .aborts(fb_aborts), .q_full(fb_qfull),
    .x_rd_req(x_rd_req & ~(PSR & x_chip)), .x_wr_req(x_wr_req & ~(PSR & x_chip)),
    .x_addr(x_addr), .x_wdata(x_wdata),
    .x_take(sr_x_take), .x_ack(sr_x_ack), .kd_mark(kd_mark), .kd_idx(kd_idx),
    .p_rd_req(PSR ? 1'b0 : pcm_rd_req), .p_addr(pcm_raddr), .p_take(sr_p_take), .p_ack(sr_p_ack),
    .m_stb(ps_m_stb), .m_a(ps_m_a), .m_d(ps_m_d)
);
end else begin : g_no_sram
    assign fb_addr = 16'd0; assign fb_page = 3'd0; assign fb_ce0_n = 1'b1; assign fb_ce1_n = 1'b1;
    assign fb_oe_n = 1'b1; assign fb_we_n = 1'b1; assign fb_dq = 8'd0; assign fb_dq_oe = 1'b0;
    assign fbc_rack = 1'b0; assign fbc_wack = 1'b0; assign fbf_ack = 1'b0;
    assign fbc_rtake = 1'b0; assign fbc_wtake = 1'b0; assign fbf_take = 1'b0; assign sr_rdata = 8'd0;
    assign fb_w_mark = 1'b0; assign fb_w_row = 8'd0; assign fb_aborts = 8'd0; assign fb_qfull = 8'd0;
    assign sr_x_take = 1'b0; assign sr_x_ack = 1'b0; assign kd_mark = 1'b0; assign kd_idx = 4'd0;
    assign sr_p_take = 1'b0; assign sr_p_ack = 1'b0;
    assign ps_m_stb = 1'b0; assign ps_m_a = 16'd0; assign ps_m_d = 8'd0;
end endgenerate

// rev5: PSRAM вместо DD6B — зеркало (записи процессора из sram_ctl.v), снимки,
// выборка VGA и текста, PCM, ESP (psram_arb.v).
generate if (PSR) begin : g_psram
psram_arb parb (
    .clk(clk), .reset(por), .ready(ps_ready),
    .m_stb(ps_m_stb), .m_a(ps_m_a), .m_d(ps_m_d), .m_pt(ps_m_pt), .m_pp(ps_m_pp),
    .w_mark(ps_w_mark), .w_row(ps_w_row), .q_full(ps_qfull),
    .c_req(psc_req), .c_lock(psc_lock), .c_wr(psc_wr), .c_addr(psc_addr), .c_len(psc_len), .c_wdata(psc_wdata),
    .c_go(psc_go), .c_wnext(psc_wnext), .c_rvalid(psc_rvalid), .c_done(psc_done),
    .f_req(psf_req), .f_addr(psf_addr), .f_len(psf_len),
    .f_go(psf_go), .f_rvalid(psf_rvalid), .f_done(psf_done),
    .p_req(pcm_rd_req), .p_addr(pcm_raddr), .p_go(pp_go), .p_rvalid(pp_rv), .p_done(pp_done),
    .x_req((x_rd_req | x_wr_req) & x_chip), .x_wr(x_wr_req), .x_addr(x_laddr), .x_raw(x_raw), .x_wdata(x_wdata),
    .x_go(px_go), .x_rvalid(px_rv), .x_done(px_done),
    .rdata(ps_rdata),
    .ps_cs_n(ps_cs_n), .sclk_en(ps_sclk_en), .ps_io_o(ps_io_o), .ps_io_oe(ps_io_oe), .ps_io_i(ps_io_i)
);
end else begin : g_no_psram
    assign ps_ready = 1'b0; assign ps_rdata = 8'd0;
    assign ps_w_mark = 1'b0; assign ps_w_row = 8'd0; assign ps_qfull = 8'd0;
    assign psc_go = 1'b0; assign psc_wnext = 1'b0; assign psc_rvalid = 1'b0; assign psc_done = 1'b0;
    assign psf_go = 1'b0; assign psf_rvalid = 1'b0; assign psf_done = 1'b0;
    assign pp_go = 1'b0; assign pp_done = 1'b0; assign pp_rv = 1'b0; assign px_go = 1'b0; assign px_done = 1'b0; assign px_rv = 1'b0;
    assign ps_cs_n = 1'b1; assign ps_sclk_en = 1'b0; assign ps_io_o = 4'd0; assign ps_io_oe = 4'd0;
end endgenerate

// -------------------------------------------------- буфер данных rev4
// SN74LVC8T245 режет ШД: сторона разъёма и сторона памяти (статика, DD3).
//   процессор читает квазидиск, подставное ПЗУ, наш порт -> память -> разъём;
//   процессор пишет (что угодно: квазидиск, зеркало, порты, палитру) -> к памяти;
//   под СТРОБ СОСТ. -> к памяти: слово состояния для опоры по INTA
//     (vid_raster.v) — без этого ПЛИС видит подтяжки RN1, RN2, нули;
//   иначе выключен, в том числе в нашем чтении кадра (там стробов нет).
// НАПРАВЛЕНИЕ — по ОЧИЩЕННЫМ стробам (memrd, bus_oe из iord): на ~ЧТЗУ замерен
// звон с провалами 30-70 нс, и DIR от сырого строба перекинулся бы посреди
// записи (doc/REV4.md). ВКЛЮЧЕНИЕ — по СЫРЫМ, комбинационно, как latch_clk:
// гаснет ровно со стробом машины. По очищенному хвост в 20-40 нс дрался бы с
// D19, который ведёт ШД всегда, кроме чтений процессора. Чтение включает буфер
// только при направлении «к разъёму», запись — только «к памяти»: звон одного
// строба во время другого буфер не откроет навстречу.
// СТРОБ СОСТ. (найдено валидацией rev4, 04.10.2026, п. 19): слово состояния ведёт
// D19, сторона памяти в этот момент ничья — статика не выбрана (её /OE только
// под ~ЧТЗУ), DD3 смотрит к ПЛИС (shd_dir = bus_oe, это наши чтения), наше
// чтение кадра под стробом отбито (vid_fetch.v). Открывается тоже по сырому.
// Чтение включает буфер через ~60 нс после спада ~ЧТЗУ: направление ждёт
// очищенного строба, и это нарочно — ~ЧТЗУ держится от 580 нс.
// ПЕРВЫЕ ЧТЕНИЯ ПОСЛЕ СБРОСА (rom_sense.v) — тоже к памяти: ПЛИС должна
// видеть байты ПЗУ или ОЗУ машины. Сторона памяти в этот момент ничья:
// квазидиск после сброса выключен, чтение кадра гаснет по сырому ~ЧТЗУ
// (vid_fetch.v), зеркало выбирает статику только на записи. В окне
// загрузчика не открываем: там на чтение отвечаем мы сами.
wire buf_rd = (memrd & (kv_on | fr_blk)) | bus_oe;   // процессор читает у нас
wire kb_rd  = kb_listen & ~fr_on & ~kv_on & ~chtzu_n;
assign buf_dir  = buf_rd;
assign buf_oe_n = ~((buf_rd & (~chtzu_n | ~chtvv_n)) |
                    (~buf_rd & (~zpzu_n | ~zpvv_n | strob | kb_rd)));

// ------------------------------------------------------------- SPI к ESP32
// ЗАДЕЛ, ЛОГИКИ ЕЩЁ НЕТ. Замысел: ESP32 снаружи держит файловую систему, а
// сектора читает и пишет через нас — контроллер IDE уже здесь, второй ведущий на
// шине привода не нужен. Останется добавить ведомого SPI, буфер сектора на
// 512 байт во внутренней памяти и арбитраж: софт «Вектора» отдаёт диск записью в
// отдельный порт, пока не отдал — ESP получает отказ.
//
// Почему не сделано сразу: неизвестна занятость кристалла. Ядро AY на VHDL может
// съесть половину, а Diamond проект ещё не собирал. Оценка добавки — 400-450 LUT
// плюс 512 байт внутренней памяти из имеющихся 9,2 кб.
//
// Пока выход ведомого ведёт себя как положено ведомому: высокий импеданс, когда
// не выбран. Так линия не мешает, если на ней окажется кто-то ещё.
// Ведомый SPI теперь настоящий. Заглушка «высокий импеданс, когда не выбраны»
// сохранена по смыслу: линию отпускаем по esp_miso_oe от spi_slave.
assign esp_miso = esp_miso_oe ? esp_miso_o : 1'bz;
// QSPI (rev5): IO0, IO2, IO3 ведём только в выдаче по четырём линиям
assign esp_mosi = esp_io_oe[0] ? esp_io_o[0] : 1'bz;
assign esp_io2  = esp_io_oe[2] ? esp_io_o[2] : 1'bz;
assign esp_io3  = esp_io_oe[3] ? esp_io_o[3] : 1'bz;

// ------------------------------------------------------- светодиод привода
// Обращение к приводу длится микросекунды, глазом не увидеть, поэтому
// растягиваем.
reg [27:0] led_cnt;
always @(posedge clk) begin
    if (reset)
        led_cnt <= 28'd0;
    else if (~ide_cs0_n)
        led_cnt <= LED_TICKS;
    else if (led_cnt != 28'd0)
        led_cnt <= led_cnt - 1'b1;
end
assign ide_led_n = (led_cnt == 28'd0);

// -------------------------------------------- необязательные выводы rev3
// Оба заведены на плате, но логики за ними пока нет. Держим их в отжатом
// состоянии явно, чтобы синтез не додумывал.
//
// `ide_cs1_n` — выборка блока управления ATA (контакт 38). Вывод ядра `ide`
// теперь доходит до разъёма, а не обрывается здесь: само ядро держит его на
// единице, «как в оригинале». Понадобится, когда будет нужен Device Control:
// программный сброс SRST и запрет прерывания nIEN, а также Alternate Status.

// `esp_attn` — «обслужи меня» модулю ESP. Пока SPI ведёт ESP и опрашивает
// ведомую ПЛИС, этого хватает для передачи файлов. Понадобится, когда
// появится виртуальная дискета: там задержка опроса это скорость дисковода.
assign esp_attn = 1'b0;

// ------------------------------------------- диагностика новых узлов по SPI
// Блок 4, 0x60..0x67:
//   0  {загрузчик: окно, взведён; клавиши: СБР, ВВОД; привязка 50 Гц точна,
//       VGA в 60 Гц, захват различителя, опора растра}
//   1  опозданий строки к показу      2  отбоев цикла выборки
//   3  событий журнала сверх 16       4  ошибка привязки 50 Гц, строк со знаком
//   5  поправка растра по вертикали   6  по горизонтали (калибровка vid_raster)
//   7  записей машины мимо зеркала (mirror.v, замер ~ЗПЗУ относительно ~RAS)
// Блок 5, 0x68..0x6F:
//   0  прокрутка, какой её взяла машина   1  S в строке калибровки
//   2  {опора по адресу, есть палитра для снимка (0x57), ФАПЧ держит захват с
//       первого захвата без срывов (pll_ok), колонка перед нулём}   3  строка растра
//   4  дисковод {готов 34, запись, защита, дорожка 0, индекс, мотор, B:, A:}
//   5  строк кадра выбрано
//   6  {версия раскладки 1, KBD_RST, AUDIO_SPLIT, HAS_KVAZ2, HAS_AY}
//   7  {VIDEO, HAS_WATCH, HAS_MIRROR, HAS_LOADER, HAS_KEYS, HAS_MOUSE, HAS_VI53, HAS_FDC}
// Счётчики насыщаются и сбрасываются только по питанию.
// ФАПЧ: захват есть и с первого захвата ни разу не срывался. Один разряд на
// оба признака: нуль и при «нет захвата», и при «был срыв» — для разбора
// дрожания VGA этого хватает (pll_fdc.v, 22.10.2026).
reg [1:0] pll_s = 2'b00;
reg       pll_seen = 1'b0, pll_lost = 1'b0;
always @(posedge clk) begin
    pll_s <= {pll_s[0], clk_fdc_lock};
    if (pll_s[1])  pll_seen <= 1'b1;
    if (pll_seen & ~pll_s[1]) pll_lost <= 1'b1;
end
wire pll_ok = pll_s[1] & ~pll_lost;

// DIAG_LITE: сама ошибка привязки читается нулями — признак берётся готовым
// из проигрывателя, вычитатель ошибки и её триггеры уходят (01.11.2026, ужимка)
wire lock_good = DIAG_LITE ? vd_lock_ok
               : (vd_lockerr == 8'h00) | (vd_lockerr == 8'h01) | (vd_lockerr == 8'hFF);
assign diag4 = {mir_miss, vd_sliph, vd_slipv, vd_lockerr, vd_ovf, vd_aborts, vd_underrun,
                fr_on, fr_armed, key_sbr, key_vvod, lock_good, vd_m60, vid_lock, vd_rast_ok};
assign diag5 = {(VIDEO != 0), (HAS_WATCH != 0), (HAS_MIRROR != 0), (HAS_LOADER != 0),
                (HAS_KEYS != 0), (HAS_MOUSE != 0), (HAS_VI53 != 0), (HAS_FDC != 0),
                4'h1, (KBD_RST != 0), (AUDIO_SPLIT != 0), (HAS_KVAZ2 != 0), (HAS_AY != 0),
                // байт 5 при смесителе — набор узлов 3, как у rev4 раскладки 3
                // (main top.v): разряд 0 — смеситель, 1 — проигрыватель PCM,
                // 3 — почта копировщика; разряда 2 (запись SPI только в свой
                // буфер, rev4-fb-72) у rev5 нет. Без смесителя — vd_fetched.
                // Раскладка у rev5 остаётся 1: прошивка rev5 другую не узнаёт.
                MIX_ON ? 8'b0000_1011 : vd_fetched,
                ~fdd_rdy_n, ~fdd_wgate_n, ~fdd_wpt_n, ~fdd_trk00_n, ~fdd_index_n,
                ~fdd_moton_n, ~fdd_ds1_n, ~fdd_ds0_n,
                vd_line,
                vd_scroll_ok, (VIDEO != 0), pll_ok, vd_last_v,
                vd_last_s,
                vd_scroll_hw};

endmodule

`default_nettype wire
