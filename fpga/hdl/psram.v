// Контроллер QSPI PSRAM (ESP-PSRAM64H, IS66WVS8M8FBLL, APS6404L) в режиме QPI —
// rev5, вместо статики DD6B (doc/NEXT.md, 16). Времена — худшие из даташитов:
// tCEM 4 мкс у ISSI (у ESP-PSRAM64H 8), tCHD 20 нс и tCPH 50 нс у ESP-PSRAM64H.
//
// ЗАЧЕМ. Буфер кадра и всё, что лежало в DD6B, уходит в свою память мимо шины
// стороны памяти машины: на ней буфер упирался в окна, которые машина отдаёт
// (стенд tb_fb.v, худшая нагрузка). Здесь только доставка пакетов; кто что
// читает и пишет, решает арбитр выше.
//
// ТАКТ ПАМЯТИ — 50 МГц, САМ clk, сдвинутый на полтакта: на выводе ODDRXE с
// D0 = 0, D1 = sclk_en (rev5_top.v). ODDRXE берёт D0, D1 по фронту SCLK и
// отдаёт их в СЛЕДУЮЩЕМ такте (модель Diamond 3.5, cae_library machxo2
// ODDRXE.v: D0 — первая половина, D1 — вторая), то есть импульс SCLK идёт на
// такт позже, чем поставлен sclk_en. Поэтому CE и линии данных тоже идут через
// регистр (ps_*: Diamond кладёт его в блок ввода-вывода, tCO меньше): всё на
// выводах — на такт позже автомата, и данные меняются по фронту clk, а
// память берёт их по фронту SCLK — через 10 нс, в середине.
// Чтение: память выставляет тетраду по спаду SCLK (это фронт clk), не позже
// tACLK = 7 нс, и держит её до следующего спада плюс tOH = 1,5 нс. Мы берём её
// входным регистром на СЛЕДУЮЩЕМ фронте clk, через 20 нс после спада: окно —
// от tCO вывода SCLK + 7 нс + дорожки до tCO + 21,5 нс. Сдвинутого такта от
// ФАПЧ не нужно, если tCO и дорожки в это укладываются; проверяют стенд с
// задержками выводов (tb_psram.v) и Diamond (сроки выводов ps_*). 25 МГц,
// прежний вариант (полтакта на тетраду), пропускал вдвое меньше: худшая строка
// машины не влезала в 64 мкс (doc/NEXT.md, 16).
//
// ПАКЕТ. Запрос держать, пока не поднимется busy; адрес — до done (его
// тетрады идут на выводы прямо с req_addr). Адрес
// 23 разряда, длина 1..MAXLEN байт. Пакет не пересекает страницу памяти (1 КБ):
// у памяти пакет внутри страницы заворачивается, и данные легли бы не туда —
// это забота того, кто просит. CE низкий не дольше tCEM: у IS66WVS8M8 4 мкс до
// 85 °C (даташит Rev. A, 01/2025, табл. 7.6); пакет чтения из 64 байт держит его
// 2,9 мкс. Запись: байт берётся с wr_data, и тем же тактом поднимается wr_next;
// следующий байт должен стоять на wr_data через такт (на байт два такта).
// Первый байт — на wr_data вместе с запросом. Чтение: rd_valid с байтом на
// rd_data.
//
// ЗАПУСК. После сброса — выдержка T_PU тактов (tPU 150 мкс), затем по SPI
// сброс памяти (66h, 99h) и вход в QPI (35h). Дальше только QPI: чтение EBh с
// W_RD тактами ожидания (6 у IS66WVS8M8 на 104 МГц), запись 38h без ожидания.
`default_nettype none

module psram #(
    parameter integer T_PU   = 7500,     // тактов clk после сброса: 150 мкс при 50 МГц
    parameter integer W_RD   = 6,        // тактов ожидания в чтении QPI (EBh)
    parameter integer MAXLEN = 64        // байт в пакете, не больше (tCEM)
) (
    input  wire        clk,
    input  wire        reset,
    output reg         ready = 1'b0,     // запуск прошёл, можно просить

    input  wire        req,              // пакет: держать (и адрес, длину), пока не поднимется busy
    input  wire        req_wr,
    input  wire [22:0] req_addr,
    input  wire [6:0]  req_len,          // 1..MAXLEN
    output reg         busy = 1'b0,

    input  wire [7:0]  wr_data,
    output reg         wr_next = 1'b0,   // такт: байт с wr_data взят
    output reg  [7:0]  rd_data = 8'd0,
    output reg         rd_valid = 1'b0,  // такт: байт чтения
    output reg         done = 1'b0,      // такт: пакет закончен, CE поднят

    // к выводам: SCLK — через ODDRXE (D0 = 0, D1 = sclk_en)
    output reg         ps_cs_n = 1'b1,
    output reg         sclk_en = 1'b0,
    output reg  [3:0]  ps_io_o = 4'd0,
    output reg  [3:0]  ps_io_oe = 4'd0,
    input  wire [3:0]  ps_io_i
);

localparam [3:0] S_PU = 4'd0, S_SPI = 4'd1, S_GAP = 4'd2, S_IDLE = 4'd3,
                 S_CMD = 4'd4, S_ADDR = 4'd5, S_WAIT = 4'd6, S_WR = 4'd7,
                 S_RD = 4'd8, S_TAIL = 4'd9, S_END = 4'd10, S_HOLD = 4'd11;

reg [3:0]  st = S_PU;
// автомат -> регистр вывода (такт, как у ODDRXE на SCLK)
reg        cs_q = 1'b1;
reg [3:0]  io_q = 4'd0, oe_q = 4'd0;
always @(posedge clk) begin ps_cs_n <= cs_q; ps_io_o <= io_q; ps_io_oe <= oe_q; end
reg [12:0] cnt = 13'd0;
reg [1:0]  init_k = 2'd0;                // команда запуска: 66h, 99h, 35h
reg [7:0]  sh = 8'd0;                    // байт команды по SPI
reg        wr = 1'b0;
reg [7:0]  left = 8'd0;                  // тетрад осталось (чтение) / байт (запись)
reg        nib = 1'b0;                   // 0 — старшая тетрада, 1 — младшая
reg [7:0]  cur = 8'd0;
reg [1:0]  gap = 2'd0;                   // тактов CE вверху после пакета (tCPH)

// Тетрада адреса — прямо с заявки: адрес держит тот, кто просит, до done
// (psram_arb.v), своя копия в 24 триггера не нужна.
wire [23:0] a24 = {1'b0, req_addr};
reg  [3:0]  a_nib;
always @* case (cnt[2:0])
    3'd0: a_nib = a24[23:20];
    3'd1: a_nib = a24[19:16];
    3'd2: a_nib = a24[15:12];
    3'd3: a_nib = a24[11:8];
    3'd4: a_nib = a24[7:4];
    default: a_nib = a24[3:0];
endcase

// Входной регистр (в блоке ввода-вывода) и метка «в этом такте импульс SCLK,
// по спаду которого память выставит тетраду чтения», задержанная на три
// фронта: на первом импульс выходит из ODDRXE, спад — на втором, входной
// регистр берёт тетраду на третьем.
reg [3:0]  io_r = 4'd0;
reg [2:0]  rdv = 3'b000;
reg        rd_pulse = 1'b0;
reg        hi_have = 1'b0;
reg [3:0]  hi = 4'd0;

always @(posedge clk) io_r <= ps_io_i;

always @(posedge clk) begin
    wr_next  <= 1'b0;
    rd_valid <= 1'b0;
    done     <= 1'b0;
    rdv      <= {rdv[1:0], rd_pulse};

    if (rdv[2]) begin
        if (!hi_have) begin hi <= io_r; hi_have <= 1'b1; end
        else begin hi_have <= 1'b0; rd_data <= {hi, io_r}; rd_valid <= 1'b1; end
    end

    if (reset) begin
        st <= S_PU; cnt <= 13'd0; ready <= 1'b0; busy <= 1'b0; rd_pulse <= 1'b0;
        cs_q <= 1'b1; sclk_en <= 1'b0; oe_q <= 4'd0; init_k <= 2'd0;
        rdv <= 3'b000; hi_have <= 1'b0;
    end
    else case (st)
    S_PU: begin
        if (cnt == T_PU[12:0]) begin
            cnt <= 13'd0; st <= S_SPI; sh <= 8'h66; cs_q <= 1'b0;
        end
        else cnt <= cnt + 13'd1;
    end
    S_SPI: begin                         // команда по SPI: SI = IO0, старшим вперёд
        oe_q <= 4'b0001; io_q <= {3'b000, sh[7]}; sclk_en <= 1'b1;
        sh <= {sh[6:0], 1'b0};
        if (cnt == 13'd7) begin cnt <= 13'd0; st <= S_GAP; end
        else cnt <= cnt + 13'd1;
    end
    S_GAP: begin                         // CE вверх между командами, следующая
        sclk_en <= 1'b0;                 // CE — тактом позже: tCHD
        if (cnt == 13'd1) begin cs_q <= 1'b1; oe_q <= 4'd0; end
        if (cnt == 13'd4) begin          // CE вверху 60 нс (tCPH 50)
            cnt <= 13'd0;
            if (init_k == 2'd2) begin st <= S_IDLE; ready <= 1'b1; end
            else begin init_k <= init_k + 2'd1; sh <= (init_k == 2'd0) ? 8'h99 : 8'h35;
                       cs_q <= 1'b0; st <= S_SPI; end
        end
        else cnt <= cnt + 13'd1;
    end
    S_IDLE: begin
        sclk_en <= 1'b0; cs_q <= 1'b1; oe_q <= 4'd0;
        if (gap != 2'd0) gap <= gap - 2'd1;          // CE вверху не меньше 60 нс
        else if (req && !busy) begin
            busy <= 1'b1; wr <= req_wr;
            left <= req_wr ? {1'b0, req_len} : {req_len, 1'b0};
            cur <= req_wr ? 8'h38 : 8'hEB; nib <= 1'b0; cnt <= 13'd0;
            cs_q <= 1'b0; st <= S_CMD;
        end
    end
    S_CMD: begin                         // команда: две тетрады
        oe_q <= 4'b1111; sclk_en <= 1'b1;
        io_q <= nib ? cur[3:0] : cur[7:4];
        nib <= ~nib;
        if (nib) begin st <= S_ADDR; cnt <= 13'd0; end
    end
    S_ADDR: begin                        // адрес: шесть тетрад
        io_q <= a_nib;
        if (cnt == 13'd5) begin
            cnt <= 13'd0; nib <= 1'b0;
            st <= wr ? S_WR : S_WAIT;
        end
        else cnt <= cnt + 13'd1;
    end
    S_WAIT: begin                        // ожидание: линии отпущены, такты идут;
        oe_q <= 4'd0;                // спад последнего — первая тетрада
        if (cnt == W_RD[12:0] - 13'd1) begin cnt <= 13'd0; st <= S_RD; rd_pulse <= 1'b1; end
        else cnt <= cnt + 13'd1;
    end
    S_RD: begin                          // по импульсу на каждую следующую тетраду
        if (left == 8'd1) begin rd_pulse <= 1'b0; sclk_en <= 1'b0; st <= S_TAIL; end
        left <= left - 8'd1;
    end
    S_TAIL: begin                        // последние тетрады ещё идут к входному регистру
        if (rdv == 3'b000 && !rd_pulse) st <= S_END;
    end
    S_WR: begin                          // запись: байт — две тетрады
        if (!nib) begin
            io_q <= wr_data[7:4]; cur <= wr_data; wr_next <= 1'b1;
        end
        else begin
            io_q <= cur[3:0];
            if (left == 8'd1) st <= S_HOLD;
            left <= left - 8'd1;
        end
        nib <= ~nib;
    end
    S_HOLD: begin                        // последний импульс SCLK — в прошлом такте:
        sclk_en <= 1'b0;                 // CE поднимем через 30 нс после его фронта (tCHD 20)
        st <= S_END;
    end
    S_END: begin
        sclk_en <= 1'b0; cs_q <= 1'b1; oe_q <= 4'd0;
        busy <= 1'b0; done <= 1'b1; st <= S_IDLE; gap <= 2'd2;
    end
    default: st <= S_IDLE;
    endcase
end

endmodule

`default_nettype wire
