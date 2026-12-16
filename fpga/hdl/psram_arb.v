// rev5: кто и когда ходит в PSRAM (psram.v) — всё, что в rev4 лежало в DD6B
// (doc/NEXT.md, 16).
//
// ЗАЯВИТЕЛИ (по старшинству — Q, P, C, F, X):
//   Q — записи процессора в зеркало ОЗУ. Байт и адрес sram_ctl.v отдаёт в тот
//        такт строба, когда сам взял бы его в статику (m_stb); здесь очередь на
//        8 записей. Отметка «строка экрана грязная» (w_mark, для fb_snap.v) —
//        когда байт лёг в PSRAM, не раньше: снимок, прочитавший строку до
//        этого, снимет её ещё раз. Запись, до которой луч машины не дошёл
//        (pt от fb_snap.v в такт m_stb), вторым шагом ложится и в снимок
//        кадра: 80000h + чётность x 10000h + тот же байт строки, что в зеркале;
//   C — снимок кадра (fb_snap.v): пакеты чтения зеркала и записи снимка,
//        одиночные записи бордюра, номера кадра и звука;
//   F — выборка VGA (fb_pfetch.v или txt_fetch.v): пакеты чтения;
//   P — проигрыватель PCM (pcm.v): пара байт кольца (левый, правый) одним
//        пакетом. По старшинству — сразу за Q (05.11.2026): у него 22,7 мкс
//        на отсчёт, и за выборкой VGA (три пакета на строку) он мог не успеть;
//        худшее ожидание теперь — идущий пакет (3 мкс) и очередь Q;
//   X — ESP (esp_mem.v): байт чтения или записи, ждать может дольше всех.
// Адреса C и F — адреса PSRAM, они сами знают раскладку. P, X и Q дают
// логический адрес «DD6B» {страница, A15..A0} — его переводит ps_map.v.
//
// ЗАЯВКА: k_req держать, пока не придёт k_go; адрес, длину и направление —
// до k_done (арбитр своих копий не держит). Дальше — k_wnext (байт записи взят, следующий — на k_wdata
// через такт), k_rvalid с байтом на rdata, k_done — пакет закончен.
// Владелец PSRAM меняется только между пакетами: пакет не длиннее 64 байт
// (tCEM), и на нём стоит всё остальное, — до 3 мкс.
`default_nettype none
module psram_arb #(
    parameter integer T_PU = 7500
) (
    input  wire        clk,
    input  wire        reset,
    output wire        ready,
    // Q: записи процессора в зеркало (sram_ctl.v)
    input  wire        m_stb,
    input  wire [15:0] m_a,                // адрес процессора
    input  wire [7:0]  m_d,
    input  wire        m_pt,               // дописать и в снимок (fb_snap.v, pt)
    input  wire        m_pp,               // чётность снимка (сейчас, не в такт m_stb)
    output reg         w_mark = 1'b0,      // байт видеопамяти лёг: строка памяти w_row
    output reg  [7:0]  w_row = 8'd0,
    output reg  [7:0]  q_full = 8'd0,      // записей, не влезших в очередь
    // C: снимок
    input  wire        c_req,
    input  wire        c_wr,
    input  wire [22:0] c_addr,
    input  wire [6:0]  c_len,
    input  wire [7:0]  c_wdata,
    input  wire        c_lock,             // кусок снимка прочитан, не записан: только C
    output reg         c_go = 1'b0,
    output wire        c_wnext,
    output wire        c_rvalid,
    output wire        c_done,
    // F: выборка
    input  wire        f_req,
    input  wire [22:0] f_addr,
    input  wire [6:0]  f_len,
    output reg         f_go = 1'b0,
    output wire        f_rvalid,
    output wire        f_done,
    // P: PCM, байт
    input  wire        p_req,
    input  wire [18:0] p_addr,
    output reg         p_go = 1'b0,
    output wire        p_rvalid,           // байт пары — на rdata
    output wire        p_done,
    // X: ESP, байт
    input  wire        x_req,
    input  wire        x_wr,
    input  wire [18:0] x_addr,
    input  wire        x_raw,              // адрес — PSRAM 80000h + x_addr, без ps_map; чтение — 2 байта
    input  wire [7:0]  x_wdata,
    output reg         x_go = 1'b0,
    output wire        x_rvalid,           // байт чтения X — на rdata
    output wire        x_done,             // чтение — байт на rdata
    output wire [7:0]  rdata,
    // к выводам
    output wire        ps_cs_n,
    output wire        sclk_en,
    output wire [3:0]  ps_io_o,
    output wire [3:0]  ps_io_oe,
    input  wire [3:0]  ps_io_i
);
// ---------------------------------------------------------------- очередь Q
// чётность снимка для дописи берётся при выдаче (m_pp): она меняется только в
// гасящих строках, а запись из очереди уходит за единицы микросекунд
reg  [24:0] qm [0:7];                     // {в снимок, A 16, байт 8}
reg  [2:0]  q_wp = 3'd0, q_rp = 3'd0;
reg  [3:0]  q_n = 4'd0;
wire [24:0] q_head = qm[q_rp];


// ---------------------------------------------------------------- PSRAM
localparam [2:0] O_Q = 3'd0, O_C = 3'd1, O_F = 3'd2, O_P = 3'd3, O_X = 3'd4;
reg  [2:0]  own = O_Q;
reg         r_req = 1'b0, fl = 1'b0;
reg  [15:0] r_qa = 16'd0;
reg  [7:0]  r_qd = 8'd0;
reg         r_qt = 1'b0, r_qp = 1'b0;      // Q: дописать в снимок чётности r_qp
reg         q_ph = 1'b0;                   // Q: идёт второй шаг — байт в снимок
wire        ps_busy, ps_wnext, ps_rv, ps_done;
wire [7:0]  ps_wdata = (own == O_Q) ? r_qd : (own == O_C) ? c_wdata : x_wdata;
// Адрес, длина и направление — прямо от владельца, без своих регистров:
// заявитель держит их до конца пакета (C и F меняют адрес только на новой
// заявке, P и X — по своему done, Q — из r_qa). Логические адреса Q, P, X —
// через один ps_map.v.
wire [18:0] l_addr = (own == O_Q) ? {3'd0, r_qa} : (own == O_P) ? p_addr : x_addr;
wire [22:0] l_map;
ps_map lm (.l(l_addr), .p(l_map));
// X с x_raw — окно ESP на PSRAM как есть (снимки кадра, esp_mem.v): 80000h + x_addr,
// чтение — пара байт одним пакетом
wire        x_win  = (own == O_X) && x_raw;
// второй шаг Q: снимок — 80000h + p x 10000h + байт строки, как в зеркале
// (fb_snap.v, snap_a). Видеопамять зеркала — 08000h + тот же байт (ps_map.v):
// разнятся три разряда, их и правим, без второго выбора адреса.
wire [22:0] q_map  = {l_map[22:20], l_map[19] | q_ph, l_map[18:17], l_map[16] | (q_ph & r_qp),
                      l_map[15] & ~q_ph, l_map[14:0]};
wire [22:0] r_addr = (own == O_C) ? c_addr : (own == O_F) ? f_addr : x_win ? {4'd1, x_addr} : q_map;
wire [6:0]  r_len  = (own == O_C) ? c_len  : (own == O_F) ? f_len
                   : ((own == O_P) || (x_win && !x_wr)) ? 7'd2 : 7'd1;
wire        r_wr   = (own == O_Q) | ((own == O_C) & c_wr) | ((own == O_X) & x_wr);

psram #(.T_PU(T_PU)) mem (
    .clk(clk), .reset(reset), .ready(ready),
    .req(r_req), .req_wr(r_wr), .req_addr(r_addr), .req_len(r_len), .busy(ps_busy),
    .wr_data(ps_wdata), .wr_next(ps_wnext), .rd_data(rdata), .rd_valid(ps_rv), .done(ps_done),
    .ps_cs_n(ps_cs_n), .sclk_en(sclk_en), .ps_io_o(ps_io_o), .ps_io_oe(ps_io_oe), .ps_io_i(ps_io_i)
);

assign c_wnext  = ps_wnext & (own == O_C);
assign c_rvalid = ps_rv    & (own == O_C);
assign c_done   = ps_done  & (own == O_C);
assign f_rvalid = ps_rv    & (own == O_F);
assign f_done   = ps_done  & (own == O_F);
assign p_rvalid = ps_rv    & (own == O_P);
assign p_done   = ps_done  & (own == O_P);
assign x_done   = ps_done  & (own == O_X);
assign x_rvalid = ps_rv    & (own == O_X);

wire free = !r_req && !fl && ready;
// c_lock (fb_snap.v): кусок строки прочитан из зеркала, а в снимок ещё не
// записан — дальше только C. Запись процессора с дописью легла бы в снимок
// раньше куска, и кусок затёр бы её старым байтом.
wire go_q = free && !c_lock && (q_n != 4'd0);
wire go_p = free && !c_lock && !go_q && p_req;
wire go_c = free && (c_lock || (!go_q && !p_req)) && c_req;
wire go_f = free && !c_lock && !go_q && !p_req && !c_req && f_req;
wire go_x = free && !c_lock && !go_q && !p_req && !c_req && !f_req && x_req;

always @(posedge clk) begin
    c_go <= 1'b0; f_go <= 1'b0; p_go <= 1'b0; x_go <= 1'b0;
    w_mark <= 1'b0;
    if (reset) begin
        r_req <= 1'b0; fl <= 1'b0; q_wp <= 3'd0; q_rp <= 3'd0; q_n <= 4'd0; q_ph <= 1'b0;
    end
    else begin
        // очередь: приём и выдача в одном такте — обе
        if (m_stb) begin
            if (q_n != 4'd8) begin qm[q_wp] <= {m_pt, m_a, m_d}; q_wp <= q_wp + 3'd1; end
            else if (~&q_full) q_full <= q_full + 8'd1;
        end
        q_n <= q_n + ((m_stb && q_n != 4'd8) ? 4'd1 : 4'd0) - (go_q ? 4'd1 : 4'd0);
        if (go_q) q_rp <= q_rp + 3'd1;

        if (r_req && ps_busy) begin r_req <= 1'b0; fl <= 1'b1; end
        if (ps_done) begin
            fl <= 1'b0;
            if (own == O_Q && !q_ph && r_qa[15]) begin w_mark <= 1'b1; w_row <= r_qa[7:0]; end
            // байт лёг в зеркало — тот же байт в снимок, сразу, без арбитража
            if (own == O_Q && !q_ph && r_qt) begin q_ph <= 1'b1; r_req <= 1'b1; end
            else q_ph <= 1'b0;
        end

        if (go_q) begin
            own <= O_Q; r_req <= 1'b1; r_qa <= q_head[23:8]; r_qd <= q_head[7:0];
            r_qt <= q_head[24] & q_head[23]; r_qp <= m_pp;
        end
        else if (go_p) begin own <= O_P; r_req <= 1'b1; p_go <= 1'b1; end
        else if (go_c) begin own <= O_C; r_req <= 1'b1; c_go <= 1'b1; end
        else if (go_f) begin own <= O_F; r_req <= 1'b1; f_go <= 1'b1; end
        else if (go_x) begin own <= O_X; r_req <= 1'b1; x_go <= 1'b1; end
    end
end
endmodule
`default_nettype wire
