// rev5: ESP читает и пишет статику — заливка квазидиска из образа на карте и
// выгрузка изменённого обратно (doc/NEXT.md, 13).
//
// МЕСТО В СТОПКЕ. Перенос блока в ide_remote.v (команды 0x50..0x55, 256 слов
// между буфером сектора и «приводом») в rev5 ходит сюда: привода нет, а слово
// регистра данных — это два байта статики по указателю. Указатель ставит
// ESP командой 0x5A + 3 байта, после каждого слова он прибавляет 2. Так
// образ идёт по SPI теми же буферами по 512 байт, что и сектор винта, и
// скорость SPI не зависит от того, когда статика свободна: буфер наполняется
// на полной скорости, а в статику ложится собственными циклами sram_ctl.v.
//
// АДРЕС — КАК У ПРОЦЕССОРА: {микросхема, страница 3, A15..A0}. Статика
// подключена с перестановкой: строка и столбец ~ШАП, как их брали защёлки
// rev4 (sram_ctl.v, shap_demux.v). Перестановку делаем здесь, и образ
// квазидиска на карте лежит в порядке адресов процессора — тот же, что у
// эмуляторов и у программ, читающих квазидиск на самом «Векторе». Зеркало
// ОЗУ (DD6B, страница 0) читается так же, в порядке адресов «Вектора».
//
// Байт по указателю — старший байт слова: в буфере и по SPI слово идёт
// старшим байтом вперёд (ide_remote.v, P_BUF_RD), и поток байт по SPI
// совпадает с порядком байт в статике.
//
// ОКНО НА PSRAM КАК ЕСТЬ (разряд 20 указателя, rev5, 05.11.2026). Снимки
// кадра лежат в PSRAM выше 512 КБ (fb_snap.v), логический адрес «DD6B» туда
// не достаёт. С разрядом 20 (и 19 — микросхема 1) адрес — PSRAM 80000h +
// A18..A0, без перестановок ps_map.v (psram_arb.v, x_raw). Слово там читается
// одним пакетом в два байта (PAIR): адреса подряд, указатель чётный; ack —
// каждый пришедший байт. Так ESP забирает кадр (doc/NEXT.md 16.2).
//
// КАРТА ИЗМЕНЁННЫХ БЛОКОВ. Записи процессора в квазидиск (DD6) отмечают блок
// 32 КБ: {страница 3, A15}, 16 блоков на оба квазидиска. ESP читает карту
// командой 0x5B, два байта, и каждый байт гасится в тот такт, когда
// уходит в SPI (kd_load): запись, пришедшая позже, останется отмеченной до
// следующего опроса. Свои записи ESP карту не трогают.
`default_nettype none
module esp_mem #(
    parameter PAIR = 1'b0
) (
    input  wire        clk,
    input  wire        por,
    // указатель: {микросхема, страница 3, A15..A0}
    input  wire        ptr_ld,
    input  wire [20:0] ptr_val,
    // слово по указателю (перенос блока, ide_remote.v)
    input  wire        start,
    input  wire        wr,
    input  wire [15:0] wdata,
    output wire [15:0] rdata,
    output wire        busy,
    output reg         done = 1'b0,
    // к sram_ctl.v
    output reg         x_rd_req = 1'b0,
    output reg         x_wr_req = 1'b0,
    output wire [19:0] x_addr,
    // rev5 с PSRAM: микросхема 1 («DD6B») — это PSRAM (psram_arb.v, заявитель
    // X), адрес туда — логический, без перестановки статики: {страница, A15..A0}
    output wire        x_chip,
    output wire [18:0] x_laddr,
    output wire        x_raw,             // окно на PSRAM как есть
    output wire        x_pair,            // чтение слова одним пакетом: ack — по байту
    output wire [7:0]  x_wdata,
    input  wire        x_take,
    input  wire        x_ack,
    input  wire [7:0]  x_rdata,
    // карта изменённых блоков
    input  wire        kd_mark,
    input  wire [3:0]  kd_idx,
    input  wire        kd_start,          // команда 0x5B: выдача с первого байта
    input  wire        kd_load,           // байт kd_byte уходит в SPI
    output wire [7:0]  kd_byte
);
reg [20:0] ptr = 21'd0;
reg        half = 1'b0;                   // 0 — старший байт слова, 1 — младший
reg        run = 1'b0;
reg        w = 1'b0;
reg [7:0]  rd_hi = 8'h00;
assign busy = run;
// Младший байт — прямо регистр байта sram_ctl.v: done приходит тактом позже
// x_ack, а следующее чтение кончится там не раньше чем через RD_SAMPLE + 2
// такта; ide_remote.v берёт слово по done. Слово записи держит ide_remote
// (cyc_wdata) до следующего цикла — копия не нужна.
assign rdata = {rd_hi, x_rdata};

// перестановка адреса процессора в адрес статики (sram_ctl.v: {строка, столбец})
wire [15:0] a = ptr[15:0];
assign x_addr  = {ptr[19:16],
                  ~a[13], a[1], a[0], a[12], a[11], a[10], a[9], a[8],
                  ~a[14], a[15], a[7], a[6], a[5], a[4], a[3], a[2]};
assign x_wdata = half ? wdata[7:0] : wdata[15:8];
assign x_chip  = ptr[19];
assign x_laddr = ptr[18:0];
assign x_raw   = ptr[20];
assign x_pair  = PAIR && ptr[20] && ptr[19] && !w;

always @(posedge clk) begin
    done <= 1'b0;
    if (por) begin
        run <= 1'b0; x_rd_req <= 1'b0; x_wr_req <= 1'b0; half <= 1'b0;
    end
    else begin
        if (ptr_ld && !run) ptr <= ptr_val;
        if (start && !run) begin
            run <= 1'b1; half <= 1'b0; w <= wr;
            x_rd_req <= ~wr; x_wr_req <= wr;
        end
        if (x_take) begin x_rd_req <= 1'b0; x_wr_req <= 1'b0; end
        if (x_ack && run) begin
            if (!w && !half) rd_hi <= x_rdata;
            ptr <= ptr + 21'd1;
            if (half) begin run <= 1'b0; done <= 1'b1; end
            else begin half <= 1'b1; x_rd_req <= ~w & ~x_pair; x_wr_req <= w; end
        end
    end
end

// ------------------------------------------------- карта изменённых блоков
reg [15:0] kd_map = 16'd0;
reg        kd_sel = 1'b0;
// spi_slave берёт новый байт ответа и после последнего байта посылки (спад SCK
// за восьмым фронтом, пока CS ещё низкий): за два байта карты приходит третий
// kd_load. Он гасил байт 0 вторично, и отметка, пришедшая между вторым и
// третьим, терялась. После второго kd_load гасить больше нечего (tb_emu_race.v).
reg        kd_over = 1'b0;
assign kd_byte = kd_sel ? kd_map[15:8] : kd_map[7:0];
wire [15:0] kd_set = kd_mark ? (16'd1 << kd_idx) : 16'd0;
wire [15:0] kd_clr = (!kd_load || kd_over) ? 16'd0 : kd_sel ? 16'hFF00 : 16'h00FF;
always @(posedge clk) begin
    if (por) begin kd_map <= 16'd0; kd_sel <= 1'b0; kd_over <= 1'b0; end
    else begin
        kd_map <= (kd_map & ~kd_clr) | kd_set;
        if (kd_start)     begin kd_sel <= 1'b0; kd_over <= 1'b0; end
        else if (kd_load) begin kd_sel <= ~kd_sel; if (kd_sel) kd_over <= 1'b1; end
    end
end
endmodule
`default_nettype wire
