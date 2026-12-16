// Звук для зеркала экрана: средний уровень каждой строки растра, левый и правый,
// с номером кадра машины — ESP отдаёт его браузеру вместе с экраном, и браузер
// играет звук и показывает кадр по одному счёту (www/vscreen.mjs).
//
// УРОВЕНЬ — число единиц на выходе сигма-дельты (audio.v) за строку: у
// модулятора первого порядка оно и есть средний уровень. Строка — 3200 тактов
// 50 МГц, счёт 0..3200, наружу — счёт / 16, 0..200. Среднее за строку —
// заодно и фильтр: меандры AY выше половины частоты строк не заворачиваются в
// шум, как при выборке одной точки.
//
// КАДР — счёт 6 разрядов, +1 на строке растра 0. Отсчёт строки L уходит на
// начале строки L+1 с номером кадра, в котором строка L шла. fc_stb — номер
// нового кадра на его строке 0 (fb_copy.v кладёт его рядом с бордюром).
`default_nettype none
module snd_tap (
    input  wire       clk,
    input  wire       rast_ok,
    input  wire       line_stb,
    input  wire [8:0] line_no,
    input  wire       pdm_l,
    input  wire       pdm_r,
    output reg        s_stb = 1'b0,
    output reg  [8:0] s_line = 9'd0,
    output reg  [5:0] s_fc = 6'd0,
    output reg  [7:0] s_l = 8'd0,
    output reg  [7:0] s_r = 8'd0,
    output reg        fc_stb = 1'b0,
    output reg  [5:0] fc = 6'd0
);
reg [11:0] cl = 12'd0, cr = 12'd0;     // единиц за строку, с насыщением
reg  [8:0] cur = 9'd0;
reg        cur_ok = 1'b0;
// Насыщение — по переносу из того же сумматора, а не «и» по 12 разрядам
// (01.11.2026, ужимка): cl + 1 переносит ровно при cl = FFFh.
wire [12:0] cl_inc = {1'b0, cl} + 13'd1;
wire [12:0] cr_inc = {1'b0, cr} + 13'd1;
always @(posedge clk) begin
    s_stb  <= 1'b0;
    fc_stb <= 1'b0;
    if (line_stb) begin
        s_stb  <= cur_ok;
        s_line <= cur; s_fc <= fc;
        s_l <= cl[11:4]; s_r <= cr[11:4];
        cl <= 12'd0; cr <= 12'd0;
        cur <= line_no; cur_ok <= rast_ok;
        if (line_no == 9'd0) begin fc <= fc + 6'd1; fc_stb <= rast_ok; end
    end
    else begin
        if (pdm_l && !cl_inc[12]) cl <= cl_inc[11:0];
        if (pdm_r && !cr_inc[12]) cr <= cr_inc[11:0];
    end
end
endmodule
`default_nettype wire
