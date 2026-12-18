// rev5: снимок кадра под лучом в PSRAM — fb_copy.v, переложенный на пакеты
// (doc/NEXT.md, 16). Что снимаем, когда и почему так — там же, в fb_copy.v:
// задание на строку растра (карта и, если грязная, строка памяти), грязные
// строки по чётности, бордюр, номер кадра и звук рядом.
//
// ЧТО ИНАЧЕ. Свои циклы на общей шине статики шли по байту и упирались в окна
// машины. Здесь строка памяти — 128 байт подряд и в зеркале, и в снимке
// (ps_map.v): четыре пары «пакет чтения 32 байта в буфер — пакет записи 32
// байта из буфера». Буфер — прежняя очередь на 32 байта в распределённой
// памяти; пакеты по 64 байта сэкономили бы 10 % времени, но вдвое больше
// памяти. Порядок байт в строке — как идёт луч: {колонка 5, слой 2}, и
// колонку c мы читаем раньше, чем луч до неё дойдёт (c x 1,32 мкс после опоры:
// первые 8 колонок — за 1,7 мкс).
//
// РАСКЛАД В PSRAM (выше 512 КБ, ESP их не видит):
//   снимок чётности p, строка памяти r, байт j — 80000h + p x 10000h + r x 128 + j;
//   карта, строка экрана y                      — 88000h + p x 10000h + y;
//   отметка строки экрана y                     — 88100h + p x 10000h + y.
// Бордюр, номер кадра и звук — по прежним логическим адресам «DD6B» (их
// читает ESP, fw/board.c): ps_map.v их не переставляет, адрес — как есть.
//
// ТОЧНО ПО ЛУЧУ (07.11.2026, doc/NEXT.md 16.1). Снимок — то, что показал
// телевизор: каждый байт таким, каким его прочитал видеоцикл машины. Раньше
// (PACE, 05.11) кусок строки читался, когда луч у его середины, — ошибка до
// четырёх колонок, а строку, чистую в миг опоры, запись под лучом не делала
// грязной до следующего кадра. Теперь так:
//   * СТРОКУ ПАМЯТИ БЕРЁМ НА СТРОКУ РАНЬШЕ. На опоре строки y (s_stb, видеоцикл
//     колонки 1) ставится задание на строку y + 1: строка памяти — s_row - 1
//     (счётчик S машины убывает на строку), у первой строки картинки —
//     прокрутка из порта A (опора строки PIC_LINE0 - 1). Луч до неё ещё не
//     дошёл, и всё, что лежит в зеркале к чтению, телевизор тоже покажет;
//   * ЗАПИСЬ ДО ЛУЧА ДОПИСЫВАЕМ В СНИМОК (pt). Строки «под ружьём» две: cu_r
//     (по ней идёт луч) и pv_r (следующая, задание уже стоит). Запись
//     процессора в такую строку, в колонку c, до которой луч не дошёл (cyc <
//     CYC_COL0 + c: видеоцикл колонки c ещё не начался), psram_arb.v кладёт и
//     в зеркало, и в снимок этой чётности. Запись после луча — только в
//     зеркало и в признак «грязная»: её покажет следующий кадр, как и
//     телевизор. Место луча — счёт видеоциклов vid_raster.v (cyc), а не
//     время: видеоцикл и цикл процессора на шине машины не пересекаются,
//     порядок их однозначен;
//   * ЧИСТУЮ СТРОКУ НЕ ЧИТАЕМ И ТАК: в снимке этой чётности она та же, что в
//     зеркале на миг задания (её не писали с прошлого задания, а всё, что
//     писали до луча в прошлый раз, дописано), а записи после задания
//     дописываются;
//   * ПОРЯДОК В PSRAM. Кусок прочитан, а записан в снимок ещё нет — c_lock:
//     арбитр не пускает очередь процессора, иначе дописка легла бы раньше
//     записи куска и та затёрла бы её старым байтом;
//   * ПРЕДСКАЗАНИЕ НЕ СБЫЛОСЬ (на опоре строки y s_row не та, что в задании,
//     или задания не было — опора пропала, первая строка после потери растра):
//     строку y снимаем сразу, как до 05.11 (fix), колонки, которые луч уже
//     прошёл, — с ошибкой, только в этой строке;
//   * ГОТОВНОСТЬ ВЫБОРКЕ (done_y) — не дальше луча: строка y окончательна,
//     когда луч её прошёл, до того в неё ещё дописывают (bl).
//
// ОТМЕТКИ ДЛЯ ESP (doc/NEXT.md 16.3). Вслед за заданием строки экрана y —
// байт 88100h + p x 10000h + y: разряд 0 — строку памяти снимали заново
// (была грязной для этой чётности или снимок целый). Карта и отметки — один
// блок ESP, 512 байт. Строку, которую не снимали, с прошлой своей съёмки не
// писали, и в снимке p она та же, что в снимке другой чётности, если и там
// показана: ESP шлёт браузеру только отмеченные строки памяти и карту, кадр
// по карте собирает браузер, и прокрутка строк не тащит. Номер снятого
// целиком кадра — ok_seq, его чётность — ok_par (меняются, когда легла
// отметка строки 255; снимок живёт до строки 40 через кадр). ok_bad — в
// кадре терялось задание: его строки и отметки — от кадра раньше, ESP
// считает изменённым всё.
//
// ПАУЗА (pause) — в текстовом режиме снимки не нужны, а полоса PSRAM нужна
// шрифту: заданий не берём, и после паузы оба снимка снимаются целиком.
//
// ДВОЙНАЯ БУФЕРИЗАЦИЯ (db_on, порт 3Fh, doc/DBUF.md). Программа рисует в
// видеопамять без оглядки на луч, а VGA показывает только кадры, которые она
// объявила готовыми. Пока db_on, заданий по лучу нет и запись до луча в снимок
// не дописывается: снимок db_par стоит, выборка показывает его и готовности
// не ждёт. По present — проход: задания на строки 0..255 подряд, не по лучу,
// в снимок другой чётности (tp), строка памяти — прокрутка - y, как считает S
// машины. Читается строка, только если грязная для tp (или снимок tp целый),
// карта и отметка пишутся всегда. Проход кончился — db_par = tp; выборка
// берёт его со следующего кадра VGA. Новый проход ждёт, пока выборка не
// перейдёт на db_par: иначе он писал бы в показываемый снимок.
// Записи процессора, легшие до present, в проход попадают: очередь Q у
// арбитра старше C. Записи во время прохода могут попасть в кадр — поэтому
// db_busy: программа ждёт его снятия и только потом рисует дальше.
// ПРОХОД — ТЕМ ЖЕ ПУТЁМ, ЧТО ЗАДАНИЕ ВПЕРЁД ПО ЛУЧУ (ради места в ПЛИС): в
// режиме cu_y, pv_r и h_v лучу не нужны, номер строки — cu_y1, строка памяти
// — pv_r, она убывает через тот же вычитатель, что s_row - 1. Чётность
// заданий — общая (cp), своей у задания нет; поэтому на входе и на выходе
// оба снимка считаются целыми: задание, которое шло при переключении, могло
// лечь не в тот снимок, а полный проход это закрывает (около 5 мс один раз).
//
// СЛОЙ БЛИТТЕРА (02.12.2026, doc/programming/blitter.md). Пока bl_on
// (программа включила слой разрядом 2 порта 3Fh и ESP с блиттером жива),
// каждый кусок строки после чтения зеркала читается ещё и из слоя — 48 байт:
// 8 колонок по {M01, P0, P1, M23, P2, P3}, A0000h + {страница, строка, кусок,
// 6 нулей} — и сводится в буфере на месте: байт = (зеркало & ~маска) | план
// (ESP кладёт планы уже под маской). Маска — на пару планов (02.12.2026):
// в режиме 512 правую точку дают только 8000/A000 (P0, P1), левую — только
// C000/E000 (P2, P3), и маска на точку 512 — своя у каждой пары. В режиме
// 256 ESP пишет M01 = M23; режим ПЛИС тут знать не нужно. Смена страницы (SHOW) пересводит только строки,
// которые ESP пометила (em: 0x52 + поток строк), включение и выключение слоя —
// весь экран. Дописка «до луча» (pt) при слое выключена: она миновала бы свод.
// В двойном буфере со слоем «кадр готов» ждёт ESP (need_go -> esp_go).
`default_nettype none
module fb_snap #(
    parameter [8:0]  PIC_LINE0 = 9'd40,
    parameter [5:0]  CYC_COL0  = 6'd8       // видеоцикл колонки 0 (vid_raster.v)
) (
    input  wire        clk,
    input  wire        reset,
    input  wire        pause,
    // двойная буферизация (порт 3Fh, db_port в top.v)
    input  wire        db_on,
    input  wire        db_present,         // импульс: кадр готов
    input  wire        f_par,              // чётность, которую выборка показывает сейчас
    output wire        db_busy,
    output wire        db_show,            // выборке: показывать db_par, готовности не ждать
    output reg         db_par = 1'b0,
    // слой блиттера (ESP): сводится со строкой зеркала при снимке
    input  wire        bl_on,
    input  wire        bl_page,
    input  wire        esp_go,             // импульс: ESP досчитала кадр блиттера
    input  wire        em_stb,             // ESP изменила строку памяти em_row слоя
    input  wire [7:0]  em_row,
    output wire        bl_need,            // ESP: «кадр готов» ждёт тебя
    // растр (vid_raster.v)
    input  wire        rast_ok,
    input  wire [8:0]  line,
    input  wire        s_stb,
    input  wire [7:0]  s_row,
    input  wire        par,
    input  wire        l_stb,              // началась строка счёта (видеоцикл 0)
    input  wire [5:0]  cyc,                // видеоцикл в строке (pos[7:2])
    input  wire [7:0]  port_a,             // прокрутка: строка памяти первой строки картинки
    // горизонтальная прокрутка (порт 3Bh, top.v): берётся в снимок тогда же,
    // когда вертикальная, — у каждого снимка своя (hs0, hs1 — fb_pfetch.v)
    input  wire [7:0]  hs_in,
    output reg  [7:0]  hs0 = 8'd0,
    output reg  [7:0]  hs1 = 8'd0,
    // запись процессора, которую sram_ctl.v отдаёт сейчас (m_stb): дописать ли её в снимок
    input  wire        m_stb,
    input  wire [15:0] m_a,
    output wire        pt,
    output wire        pt_p,               // чётность снимка
    // записи машины в видеопамять легли в PSRAM (psram_arb.v)
    input  wire        w_mark,
    input  wire [7:0]  w_row,
    // бордюр строки (vid_rec.v)
    input  wire        brd_stb,
    input  wire [8:0]  brd_line,
    input  wire [7:0]  brd_val,
    // звук и номер кадра (snd_tap.v)
    input  wire        snd_stb,
    input  wire [8:0]  snd_line,
    input  wire [5:0]  snd_fc,
    input  wire [7:0]  snd_l,
    input  wire [7:0]  snd_r,
    input  wire        fc_stb,
    input  wire [5:0]  fc,
    // PSRAM (psram_arb.v, заявитель C)
    output reg         c_req = 1'b0,
    output reg         c_wr = 1'b0,
    output reg  [22:0] c_addr = 23'd0,
    output reg  [6:0]  c_len = 7'd1,
    output wire [7:0]  c_wdata,
    input  wire        c_go,
    input  wire        c_wnext,
    input  wire        c_rvalid,
    input  wire        c_done,
    input  wire [7:0]  rdata,
    // выборке
    output reg  [8:0]  done_y = 9'd0,
    output reg         done_par = 1'b0,
    // показания
    output reg  [7:0]  late = 8'd0,
    output wire        c_lock,            // арбитру: кусок прочитан, не записан — Q не пускать
    // снятый целиком кадр — для ESP
    output reg  [7:0]  ok_seq = 8'd0,
    output reg         ok_par = 1'b0,
    output reg         ok_bad = 1'b0
);
// ------------------------------------------------------------ грязные строки (как fb_copy.v)
reg  [3:0] dm [0:127];
function [3:0] dm_put(input [3:0] w, input odd, input [1:0] v);
    dm_put = odd ? {v, w[1:0]} : {w[3:2], v};
endfunction
reg        full0 = 1'b1, full1 = 1'b1;
// full выставлен посреди кадра (слой включили или сняли, задание потеряно,
// пауза): строки до этого места в нем уже прошли без full, и строка 255 его
// не гасит - снимок этой четности снимется целиком еще раз со строки 0
reg        nc0 = 1'b0, nc1 = 1'b0;
reg        mk_pend = 1'b0;
reg  [7:0] mk_row = 8'd0;

wire [8:0] y_raw = line - PIC_LINE0;
wire       pic = rast_ok && (line >= PIC_LINE0) && !y_raw[8];
wire [7:0] y8 = y_raw[7:0];
wire       sg = s_stb && rast_ok;         // опора; дальше — только через провода, как было
// двойная буферизация: db — режим, взятый тактом позже входа (фронты ниже)
reg        db = 1'b0;
reg        pr_pend = 1'b0;                 // present пришёл, проход не начат
reg        sw_on = 1'b0;                   // идёт проход
reg        sw_end = 1'b0;                  // строка 255 прохода поставлена
wire       tp = ~db_par;                   // снимок прохода
wire       stop = pause || db;             // задания по лучу не ставить
wire       go = sg && !stop;

// ------------------------------------------------------------ строки под лучом
reg  [7:0] cu_r = 8'd0, cu_y = 8'd0, pv_r = 8'd0;
// номер строки задания вперёд — cu_y + 1: на опоре строки y cu_y = y, а у
// строки PIC_LINE0 - 1 y8 = FFh, и вперёд выходит строка 0
wire [8:0] cu_y1 = {1'b0, cu_y} + 9'd1;
reg        cu_v = 1'b0, pv_v = 1'b0, nl = 1'b0;   // nl — строка счёта сменилась после опоры
wire [5:0] c_at = CYC_COL0 + {1'b0, m_a[12:8]};   // видеоцикл колонки записи
wire       ahead = cyc < c_at;
wire       pt_cu = cu_v && !nl && m_a[7:0] == cu_r && ahead;
wire       pt_pv = pv_v && m_a[7:0] == pv_r && (!nl || ahead);
assign pt   = m_a[15] && !stop && !bl_on && (pt_cu || pt_pv);
// Дописанную строку ESP должен увидеть изменённой (отметка, doc/NEXT.md 16.3):
// чистую строку задание не снимало и отметило нулём. pf_* — в строку дописали;
// когда луч её прошёл, отметка строки экрана ставится заново (mf, боковая запись).
reg        pf_cu = 1'b0, pf_pv = 1'b0;
reg        mf_v = 1'b0;                    // строка — cu_y: до следующей опоры 12 мкс
wire       mf_set = l_stb && !(sg) && cu_v && !nl && pf_cu;
// снятый целиком кадр (ok_seq) — когда луч прошёл строку 255 и её отметка легла
reg        ok_pend = 1'b0, okp_bad = 1'b0;
assign pt_p = par;

// задание вперёд (строка y + 1) и снятие сразу (строка y, предсказание не сбылось)
wire       pre   = rast_ok && (line == PIC_LINE0 - 9'd1);
wire       ah    = go && (pre || (pic && y8 != 8'd255));
// в режиме тот же вычитатель ведёт строку памяти прохода: pv_r - 1, а на
// начале прохода — прокрутка
wire       sw_st;
wire [7:0] ah_r  = (db ? sw_st : pre) ? port_a : (db ? pv_r : s_row) - 8'd1;
wire       fix   = go && pic && !(pv_v && cu_y1[7:0] == y8 && pv_r == s_row);
reg        h_v = 1'b0;                     // задание вперёд: признак — тактом позже, строка и
                                           // номер — pv_r и cu_y1, чётность одна на всю картинку

// в режиме опора строк dm не трогает: такт отдан проходу (h_v)
wire       sgb    = sg && !db;
// ESP помечает строки слоя блиттера (em): тем же путём, что запись процессора,
// но после неё — байты ESP идут раз в микросекунду, место всегда найдётся
reg        em_pend = 1'b0;
reg  [7:0] em_r = 8'd0;
wire       em_do = !w_mark && !mk_pend && em_pend;
wire [7:0] dm_row = sgb ? s_row : h_v ? pv_r : w_mark ? w_row : em_do ? em_r : mk_row;
wire [3:0] dw     = dm[dm_row[7:1]];
wire [1:0] d_now  = dm_row[0] ? dw[3:2] : dw[1:0];
wire       cp     = db ? tp : par;        // чётность заданий
wire       is_dirty = cp ? d_now[1] : d_now[0];
wire       is_full  = cp ? full1 : full0;
wire       take   = is_full || is_dirty;
wire [1:0] d_clr  = cp ? {1'b0, d_now[0]} : {d_now[1], 1'b0};

// постановка: в такт опоры — fix, тактом позже — задание вперёд (в режиме
// — строка прохода)
wire       psh   = fix || h_v;
wire [7:0] psh_y = h_v ? cu_y1[7:0] : y8;
wire [7:0] psh_r = h_v ? pv_r : s_row;
wire       psh_p = cp;

// ------------------------------------------------------------ задания: одно ждёт, одно в работе
// fix и задание вперёд ставятся тактом друг за другом: fix сразу уходит в
// работу (прошлое задание кончилось строку назад), место освобождается. Если
// задание строки ещё идёт, новое теряется — снимок этой чётности заново целиком.
reg        j_v = 1'b0;
reg  [7:0] j_y = 8'd0, j_r = 8'd0;
reg        j_c = 1'b0;                     // чётность заданий — par: задания только в картинке
reg  [8:0] bl = 9'd0;                      // строки выше bl луч прошёл

reg        a_v = 1'b0;
reg  [7:0] a_y = 8'd0, a_row = 8'd0;
reg        a_c = 1'b0;
wire       a_p = cp, j_p = cp;
reg        okp_par = 1'b0;
reg  [3:0] stp = 4'd0;                     // 0 — карта; 1..8 — чтение / запись куска (stp - 1) / 2; 9 — отметка
reg        cur_bad = 1'b0;                 // в этом кадре терялось задание
reg  [7:0] buf_m [0:31];
// СЛОЙ БЛИТТЕРА: кусок строки — 8 колонок по {M01, P0, P1, M23, P2, P3}, 48 байт,
// по адресу A0000h + {страница, строка 8, кусок 2, 6 нулей}. Байт снимка =
// (зеркало & ~маска) | блиттер (ESP кладёт блиттер уже под маской).
reg        bph = 1'b0;                     // кусок зеркала прочитан, читаем слой
reg        op_cmb = 1'b0;                  // идёт чтение слоя: свод в буфер
reg  [2:0] cpos = 3'd0;                    // место в шестёрке {M01, P0, P1, M23, P2, P3}
reg  [7:0] cm = 8'd0;                      // маска колонки
reg        bl_on_q = 1'b0, bl_page_q = 1'b0;
// ОЖИДАНИЕ ESP (02.12.2026). В двойном буфере со слоем «кадр готов» — кадр
// обоих слоёв: проход начинается, только когда ESP досчитала кольцо до
// запроса и выгрузила страницу слоя (esp_go). Иначе слой процессора и слой
// блиттера одного кадра могли бы выйти в разных кадрах VGA. Ждём, только пока
// слой включён — а он включён, пока ESP жива (признак g, top.v): упавшая ESP
// игру не повесит.
reg        need_go = 1'b0;
assign bl_need = db && bl_on && need_go;
reg  [4:0] bw = 5'd0, br = 5'd0;           // буфер: куда пишем (чтение), откуда берём (запись)

reg        b_v = 1'b0, f_v = 1'b0;
reg        s_v = 1'b0, s_r = 1'b0;
wire       side = b_v | f_v | s_v | mf_v;

reg        fl = 1'b0;                      // пакет в работе (после c_go)
reg        op_side = 1'b0;                 // это боковая запись
reg  [1:0] op_sk = 2'd0;                   // какая: 0 бордюр, 1 номер кадра, 2 звук, 3 отметка дописанной строки
reg        op_sr = 1'b0;                   // звук: канал
reg        op_burst_wr = 1'b0;             // запись куска строки — байты из буфера
reg  [7:0] r_wd = 8'd0;
reg        lk = 1'b0;
assign c_wdata = op_burst_wr ? buf_m[br] : r_wd;
assign c_lock  = lk;

localparam [22:0] SNAP0 = 23'h080000;
function [22:0] snap_a(input p, input [7:0] r, input [1:0] k);
    snap_a = SNAP0 | {6'd0, p, 1'b0, r, k, 5'd0};
endfunction
function [22:0] map_a(input p, input [7:0] y);
    map_a = SNAP0 | {6'd0, p, 1'b1, 7'd0, y};
endfunction
function [22:0] blt_a(input p, input [7:0] r, input [1:0] k);
    blt_a = 23'h0A0000 | {6'd0, p, r, k, 6'd0};
endfunction
function [22:0] mir_a(input [7:0] r, input [1:0] k);
    mir_a = {7'd0, 1'b1, r, k, 5'd0};
endfunction

wire       start = !a_v && j_v;
wire [1:0] kk = stp[2:1] - {1'b0, ~stp[0]} ;   // кусок: (stp - 1) / 2 при stp = 1..8
wire       idle_op = !c_req && !fl;
wire       wb = a_v && !stp[0] && (stp != 4'd0);   // кусок прочитан — записать его в снимок
wire       rd_op = a_v && stp[0] && (stp != 4'd9);
// проход: строку ставим, когда место задания свободно — через такт после
// прошлой постановки (h_v), так что к постановке место ещё свободно
wire       sw_go = db && sw_on && !sw_end && !h_v && !j_v;
assign sw_st   = db && pr_pend && !sw_on && !h_v && !a_v && !j_v && f_par == db_par
               && !(bl_on && need_go);
assign db_busy = pr_pend | sw_on;
assign db_show = db;

always @(posedge clk) begin
    if (reset) begin
        a_v <= 1'b0; j_v <= 1'b0; h_v <= 1'b0; b_v <= 1'b0; f_v <= 1'b0; s_v <= 1'b0;
        full0 <= 1'b1; full1 <= 1'b1; mk_pend <= 1'b0; c_req <= 1'b0; fl <= 1'b0; lk <= 1'b0;
        cu_v <= 1'b0; pv_v <= 1'b0; nl <= 1'b0;
        pf_cu <= 1'b0; pf_pv <= 1'b0; mf_v <= 1'b0; ok_pend <= 1'b0;
        db <= 1'b0; pr_pend <= 1'b0; sw_on <= 1'b0;
    end
    else begin
        // ---- строки под лучом
        if (sg) begin
            cu_r <= s_row; cu_v <= pic && !stop; nl <= 1'b0;
            if (!db) begin cu_y <= y8; pv_r <= ah_r; end
            pf_cu <= pf_pv && pv_v && pv_r == s_row; pf_pv <= 1'b0;
            if (mf_v) begin mf_v <= 1'b0; cur_bad <= 1'b1; end   // отметка не успела: ESP возьмёт всё
            pv_v <= ah;
            if (pic) bl <= {1'b0, y8};
            else if (line >= PIC_LINE0 + 9'd256) bl <= 9'd256;
        end
        else if (l_stb) begin
            nl <= 1'b1;
            if (cu_v && !nl) bl <= cu_y1;                   // луч прошёл строку cu_y
            pf_cu <= 1'b0;
            if (nl) begin cu_v <= 1'b0; pv_v <= 1'b0; end   // опоры не было целую строку
        end
        if (!rast_ok || stop) begin cu_v <= 1'b0; pv_v <= 1'b0; end
        if (m_stb && pt) begin
            if (pt_cu) pf_cu <= 1'b1;
            if (pt_pv) pf_pv <= 1'b1;
        end
        if (mf_set) mf_v <= 1'b1;
        if (ok_pend && bl[8] && !mf_v && !mf_set) begin
            ok_pend <= 1'b0; ok_seq <= ok_seq + 8'd1; ok_par <= db ? okp_par : par; ok_bad <= okp_bad;
        end

        // ---- признаки (как fb_copy.v): в такт опоры — строка fix, тактом
        // позже — строка задания вперёд; запись, легшая в эти такты, ждёт
        h_v <= ah | sw_go;
        if (sgb || h_v) begin
            if ((sgb ? fix : 1'b1) && take) dm[dm_row[7:1]] <= dm_put(dw, dm_row[0], d_clr);
            if (w_mark) begin mk_pend <= 1'b1; mk_row <= w_row; end
        end
        // адрес записи — тот же dm_row, что у чтения: одна память с одним портом
        else if (w_mark || mk_pend) begin
            dm[dm_row[7:1]] <= dm_put(dw, dm_row[0], 2'b11);
            if (!w_mark) mk_pend <= 1'b0;
        end
        else if (em_pend) begin
            dm[dm_row[7:1]] <= dm_put(dw, dm_row[0], 2'b11);
            em_pend <= 1'b0;
        end
        if (em_stb) begin em_pend <= 1'b1; em_r <= em_row; end
        if (pause) begin full0 <= 1'b1; full1 <= 1'b1; nc0 <= 1'b1; nc1 <= 1'b1; end
        bl_on_q <= bl_on; bl_page_q <= bl_page;
        // горизонтальная прокрутка снимка: по лучу — на строке перед картинкой
        // (как port_a в ah_r), в двойном буфере — в начале прохода
        if (db ? sw_st : pre) begin
            if (db ? tp : par) hs1 <= hs_in; else hs0 <= hs_in;
        end
        // включение и выключение слоя — весь экран заново; смена страницы —
        // только строки, которые пометила ESP (em)
        if (bl_on != bl_on_q) begin
            full0 <= 1'b1; full1 <= 1'b1;
            // по лучу кадр идет всегда, в режиме - только пока идет проход; иначе
            // следующий проход начнется со строки 0 и возьмет все строки сам
            if (!db || sw_on) begin if (cp) nc1 <= 1'b1; else nc0 <= 1'b1; end
        end

        // ---- двойная буферизация
        if (db_on && !db) begin
            // вход: показываем то, что выборка показывает сейчас, и сразу проход
            // по целым снимкам (шапка: задание при переключении)
            db <= 1'b1; db_par <= f_par; pr_pend <= 1'b1; sw_on <= 1'b0;
            full0 <= 1'b1; full1 <= 1'b1; nc0 <= 1'b0; nc1 <= 1'b0;
            need_go <= bl_on;                       // вход — тоже «кадр готов»
        end
        else if (!db_on && db) begin
            // выход: проход бросаем (поставленные задания доделаются), снимки
            // по лучу — оба заново целиком
            db <= 1'b0; pr_pend <= 1'b0; sw_on <= 1'b0;
            full0 <= 1'b1; full1 <= 1'b1;
        end
        else if (db) begin
            if (sw_st) begin
                sw_on <= 1'b1; sw_end <= 1'b0; pr_pend <= db_present;
                cu_y <= 8'hFF; pv_r <= ah_r;            // cu_y1 = 0, строка — прокрутка
            end
            else if (db_present) pr_pend <= 1'b1;
            // новый запрос сильнее ответа на прошлый в тот же такт
            if (esp_go) need_go <= 1'b0;
            if (db_present && bl_on) need_go <= 1'b1;
            if (h_v) begin
                cu_y <= cu_y1[7:0]; pv_r <= ah_r;       // pv_r - 1
                if (cu_y1[7:0] == 8'd255) sw_end <= 1'b1;
            end
            if (sw_on && sw_end && !h_v && !a_v && !j_v) begin sw_on <= 1'b0; db_par <= tp; end
        end

        // ---- очередь заданий
        if (start) begin
            a_v <= 1'b1; a_y <= j_y; a_row <= j_r; a_c <= j_c; stp <= 4'd0;
            j_v <= 1'b0;
        end
        if (psh) begin
            if (psh_y == 8'd0 && !db) begin done_par <= psh_p; bl <= 9'd0; end
            if (psh_y == 8'd255) begin
                if (psh_p) begin if (nc1) nc1 <= 1'b0; else full1 <= 1'b0; end
                else       begin if (nc0) nc0 <= 1'b0; else full0 <= 1'b0; end
            end
            if (!j_v || start) begin
                j_v <= 1'b1; j_y <= psh_y; j_r <= psh_r; j_c <= take;
            end
            else begin
                // задание потеряно: весь снимок этой чётности — заново
                late <= (&late) ? late : late + 8'd1;
                if (psh_p) full1 <= 1'b1; else full0 <= 1'b1;
                if (psh_y != 8'd255) begin if (psh_p) nc1 <= 1'b1; else nc0 <= 1'b1; end
                if (psh_y == 8'd255) begin
                    ok_seq <= ok_seq + 8'd1; ok_par <= psh_p; ok_bad <= 1'b1; cur_bad <= 1'b0;
                end
                else cur_bad <= 1'b1;
            end
        end

        // ---- боковые записи: флаги
        if (brd_stb && rast_ok) b_v <= 1'b1;
        if (snd_stb) begin s_v <= 1'b1; s_r <= 1'b0; end
        if (fc_stb) f_v <= 1'b1;

        // ---- пакеты
        if (c_go) begin
            c_req <= 1'b0; fl <= 1'b1;
            if (!op_side && rd_op) lk <= 1'b1;
        end
        if (c_rvalid) begin
            if (!op_cmb) begin buf_m[bw] <= rdata; bw <= bw + 5'd1; end
            else begin
                cpos <= (cpos == 3'd5) ? 3'd0 : cpos + 3'd1;
                if (cpos == 3'd0 || cpos == 3'd3) cm <= rdata;
                else begin buf_m[bw] <= (buf_m[bw] & ~cm) | rdata; bw <= bw + 5'd1; end
            end
        end
        if (c_wnext) br <= br + 5'd1;
        if (c_done) begin
            fl <= 1'b0; op_burst_wr <= 1'b0; op_cmb <= 1'b0;
            if (op_side) begin
                // гасим ту, что писали: новая строка могла поднять другую
                if (op_sk == 2'd0) b_v <= brd_stb & rast_ok;
                else if (op_sk == 2'd1) f_v <= fc_stb;
                else if (op_sk == 2'd3) mf_v <= mf_set;
                else if (!snd_stb) begin
                    if (op_sr) s_v <= 1'b0; else s_r <= 1'b1;
                end
            end
            else if (stp == 4'd9) begin
                a_v <= 1'b0;
                if (a_y == 8'd255) begin
                    ok_pend <= 1'b1; okp_bad <= cur_bad; okp_par <= a_p; cur_bad <= 1'b0;
                end
            end
            else if (stp[0] && bl_on && !bph) bph <= 1'b1;   // ещё слой этого куска
            else begin
                if (wb) lk <= 1'b0;
                bph <= 1'b0;
                if (stp == 4'd8 || (stp == 4'd0 && !a_c)) stp <= 4'd9;
                else stp <= stp + 4'd1;
            end
        end
        if (idle_op && !c_done) begin
            bw <= 5'd0; br <= 5'd0; cpos <= 3'd0;
            // прочитанный кусок пишем в снимок раньше всего: пока он не лёг,
            // очередь процессора стоит (c_lock)
            if (side && !wb) begin
                c_req <= 1'b1; c_wr <= 1'b1; c_len <= 7'd1; op_side <= 1'b1;
                op_sk <= b_v ? 2'd0 : f_v ? 2'd1 : mf_v ? 2'd3 : 2'd2; op_sr <= s_r;
                if (!b_v && !f_v && mf_v) begin
                    c_addr <= map_a(par, cu_y) | 23'h000100; r_wd <= 8'd1;
                end
                else if (b_v | f_v) begin
                    c_addr <= {4'd0, 3'd1, 16'h4200 + {7'd0, b_v ? brd_line : 9'd312}};
                    r_wd   <= b_v ? brd_val : {2'b00, fc};
                end
                else begin
                    c_addr <= {4'd0, 3'd3, snd_fc, snd_line, s_r};
                    r_wd   <= s_r ? snd_r : snd_l;
                end
            end
            else if (a_v) begin
                c_req <= 1'b1; op_side <= 1'b0;
                if (stp == 4'd0) begin
                    c_wr <= 1'b1; c_len <= 7'd1; c_addr <= map_a(a_p, a_y); r_wd <= a_row;
                end
                else if (stp == 4'd9) begin
                    c_wr <= 1'b1; c_len <= 7'd1; c_addr <= map_a(a_p, a_y) | 23'h000100; r_wd <= {7'd0, a_c};
                end
                else if (stp[0] && bph) begin
                    c_wr <= 1'b0; c_len <= 7'd48; c_addr <= blt_a(bl_page, a_row, kk);
                    op_cmb <= 1'b1;
                end
                else if (stp[0]) begin
                    c_wr <= 1'b0; c_len <= 7'd32; c_addr <= mir_a(a_row, kk);
                end
                else begin
                    c_wr <= 1'b1; c_len <= 7'd32; c_addr <= snap_a(a_p, a_row, kk);
                    op_burst_wr <= 1'b1;
                end
            end
        end

        // ---- готовность: что снято и что луч уже прошёл
        begin : rdy
            reg [8:0] jb;
            if (a_v && a_p == done_par)      jb = {1'b0, a_y};
            else if (j_v && j_p == done_par) jb = {1'b0, j_y};
            else                             jb = 9'd256;  // заданий нет: держит луч (bl)
            done_y <= (jb < bl) ? jb : bl;
        end
    end
end
endmodule
`default_nettype wire
