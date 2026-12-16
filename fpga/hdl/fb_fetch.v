// Выборка строк экрана из снимка кадра в строчный буфер проигрывателя —
// доработка rev4 под буфер кадра (doc/REV4-FB-MOD.md), вместо vid_fetch.v.
//
// ЧТО ИНАЧЕ. Прежняя выборка читала живое зеркало через счётчики 74HC590 —
// только вперёд, с подводом к началу кадра, — и видела записи программы,
// сделанные уже после того, как машина эту строку показала. Здесь адрес статики
// произвольный (sram_ctl.v), а читаем снимок кадра, снятый под лучом машины
// (fb_copy.v): страница 1 или 2 по чётности кадра, который выбрал проигрыватель
// (vid_play.v, «ВЫБОР КАДРА»). Снимок лежит по строкам памяти; какая строка
// памяти показана на строке экрана y, говорит карта снимка (fb_copy.v): на
// строку — сперва байт карты, потом 128 байт строки.
//
// ТЕМП — КАК У vid_fetch.v: кадр начинается с frame_tog проигрывателя, строка
// r выбирается, пока показ не дальше r - (2^RING_BITS - 1). И ещё одно условие:
// строку кадра, который машина рисует сейчас (чётность done_par), берём только
// снятой — r < done_y. Кадр другой чётности снят целиком.
`default_nettype none
module fb_fetch #(
    parameter RING_BITS = 5
) (
    input  wire        clk,                // 50 МГц
    input  wire        reset,
    // проигрыватель (такт точки)
    input  wire        frame_tog,          // начался кадр показа
    input  wire        sel_par,            // чётность выбранного кадра машины, вместе с frame_tog
    input  wire [7:0]  cur_row,            // строка картинки на экране сейчас
    output reg  [8:0]  fetched = 9'd0,     // строк кадра готово
    // снимок (fb_copy.v)
    input  wire [8:0]  done_y,
    input  wire        done_par,
    // статика (sram_ctl.v)
    output reg         rd_req = 1'b0,
    output reg  [18:0] addr = 19'd0,
    input  wire        take,               // заявка принята (sram_ctl.v)
    input  wire        ack,
    input  wire [7:0]  rdata,
    // rev5, текстовый режим: hold — новых строк не начинать (порт статики
    // отдаётся txt_fetch.v, когда busy снят)
    input  wire        hold,
    output wire        busy,
    // строчный буфер
    output reg         lb_we = 1'b0,
    output reg  [RING_BITS+6:0] lb_waddr = 0,  // {строка, слой 2, колонка 5}
    output reg  [7:0]  lb_wdata = 8'd0,
    output reg  [7:0]  lb_row = 8'd0,      // строка картинки этой записи (scr_buf.v)
    output reg  [7:0]  scroll_now = 8'd0   // прокрутка выбранного кадра: строка памяти на y = 0 (scr_buf.v)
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

reg        p = 1'b0;                       // чётность кадра, который выбираем
reg  [8:0] r = 9'd256;
reg  [6:0] i = 7'd0;
reg        m = 1'b1;                       // 1 — следующим читаем байт карты строки r
reg  [7:0] row = 8'd0;                     // строка памяти строки r
reg        fl = 1'b0;                      // чтение в пути: принято, байта ещё нет
reg        fl_m = 1'b0;                    // это байт карты
reg  [6:0] fl_i = 7'd0;
reg  [8:0] fl_r = 9'd0;
wire [8:0] lim   = {1'b0, cr} + ((9'd1 << RING_BITS) - 9'd1);
wire       ready = (p != done_par) || (r < done_y);

// Строка: байт карты (ждём его — от него адрес), потом 128 чтений подряд:
// следующее заявляем по приёму предыдущего, байт пишем в кольцо по его концу.
wire row_go = r != 9'd256 && r <= lim && ready && !hold;
assign busy = rd_req | fl;
always @(posedge clk) begin
    lb_we <= 1'b0;
    if (reset) begin
        fr_seen <= fr_s[2]; r <= 9'd256; fetched <= 9'd0; rd_req <= 1'b0; fl <= 1'b0;
    end
    else begin
        if (take) begin
            fl <= 1'b1; fl_m <= m; fl_i <= i; fl_r <= r;
            if (m) rd_req <= 1'b0;                  // адрес строки — из байта карты
            else if (i == 7'd127) begin rd_req <= 1'b0; i <= 7'd0; m <= 1'b1; r <= r + 9'd1; end
            else begin
                i    <= i + 7'd1;
                addr <= {p ? 3'd2 : 3'd1, 1'b0, i + 7'd1, row};
            end
        end
        if (ack) begin
            fl <= take;
            if (fl_m) begin
                row  <= rdata;
                m    <= 1'b0;
                if (fl_r == 9'd0) scroll_now <= rdata;
                addr   <= {p ? 3'd2 : 3'd1, 1'b0, 7'd0, rdata};
                rd_req <= 1'b1;
            end
            else begin
                lb_we    <= 1'b1;
                lb_waddr <= {fl_r[RING_BITS-1:0], fl_i};
                lb_wdata <= rdata;
                lb_row   <= fl_r[7:0];
                if (fl_i == 7'd127) fetched <= fl_r + 9'd1;
            end
        end
        if (fr_s[2] != fr_seen && !rd_req && !fl && !take && !ack) begin
            // новый кадр показа: начатое чтение доводим, новое — с нуля
            fr_seen <= fr_s[2];
            p       <= sp_s[2];
            r       <= 9'd0;
            fetched <= 9'd0;
            i       <= 7'd0;
            m       <= 1'b1;
        end
        else if (!rd_req && !fl && !take && !ack && m && row_go) begin
            addr   <= {p ? 3'd2 : 3'd1, 1'b1, 7'd0, r[7:0]};
            rd_req <= 1'b1;
        end
    end
end
endmodule
`default_nettype wire
