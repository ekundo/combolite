// rev5: выборка текстового режима 80x25 (doc/TEXT.md) — из зеркала ОЗУ и
// шрифта в статике в строчный буфер проигрывателя (vid_play.v).
//
// ЧТО КЛАДЁМ. Строка текста — 400 строк точек на кадр (25 строк знаков по 16).
// Строчный буфер в текстовом режиме — 4 места по 512 байт, место строки t —
// t mod 4; в месте три поля по 128 байт (используются 80):
//   {t, 00, c} — байт шрифта знакоместа c в этой строке точек (курсор и
//                 мигание уже наложены);
//   {t, 01, c} — цвет знакоместа;
//   {t, 10, c} — девятая точка (разряд 0): у знаков C0h..DFh — повтор
//                 восьмой, у курсора — 1, иначе 0 (vid_play.v берёт её в 16:10).
//
// ОТКУДА (PSRAM, psram_arb.v, заявитель F). На строку знаков — 160 байт
// зеркала (знак, цвет парами) по байту в половину блока EBR tc: коды знаков —
// в 0..79, цвета — в 128..207 половины (ПОДКАЧКА, ниже). На строку точек — строка s шрифта всех
// 256 знаков: ps_map.v кладёт шрифт (страница 2, 1000h + 16 x код + s) как
// {s, код}, это 256 байт подряд — четыре пакета по 64 байта в tc, 256..511.
// Знакоместа собираются из tc: код, байт шрифта по коду, цвет. Одиночное
// чтение шрифта на знак (как было со статикой) PSRAM не тянет: 80 x 0,4 мкс —
// дольше строки точек.
//
// ТЕМП. Проигрыватель сообщает, какую пару строк точек он показывает
// (cur_row = t / 2), строку t берём, пока t <= 2 x cur_row + 3: четыре места
// кольца, текущая строка не затирается. Новый кадр (frame_tog) — с нуля.
// Строка знаков, с которой начинается кадр, — верхняя (top): адрес экрана
// сдвигаем на 160 x top счётом, без умножителя (до 3840 тактов, в гасящих
// строках кадра их с запасом).
//
// КУРСОР — подчёркивание в строках 14 и 15, мигает раз в 16 кадров; знак с
// разрядом 7 цвета при включённом мигании гаснет раз в 32 кадра.
`default_nettype none
module txt_fetch (
    input  wire        clk,                // 50 МГц
    input  wire        reset,
    input  wire        en,                 // выборка наша (PSRAM не у fb_pfetch.v)
    // проигрыватель (такт точки)
    input  wire        frame_tog,
    input  wire [7:0]  cur_row,            // пара строк точек на экране
    // регистры (txt_regs.v)
    input  wire [15:0] base,
    input  wire [4:0]  top,
    input  wire [6:0]  ccol,
    input  wire [4:0]  crow,
    input  wire        cur_on,
    input  wire        blink_on,
    // PSRAM (psram_arb.v, заявитель F)
    output reg         f_req = 1'b0,
    output reg  [22:0] f_addr = 23'd0,
    output reg  [6:0]  f_len = 7'd1,
    input  wire        f_go,
    input  wire        f_rvalid,
    input  wire        f_done,
    input  wire [7:0]  rdata,
    output wire        busy,
    // строчный буфер
    output reg         lb_we = 1'b0,
    output reg  [10:0] lb_waddr = 11'd0,
    output reg  [7:0]  lb_wdata = 8'd0
);
// ---------------------------------------------------------------- из такта точки
reg  [2:0] fr_s = 3'b000;
reg  [7:0] cr1 = 8'd0, cr2 = 8'd0, cr = 8'd0;
always @(posedge clk) begin
    fr_s <= {fr_s[1:0], frame_tog};
    cr1  <= cur_row;
    cr2  <= cr1;
    if (cr1 == cr2) cr <= cr2;
end
reg        fr_seen = 1'b0;

// ---------------------------------------------------------------- tc: строки знаков и строка шрифта
// Строка знаков — в одной из двух половин (b): {b, 0, 0, знакоместо} — коды,
// {b, 0, 1, знакоместо} — цвета; {0, 1, код} — строка точек шрифта. Один блок
// EBR (1024 x 9) — как прежний на 256 байт.
//
// ПОДКАЧКА. Экран в видеопамяти (8000h-FFFFh, там его держит резидент
// МикроДОС, doc/TEXT.md) PSRAM отдаёт только по байту (ps_map.v): 160 байт —
// 67 мкс, дольше двух строк точек. Поэтому строку знаков sr + 1 берём
// заранее, пока показывается строка sr: по 12 байт на строку точек, 5 мкс.
// Целиком сразу — только первая строка кадра, в рамке сверху.
reg  [9:0] tc_wa = 10'd0, tc_ra = 10'd0;
reg  [7:0] tc_wd = 8'd0;
reg        tc_we = 1'b0;
wire [7:0] tc_q;
bram_sdp #(.AW(10), .DW(8)) tc (
    .wclk(clk), .we(tc_we), .wa(tc_wa), .wd(tc_wd),
    .rclk(clk), .re(1'b1), .ra(tc_ra), .q(tc_q));

// ---------------------------------------------------------------- автомат
localparam [3:0] S_IDLE = 4'd0, S_SKIP = 4'd1, S_ROW = 4'd2, S_FNT = 4'd3,
                 S_C2 = 4'd5, S_C3 = 4'd6, S_C4 = 4'd7, S_C5 = 4'd8,
                 S_C6 = 4'd9, S_ATTR = 4'd10, S_B9 = 4'd11;
reg  [3:0]  st = S_IDLE;
reg  [15:0] ap = 16'd0;                 // адрес экрана: следующий байт, который берём
reg  [4:0]  rb = 5'd0;                  // строка буфера экрана, в которой ap
reg  [4:0]  skip = 5'd0;
reg  [7:0]  i = 8'd0;                   // знакоместо / байт шрифта
reg  [7:0]  ni = 8'd0;                  // байт строки знаков, которую берём (0..160)
reg         first = 1'b0;               // строка знаков 0 кадра — целиком
reg  [8:0]  ln = 9'd400;
reg  [4:0]  sr = 5'd0;
reg  [4:0]  fc = 5'd0;
reg  [7:0]  code = 8'd0, fnt_raw = 8'd0, fnt_r = 8'd0;
reg         fl = 1'b0;                  // пакет заявлен или идёт
reg  [2:0]  nb = 3'd0;                  // пакетов шрифта заявлено
wire        cb = sr[0];                 // половина tc текущей строки знаков
wire [22:0] ap_ps;
ps_map apm (.l({3'd0, ap}), .p(ap_ps));
assign busy = fl | (st != S_IDLE && st != S_SKIP);

// Подкачка — по байту, не больше 12 за строку точек (nl): 12 x 15 > 160, к
// последней строке точек следующая строка знаков вся в tc. Пакеты здесь не
// окупаются: 12 байт — 5 мкс и по байту, а расчёт длины пакета (граница 1 КБ,
// видеопамять) стоил ~80 LUT4.
reg  [3:0]  nl = 4'd0;
wire        nx_want = ni != 8'd160 && (first || (sr != 5'd24 && nl != 4'd12));
// половина, в которую идёт подкачка: первая строка — в текущую (0), иначе — в другую
wire        nbuf = first ? cb : ~cb;

wire        go_line = (ln != 9'd400) && ({1'b0, ln[8:1]} <= {1'b0, cr} + 9'd1);
wire        last_ch = (i == 8'd79);
wire        cur_here = cur_on && fc[3] && sr == crow && i[6:0] == ccol && ln[3:1] == 3'b111;
// цвет — tc_q в S_C6
wire        blink_off = blink_on && tc_q[7] && fc[4];
wire [7:0]  fnt = cur_here ? 8'hFF : blink_off ? 8'h00 : fnt_raw;

always @(posedge clk) begin
    lb_we <= 1'b0;
    tc_we <= 1'b0;
    if (reset) begin
        st <= S_IDLE; f_req <= 1'b0; fl <= 1'b0; ln <= 9'd400; fr_seen <= fr_s[2];
    end
    else begin
        if (f_go) f_req <= 1'b0;
        if (f_done) fl <= 1'b0;
        case (st)
        S_IDLE:
            if (fr_s[2] != fr_seen && !fl) begin
                fr_seen <= fr_s[2];
                fc   <= fc + 5'd1;
                ap   <= base; rb <= 5'd0; skip <= top; i <= 8'd0;
                ln   <= 9'd0; sr <= 5'd0; ni <= 8'd0; first <= 1'b1;
                st   <= (top != 5'd0) ? S_SKIP : S_IDLE;
            end
            else if (en && go_line && !fl) begin
                i <= 8'd0; nb <= 3'd0; nl <= 4'd0;
                st <= S_ROW;
            end
        S_SKIP: begin                    // ap += 160 на каждую строку до верхней
            ap <= ap + 16'd1;
            if (i == 8'd159) begin
                i <= 8'd0; rb <= rb + 5'd1; skip <= skip - 5'd1;
                if (skip == 5'd1) st <= S_IDLE;
            end
            else i <= i + 8'd1;
        end
        S_ROW: begin                     // подкачка строки знаков в tc, пакетами
            if (f_rvalid) begin
                tc_we <= 1'b1;
                tc_wa <= {nbuf, 1'b0, ni[0], ni[7:1]};
                tc_wd <= rdata;
                ni    <= ni + 8'd1;
                if (ni == 8'd159) begin
                    if (rb == 5'd24) begin ap <= base; rb <= 5'd0; end
                    else begin ap <= ap + 16'd1; rb <= rb + 5'd1; end
                end
                else ap <= ap + 16'd1;
            end
            if (!fl && !f_done && !f_rvalid) begin
                if (!nx_want) begin
                    if (first) begin first <= 1'b0; ni <= 8'd0; end
                    st <= S_FNT;
                end
                else begin
                    fl <= 1'b1; f_req <= 1'b1; f_addr <= ap_ps; f_len <= 7'd1; nl <= nl + 4'd1;
                end
            end
        end
        S_FNT: begin                     // строка точек шрифта: 256 байт, 4 пакета
            if (f_rvalid) begin
                tc_we <= 1'b1;
                tc_wa <= {1'b0, 1'b1, i};
                tc_wd <= rdata;
                i     <= i + 8'd1;
            end
            if (!fl && !f_done) begin
                if (nb == 3'd4) begin tc_ra <= {cb, 9'd0}; st <= S_C2; end
                else begin
                    fl <= 1'b1; f_req <= 1'b1; f_len <= 7'd64; nb <= nb + 3'd1;
                    f_addr <= {4'd0, 3'd2, 4'h1, ln[3:0], nb[1:0], 6'd0};
                end
            end
        end
        // ---- знакоместо i: код, байт шрифта по коду, цвет
        S_C2: st <= S_C3;                                      // tc отдаёт тактом позже
        S_C3: begin code <= tc_q; tc_ra <= {2'b01, tc_q}; st <= S_C4; end
        S_C4: begin tc_ra <= {cb, 2'b01, i[6:0]}; st <= S_C5; end
        S_C5: begin fnt_raw <= tc_q; st <= S_C6; end
        S_C6: begin                                            // tc_q — цвет
            fnt_r    <= fnt;
            lb_we    <= 1'b1;
            lb_waddr <= {ln[1:0], 2'b00, i[6:0]};
            lb_wdata <= fnt;
            st       <= S_ATTR;
        end
        S_ATTR: begin
            lb_we    <= 1'b1;
            lb_waddr <= {ln[1:0], 2'b01, i[6:0]};
            lb_wdata <= tc_q;
            st       <= S_B9;
        end
        S_B9: begin
            lb_we    <= 1'b1;
            lb_waddr <= {ln[1:0], 2'b10, i[6:0]};
            lb_wdata <= {7'd0, cur_here | (code[7:5] == 3'b110 & fnt_r[0])};
            if (last_ch) begin
                ln <= ln + 9'd1;
                if (ln[3:0] == 4'd15) begin sr <= sr + 5'd1; ni <= 8'd0; end
                st <= S_IDLE;
            end
            else begin
                i <= i + 8'd1; tc_ra <= {cb, 2'b00, i[6:0] + 7'd1}; st <= S_C2;
            end
        end
        default: st <= S_IDLE;
        endcase
    end
end
endmodule
`default_nettype wire
