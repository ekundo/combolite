// rev5: порт двойной буферизации VGA и блиттера (doc/DBUF.md, fb_snap.v,
// doc/programming/blitter.md).
//
// Запись, разряд 7 = 0: разряд 0 — режим (1 — VGA показывает только готовые
// кадры), разряд 1 — «кадр готов» (present), разряд 2 — слой блиттера
// поверх слоя процессора (lay; действует, пока признак g, top.v). Вход в
// режим сам объявляет кадр готовым.
// Запись, разряд 7 = 1 — ПОЧТОВЫЙ ЯЩИК к ESP (02.12.2026): разряды 6..0 —
// слово блиттеру (INIT: 80h|p, затем 90h|n; STOP: FFh). Очередь на два слова:
// INIT из двух записей проходит без ожидания между ними. Третье слово до того,
// как ESP забрала очередь, вытесняет старшее. ESP забирает очередь журналом
// (выдача 53h, top.v): в такт take снимок — в snap_*, очередь пуста.
// Чтение: 0101 g m busy on — старшая тетрада 5 отличает плату от пустого
// порта (FFh). busy — плата снимает кадр или ждёт, пока VGA перейдёт на
// прошлый: рисовать дальше можно, когда он снят. m — в ящике есть слово,
// ESP его ещё не забрала. g — блиттер готов: ESP сказала, что он есть, и она
// жива (top.v).
// Сброс машины режим снимает: упавшая программа не оставит VGA стоять. Ящик
// сброс не трогает: STOP после сброса программа шлёт сама.
`default_nettype none
module db_port #(
    parameter [7:0] PORT = 8'h3F
) (
    input  wire       clk,
    input  wire       reset,             // сброс машины или включение
    input  wire [7:0] port,
    input  wire       iord,
    input  wire       iowr_reg,
    input  wire [7:0] din,
    input  wire       busy,
    input  wire       g,                 // блиттер готов
    output wire [7:0] dout,
    output wire       dout_oe,
    output reg        on = 1'b0,
    output reg        present = 1'b0,    // импульс в такт
    output reg        lay = 1'b0,        // слой блиттера
    // ящик: ESP забирает (take) — снимок очереди
    input  wire       take,
    output reg  [1:0] snap_n = 2'd0,     // слов в снимке, 0..2
    output reg  [6:0] snap_old = 7'd0,   // раньше записанное (при snap_n = 2)
    output reg  [6:0] snap_new = 7'd0    // последнее
);
wire sel = (port == PORT);
wire wr  = iowr_reg && sel;
reg  [1:0] mb_n = 2'd0;
reg  [6:0] mb_old = 7'd0, mb_new = 7'd0;
assign dout_oe = iord & sel;
assign dout    = {4'h5, g, mb_n != 2'd0, busy, on};
always @(posedge clk) begin
    present <= 1'b0;
    if (reset) begin on <= 1'b0; lay <= 1'b0; end
    else if (wr && !din[7]) begin
        on      <= din[0];
        present <= din[0] & din[1];
        lay     <= din[2];
    end
    if (take) begin
        snap_n <= mb_n; snap_old <= mb_old; snap_new <= mb_new;
    end
    // запись в такт take — уже в новую очередь
    if (wr && din[7]) begin
        mb_old <= mb_new; mb_new <= din[6:0];
        mb_n   <= take ? 2'd1 : (mb_n == 2'd2 ? 2'd2 : mb_n + 2'd1);
    end
    else if (take) mb_n <= 2'd0;
end
endmodule
`default_nettype wire
