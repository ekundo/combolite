// rev5: регистры текстового режима 80x25 (doc/TEXT.md, «Порты»).
//
// «Вектор» пишет номер регистра в порт PORT, значение — в PORT + 1; чтение
// PORT — состояние {1010000, режим включён}. Экран — в ОЗУ программы: его
// плата берёт из зеркала (txt_fetch.v), портов на каждый знак нет.
//
// Палитра — 16 ячеек по 6 разрядов, как у EGA. Сама память ячеек — в
// проигрывателе (vid_play.v, читает её такт точки), сюда — только порт
// записи. Цвета EGA по включению платы ставит счётчик pi: 16 тактов после
// сброса пишет стандартную палитру.
//
// После сброса «Вектора» (reset) режим выключается: программа после ВВОД
// ждёт обычной картинки. Запись палитры «Вектора» (порты 0Ch-0Fh: «Вектор»
// дешифрирует их не полностью) тоже выключает его: так ставит свои цвета
// почти любая игра, а консольным программам палитра не нужна. Игра, запущенная
// из текстового режима, показывается графикой; драйвер TEXT.COM включит режим
// обратно, когда ОС снова будет ждать клавишу. Программа, что гасит телевизор
// палитрой, пишет её до включения режима. Остальное держится до выключения
// платы.
`default_nettype none
module txt_regs #(
    parameter [7:0] PORT = 8'h3D,
    parameter [7:0] PAL  = 8'h0C          // палитра «Вектора»: 0Ch-0Fh, как у vid_rec.v
) (
    input  wire        clk,
    input  wire        por,               // включение платы
    input  wire        reset,             // сброс «Вектора»
    // шина «Вектора»
    input  wire [7:0]  port,
    input  wire        iord,
    input  wire        iowr_reg,
    input  wire [7:0]  din,
    output wire [7:0]  dout,
    output wire        dout_oe,
    // регистры
    output reg  [2:0]  mode = 3'd0,       // 0 — текст, 1 — курсор, 2 — мигание
    output reg  [15:0] base = 16'd0,      // адрес экрана в ОЗУ
    output reg  [4:0]  top = 5'd0,        // верхняя строка
    output reg  [6:0]  ccol = 7'd0,       // курсор
    output reg  [4:0]  crow = 5'd0,
    output reg  [3:0]  bord = 4'd0,       // цвет рамки (ячейка палитры)
    // запись палитры (vid_play.v)
    output reg         pal_we = 1'b0,
    output reg  [3:0]  pal_wa = 4'd0,
    output reg  [5:0]  pal_wd = 6'd0,
    // состояние для ESP (блок диагностики 6)
    output wire [63:0] diag
);
// стандартная палитра EGA: {r, g, b (1/3), R, G, B (2/3)}
function [5:0] ega_def;
    input [3:0] i;
    case (i)
        4'd6:    ega_def = 6'h14;                        // коричневый, не тёмно-жёлтый
        default: ega_def = i[3] ? {3'b111, i[2:0]} : {3'b000, i[2:0]};
    endcase
endfunction

reg  [3:0] idx  = 4'd0;
reg  [3:0] pidx = 4'd0;
reg  [4:0] pi   = 5'd0;                   // 0..15 — пишем палитру по умолчанию
wire sel_i = (port == PORT);
wire sel_d = (port == PORT + 8'd1);
assign dout_oe = iord & sel_i;
assign dout    = {7'b1010000, mode[0]};

always @(posedge clk) begin
    pal_we <= 1'b0;
    if (por) begin
        mode <= 3'd0; base <= 16'd0; top <= 5'd0; ccol <= 7'd0; crow <= 5'd0;
        bord <= 4'd0; idx <= 4'd0; pidx <= 4'd0; pi <= 5'd0;
    end
    else if (!pi[4]) begin
        pal_we <= 1'b1; pal_wa <= pi[3:0]; pal_wd <= ega_def(pi[3:0]);
        pi <= pi + 5'd1;
    end
    else begin
        if (reset || (iowr_reg && port[7:2] == PAL[7:2])) mode[0] <= 1'b0;
        if (iowr_reg && sel_i) idx <= din[3:0];
        if (iowr_reg && sel_d)
            case (idx)
                4'd0: mode <= din[2:0];
                4'd1: base[7:0] <= din;
                4'd2: base[15:8] <= din;
                4'd3: top <= din[4:0];
                4'd4: ccol <= din[6:0];
                4'd5: crow <= din[4:0];
                4'd6: bord <= din[3:0];
                4'd7: pidx <= din[3:0];
                4'd8: begin
                    pal_we <= 1'b1; pal_wa <= pidx; pal_wd <= din[5:0];
                    pidx <= pidx + 4'd1;
                end
                default: ;
            endcase
    end
end

assign diag = {8'hA5, 4'd0, bord, 3'd0, crow, 1'b0, ccol, 3'd0, top,
               base[15:8], base[7:0], 5'd0, mode};
endmodule
`default_nettype wire
