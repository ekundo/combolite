// USB-мышь «Вектора», интерфейс KTSerg на порту D4h — регистры считает ESP
// (02.12.2026, ради места в rev5 под свод слоёв блиттера; прежний mouse.v
// считал всё сам и стоил 278 LUT-экв.).
//
// РАЗДЕЛЕНИЕ. ESP ведёт накопители, курсор, деление скорости на восемь и
// ограничения (fw/mouse_tab.c) и кладёт сюда готовые байты 16 регистров. Здесь
// — только выдача: порт отвечает мгновенно, как и раньше.
//
// РЕГИСТРЫ СОСТОЯНИЯ (кнопки, курсор, идентификатор) ESP просто обновляет.
//
// РЕГИСТРЫ СМЕЩЕНИЯ (3..7, 9, 10: DELTA) — ПОСЫЛКИ. Чтение забирает посылку
// целиком (taken), и до следующей регистр читается нулём: «с прошлого чтения
// не двигалась». Новую посылку ESP кладёт в теневую копию, и при переключении
// она ложится, только если прошлую уже забрали; иначе прошлая лежит дальше, а
// новая пропадает. В такт переключения прежние taken уходят в журнал
// (log_taken): ESP узнаёт ровно, какие посылки легли, и пропавшие возвращает в
// накопитель. Так каждое движение отдаётся ровно один раз, без гонок между
// чтением «Вектора» и записью ESP. Остаток сверх 127 ESP держит у себя и кладёт
// следующей посылкой, как прежде отдавал следующим чтением.
//
// РЕГИСТР 0, разряд 0 — младший разряд X для режима 512, обновляется при
// чтении регистра 1: значение даёт ESP (x8), защёлка здесь.
//
// УПРАВЛЯЮЩЕЕ СЛОВО (запись D4h): разряд 5 — выключить и сбросить, 3..0 —
// номер регистра. Сброс поднимает rst_seen (ESP видит его в журнале и
// обнуляет своё) и до следующего переключения даёт значения после сброса:
// курсор 128/128, идентификатор 6Dh, остальное нули.
`default_nettype none
module mouse #(
    parameter [7:0]  PORT  = 8'hD4,
    parameter [15:0] DELTA = 16'b0000_0110_1111_1000   // 3..7, 9, 10
) (
    input  wire       clk,
    input  wire       reset,
    // шина машины
    input  wire [7:0] port,
    input  wire       iord,
    input  wire       iord_end,
    input  wire       iowr_reg,
    input  wire [7:0] din,
    output wire [7:0] dout,
    output wire       dout_oe,
    // от ESP (ide_remote.v, команда 0x42): байт теневой копии, переключение
    input  wire       t_we,
    input  wire [3:0] t_wa,
    input  wire [7:0] t_wd,
    input  wire       t_commit,
    input  wire       t_present,          // мышь подключена
    input  wire       t_x8,               // для разряда 0 регистра 0
    // журнал для ESP (выдача 0x53): taken в такт последнего переключения
    output reg [15:0] log_taken = 16'd0,
    output reg        rst_seen = 1'b1,    // было управляющее слово со сбросом
    input  wire       rst_ack
);
reg  [7:0] ctrl = 8'hFF;
wire       off  = ctrl[5];
wire [3:0] rsel = ctrl[3:0];
wire       wr_me = iowr_reg & (port == PORT);

reg [15:0] bnk = 16'd0;                   // какая копия регистра показывается
reg [15:0] taken = DELTA;                 // посылка забрана (до первой — нет посылки)
reg        dflt = 1'b1;
reg        xlsb = 1'b0, x8 = 1'b0;
(* syn_ramstyle = "distributed" *) reg [7:0] t [0:31];

wire [7:0] tv = t[{bnk[rsel], rsel}];
reg  [7:0] dv;
always @(*) case (rsel)
    4'd1, 4'd2: dv = 8'd128;
    4'd15:      dv = 8'h6D;
    default:    dv = 8'h00;
endcase
wire [7:0] cur = dflt ? dv
               : (DELTA[rsel] & taken[rsel]) ? 8'h00
               : (rsel == 4'd0) ? {tv[7:1], xlsb} : tv;

wire rd_me = iord & (port == PORT);
reg  rd_mine = 1'b0;
reg  [7:0] q = 8'h00;
wire rd_end = rd_mine & iord_end;
wire rd_beg = rd_me & ~rd_mine;
assign dout    = rd_beg ? cur : q;
assign dout_oe = rd_me & ~off & t_present;

// Чтение забирает посылку в такт начала (rd_beg): тогда же снят и отданный
// байт, так что «что отдали» и «что забрали» — из одной копии. Чтение в такт
// переключения шло из старой копии: забранной там была старая посылка, а
// новая, если легла, ещё не тронута.
wire [15:0] rbit = rd_beg ? (16'd1 << rsel) & DELTA : 16'd0;
// переключение: состояние — всегда, смещение — где посылку забрали
wire [15:0] flip = ~DELTA | taken;

always @(posedge clk) if (t_we) t[{~bnk[t_wa], t_wa}] <= t_wd;

always @(posedge clk)
    if (reset) begin
        ctrl <= 8'hFF; dflt <= 1'b1; rst_seen <= 1'b1;
        rd_mine <= 1'b0; q <= 8'h00; xlsb <= 1'b0;
    end else begin
        if (rd_me)         rd_mine <= 1'b1;
        else if (iord_end) rd_mine <= 1'b0;
        if (!rd_me && !rd_mine) q <= cur;
        if (rd_beg && rsel == 4'd1) xlsb <= x8;
        if (t_commit) begin
            bnk <= bnk ^ flip; x8 <= t_x8;
            log_taken <= taken;
            taken <= (taken | rbit) & ~flip;  // легли — не забраны
            if (!(wr_me && din[5])) dflt <= 1'b0;
        end
        else taken <= taken | rbit;
        if (wr_me) begin
            ctrl <= din;
            // сброс: и непрочитанные посылки — в прошлое (ESP обнулит своё)
            if (din[5]) begin dflt <= 1'b1; xlsb <= 1'b0; rst_seen <= 1'b1; taken <= DELTA; end
        end
        else if (rst_ack) rst_seen <= 1'b0;
    end
endmodule
`default_nettype wire
