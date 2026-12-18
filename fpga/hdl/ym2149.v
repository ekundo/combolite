// Ядро звукового синтезатора YM2149 (совместим с AY-3-8910).
//
// ПЕРЕВОД С VHDL. Исходник и его происхождение — в ../ref/ym2149.vhd.orig и
// ../ref/ym2149.PROVENANCE.md. Перевод сделан ради проверяемости: Diamond
// смешанный проект собрал бы, но Icarus VHDL не берёт вовсе, и ядро оставалось
// единственным непроверенным блоком проекта.
//
// Перевод буквальный. Там, где оригинал вызывает сомнения, поведение сохранено,
// а сомнение помечено словом ОСОБЕННОСТЬ — менять молча хуже, чем оставить.
//
// Единственное отличие от оригинала: `env_reset` заведён в цепь сброса. В VHDL
// он не сбрасывался вовсе и до первой записи имел неопределённое значение, что
// в симуляции даёт X по всей огибающей.

`default_nettype none

module ym2149 #(
    // 0 — без регистров портов ввода-вывода R14/R15 (у «Вектора» к выводам
    // портов AY ничего не подключено; читаются FF, как вход с подтяжкой)
    parameter HAS_PORTS = 1
) (
    input  wire       CLK,
    input  wire       ENA,      // разрешение: одно на каждый такт синтезатора
    input  wire       RESET,
    input  wire       BDIR,     // шина AY: направление
    input  wire       CS,
    input  wire       BC,       // 1 — защёлка адреса, 0 — данные
    input  wire [7:0] DI,
    output wire [7:0] DO,
    output reg  [7:0] OUT_A,
    output reg  [7:0] OUT_B,
    output reg  [7:0] OUT_C
);

// ---------------------------------------------------- таблица громкостей
// 32 значения, шаг примерно 1,5 дБ. Это таблица из оригинала, значение в
// значение; она НЕ линейная и не логарифмическая точно — такая в микросхеме.
function [7:0] vol_table;
    input [4:0] v;
    case (v)
        5'd0:  vol_table = 8'h00;   5'd1:  vol_table = 8'h01;
        5'd2:  vol_table = 8'h02;   5'd3:  vol_table = 8'h02;
        5'd4:  vol_table = 8'h03;   5'd5:  vol_table = 8'h03;
        5'd6:  vol_table = 8'h04;   5'd7:  vol_table = 8'h05;
        5'd8:  vol_table = 8'h06;   5'd9:  vol_table = 8'h07;
        5'd10: vol_table = 8'h08;   5'd11: vol_table = 8'h09;
        5'd12: vol_table = 8'h0B;   5'd13: vol_table = 8'h0D;
        5'd14: vol_table = 8'h10;   5'd15: vol_table = 8'h13;
        5'd16: vol_table = 8'h16;   5'd17: vol_table = 8'h1A;
        5'd18: vol_table = 8'h1F;   5'd19: vol_table = 8'h25;
        5'd20: vol_table = 8'h2C;   5'd21: vol_table = 8'h34;
        5'd22: vol_table = 8'h3D;   5'd23: vol_table = 8'h48;
        5'd24: vol_table = 8'h54;   5'd25: vol_table = 8'h63;
        5'd26: vol_table = 8'h74;   5'd27: vol_table = 8'h88;
        5'd28: vol_table = 8'h9F;   5'd29: vol_table = 8'hBA;
        5'd30: vol_table = 8'hD9;   5'd31: vol_table = 8'hFF;
        default: vol_table = 8'h00;
    endcase
endfunction

// ------------------------------------------------------------ регистры
reg [11:0] freq_a, freq_b, freq_c;
reg  [4:0] noise;
reg  [7:0] settings;
reg  [4:0] level_a, level_b, level_c;
reg [15:0] envelope;
reg  [3:0] shape;
reg  [3:0] addr;
reg        env_reset;

always @(posedge CLK or posedge RESET) begin
    if (RESET) begin
        freq_a <= 12'd0; freq_b <= 12'd0; freq_c <= 12'd0;
        noise <= 5'd0;
        settings <= 8'hFF;
        level_a <= 5'd0; level_b <= 5'd0; level_c <= 5'd0;
        envelope <= 16'd0;
        shape <= 4'd0;
        addr <= 4'd0;
        env_reset <= 1'b0;      // отличие от оригинала, см. шапку
    end
    else begin
      // ИСПРАВЛЕНО (17.12.2026): env_reset держится, пока идёт запись в регистр
      // 13, и ещё один такт. В оригинале он снимался только следующей записью
      // данных в любой регистр, и огибающая после записи формы стояла в
      // начальном состоянии (при спаде на максимуме) до неё: живая микросхема
      // стартует огибающую сразу (tb_ym2149, раздел 9).
      env_reset <= 1'b0;
      if (CS && BDIR) begin
        if (BC)
            addr <= DI[3:0];
        else begin
            case (addr)
                4'h0: freq_a[7:0]    <= DI;
                4'h1: freq_a[11:8]   <= DI[3:0];
                4'h2: freq_b[7:0]    <= DI;
                4'h3: freq_b[11:8]   <= DI[3:0];
                4'h4: freq_c[7:0]    <= DI;
                4'h5: freq_c[11:8]   <= DI[3:0];
                4'h6: noise          <= DI[4:0];
                4'h7: settings       <= DI;
                4'h8: level_a        <= DI[4:0];
                4'h9: level_b        <= DI[4:0];
                4'hA: level_c        <= DI[4:0];
                4'hB: envelope[7:0]  <= DI;
                4'hC: envelope[15:8] <= DI;
                4'hD: begin shape <= DI[3:0]; env_reset <= 1'b1; end
                default: ;          // 14, 15 — только в копии для чтения, ниже
            endcase
        end
      end
    end
end

// ------------------------------------------------------------ чтение
// Регистры 14 и 15 читаются только когда соответствующий порт настроен на
// ввод; иначе, как и у всех неописанных случаев, читается 0xFF.
//
// КОПИЯ ДЛЯ ЧТЕНИЯ — В РАСПРЕДЕЛЁННОЙ ПАМЯТИ (01.11.2026, ужимка). Выбор
// «один из шестнадцати» на восемь разрядов был самым большим узлом ядра после
// таблиц громкости. Здесь каждая запись данных кладёт байт ещё и в память
// 16 x 8 по тому же адресу, уже обрезанный до ширины регистра, а читается
// память по addr — тот же адрес, что у записи, и порт у неё один.
// Порты 14, 15 больше нигде не нужны и живут только здесь.
// Память сбросом не обнуляется, поэтому у каждого регистра признак «записан
// после сброса» (wr_ok, асинхронный сброс, как у регистров): незаписанный
// читается значением по сбросу — 0, у регистра 7 — FFh.
function [7:0] rd_mask;            // какие разряды у регистра есть
    input [3:0] a;
    case (a)
        4'h1, 4'h3, 4'h5, 4'hD:  rd_mask = 8'h0F;
        4'h6, 4'h8, 4'h9, 4'hA:  rd_mask = 8'h1F;
        default:                 rd_mask = 8'hFF;
    endcase
endfunction

(* syn_ramstyle = "distributed" *) reg [7:0] rb [0:15];
reg [15:0] wr_ok;
wire       rb_we = CS & BDIR & ~BC;
integer    rb_k;
initial for (rb_k = 0; rb_k < 16; rb_k = rb_k + 1) rb[rb_k] = 8'h00;
always @(posedge CLK)
    if (rb_we && !RESET) rb[addr] <= DI & rd_mask(addr);
always @(posedge CLK or posedge RESET)
    if (RESET)      wr_ok <= 16'd0;
    else if (rb_we) wr_ok[addr] <= 1'b1;

wire rd_ff = (addr == 4'hE) ? !(HAS_PORTS && settings[6])
           : (addr == 4'hF) ? !(HAS_PORTS && settings[7])
           : 1'b0;
assign DO = rd_ff        ? 8'hFF
          : wr_ok[addr]  ? rb[addr]
          : (addr == 4'h7) ? 8'hFF : 8'h00;

// ------------------------------------------------------------ делитель
// Тональные счётчики тикают раз в 8 разрешений, шумовой — раз в 16.
// НАЧАЛЬНЫЕ ЗНАЧЕНИЯ ОБЯЗАТЕЛЬНЫ. В VHDL они заданы при объявлении
// (`cnt_div : unsigned := (others => '0')` и так далее), и на них всё держится:
// без них cnt_div стартует неопределённым, условие cnt_div == 0 не выполняется
// никогда, делитель не тикает и тона нет вовсе. При переводе я их сперва
// потерял, и тестбенч это поймал — зависанием на ожидании смены уровня.
// Для Lattice это ещё и значение после конфигурации, то есть не только про
// симуляцию.
reg [2:0] cnt_div = 3'd0;
reg       noise_div = 1'b0;
reg       ena_div = 1'b0, ena_div_noise = 1'b0;

always @(posedge CLK) begin
    if (ENA) begin
        ena_div       <= 1'b0;
        ena_div_noise <= 1'b0;
        if (cnt_div == 3'd0) begin
            cnt_div   <= 3'd7;
            ena_div   <= 1'b1;
            noise_div <= ~noise_div;
            // Читается СТАРОЕ значение noise_div — так же, как в VHDL: там
            // сигнал в том же такте ещё не обновлён, здесь неблокирующее
            // присваивание вступит в силу только в конце такта.
            if (noise_div)
                ena_div_noise <= 1'b1;
        end
        else
            cnt_div <= cnt_div - 3'd1;
    end
end

// -------------------------------------------------------- генератор шума
// Сдвиговый регистр на 17 разрядов, отводы 0 и 3 (как у настоящей микросхемы,
// период 2^17 - 1; в исходном VHDL стояли 0 и 2, период 114681, tb_ym2149_noise).
// Слагаемое poly17_zero
// выводит регистр из нулевого состояния, в котором он иначе залипнет навсегда.
//
// СРАВНЕНИЕ С ПЕРИОДОМ (здесь и ниже). В оригинале `cnt >= (p == 0 ? 0 : p - 1)`;
// это то же самое, что `cnt + 1 >= p` (при p = 0 обе части верны всегда), а
// cnt + 1 нужен и так. Вычитателей периода и проверок на нуль не остаётся
// (31.10.2026, ужимка кристалла; сверено с прежним ядром по тактам).
reg [16:0] poly17 = 17'd0;
reg  [4:0] noise_gen_cnt = 5'd0;
wire [5:0] noise_gen_nxt = noise_gen_cnt + 6'd1;
// Нуль регистра — признаком, а не сравнением 17 разрядов (01.11.2026,
// ужимка). Из ненулевого состояния сдвиг в нуль не попадает: нуль после
// сдвига требует poly17[16:1] = 0, тогда и отвод 2 нулевой, а с ним и 0.
// Значит, нуль — только начальное состояние до первого сдвига.
reg        poly17_zero    = 1'b1;

always @(posedge CLK) begin
    if (ENA && ena_div_noise) begin
        if (noise_gen_nxt >= {1'b0, noise}) begin
            noise_gen_cnt <= 5'd0;
            poly17 <= {poly17[0] ^ poly17[3] ^ poly17_zero, poly17[16:1]};
            poly17_zero <= 1'b0;
        end
        else
            noise_gen_cnt <= noise_gen_nxt[4:0];
    end
end

wire noise_gen_op = poly17[0];

// ------------------------------------- тональные генераторы и делитель огибающей
// Период 0 равен периоду 1 — так в микросхеме.
//
// ПО ОЧЕРЕДИ НА ОДНОМ СУММАТОРЕ (13.11.2026, ужимка). Прежде у каналов A, B, C
// и делителя огибающей были свои «+1» и свои сравнения с периодом — восемь
// цепочек переноса (~60 CCU2D). Все четыре шагают в одном и том же такте
// (ENA при ena_div), и дальше их до следующего ENA никто не читает: тон —
// смеситель, env_ena — огибающая, и оба только по ENA. Поэтому шаг A делается
// в такте ENA, B, C и огибающая — в трёх следующих тактах (ph = 1, 2, 3).
// ENA ay_iface.v даёт не чаще раза в 28 тактов, так что к следующему ENA всё
// уже на местах. ВНИМАНИЕ: ядро теперь требует ENA не чаще раза в 4 такта
// (tb_ym2149 с ENA = 1 видит тон на такт позже — тот же период).
//
// Периоды — какими они были в такте ENA: B, C и огибающая снимаются в
// триггеры на этом такте (запись с шины или RESET тактом позже их уже не
// касаются, как и в прежнем ядре). A считается в самом такте ENA, живым.
// Счётчики — кольцом из четырёх регистров: голова rq0 идёт в сумматор,
// результат — в хвост, за четыре шага кольцо возвращается на место
// (rq0 — A, rq1 — B, rq2 — C, rq3 — огибающая). Выбора счётчика нет.
// Тональные счётчики меньше 4096 (сброс при nxt >= freq), и в 16 разрядах
// кольца старшие четыре у них нули — сравнение то же, что прежнее 13-разрядное.
reg        tone_op_a = 1'b0, tone_op_b = 1'b0, tone_op_c = 1'b0;
reg        env_ena = 1'b0;
// syn_srlstyle: иначе Synplify кладёт кольцо в распределённую память со
// счётчиком адреса (seqShift, 4 SPR16X4C).
(* syn_srlstyle = "registers" *) reg [15:0] rq0 = 16'd0, rq1 = 16'd0, rq2 = 16'd0, rq3 = 16'd0;
reg [11:0] sn_b = 12'd0, sn_c = 12'd0;
reg [15:0] sn_e = 16'd0;
reg  [1:0] ph = 2'd0;                   // 0 — A (в такте ENA) или покой
wire       p_go  = ENA & ena_div;
wire       p_on  = p_go | (ph != 2'd0);
reg [15:0] p_per;
always @(*) case (ph)
    2'd0: p_per = {4'd0, freq_a};
    2'd1: p_per = {4'd0, sn_b};
    2'd2: p_per = {4'd0, sn_c};
    default: p_per = sn_e;
endcase
wire [16:0] p_nxt  = {1'b0, rq0} + 17'd1;
wire        p_wrap = (p_nxt >= {1'b0, p_per});

always @(posedge CLK) begin
    if (p_go) begin sn_b <= freq_b; sn_c <= freq_c; sn_e <= envelope; end
    if (ENA) env_ena <= 1'b0;
    if (p_on) begin
        ph  <= ph + 2'd1;
        rq0 <= rq1; rq1 <= rq2; rq2 <= rq3;
        rq3 <= p_wrap ? 16'd0 : p_nxt[15:0];
        if (p_wrap) case (ph)
            2'd0: tone_op_a <= ~tone_op_a;
            2'd1: tone_op_b <= ~tone_op_b;
            2'd2: tone_op_c <= ~tone_op_c;
            default: env_ena <= 1'b1;
        endcase
    end
end

// ------------------------------------------------------------ огибающая
// shape[3] — продолжение, shape[2] — атака, shape[1] — чередование,
// shape[0] — удержание. Логика ниже повторяет оригинал ветка в ветку.
reg [4:0] env_vol = 5'd0;
reg       env_inc = 1'b0, env_hold = 1'b0;

// ЗАГРУЗКА СИНХРОННАЯ, в отличие от оригинала, и это не вкусовщина.
// В VHDL env_reset стоял в списке асинхронного сброса, а загружаемое им значение
// зависит от shape, то есть непостоянно. Синтез такое не берёт: асинхронный вход
// триггера загружает только константу. Yosys прямо и сказал: «Async reset
// env_reset yields non-constant value 5'mmmmm for signal env_vol». Оригинал
// собирался в Quartus, который это проглатывал.
//
// Поведение сохраняется: env_reset ставится тактируемым процессом и держится до
// следующей записи данных, а огибающая двигается только по ENA и env_ena —
// значит задержка загрузки на один такт ни на что не влияет. Зато уходит
// асинхронный сброс, управляемый обычной логикой.
always @(posedge CLK) begin
    if (env_reset) begin
        // shape[2] — бит атаки: ноль означает спад, и тогда начинаем сверху.
        env_vol  <= shape[2] ? 5'b00000 : 5'b11111;
        env_inc  <= shape[2];
        env_hold <= 1'b0;
    end
    else if (ENA && env_ena) begin
        if (!env_hold)
            env_vol <= env_vol + {{4{~env_inc}}, 1'b1};   // +1 или +31 = -1: один сумматор
        if (!shape[3]) begin
            if (!env_inc) begin
                if (env_vol == 5'b00001) env_hold <= 1'b1;
            end
            else begin
                if (env_vol == 5'b11111) env_hold <= 1'b1;
            end
        end
        else if (shape[0]) begin
            if (!env_inc) begin
                if (shape[1]) begin
                    if (env_vol == 5'b00000) env_hold <= 1'b1;
                end
                else begin
                    if (env_vol == 5'b00001) env_hold <= 1'b1;
                end
            end
            else begin
                if (shape[1]) begin
                    if (env_vol == 5'b11111) env_hold <= 1'b1;
                end
                else begin
                    if (env_vol == 5'b11110) env_hold <= 1'b1;
                end
            end
        end
        else if (shape[1]) begin
            if (!env_inc) begin
                if (env_vol == 5'b00001) env_hold <= 1'b1;
                if (env_vol == 5'b00000) begin env_hold <= 1'b0; env_inc <= 1'b1; end
            end
            else begin
                if (env_vol == 5'b11110) env_hold <= 1'b1;
                if (env_vol == 5'b11111) begin env_hold <= 1'b0; env_inc <= 1'b0; end
            end
        end
    end
end

// ------------------------------------------------------------ смеситель
// settings[2:0] — запрет тона по каналам, settings[5:3] — запрет шума.
// Единица ЗАПРЕЩАЕТ, поэтому «или»: канал звучит, когда разрешённый источник
// даёт единицу. level[4] выбирает между постоянной громкостью и огибающей —
// до таблицы: одна таблица на канал вместо двух (31.10.2026, то же значение).
//
// ОДНА ТАБЛИЦА НА ТРИ КАНАЛА (01.11.2026, ужимка). Каналы берут таблицу по
// очереди: A — в такте ENA, B — тактом позже, C — двумя. Выход канала c —
// ровно прежний выход, задержанный на c тактов clk (20 и 40 нс): индекс
// таблицы B и C снимается в такте ENA, из того же состояния, что читал
// прежний смеситель, и только ждёт своей очереди в q_b, q_c. Заглушённый канал
// идёт в таблицу индексом 0 — там и так 0, отдельный выбор нуля не нужен.
// Опора: ENA не чаще раза в 3 такта clk (у ay_iface — раз в 28-29).
// Сброс тоже задержан: прежний выход обнулялся асинхронно, то есть уже в такте
// сброса, поэтому B обнуляется синхронно по самому RESET, C — по RESET
// тактом позже; очередь по ENA в такте сброса не начинается (как и прежде,
// сброс главнее ENA).
wire [4:0] vsel_a = level_a[4] ? env_vol : {level_a[3:0], 1'b1};
wire [4:0] vsel_b = level_b[4] ? env_vol : {level_b[3:0], 1'b1};
wire [4:0] vsel_c = level_c[4] ? env_vol : {level_c[3:0], 1'b1};
wire [4:0] vi_a = ((settings[0] | tone_op_a) & (settings[3] | noise_gen_op)) ? vsel_a : 5'd0;
wire [4:0] vi_b = ((settings[1] | tone_op_b) & (settings[4] | noise_gen_op)) ? vsel_b : 5'd0;
wire [4:0] vi_c = ((settings[2] | tone_op_c) & (settings[5] | noise_gen_op)) ? vsel_c : 5'd0;

reg  [4:0] q_b = 5'd0, q_c = 5'd0;      // индексы B и C, снятые в такте ENA
reg        mx_b = 1'b0, mx_c = 1'b0;    // очередь B, очередь C
reg        rst_c = 1'b1;                // RESET тактом позже, для C
wire [7:0] vt = vol_table(ENA ? vi_a : q_b);

always @(posedge CLK) begin
    mx_b  <= ENA & ~RESET;
    mx_c  <= mx_b;
    rst_c <= RESET;
    if (ENA) begin q_b <= vi_b; q_c <= vi_c; end
    else if (mx_b) q_b <= q_c;          // C встаёт на место B
end

always @(posedge CLK or posedge RESET) begin
    if (RESET)    OUT_A <= 8'd0;
    else if (ENA) OUT_A <= vt;
end
always @(posedge CLK) begin
    if (RESET)     OUT_B <= 8'd0;
    else if (mx_b) OUT_B <= vt;
    if (rst_c)     OUT_C <= 8'd0;
    else if (mx_c) OUT_C <= vt;
end

endmodule

`default_nettype wire
