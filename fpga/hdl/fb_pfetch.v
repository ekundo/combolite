// rev5: выборка строк экрана из снимка в PSRAM — fb_fetch.v на пакетах
// (doc/NEXT.md, 16). Темп и условия — как там: кадр с frame_tog, строка r —
// пока показ не дальше r - (2^RING_BITS - 1), строку кадра, который машина
// рисует сейчас, — только снятой (r < done_y).
//
// НА СТРОКУ: байт карты (от него адрес строки снимка), потом строка — два
// пакета по 64 байта прямо в строчный буфер. В снимке байт j лежит в порядке
// луча {колонка 5, слой 2} (fb_snap.v), в строчном буфере — i = {слой 2,
// колонка 5}: перестановка — в адресе записи буфера.
//
// ДВОЙНАЯ БУФЕРИЗАЦИЯ (fb_snap.v, db_show): кадр VGA берёт снимок db_par и
// готовности не ждёт — этот снимок стоит, проход пишет в другой. Какой снимок
// показываем сейчас — cur_p: fb_snap.v не начинает проход, пока выборка не
// перешла на db_par.
`default_nettype none
module fb_pfetch #(
    parameter RING_BITS = 5
) (
    input  wire        clk,
    input  wire        reset,
    input  wire        frame_tog,
    input  wire        sel_par,
    input  wire [7:0]  cur_row,
    output reg  [8:0]  fetched = 9'd0,
    input  wire [8:0]  done_y,
    input  wire        done_par,
    input  wire        db_show,
    input  wire        db_par,
    output wire        cur_p,
    // горизонтальная прокрутка снимков (fb_snap.v): кадру VGA — та, что у
    // снимка, который он показывает (vid_play.v берёт её на первой строке)
    input  wire [7:0]  hs0,
    input  wire [7:0]  hs1,
    output reg  [7:0]  hs_now = 8'd0,
    // PSRAM (psram_arb.v, заявитель F)
    output reg         f_req = 1'b0,
    output reg  [22:0] f_addr = 23'd0,
    output reg  [6:0]  f_len = 7'd1,
    input  wire        f_go,
    input  wire        f_rvalid,
    input  wire        f_done,
    input  wire [7:0]  rdata,
    // текстовый режим: hold — новых строк не начинать
    input  wire        hold,
    output wire        busy,
    // строчный буфер
    output reg         lb_we = 1'b0,
    output reg  [RING_BITS+6:0] lb_waddr = 0,
    output reg  [7:0]  lb_wdata = 8'd0,
    output reg  [7:0]  lb_row = 8'd0,
    output reg  [7:0]  scroll_now = 8'd0
);
reg  [2:0] fr_s = 3'b000;
reg  [2:0] sp_s = 3'b000;
reg        fr_seen = 1'b0;
reg  [7:0] cr1 = 8'd0, cr2 = 8'd0, cr = 8'd0;
always @(posedge clk) begin
    fr_s <= {fr_s[1:0], frame_tog};
    sp_s <= {sp_s[1:0], sel_par};
    cr1  <= cur_row;
    cr2  <= cr1;
    if (cr1 == cr2) cr <= cr2;
end

localparam [22:0] SNAP0 = 23'h080000;
reg        p = 1'b0;
reg  [8:0] r = 9'd256;
reg  [1:0] ph = 2'd0;                      // 0 — байт карты, 1, 2 — половины строки
reg  [7:0] row = 8'd0;
reg  [6:0] j = 7'd0;                       // байт строки, который придёт следующим
reg        fl = 1'b0;
wire [8:0] lim   = {1'b0, cr} + ((9'd1 << RING_BITS) - 9'd1);
wire       ready = db_show || (p != done_par) || (r < done_y);
assign cur_p = p;
wire       row_go = r != 9'd256 && r <= lim && ready && !hold;
assign busy = f_req | fl | (ph != 2'd0);

always @(posedge clk) begin
    lb_we <= 1'b0;
    if (reset) begin
        fr_seen <= fr_s[2]; r <= 9'd256; fetched <= 9'd0; f_req <= 1'b0; fl <= 1'b0; ph <= 2'd0;
    end
    else begin
        if (f_go) begin f_req <= 1'b0; fl <= 1'b1; end
        if (f_rvalid) begin
            if (ph == 2'd0) begin
                row <= rdata;
                if (r == 9'd0) scroll_now <= rdata;
            end
            else begin
                lb_we    <= 1'b1;
                lb_waddr <= {r[RING_BITS-1:0], j[1:0], j[6:2]};
                lb_wdata <= rdata;
                lb_row   <= r[7:0];
                j        <= j + 7'd1;
            end
        end
        if (f_done) begin
            fl <= 1'b0;
            if (ph == 2'd2) begin
                ph <= 2'd0; fetched <= r + 9'd1; r <= r + 9'd1;
            end
            else begin
                // следующая половина строки: адрес — из байта карты
                f_req  <= 1'b1; f_len <= 7'd64;
                // (байт карты пришёл с f_rvalid раньше f_done — row уже взят)
                f_addr <= SNAP0 | {6'd0, p, 1'b0, row, ph[0], 6'd0};
                ph     <= ph + 2'd1;
            end
        end
        if (fr_s[2] != fr_seen && !busy && !f_done) begin
            fr_seen <= fr_s[2];
            p       <= db_show ? db_par : sp_s[2];
            hs_now  <= (db_show ? db_par : sp_s[2]) ? hs1 : hs0;
            r       <= 9'd0;
            fetched <= 9'd0;
        end
        else if (!busy && !f_done && row_go) begin
            f_req  <= 1'b1; f_len <= 7'd1; j <= 7'd0;
            f_addr <= SNAP0 | {6'd0, p, 1'b1, 7'd0, r[7:0]};
        end
    end
end
endmodule
`default_nettype wire
