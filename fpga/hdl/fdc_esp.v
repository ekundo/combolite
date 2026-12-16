// rev5: ESP берёт ВГ93 платы себе — снять образ с живой дискеты или записать
// его обратно, пока «Вектор» дисковод не трогает.
//
// ЗАЧЕМ ЗДЕСЬ, А НЕ В ESP ЦЕЛИКОМ. Регистры ВГ93 ESP читает и пишет посылкой
// SPI (0x04), но байт данных на двойной плотности идёт раз в 32 мкс, и ни одна
// посылка ESP-IDF так часто не успеет. Поэтому байты ходят через очередь на 64
// (блочная память, последний свободный блок rev5 — см. «ОЧЕРЕДЬ В EBR»): по DRQ мост сам читает
// регистр данных в очередь или пишет в него из очереди, а ESP забирает или
// докладывает очередь пачками (0x05, 0x06) — на пачку у неё 2 мс. Меньше
// нельзя: такт FreeRTOS — 1 мс, и задача, уступившая процессор, спит до него,
// а не уступать долго не даст сторож задач.
// Запись на дискету: очередь надо наполнить ДО команды, пустая очередь на DRQ —
// потерянные данные, как у живой ВГ93.
//
// ЕСЛИ «ВЕКТОР» ПОЛЕЗ В ДИСКОВОД. ESP берёт контроллер, когда машина его не
// трогала (решает прошивка), но процессор может прийти в любой момент. Тогда:
//   * чтение любого порта 18h..1Ch получает 01h — «занято, готов»: драйвер
//     ждёт конца занятости и дальше не идёт;
//   * запись в 18h..1Ch запоминается (последнее значение каждого регистра), а
//     контроллеру не идёт;
//   * поднимается knock (разряд 7 байта очереди, 0x05). ESP прерывает своё
//     (D0h), возвращает головку и регистры как было и отпускает контроллер;
//   * отпущенному контроллеру мост повторяет запомненные записи в порядке
//     1Ch, 1Ah, 19h, 18h и последней 1Bh — команду. Драйвер дождался конца
//     занятости уже настоящей командой.
// Так ни одна запись процессора не теряется. Две команды подряд за одно
// владение драйвер дать не может: после первой он ждёт занятость, а она не
// кончается.
//
// ВНУТРЕННИЙ ЦИКЛ — как цикл процессора: адрес и данные, уровень iord или
// iowr на STB тактов, пауза GAP. Ядро ВГ93 видит его своими триггерами на
// 16 МГц (fdc.v), длина строба — как у «Вектора», 480 нс.
`default_nettype none

module fdc_esp #(
    parameter integer STB = 24,
    parameter integer GAP = 8,
    parameter integer QW  = 6           // очередь на 2^QW байт
) (
    input  wire       clk,
    input  wire       por,
    // процессор
    input  wire [7:0] port,
    input  wire       iord,
    input  wire       iowr,
    input  wire [7:0] din,
    output wire [7:0] cpu_dout,         // ответ процессору, пока контроллер не его
    output wire       cpu_dout_oe,
    // ВГ93 (fdc.v)
    output wire [7:0] f_port,
    output wire       f_iord,
    output wire       f_iowr,
    output wire [7:0] f_din,
    input  wire [7:0] f_dout,
    input  wire       f_drq,            // из домена ядра, здесь синхронизируется
    input  wire       f_intrq,          // не нужен: конец команды ESP видит по занятости
    output wire       f_bus_hide,       // байт ВГ93 на шину машины не пускать
    // ESP (ide_remote.v)
    input  wire       ctl_stb,          // 0x03 + байт: разряд 0 — контроллер у ESP
    input  wire [7:0] ctl,
    input  wire       reg_stb,          // 0x04: {запись, номер 18h + n}, 0..4
    input  wire [3:0] reg_sel,
    input  wire       wr_stb,           //   байт записи
    input  wire [7:0] wr_data,
    output reg  [7:0] rd_data = 8'h00,  //   прочитанный регистр
    input  wire       q_pop,            // 0x05: байт ушёл ESP
    input  wire       q_push,           // 0x06: байт от ESP
    input  wire [7:0] q_wdata,
    output wire [7:0] q_head,
    output wire [7:0] q_state,          // {knock, число байт 0..64}
    output reg        own = 1'b0
);

// ------------------------------------------------------------- процессор
wire cpu_sel = (port[7:3] == 5'b00011) & (port[2:0] <= 3'd4);   // 18h..1Ch
wire [2:0] cpu_r = port[2:0];
reg        knock = 1'b0;
reg  [7:0] sh [0:7];                  // запомненные записи (распределённая память)
reg  [4:0] sh_v = 5'd0;
reg        wr_d = 1'b0;
wire       replay = (sh_v != 5'd0) & ~own;
// Контроллер не у процессора: у ESP, есть что повторить или цикл моста ещё
// идёт — последний повтор начинается, когда отметок уже нет.
wire       hold;
integer i;
initial for (i = 0; i < 8; i = i + 1) sh[i] = 8'h00;

assign cpu_dout    = 8'h01;
assign cpu_dout_oe = hold & cpu_sel & iord;

// ------------------------------------------------------------------ очередь
// (01.11.2026, ужимка) Указатели — не двоичные: адрес распределённой памяти
// может идти в любом порядке, лишь бы по кругу из 2^QW. Это круг де Брёйна (LFSR
// Фибоначчи по x^QW + x^(QT+1) + 1, дополненный нулевым состоянием), без
// цепочек CCU2D. Число байт — свой счётчик q_n, «полна» — прямо его старший
// разряд, без вычитателя. По тактам то же самое, доказано yosys индукцией.
localparam integer QT = (QW == 5) ? 2 : QW - 2;     // отвод обратной связи
function [QW-1:0] q_step;
    input [QW-1:0] p;
    q_step = {p[QW-2:0], p[QW-1] ^ p[QT] ^ ~|p[QW-2:0]};
endfunction
reg  [QW-1:0] q_rp = {QW{1'b0}}, q_wp = {QW{1'b0}};
reg  [QW:0]   q_n = {(QW+1){1'b0}};
wire          q_full = q_n[QW], q_empty = (q_n == {(QW+1){1'b0}});

// --------------------------------------------------------- внутренний цикл
localparam [1:0] S_IDLE = 2'd0, S_STB = 2'd1, S_GAP = 2'd2;
reg  [1:0] st = S_IDLE;
// Счётчик строба и паузы — LFSR Галуа (умножение на x по модулю примитивного
// многочлена, как выдержки в fdc.v): остаток n — состояние x^(CM - n), шаг —
// минус такт, x^CM — ноль. Значение наружу не идёт, нужны только «ноль» и
// загрузка, а вычитатель Synplify строит на CCU2D (01.11.2026, ужимка; по тактам
// то же самое, доказано yosys индукцией).
function [7:0] lf_poly;               // примитивный многочлен степени w (2..6), с x^w
    input integer w;
    case (w)
    2: lf_poly = 8'b111;
    3: lf_poly = 8'b1101;
    4: lf_poly = 8'b11001;
    5: lf_poly = 8'b101001;
    default: lf_poly = 8'b1100001;
    endcase
endfunction
function [7:0] lf_pow;                // x^k mod P: состояние через k шагов от 1
    input integer k;
    input integer w;
    integer i;
    reg [7:0] r;
    begin
        r = 1;
        for (i = 0; i < k; i = i + 1) begin
            r = r << 1;
            if (r[w]) r = r ^ lf_poly(w);
        end
        lf_pow = r;
    end
endfunction
localparam integer CM = (STB > GAP) ? STB - 1 : GAP - 1;
localparam integer CW = (CM < 3) ? 2 : (CM < 7) ? 3 : (CM < 15) ? 4 : (CM < 31) ? 5 : 6;
localparam [CW-1:0] C_P   = lf_poly(CW);
localparam [CW-1:0] C_0   = lf_pow(CM, CW);             // ноль
localparam [CW-1:0] C_STB = lf_pow(CM - (STB - 1), CW); // STB - 1
localparam [CW-1:0] C_GAP = lf_pow(CM - (GAP - 1), CW); // GAP - 1
// LFSR, не автомат: иначе Synplify раскладывает его по горячему разряду на
// все состояния (Diamond rev5-15e, 01.11.2026, ужимка)
reg  [CW-1:0] cnt /* synthesis syn_state_machine = 0 */ = C_0;
wire [CW-1:0] cnt_dec = {cnt[CW-2:0], 1'b0} ^ ({CW{cnt[CW-1]}} & C_P);
reg  [2:0] c_reg = 3'd0;
reg        c_wr = 1'b0;
reg  [7:0] c_data = 8'h00;
localparam [1:0] K_REG = 2'd0, K_PUMP = 2'd1, K_REPLAY = 2'd2;
reg  [1:0] c_kind = K_REG;
reg        reg_pend = 1'b0, reg_w = 1'b0;
reg  [2:0] reg_n = 3'd0;
reg  [7:0] reg_d = 8'h00;
reg        dir_wr = 1'b0;             // последняя команда ESP — запись на дискету
// DRQ — по фронту: после байта ядро снимает его не сразу (свой такт, два
// триггера сюда), и по уровню мост взял бы на один DRQ два байта.
reg  [2:0] drq_s = 3'b000;
reg        drq = 1'b0;                // фронт был, байт ещё не взят

wire [6:0] qn7 = q_n;                 // QW не больше 6
assign q_state = {knock, qn7};

// порядок повтора: 1Ch, 1Ah, 19h, 18h, 1Bh
wire [2:0] rp_n = sh_v[4] ? 3'd4 : sh_v[2] ? 3'd2 : sh_v[1] ? 3'd1 : sh_v[0] ? 3'd0 : 3'd3;

wire cyc_on = (st == S_STB);
// С триггера: от отметок повтора до выбора порта ВГ93 и дальше в fdc.v путь не
// влезал в такт (Diamond rev5-3, 31.10.2026). Запаздывает на такт только при
// смене владельца — обращение процессора в этот такт проходит как раньше, а
// после отдачи контроллера мост держит шину такт лишний.
reg hold_r = 1'b0;
always @(posedge clk) hold_r <= own | (sh_v != 5'd0) | (st != S_IDLE) | (ctl_stb & ctl[0]);
assign hold = hold_r | (st != S_IDLE);

// Очередь: в чтении с дискеты кладёт мост (конец строба), берёт ESP; в записи
// кладёт ESP, берёт мост (начало цикла). Оба источника с одной стороны разом
// бывают, только если ESP путает направление: тогда байт ESP теряется.
wire pump_go  = (st == S_IDLE) & ~replay & ~(own & reg_pend) & own & drq
              & (dir_wr ? ~q_empty : ~q_full) & ~q_push & ~q_pop;
wire pump_in  = (st == S_STB) & (cnt == C_0) & ~c_wr & (c_kind == K_PUMP);
wire q_in     = pump_in | (q_push & ~pump_in & ~q_full);
wire q_out    = (pump_go & dir_wr) | (q_pop & ~(pump_go & dir_wr) & ~q_empty);
always @(posedge clk)
    if (hold & cpu_sel & iowr & ~wr_d) sh[cpu_r] <= din;
// ОЧЕРЕДЬ В EBR (13.11.2026). Была распределённой памятью: 8 ячеек DPR16X4 и
// выбор из четырёх на выходе, около 24 SLICE — место ушло под сдвиг отсчётов
// проигрывателя (pcm.v). Блок читает с триггера, на такт позже адреса, а
// голова очереди нужна в том же такте, что и раньше. Поэтому адрес чтения —
// указатель СЛЕДУЮЩЕГО такта (rp_nx, та же логика, что у q_rp ниже), и к
// началу такта на выходе блока уже q[q_rp]. Не успевает только байт, записанный
// в такт перед этим в тот же адрес: его отдаёт обход (byp). По тактам голова
// та же, что у прежнего массива.
wire          q_take = ctl_stb & ctl[0] & ~own;
wire [QW-1:0] rp_nx  = por ? {QW{1'b0}} : q_take ? q_wp : q_out ? q_step(q_rp) : q_rp;
wire [7:0]    q_wd   = pump_in ? f_dout : q_wdata;
wire [7:0]    q_rd;
reg           byp = 1'b0;
reg  [7:0]    byp_d = 8'h00;
bram_sdp #(.AW(QW), .DW(8)) qm (
    .wclk(clk), .we(q_in), .wa(q_wp), .wd(q_wd),
    .rclk(clk), .re(1'b1), .ra(rp_nx), .q(q_rd)
);
always @(posedge clk) begin
    byp   <= q_in & (q_wp == rp_nx);
    byp_d <= q_wd;
end
assign q_head = byp ? byp_d : q_rd;
assign f_port = hold ? {5'b00011, c_reg} : port;
assign f_iord = hold ? (cyc_on & ~c_wr) : iord;
assign f_iowr = hold ? (cyc_on &  c_wr) : iowr;
assign f_din  = hold ? c_data : din;
assign f_bus_hide = hold;

always @(posedge clk) begin
    drq_s <= {drq_s[1:0], f_drq};
    if (drq_s[1] & ~drq_s[2]) drq <= 1'b1;
    else if (pump_go | ~drq_s[1]) drq <= 1'b0;
    wr_d  <= cpu_sel & iowr;

    if (por) begin
        own <= 1'b0; knock <= 1'b0; sh_v <= 5'd0; st <= S_IDLE;
        q_rp <= {QW{1'b0}}; q_wp <= {QW{1'b0}}; q_n <= {(QW+1){1'b0}};
        reg_pend <= 1'b0; dir_wr <= 1'b0;
    end
    else begin
        // ESP
        if (ctl_stb) begin
            own <= ctl[0];
            if (ctl[0]) knock <= 1'b0;
        end
        if (reg_stb) begin
            reg_n <= reg_sel[2:0]; reg_w <= reg_sel[3];
            reg_pend <= ~reg_sel[3];             // чтение — сразу, запись — по байту
        end
        if (wr_stb & reg_w) begin reg_d <= wr_data; reg_pend <= 1'b1; end

        // очередь: один порт записи, счёт — по всем источникам разом; взятие
        // контроллера очередь опустошает
        if (q_take) begin q_rp <= q_wp; q_n <= {(QW+1){1'b0}}; end  // взятие опустошает
        else begin
            if (q_in)  q_wp <= q_step(q_wp);
            if (q_out) q_rp <= q_step(q_rp);
            q_n <= q_n + {{QW{q_out & ~q_in}}, q_in ^ q_out};   // +1, -1 или 0
        end

        case (st)
        S_IDLE:
            if (replay) begin
                c_kind <= K_REPLAY; c_reg <= rp_n; c_wr <= 1'b1; c_data <= sh[rp_n];
                sh_v[rp_n] <= 1'b0;
                st <= S_STB; cnt <= C_STB;
            end
            else if (own & reg_pend) begin
                c_kind <= K_REG; c_reg <= reg_n; c_wr <= reg_w; c_data <= reg_d;
                reg_pend <= 1'b0;
                if (reg_w & (reg_n == 3'd3)) dir_wr <= (reg_d[7:5] == 3'b101) | (reg_d[7:4] == 4'hF);
                st <= S_STB; cnt <= C_STB;
            end
            else if (pump_go) begin
                c_kind <= K_PUMP; c_reg <= 3'd0; c_wr <= dir_wr; c_data <= q_head;
                st <= S_STB; cnt <= C_STB;
            end
        S_STB:
            if (cnt != C_0) cnt <= cnt_dec;
            else begin
                if (~c_wr & (c_kind != K_PUMP)) rd_data <= f_dout;
                st <= S_GAP; cnt <= C_GAP;
            end
        default:
            if (cnt != C_0) cnt <= cnt_dec;
            else st <= S_IDLE;
        endcase

        // Процессор, пока контроллер не его. После повтора: запись в тот же
        // регистр в такт его повтора остаётся отмеченной и уйдёт следом.
        if (hold & cpu_sel & (iord | iowr)) knock <= own | knock;
        if (hold & cpu_sel & iowr & ~wr_d) sh_v[cpu_r] <= 1'b1;
    end
end

endmodule
`default_nettype wire
