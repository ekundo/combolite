// Автозапуск: плата сама «нажимает» ВВОД и СБР на клавиатуре машины.
//
// ЖЕЛЕЗО (doc/REV3.md, «Автозапуск», проверено на живой машине 19 сентября).
// Два ключа с открытым стоком на контакты клавиатуры: 39 (`ВВОД`) и 36 (`СБР`).
// Единица на выводе ПЛИС — ключ открыт, клавиша нажата. Затворы подтянуты к
// земле, так что до конфигурации ПЛИС клавиши отпущены.
//
//   * ВВОД, пока нажат, ДЕРЖИТ машину в сбросе; загрузка идёт по отпусканию.
//   * СБР от 20 мс — загрузка с отключённым ПЗУ (то, что делает БЛК+СБР).
//
// ЧТО ДЕЛАЕТ МОДУЛЬ.
//   * С включения питания держит ВВОД: у «Вектора» нет схемы сброса по
//     питанию, и машина до первого ВВОД гудит (доработка «антигудок»). Держит
//     HOLD_TICKS или пока ESP не скажет иначе. ESP не ожила — машина всё
//     равно стартует сама, по времени: обычная загрузка из ПЗУ.
//   * Исполняет команду ESP (0x4B + код по SPI, см. ide_remote.v):
//       0 — отпустить всё сейчас же;
//       1 — нажать ВВОД на PRESS_TICKS (перезагрузка из ПЗУ);
//       2 — нажать СБР на PRESS_TICKS (загрузка с отключённым ПЗУ);
//       3 — держать ВВОД ещё HOLD_TICKS (ESP ждёт раскрутки диска и т. п.).
//     Команда 3 — продление, а не «держать, пока не отпустят»: зависшая ESP
//     не должна запереть машину в сбросе навсегда. Выглядело бы это как
//     «плата убила компьютер».
//   * Две клавиши сразу не нажимает никогда. Смена клавиши идёт через паузу
//     GAP_TICKS, когда отпущены обе: как себя ведёт машина при ВВОД и СБР
//     вместе, не мерили, и рецепт с живой машины — два НЕЗАВИСИМЫХ импульса.
//
// СБРОС — ТОЛЬКО ПО ПИТАНИЮ. Нажатый ВВОД опускает ~СБРОС на шине, и сброс
// от шины сбросил бы сам автозапуск: вышла бы петля. По той же причине разбор
// посылок SPI в ide_remote.v теперь живёт на por, а не на сбросе машины.
//
// ОГОВОРКА. Перезаливка ПЛИС на работающей машине — тоже «включение»: плата
// подержит ВВОД и перезагрузит машину. Кто заливает через ESP, тот может сразу
// послать код 0 — удержание снимется за один байт.
`default_nettype none

module autostart #(
    parameter integer HOLD_TICKS  = 100_000_000,   // 2 с при 50 МГц
    parameter integer PRESS_TICKS = 2_500_000,     // 50 мс: СБР требует от 20
    parameter integer GAP_TICKS   = 1_000_000      // 20 мс между клавишами
) (
    input  wire       clk,
    input  wire       por,
    input  wire       cmd_stb,
    input  wire [1:0] cmd,
    output reg        key_vvod = 1'b0,
    output reg        key_sbr  = 1'b0
);

// ТАЙМЕР — ДВУХСТУПЕНЧАТЫЙ (01.11.2026, ужимка). Все три выдержки кратны
// P = НОД(HOLD, PRESS, GAP) (500 000 тактов при 50 МГц), и остаток счёта
// хранится парой: rem = main * P + pre, где pre ходит по P-1..0, а main —
// по K/P-1..0. Загрузка K-1 — это main = K/P - 1, pre = P - 1: младшая
// ступень загружается всегда одной постоянной, и Synplify делает это
// входом сброса/установки триггеров, без логики. Выбор из трёх постоянных
// остаётся только у main — 8 разрядов вместо 27. Нуль остатка — нули
// обеих ступеней. Тактовое поведение то же: остаток уменьшается на 1 за
// такт и сравнивается с нулём, как прежний 27-разрядный cnt. С 13.11.2026
// обе ступени — регистры сдвига вместо вычитателей (ниже); поэтому
// HOLD/P не больше 255, а P не больше 2^19-1.
function integer gcd(input integer a, input integer b);
    integer t;
    begin
        while (b != 0) begin t = a % b; a = b; b = t; end
        gcd = a;
    end
endfunction
localparam integer P  = gcd(gcd(HOLD_TICKS, PRESS_TICKS), GAP_TICKS);
localparam integer PW = (P > 1) ? $clog2(P) : 1;
localparam integer MW = $clog2(HOLD_TICKS / P + 1);   // не больше 8: см. ниже
localparam [MW-1:0] M_HOLD  = HOLD_TICKS  / P - 1;
localparam [MW-1:0] M_PRESS = PRESS_TICKS / P - 1;
localparam [MW-1:0] M_GAP   = GAP_TICKS   / P - 1;
localparam [PW-1:0] PRE_TOP = P - 1;

localparam [1:0] S_IDLE = 2'd0, S_GAP = 2'd1, S_DOWN = 2'd2;

reg [1:0]    st;
reg          key;           // какая клавиша: 0 — ВВОД, 1 — СБР
reg          long;          // после паузы держать HOLD, а не PRESS

wire          want_key  = (cmd == 2'd2);
wire          want_long = (cmd == 2'd3);

// СТАРШАЯ СТУПЕНЬ — ТОЖЕ РЕГИСТР СДВИГА (13.11.2026, ужимка). Её значение
// видно только как «нуль» (заём вычитателя) и само себе: загрузка одной из
// трёх постоянных, «минус 1». Состояние со значением v — s(MK - v), где
// s(i) — i шагов регистра (8 разрядов, x^8+x^6+x^5+x^4+1, «или-не», период
// 255) от нуля, MK — наибольшая из трёх постоянных: «минус 1» — шаг,
// «нуль» — s(MK). Вычитатель на 8 разрядов (5 CCU2D) не нужен.
localparam integer MK_I = (M_HOLD >= M_PRESS && M_HOLD >= M_GAP) ? M_HOLD
                        : (M_PRESS >= M_GAP) ? M_PRESS : M_GAP;
function [7:0] mf_step(input [7:0] x);
    mf_step = {x[6:0], ~(x[7] ^ x[5] ^ x[4] ^ x[3])};
endfunction
function [7:0] mf_at(input integer steps);
    integer i;
    reg [7:0] x;
    begin
        x = 8'd0;
        for (i = 0; i < steps; i = i + 1) x = mf_step(x);
        mf_at = x;
    end
endfunction
localparam [7:0] L_HOLD  = mf_at(MK_I - M_HOLD);
localparam [7:0] L_PRESS = mf_at(MK_I - M_PRESS);
localparam [7:0] L_GAP   = mf_at(MK_I - M_GAP);
localparam [7:0] L_END   = mf_at(MK_I);
reg  [7:0]    main;
wire [7:0]    want_len  = want_long ? L_HOLD : L_PRESS;
wire          main_zero = &(main ~^ L_END);
// МЛАДШАЯ СТУПЕНЬ — РЕГИСТР СДВИГА (13.11.2026, ужимка). Её значение нигде
// не видно, кроме pre_zero, а шаги всегда одни: загрузка PRE_TOP, «минус 1»,
// нуль после P-1 шагов. Регистр сдвига с обратной связью (19 разрядов,
// x^19+x^18+x^17+x^14+1, «или-не», период 2^19-1 >= P) проходит те же P
// состояний: загрузка — 0 (вход сброса триггеров), шаг — один LUT4,
// «нуль» — состояние PRE_END, в которое регистр приходит за P-1 шагов от 0.
// Вычитатель на 19 разрядов (10 CCU2D) не нужен. PRE_END при P = 500 000
// (все три выдержки по умолчанию) — постоянная, иначе считается
// функцией (для стендов с маленькими выдержками). P больше 2^19-1 не
// поддержано.
localparam integer LW = 19;
function [LW-1:0] lf_step(input [LW-1:0] x);
    lf_step = {x[LW-2:0], ~(x[18] ^ x[17] ^ x[16] ^ x[13])};
endfunction
function [LW-1:0] lf_end(input integer steps);
    integer i;
    reg [LW-1:0] x;
    begin
        x = {LW{1'b0}};
        if (steps == 499999) x = 19'h2B44B;
        else for (i = 0; i < steps; i = i + 1) x = lf_step(x);
        lf_end = x;
    end
endfunction
localparam [LW-1:0] PRE_END = lf_end(P - 1);
reg  [LW-1:0] pre;
wire          pre_zero  = &(pre ~^ PRE_END);
wire          cnt_zero  = main_zero & pre_zero;

always @(posedge clk)
    if (por) begin
        st   <= S_DOWN;         // держать ВВОД с включения
        key  <= 1'b0;
        long <= 1'b0;
        main <= L_HOLD; pre <= {LW{1'b0}};
    end
    else if (cmd_stb) begin
        if (cmd == 2'd0)
            st <= S_IDLE;
        else if (st == S_DOWN && key != want_key) begin
            st   <= S_GAP;      // сперва отпустить нажатую
            main <= L_GAP; pre <= {LW{1'b0}};
            key  <= want_key;
            long <= want_long;
        end
        else if (st == S_GAP) begin
            key  <= want_key;   // пауза идёт своим чередом, меняется только цель
            long <= want_long;
        end
        else begin
            st  <= S_DOWN;      // та же клавиша — таймер заново, без паузы
            key <= want_key;
            main <= want_len; pre <= {LW{1'b0}};
        end
    end
    else if (st != S_IDLE) begin
        if (!cnt_zero) begin
            if (pre_zero) begin pre <= {LW{1'b0}}; main <= mf_step(main); end
            else          pre <= lf_step(pre);
        end
        else if (st == S_GAP) begin
            st  <= S_DOWN;
            main <= long ? L_HOLD : L_PRESS; pre <= {LW{1'b0}};
        end
        else
            st <= S_IDLE;
    end

// Выходы — с триггера: на ключ не должна пройти иголка от смены состояния.
always @(posedge clk) begin
    key_vvod <= (st == S_DOWN) & ~key;
    key_sbr  <= (st == S_DOWN) &  key;
end

endmodule

`default_nettype wire
