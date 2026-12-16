// Верхний уровень rev5: LCMXO2-7000HE в TQFP-144, выводы — constraints/pins.lpf
// (scripts/pinmap.py, раздача REV5_*), карта решений — doc/REV5.md.
//
// ЯДРО — top.v с FB_MOD (буфер кадра в статике, как доработка rev4-fb) и
// REV5. Против rev4_top:
//   - защёлок адреса, счётчиков 590 и вентиля /OE нет: адрес статики
//     apl/aph, /WE, /OE — с ПЛИС (sram_ctl.v), /CE — через DD5;
//   - IDE нет: винт изображает ПЛИС (ide_emu.v), сектора даёт ESP с SD-карты;
//   - ~ШАП7 не заведён: A13 и A14 ядро берёт с ~ШАВВ (sram_ctl.v);
//   + fdd_ds2_n — выборка на контакт 14 XS10;
//   + vfd_* — виртуальный дисковод ESP (10 линий);
//   + esp_io2, esp_io3 — QSPI к ESP (esp_mosi и esp_miso — IO0 и IO1).
//
// Адрес статики: линия APLi — разряд i адреса sram_ctl.v, APHi — разряд
// 8 + i; это те же линии, что в доработке rev4-fb вели ide_dd[15:0]
// (doc/REV4-FB-MOD.md, таблица проводов), так что расклад квазидисков и
// зеркала в статике тот же, а образ квазидиска — в порядке адресов
// процессора (esp_mem.v).
//
// Такты: 50 МГц с генератора; 53,333 МГц точке VGA и 16 МГц ядру ВГ93 — с
// одной ФАПЧ (pll_fdc.v).
`default_nettype none

module rev5_top (
    input  wire        clk50,

    // ---------------------------------------------- шина «Вектора», DD2 и DD3
    input  wire [7:0]  shavv_n,
    input  wire [6:0]  shap,
    input  wire        strob,          // СТРОБ СОСТ. = SYNC процессора
    inout  wire [7:0]  shd,
    output wire        shd_dir,
    input  wire        ras_n,
    input  wire        cas_n,
    input  wire        chtzu_n,
    input  wire        zpzu_n,
    input  wire        chtvv_n,
    input  wire        zpvv_n,
    input  wire        stack,
    input  wire        sbros_n,
    output wire        blk_n,          // через DD5
    output wire        xlat_oe_n,

    // ---------------------------------------------- кнопки машины
    output wire        key_sbr,
    output wire        key_vvod,

    // ---------------------------------------------- статика DD6
    output wire [7:0]  apl,
    output wire [7:0]  aph,
    output wire [2:0]  sram_page,
    output wire        sram_we_n,
    output wire        sram_oe_n,
    output wire        sram_ce0_n,     // через DD5 (DD6B в rev5 нет — вместо неё PSRAM ниже)
    // буфер данных DD14: сторона A — память, B — разъём
    output wire        buf_dir,
    output wire        buf_oe_n,

    // ---------------------------------------------- дисковод XS10, через DD5
    output wire        fdd_ds0_n,
    output wire        fdd_ds1_n,
    output wire        fdd_ds2_n,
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

    // ---------------------------------------------- виртуальный дисковод (ESP)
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

    // ---------------------------------------------- VGA 3-3-2
    output wire [2:0]  vga_r,
    output wire [2:0]  vga_g,
    output wire [1:0]  vga_b,
    output wire        vga_hs,
    output wire        vga_vs,

    // ---------------------------------------------- звук и ESP
    output wire        audio_l,
    output wire        audio_r,
    input  wire        esp_sck,
    input  wire        esp_cs,
    inout  wire        esp_mosi,       // QSPI IO0
    inout  wire        esp_miso,       // QSPI IO1
    inout  wire        esp_io2,
    inout  wire        esp_io3,

    // ---------------------------------------------- QSPI PSRAM вместо DD6B (psram.v)
    output wire        ps_cs_n,
    output wire        ps_sclk,
    inout  wire [3:0]  ps_io
);

wire clk16, clk40, clkv, pll_lock;
pll_fdc pll (.clk50(clk50), .clk40(clk40), .clkv(clkv), .clk16(clk16), .lock(pll_lock));

wire [15:0] sram_a;
wire        ps_sclk_en;
wire [3:0]  ps_io_o, ps_io_oe;

top #(
    .IDE_RESET_TICKS (12'd2500),
    .LED_TICKS       (28'd2500000),
    .VIDEO           (1),
    .FB_MOD          (1),
    .REV5            (1),
    // наблюдатель шины меряет циклы квазидиска старой схемы, с защёлками;
    // в rev5 его нет, как и в rev4-fb. Замеры различителя по стробу (stb_* в
    // info) — отладка защёлок rev2-rev4, в rev5 защёлок нет: -127 LUT4 по
    // yosys, место ушло под винт и заливку квазидиска.
    .HAS_WATCH       (0),
    .VID_STATS       (0),
    // отладочные счётчики диагностики (блоки 4, 6, 7) — тоже ради места:
    // rev5-1 не влезла на 41 SLICE
    .DIAG_LITE       (1),
    // проигрыватель PCM: кольцо в «DD6B» (PSRAM), почтовый порт, команда 0x7F
    .HAS_PCM         (1),
    // текстового режима пока нет: с PSRAM кристалл не вмещал его
    // (rev5-23: 103 % SLICE), решение владельца 05.11.2026
    .HAS_TEXT        (0)
) core (
    .clk(clk50),
    .shavv_n(shavv_n), .shap({1'b0, shap}), .shd(shd), .shd_dir(shd_dir),
    .ras_n(ras_n), .cas_n(cas_n),
    .chtzu_n(chtzu_n), .zpzu_n(zpzu_n),
    .chtvv_n(chtvv_n), .zpvv_n(zpvv_n),
    .stack(stack), .sbros_n(sbros_n), .beep(1'b0), .blk_n(blk_n),
    .xlat_oe_n(xlat_oe_n),
    .sram_page(sram_page), .latch_clk(), .latch_clk2(),
    .sram_ce0_n(sram_ce0_n), .sram_ce1_n(),
    // адрес и /WE статики — бывшие выводы IDE доработки rev4-fb
    .ide_dd(sram_a), .ide_dd_dir(), .ide_da(), .ide_cs0_n(),
    .ide_dior_n(), .ide_diow_n(sram_we_n), .ide_reset_n(), .ide_led_n(),
    .ide_cs1_n(), .esp_attn(),
    .audio_l(audio_l), .audio_r(audio_r),
    .esp_sck(esp_sck), .esp_mosi(esp_mosi), .esp_cs(esp_cs),
    .esp_miso(esp_miso), .esp_io2(esp_io2), .esp_io3(esp_io3),
    .clk_fdc(clk16), .clk_fdc_lock(pll_lock),
    .fdd_ds0_n(fdd_ds0_n), .fdd_ds1_n(fdd_ds1_n), .fdd_moton_n(fdd_moton_n),
    .fdd_dir_n(fdd_dir_n), .fdd_step_n(fdd_step_n), .fdd_wdata_n(fdd_wdata_n),
    .fdd_wgate_n(fdd_wgate_n), .fdd_side1_n(fdd_side1_n),
    .fdd_index_n(fdd_index_n), .fdd_trk00_n(fdd_trk00_n), .fdd_wpt_n(fdd_wpt_n),
    .fdd_rdata_n(fdd_rdata_n), .fdd_rdy_n(fdd_rdy_n),
    .fdd_ds2_n(fdd_ds2_n),
    .vfd_step(vfd_step), .vfd_dir(vfd_dir), .vfd_side(vfd_side),
    .vfd_wgate(vfd_wgate), .vfd_wdata(vfd_wdata),
    .vfd_rdata(vfd_rdata), .vfd_index(vfd_index), .vfd_trk00(vfd_trk00),
    .vfd_wpt(vfd_wpt), .vfd_rdy(vfd_rdy),
    .key_vvod(key_vvod), .key_sbr(key_sbr),
    .clk_vga(clkv), .strob(strob),
    .vga_r(vga_r), .vga_g(vga_g), .vga_b(vga_b), .vga_hs(vga_hs), .vga_vs(vga_vs),
    .addr_cpc(), .addr_cpc_d0(), .addr_cpc_d1(),
    .addr_mrc(), .addr_src(), .sram_oe_n(sram_oe_n),
    .buf_dir(buf_dir), .buf_oe_n(buf_oe_n),
    .ps_cs_n(ps_cs_n), .ps_sclk_en(ps_sclk_en), .ps_io_o(ps_io_o), .ps_io_oe(ps_io_oe),
    .ps_io_i(ps_io)
);

// SCLK PSRAM — clk50, сдвинутый на полтакта: D0 = 0, D1 = разрешение. ODDRXE
// отдаёт D0, D1 в такте ПОСЛЕ фронта, которым их взял (psram.v, «ТАКТ ПАМЯТИ»).
`ifdef SIM
reg ps_sclk_d1 = 1'b0;
always @(posedge clk50) ps_sclk_d1 <= ps_sclk_en;
assign ps_sclk = ps_sclk_d1 & ~clk50;
`else
ODDRXE ps_oddr (.SCLK(clk50), .RST(1'b0), .D0(1'b0), .D1(ps_sclk_en), .Q(ps_sclk));
`endif
genvar gp;
generate for (gp = 0; gp < 4; gp = gp + 1) begin : g_ps_io
    assign ps_io[gp] = ps_io_oe[gp] ? ps_io_o[gp] : 1'bz;
end endgenerate

assign apl = sram_a[7:0];
assign aph = sram_a[15:8];

endmodule

`default_nettype wire
