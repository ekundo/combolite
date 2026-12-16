// Статика платы целиком от ПЛИС: адрес, /WE, выбор микросхемы и страница —
// доработка rev4 под буфер кадра (doc/REV4-FB-MOD.md), прообраз rev5.
//
// ЗАЧЕМ. На заводской rev4 адрес статики ведут защёлки DD7, DD7B (адрес
// процессора) или счётчики 74HC590 (наше чтение зеркала, только вперёд), а /WE
// — прямо ~ЗПЗУ машины. ПЛИС писать в статику не может, читать — только подряд.
// После доработки адрес A0..A15 идёт с ПЛИС через разъём IDE (ide_dd[15:0] ->
// линии APL0..7, APH0..7), /WE — через ide_diow_n, защёлки погашены навсегда.
//
// ЦИКЛЫ ПРОЦЕССОРА. Защёлки повторены внутри: строка (бывшая DD7) берёт ~ШАП
// по фронту latch_clk (спад ~RAS с заморозкой и различителем видеоцикла,
// vu_bus.v), столбец (бывшая DD7B) — по фронту latch_clk2 (спад ~CAS или такт
// столбца зеркала, mirror.v). Значения — как есть с ~ШАП, ровно то, что
// выставили бы защёлки, так что расклад квазидисков и зеркала в статике
// прежний. Отсчёт по такту 50 МГц: ~ШАП держит строку 100 нс после спада ~RAS,
// берём через 20-40 нс.
//   * чтение квазидиска — в цикле, как раньше: адрес {строка, столбец}, /CE0,
//     /OE даёт ~ЧТЗУ через DD13, данные к машине — буфер DD14;
//   * запись (квазидиск и зеркало) — ОТЛОЖЕННАЯ: адрес, страница, микросхема и
//     байт запоминаются в строб, в статику пишем сами сразу после строба. Так
//     конец записи не зависит от хвоста ~ЗПЗУ и момента закрытия DD14.
//
// СВОИ ЦИКЛЫ — по заявкам: отложенные записи (первыми), чтение для снимка,
// чтение для выборки, запись снимка, в rev5 — чтение кольца проигрывателя
// (pcm.v), последними — чтение и запись по заявке ESP (esp_mem.v). Заявка принимается импульсом *_take в
// начале цикла: адрес и байт уже защёлкнуты здесь, заявитель ставит следующие.
// Конец цикла — *_ack (для чтения с байтом rdata). Цикл того же направления
// начинается сразу за концом, без такта простоя; между чтением и записью —
// такт: статика гасит выход до 20 нс, а DD3 разворачивается. Чтение — в любое время, кроме записи
// процессора (DD14 открыт к памяти), СТРОБ СОСТ., чтения портов (ведём ШД мы) и
// квазидиска; под ~ЧТЗУ статика выдаёт данные и так (/OE от DD13), машина её
// не видит — DD14 закрыт. Запись — только в полной тишине: под ~ЧТЗУ у
// статики /OE внизу, и наш байт подрался бы с её выходом. Начатый цикл
// обрывается сырым стробом комбинационно (как в прежнем vid_fetch.v) и
// повторяется отсюда же — заявитель о повторе не знает. Цикл процессора длинный (~RAS внизу дольше RAS_STOP) — запись
// машины через 440 нс после спада ~RAS (замер vid_fetch.v): новых циклов не
// начинаем.
`default_nettype none
module sram_ctl #(
    // тактов от адреса до снятия байта: снимаем через (RD_SAMPLE + 1) * 20 нс —
    // 100 нс на путь ПЛИС -> DD4 -> статика 55 нс -> DD3 -> ПЛИС; цикл чтения —
    // RD_SAMPLE + 2 такта
    parameter [3:0] RD_SAMPLE = 4'd4,
    parameter [3:0] WE_LEN    = 4'd3,     // /WE внизу, тактов (статика 55 нс: tWP 45 нс)
    parameter [4:0] RAS_STOP  = 5'd15,
    parameter [3:0] IDLE_MIN  = 4'd1,
    parameter [3:0] WR_TAKE   = 4'd3,     // такт строба, в который берём байт процессора
    // rev5 с PSRAM вместо DD6B (psram_arb.v): записи в зеркало не идут в
    // статику, а отдаются наружу (m_stb) — в том же такте строба, когда легли
    // бы в очередь. Своих циклов в DD6B нет; заявки c_*, f_*, p_* не заводятся.
    parameter       PS        = 0
) (
    input  wire        clk,               // 50 МГц
    input  wire        reset,
    // шина машины, живые
    input  wire        ras_n,
    input  wire        chtzu_n,
    input  wire        zpzu_n,
    input  wire        chtvv_n,
    input  wire        zpvv_n,
    input  wire        strob,
    input  wire [7:0]  shap,              // ~ШАП как есть; разряд 7 не заведён (pins.lpf)
    input  wire [7:0]  a_hi,              // ~ШАВВ инвертированная: A15..A8 в цикле памяти
    input  wire [7:0]  shd,               // сторона памяти ШД (DD3)
    input  wire        latch_clk,         // бывший такт DD7 (vu_bus.v)
    input  wire        latch_clk2,        // бывший такт DD7B (~CAS | столбец зеркала)
    // решения о цикле процессора (top.v)
    input  wire        kv_on,             // цикл в квазидиск
    input  wire [2:0]  kv_page,           // его страница {A18, 2 разряда}
    input  wire        mir_wr,            // запись машины уходит в зеркало (mirror.v, бывший /CE1)
    input  wire        port_rd,           // ШД ведём мы (bus_oe): только в синхронный разбор
    input  wire        blk,               // окно подставного загрузчика: под ~ЧТЗУ отвечаем мы
    // заявки: снимок (чтение зеркала, запись снимка) и выборка (чтение снимка)
    input  wire        c_rd_req,
    input  wire [18:0] c_raddr,           // {страница 3, адрес 16}; микросхема — DD6B
    output reg         c_rtake = 1'b0,    // такт: заявка принята, можно ставить следующую
    output reg         c_rack = 1'b0,     // такт: чтение для снимка выполнено (rdata)
    input  wire        c_wr_req,
    input  wire [18:0] c_waddr,
    input  wire [7:0]  c_wdata,
    output reg         c_wtake = 1'b0,
    output reg         c_wack = 1'b0,
    input  wire        f_rd_req,
    input  wire [18:0] f_addr,
    output reg         f_take = 1'b0,
    output reg         f_ack = 1'b0,
    // rev5: ESP читает и пишет статику (esp_mem.v) — заливка квазидиска из
    // образа и выгрузка обратно. Адрес уже физический: {микросхема 1 (0 —
    // DD6, 1 — DD6B), страница 3, адрес 16}. Заявки — последние по старшинству:
    // ESP ждать может, снимок и выборка — нет.
    input  wire        x_rd_req,
    input  wire        x_wr_req,
    input  wire [19:0] x_addr,
    input  wire [7:0]  x_wdata,
    output reg         x_take = 1'b0,
    output reg         x_ack = 1'b0,      // чтение — с байтом rdata
    // rev5: проигрыватель PCM (pcm.v) читает кольцо отсчётов в DD6B. Выше
    // ESP: перенос блока занимает статику на ~70 мкс, отсчёт ждёт 22 мкс.
    input  wire        p_rd_req,
    input  wire [18:0] p_addr,
    output reg         p_take = 1'b0,
    output reg         p_ack = 1'b0,
    output reg  [7:0]  rdata = 8'd0,      // байт последнего чтения (с ack)
    // к выводам
    output wire [15:0] addr,              // {APH7..0, APL7..0} -> ide_dd[15:0]
    output wire [2:0]  page,
    output wire        ce0_n,
    output wire        ce1_n,
    output wire        oe_n,              // sram_oe_n (DD13 с ~ЧТЗУ)
    output wire        we_n,              // -> ide_diow_n
    output wire [7:0]  dq,                // байт записи на сторону памяти
    output wire        dq_oe,             // ведём сторону памяти (shd_dir = 1)
    // показания
    // записи машины в видеопамять — снимку (fb_copy.v): строка памяти A0..A7
    output reg         w_mark = 1'b0,
    output reg  [7:0]  w_row = 8'd0,
    output reg  [7:0]  aborts = 8'd0,
    output reg  [7:0]  q_full = 8'd0,     // записи процессора, не влезшие в очередь
    // записи процессора в квазидиск (DD6) — карте изменённых блоков по 32 КБ
    // (rev5, esp_mem.v): {страница 3, A15}
    output reg         kd_mark = 1'b0,
    output reg  [3:0]  kd_idx = 4'd0,
    // PS: запись процессора в зеркало — адрес процессора и байт
    output reg         m_stb = 1'b0,
    output reg  [15:0] m_a = 16'd0,
    output reg  [7:0]  m_d = 8'd0
);
// ------------------------------------------------------------ защёлки внутри
reg [1:0] lc1 = 2'b00, lc2 = 2'b00;
// ~ШАП7 на плате есть, но в ПЛИС не заведён (освобождён, pinmap.RELEASABLE):
// это ~A13 в фазе строки и ~A14 в фазе столбца — берём их с ~ШАВВ.
reg [7:0] shap_s = 8'h00;
reg [1:0] a1314 = 2'b00;
reg [7:0] row = 8'h00, col = 8'h00;
always @(posedge clk) begin
    lc1    <= {lc1[0], latch_clk};
    lc2    <= {lc2[0], latch_clk2};
    shap_s <= shap;
    a1314  <= a_hi[6:5];
    if (lc1[0] & ~lc1[1]) row <= {~a1314[0], shap_s[6:0]};
    if (lc2[0] & ~lc2[1]) col <= {~a1314[1], shap_s[6:0]};
end
wire [15:0] cpu_addr = {row, col};

// ------------------------------------------------------------ тишина шины
reg  [1:0] ras_s = 2'b11, cz_s = 2'b11;
// Счётчик низкого ~RAS нужен только до порога: насыщается на RAS_STOP - 1, а
// не на 31, — разрядов меньше, вместо сравнения `>=` равенство (01.11.2026,
// ужимка; эквивалентность ras_long доказана ABC dprove).
localparam [4:0] RAS_TH = RAS_STOP - 5'd1;
localparam       RLW    = (RAS_TH < 5'd2) ? 1 : (RAS_TH < 5'd4) ? 2 : (RAS_TH < 5'd8) ? 3
                        : (RAS_TH < 5'd16) ? 4 : 5;
reg  [RLW-1:0] ras_lo = 0;
reg        ras_long = 1'b0;
always @(posedge clk) begin
    ras_s    <= {ras_s[0], ras_n};
    cz_s     <= {cz_s[0], chtzu_n};
    ras_lo   <= ras_s[1] ? {RLW{1'b0}} : (ras_lo == RAS_TH[RLW-1:0]) ? ras_lo : ras_lo + 1'b1;
    ras_long <= ~ras_s[1] & (ras_lo == RAS_TH[RLW-1:0]);
end
// чтение можно и под чтением ОЗУ машины; запись — только в полной тишине.
// Комбинационно — только сырые стробы и регистры: port_rd (bus_oe) идёт через
// дешифратор портов, и путь до /CE не укладывался в 25 нс (rev4-fb-2, 0,8 нс).
// Наши порты читаются под ~ЧТВВ, загрузчик отвечает под ~ЧТЗУ в своём окне —
// это закрыто сырыми; port_rd ловит хвост очищенного строба и разбирается
// синхронно (rq, wq): цикл в хвосте не начнётся и не закончится.
// kv_on — тоже через регистр: дешифратор квазидиска (регистры управления,
// адрес, стек) до /CE не укладывался в 25 нс (rev4-fb-3, 3,4 нс). Адрес на
// ~ШАВВ и стек стоят с начала цикла процессора, ~ЧТЗУ падает через ~120 нс —
// такт запаздывания регистра ничего не меняет, гасит по-прежнему сырой ~ЧТЗУ.
reg  kv_q = 1'b0;
reg  [2:0] kvp_q = 3'd0;
reg        mir_q = 1'b0;
always @(posedge clk) begin kv_q <= kv_on; kvp_q <= kv_page; mir_q <= mir_wr; end
wire rd_ok_raw = zpzu_n & zpvv_n & chtvv_n & ~strob & ~((kv_q | blk) & ~chtzu_n);
wire wr_ok_raw = rd_ok_raw & chtzu_n & ~ras_long;
reg  [1:0] rq = 2'b00, wq = 2'b00;
// Тактов тишины подряд — тоже только до порога: при IDLE_MIN = 1 это один
// триггер, wq[1] тактом раньше (01.11.2026, ужимка: wr_slot — в цепочке
// старшинства заявок, худшем пути clk50, а сравнение `>=` стояло в его начале).
localparam IDW = (IDLE_MIN < 4'd2) ? 1 : (IDLE_MIN < 4'd4) ? 2 : (IDLE_MIN < 4'd8) ? 3 : 4;
reg  [IDW-1:0] idle = 0;
always @(posedge clk) begin
    rq   <= {rq[0], rd_ok_raw & ~port_rd};
    wq   <= {wq[0], wr_ok_raw & ~port_rd};
    idle <= !wq[1] ? {IDW{1'b0}} : (idle == IDLE_MIN[IDW-1:0]) ? idle : idle + 1'b1;
end
// длинный ~RAS с ~ЧТЗУ внизу — машина читает, записи в этом цикле не будет
wire rd_slot = rq[1] & ~(ras_long & cz_s[1]);
wire wr_slot = wq[1] & (idle == IDLE_MIN[IDW-1:0]);

// ------------------------------------------------- отложенные записи процессора
// Строб записи в квазидиск или зеркало: байт берём на WR_TAKE-м такте строба
// (данные процессора стоят с начала строба), адрес — {строка, столбец}, к
// этому такту оба уже защёлкнуты. Очередь на четыре: записи не чаще раза в
// ~1,8 мкс, своя запись — 120 нс.
reg  [1:0] zw = 2'b11;
// Такт строба считаем до WR_TAKE + 1 и там стоим: WR_TAKE-й такт в стробе
// один, и признак «байт уже взят» (wtaken) не нужен — за WR_TAKE счёт не
// возвращается до конца строба (01.11.2026, ужимка; при WR_TAKE = 15 счёт
// упирается в 15, и признак остаётся).
localparam       WT_SAT = (WR_TAKE == 4'hF);
localparam [4:0] WT_TOP = WT_SAT ? 5'd15 : {1'b0, WR_TAKE} + 5'd1;
localparam       WCW    = (WT_TOP < 5'd2) ? 1 : (WT_TOP < 5'd4) ? 2 : (WT_TOP < 5'd8) ? 3 : 4;
reg  [WCW-1:0] wcnt = 0;
reg        wtaken = 1'b0;
reg  [27:0] wq_m [0:3];                   // {микросхема 1, страница 3, адрес 16, байт 8}
reg  [1:0]  wq_wp = 2'd0, wq_rp = 2'd0;
reg  [2:0]  wq_n = 3'd0;
wire        wq_pop;
wire [27:0] wq_head = wq_m[wq_rp];
// и в очередь записей — тоже через регистр (kv_q, kvp_q): путь от регистра
// управления квазидиска через стек и страницу до данных очереди — 28 нс в
// rev5-7 (90 % трассировка). Байт берётся на WR_TAKE-м такте строба, адрес и
// стек стоят с начала цикла: такт запаздывания ничего не меняет. То же для
// зеркала (mir_q): его выбор собран из kv_on, и путь шёл в обход (rev5-9,
// +0,2 нс); строб записи к WR_TAKE-му такту уже стоит не первый такт.
wire        cpu_wr_sram = kv_q | mir_q;
wire wpush_any = ~zw[1] & (~wtaken | ~WT_SAT) & (wcnt == WR_TAKE[WCW-1:0]) & cpu_wr_sram;
// PS: в очередь статики — только квазидиск; зеркало — наружу
wire wpush = wpush_any & (PS == 0 || kv_q);
always @(posedge clk) begin
    m_stb <= (PS != 0) && wpush_any && !kv_q;
    // адрес процессора из {строка, столбец} (раскладка — у защёлок выше)
    m_a   <= {cpu_addr[6], ~cpu_addr[7], ~cpu_addr[15], cpu_addr[12:8], cpu_addr[5:0], cpu_addr[14:13]};
    m_d   <= shd;
end
always @(posedge clk) begin
    zw <= {zw[0], zpzu_n};
    if (zw[1]) begin wcnt <= {WCW{1'b0}}; wtaken <= 1'b0; end
    else begin
        if (wcnt != WT_TOP[WCW-1:0]) wcnt <= wcnt + 1'b1;
        if (wpush_any) wtaken <= 1'b1;
    end
end
always @(posedge clk) begin
    if (reset) begin wq_wp <= 2'd0; wq_rp <= 2'd0; wq_n <= 3'd0; end
    else begin
        if (wpush) begin
            if (wq_n != 3'd4) begin
                wq_m[wq_wp] <= {kv_q ? 1'b0 : 1'b1, kv_q ? kvp_q : 3'd0, cpu_addr, shd};
                wq_wp <= wq_wp + 2'd1;
            end
            else if (~&q_full) q_full <= q_full + 8'd1;
        end
        // Отметка «строка грязная» — когда байт лёг в статику, не раньше:
        // снимок, прочитавший строку до этого, снимет её ещё раз.
        // Строка памяти: A0..A7 = {столбец 5..0, строка 6, 5}, A15 — столбец 6
        // (shap_demux.v): видеопамять — A15 = 1.
        w_mark <= wq_pop & wq_head[27] & wq_head[14];
        if (wq_pop) w_row <= {wq_head[13:8], wq_head[22:21]};
        // Блок квазидиска — {страница, A15}: A15 — столбец 6 (раскладка
        // адреса — выше, у защёлок).
        kd_mark <= wq_pop & ~wq_head[27];
        if (wq_pop) kd_idx <= {wq_head[26:24], wq_head[14]};
        if (wq_pop) wq_rp <= wq_rp + 2'd1;
        wq_n <= wq_n + ((wpush && wq_n != 3'd4) ? 3'd1 : 3'd0) - (wq_pop ? 3'd1 : 3'd0);
    end
end

// ------------------------------------------------------------ свои циклы
localparam [2:0] K_Q = 3'd0, K_CR = 3'd1, K_CW = 3'd2, K_F = 3'd3,
                 K_XR = 3'd4, K_XW = 3'd5, K_P = 3'd6;
localparam [1:0] S_IDLE = 2'd0, S_RD = 2'd1, S_WR = 2'd2;
reg  [1:0]  st = S_IDLE;
reg  [2:0]  kind = K_Q;
wire        k_wr = (kind == K_Q) || (kind == K_CW) || (kind == K_XW);
reg         retry = 1'b0;                 // цикл оборван, повторить его же
reg  [3:0]  rc = 4'd0;
reg  [18:0] o_addr = 19'd0;
reg         o_chip = 1'b1;                // 1 - DD6B (/CE1)
reg  [7:0]  o_data = 8'd0;
reg         o_we = 1'b0;
// /CE, /OE и ведение ШД — прямо из состояния (к выводам, ниже): прежние
// регистры o_ce, o_oe, o_drv всегда были равны st != S_IDLE, st == S_RD и
// st == S_WR (01.11.2026, ужимка; эквивалентность выводов доказана ABC
// dprove). Заодно ушли пути счётчик цикла -> цепочка go_* -> o_drv, o_oe:
// они шли следом за худшим в clk50.

// Конец цикла в этот такт; цикл того же направления можно начать сразу.
// Обрыв виден через синхронизатор на два такта позже, поэтому в последнем
// такте смотрим ещё и первую ступень: строб, пришедший к самому фронту снятия
// байта (или в последний такт /WE), — тоже обрыв. Байт чтения снимаем тактом
// раньше конца (rd_tmp): первая ступень в конце — это разрешение на фронте
// снятия.
wire rd_ok_end = rq[1] & rq[0];
wire wr_ok_end = wq[1] & wq[0];
wire end_rd = (st == S_RD) && rd_ok_end && (rc == RD_SAMPLE + 4'd1);
wire end_wr = (st == S_WR) && wr_ok_end && (rc == WE_LEN + 4'd1);
wire ab_rd  = (st == S_RD) && (!rq[1] || (rc == RD_SAMPLE + 4'd1 && !rq[0]));
wire ab_wr  = (st == S_WR) && (!wq[1] || (rc == WE_LEN + 4'd1 && !wq[0]));
reg  [7:0] rd_tmp = 8'd0;
wire free   = (st == S_IDLE) && !retry;
// чтения цепочкой не держат записи процессора: есть в очереди — через простой
wire rd_go  = (free || (end_rd && wq_n == 3'd0)) && rd_slot;
wire wr_go  = (free || end_wr) && wr_slot;
// голова очереди уходит в этот такт — следующую возьмём со следующего
wire go_q   = wr_go && (wq_n != 3'd0) && !(end_wr && kind == K_Q);
wire go_cr  = !go_q && rd_go && c_rd_req;
wire go_f   = !go_q && !go_cr && rd_go && f_rd_req;
wire go_cw  = !go_q && !go_cr && !go_f && wr_go && c_wr_req;
wire go_p   = !go_q && !go_cr && !go_f && !go_cw && rd_go && p_rd_req;
wire go_xr  = !go_q && !go_cr && !go_f && !go_cw && !go_p && rd_go && x_rd_req;
wire go_xw  = !go_q && !go_cr && !go_f && !go_cw && !go_p && !go_xr && wr_go && x_wr_req;
wire go_rt  = (st == S_IDLE) && retry && (k_wr ? wr_slot : rd_slot);

assign wq_pop = end_wr && (kind == K_Q);

always @(posedge clk) begin
    c_rtake <= 1'b0; c_wtake <= 1'b0; f_take <= 1'b0; x_take <= 1'b0; p_take <= 1'b0;
    c_rack  <= 1'b0; c_wack  <= 1'b0; f_ack  <= 1'b0; x_ack  <= 1'b0; p_ack  <= 1'b0;
    if (reset) begin
        st <= S_IDLE; retry <= 1'b0;
    end
    else begin
        // ---- конец и обрыв своего цикла
        if (st == S_RD && rc == RD_SAMPLE) rd_tmp <= shd;
        if (end_rd) begin
            rdata <= rd_tmp;
            if (kind == K_CR) c_rack <= 1'b1;
            else if (kind == K_F) f_ack <= 1'b1;
            else if (kind == K_P) p_ack <= 1'b1;
            else x_ack <= 1'b1;
        end
        if (end_wr && kind == K_CW) c_wack <= 1'b1;
        if (end_wr && kind == K_XW) x_ack <= 1'b1;
        if (ab_rd || ab_wr) begin
            retry  <= 1'b1;
            aborts <= (&aborts) ? aborts : aborts + 8'd1;
        end

        // ---- новый цикл (или повтор)
        rc <= rc + 4'd1;
        if (go_rt) begin
            retry <= 1'b0; rc <= 4'd0;
            st <= k_wr ? S_WR : S_RD;
        end
        else if (go_q) begin
            kind <= K_Q; st <= S_WR; rc <= 4'd0;
            o_chip <= wq_head[27]; o_addr <= wq_head[26:8]; o_data <= wq_head[7:0];
        end
        else if (go_cr) begin
            kind <= K_CR; st <= S_RD; rc <= 4'd0; c_rtake <= 1'b1;
            o_chip <= 1'b1; o_addr <= c_raddr;
        end
        else if (go_f) begin
            kind <= K_F; st <= S_RD; rc <= 4'd0; f_take <= 1'b1;
            o_chip <= 1'b1; o_addr <= f_addr;
        end
        else if (go_cw) begin
            kind <= K_CW; st <= S_WR; rc <= 4'd0; c_wtake <= 1'b1;
            o_chip <= 1'b1; o_addr <= c_waddr; o_data <= c_wdata;
        end
        else if (go_p) begin
            kind <= K_P; st <= S_RD; rc <= 4'd0; p_take <= 1'b1;
            o_chip <= 1'b1; o_addr <= p_addr;
        end
        else if (go_xr) begin
            kind <= K_XR; st <= S_RD; rc <= 4'd0; x_take <= 1'b1;
            o_chip <= x_addr[19]; o_addr <= x_addr[18:0];
        end
        else if (go_xw) begin
            kind <= K_XW; st <= S_WR; rc <= 4'd0; x_take <= 1'b1;
            o_chip <= x_addr[19]; o_addr <= x_addr[18:0]; o_data <= x_wdata;
        end
        else if (end_rd || end_wr || ab_rd || ab_wr)
            st <= S_IDLE;
    end
end
// /WE: такт 0 цикла записи — адрес, /CE и байт; 1..WE_LEN — /WE внизу; такт
// WE_LEN + 1 — /WE наверху, адрес и байт ещё держим. Прежде o_we ставился в
// той же цепочке, что st (новый цикл, конец, обрыв), и путь шёл через все go_*
// (худший в clk50, 16 уровней). Но при rc < WE_LEN в записи конца нет (он на
// WE_LEN + 1), новый цикл без конца не начнётся, а обрыв — это !wq[1]; в
// чтении и простое o_we и так 0. Значит, o_we — это (01.11.2026, ужимка;
// эквивалентность доказана ABC dprove):
always @(posedge clk)
    o_we <= !reset && (st == S_WR) && (rc < WE_LEN) && wq[1];

// ------------------------------------------------------------ к выводам
// Сырые разрешения гасят свой цикл в тот же миг, что машина начала свой.
wire own_rd = (st == S_RD) & rd_ok_raw;
wire own_wr = (st == S_WR) & wr_ok_raw;
wire own    = own_rd | own_wr;
assign addr  = own ? o_addr[15:0] : cpu_addr;
assign page  = own ? o_addr[18:16] : (kv_on ? kv_page : 3'd0);
// own — только в своём цикле (st — S_RD или S_WR), там /CE своей микросхемы
// внизу, /OE — в чтении, ШД ведём в записи.
assign ce0_n = own ? o_chip : ~kv_on;
assign ce1_n = own ? ~o_chip : 1'b1;
assign oe_n  = ~own_rd;
assign we_n  = ~(own_wr & o_we);
assign dq    = o_data;
assign dq_oe = own_wr;
endmodule
`default_nettype wire
