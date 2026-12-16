// rev5: винт без привода. Регистры IDE на портах 0x50..0x58 изображает ПЛИС,
// команды исполняет ESP по образам на SD-карте (doc/REV5.md).
//
// ЧТО ВИДИТ «ВЕКТОР». Те же порты, что у контроллера 1999 года (ide.v):
// 0x50..0x57 — командный блок ATA, 0x58 — старший байт слова данных (чтение
// 0x50, потом 0x58; запись 0x58, потом 0x50). Блока управления нет и не было.
//
// КТО ЧТО ДЕЛАЕТ. Здесь — только то, на что машине нужен ответ сразу:
// регистры, состояние и выдача слов из буфера сектора. Смысл команд знает ESP.
//   * запись в 0x57 (команда) поднимает BSY и признак pend; ESP узнаёт об этом
//     по разряду 6 байта состояния SPI (ide_remote.v), читает регистры
//     (0x10..0x17) и исполняет;
//   * данные — через буфер сектора ide_remote.v: ESP кладёт сектор в буфер N
//     по SPI и «выкладывает» его машине записью в регистр 7 (ниже). Машина
//     читает (или пишет) 256 слов; на последнем ПЛИС сама ставит BSY и признак
//     done — ESP забирает записанное или кладёт следующий сектор;
//   * конец команды ESP выставляет тоже записью в регистр 7: байт состояния без
//     DRQ.
// Задержка ответа — опрос ESP. Всё это время машина видит BSY и ждёт, как
// ждала бы раскрутки настоящего привода.
//
// СО СТОРОНЫ ESP (запись регистра, ide_remote.v, 0x20|N + младший, старший):
//   N = 1      регистр ошибки — что машина прочтёт после команды;
//   N = 7      выкладка: младший байт — состояние, которое увидит машина,
//              старший — действия:
//                0  GO      начать обмен буфером (DRQ, слово 0)
//                1  DIR     0 — машина читает буфер, 1 — пишет
//                2  BUF     номер буфера
//                3  ACK     снять done и признак сброса
//                6  TAKE    снять pend: команда взята в работу
//                4  MASTER  привод 0 есть (без него порты молчат)
//                5  SLAVE   привод 1 есть (без него состояние привода 1 — 00h)
// Чтение (0x10|N, результат 0x18): N = 2..7 — регистры, как их написала
// машина (7 — команда), N = 1 — ошибка, N = 0 — флаги. Старший байт
// любого ответа — те же флаги:
//   {MASTER, SLAVE, сброс машины был, done, pend, DRQ, DIR, BUF}
//
// СБРОС МАШИНЫ (ВВОД, БЛК+СБР) — как аппаратный сброс ATA: обмен прерван,
// состояние DRDY|DSC (50h), признак сброса — ESP бросает начатое.
//
// ЧЕГО НЕТ, ради места в кристалле: features (запись в 0x51 пропадает —
// SET FEATURES ESP и так подтверждает, не глядя), регистров адреса после
// команды ESP не правит (ATA кладёт туда последний сектор; драйверам
// «Вектора» это не нужно — проверить на UHDD и загрузчике).
`default_nettype none
module ide_emu (
    input  wire        clk,
    input  wire        por,
    input  wire        reset,             // сброс машины
    input  wire        off,               // устройство выключено (dev_off[3])
    // шина
    input  wire [7:0]  port,
    input  wire        iord,
    input  wire        iord_end,          // vu_bus.v: конец чтения, переживший выброс
    input  wire        iowr_reg,
    input  wire [7:0]  din,
    output wire [7:0]  dout,
    output wire        dout_oe,
    // буфер сектора (ide_remote.v)
    output wire        buf_own,           // буфер buf_n у машины
    output wire        buf_n,
    output wire [7:0]  buf_addr,
    output reg         buf_we = 1'b0,
    output wire [15:0] buf_din,
    input  wire [15:0] buf_q,             // слово buf_addr буфера buf_n
    // ESP
    input  wire        e_stb,
    input  wire        e_wr,
    input  wire [2:0]  e_addr,
    input  wire [15:0] e_wdata,
    output wire [15:0] e_rdata,
    output wire        attn
);
reg [7:0] err = 8'h00, cnt = 8'h00, sec = 8'h00,
          cyl_lo = 8'h00, cyl_hi = 8'h00, devh = 8'h00, cmd = 8'h00;
reg [7:0] st = 8'h00;
reg [7:0] hi_rd = 8'h00, hi_wr = 8'h00;
reg [7:0] ptr = 8'h00;
reg       master = 1'b0, slave = 1'b0;
reg       pend = 1'b0, done = 1'b0, rst_seen = 1'b0;
reg       drq = 1'b0, dir = 1'b0, bn = 1'b0;

wire in_block = (port[7:3] == 5'b01010);
wire sel_hi   = (port == 8'h58);
wire on       = master & ~off;
// привод 1 выбран, а его нет: состояние — 00h, команды не берём
wire nodev    = devh[4] & ~slave;

assign buf_own  = drq;
assign buf_n    = bn;
assign buf_addr = ptr;

wire [7:0] flags = {master, slave, rst_seen, done, pend, drq, dir, bn};
assign buf_din = {hi_wr, din};
assign attn = pend | done | rst_seen;

reg [7:0] rd_b;
always @(*) case (port[2:0])
    3'd0: rd_b = (drq & ~dir) ? buf_q[7:0] : 8'hFF;
    3'd1: rd_b = err;
    3'd2: rd_b = cnt;
    3'd3: rd_b = sec;
    3'd4: rd_b = cyl_lo;
    3'd5: rd_b = cyl_hi;
    3'd6: rd_b = devh;
    default: rd_b = nodev ? 8'h00 : st;
endcase
assign dout    = sel_hi ? hi_rd : rd_b;
assign dout_oe = on & iord & (in_block | sel_hi);

reg [7:0] e_b;
always @(*) case (e_addr)
    3'd0: e_b = flags;
    3'd1: e_b = err;
    3'd2: e_b = cnt;
    3'd3: e_b = sec;
    3'd4: e_b = cyl_lo;
    3'd5: e_b = cyl_hi;
    3'd6: e_b = devh;
    default: e_b = cmd;
endcase
assign e_rdata = {flags, e_b};

// Края строба — по iord, прошедшему триггер. Сам iord снимается по ЖИВОМУ
// ~ЧТВВ (vu_bus.v), то есть без согласования с тактом: на фронте рядом со
// снятием iord_d уже видел нуль, а условие шага ещё единицу, и конец строба
// пропадал — на плате №1 2..4 слова из 256 на сектор (rev4-fb-57, 07.11.2026).
reg  iord_q = 1'b0, iord_d = 1'b0;
wire data_rd   = on & in_block & (port[2:0] == 3'd0) & drq & ~dir;
wire rd_begin  = iord_q & ~iord_d;
// -94g: конец — iord_end из vu_bus.v (строб снят 8 тактов подряд). Спад
// iord_d давал лишний шаг на выбросе ~ЧТВВ посреди IN 50h: слово сектора
// пропадало (стенд tb_io_glitch). Начало после выброса повторяется, но ptr за это
// время не сдвинулся: data_rd_q и hi_rd берут то же самое.
wire rd_end    = iord_end;
reg  data_rd_q = 1'b0;               // чтение данных этого строба (на его конец)
wire wr_data   = iowr_reg & on & in_block & (port[2:0] == 3'd0) & drq & dir;
reg  step = 1'b0;                    // слово отдано или принято: дальше

always @(posedge clk) begin
    iord_q <= iord;
    iord_d <= iord_q;
    buf_we <= 1'b0;
    step   <= 1'b0;
    if (por) begin
        err <= 8'h00; cnt <= 8'h00; sec <= 8'h00;
        cyl_lo <= 8'h00; cyl_hi <= 8'h00; devh <= 8'h00; cmd <= 8'h00;
        st <= 8'h00; master <= 1'b0; slave <= 1'b0;
        pend <= 1'b0; done <= 1'b0; rst_seen <= 1'b0;
        drq <= 1'b0; dir <= 1'b0; bn <= 1'b0; ptr <= 8'h00; data_rd_q <= 1'b0;
    end
    else begin
        // ---- машина; в её сброс — как аппаратный сброс ATA. ESP ниже
        // работает и в сбросе: ВВОД держит машину секундами, а выкладку
        // MASTER ESP шлёт как раз тогда.
        if (reset) begin
            st <= 8'h50; err <= 8'h01; devh <= 8'h00;
            pend <= 1'b0; done <= 1'b0; rst_seen <= 1'b1; drq <= 1'b0;
            data_rd_q <= 1'b0;
        end
        else begin
            if (rd_begin) begin
                data_rd_q <= data_rd;
                if (data_rd) hi_rd <= buf_q[15:8];
            end
            // data_rd_q здесь не гасится (ужимка 01.11.2026): до следующего
            // конца строба его перепишет начало строба или погасит сброс.
            if (rd_end && data_rd_q) step <= 1'b1;
            if (iowr_reg && on && sel_hi) hi_wr <= din;
            // байт берём живым тактом позже iowr_reg: строб ещё идёт (ide.v,
            // «младший байт идёт к приводу живьём»)
            if (wr_data) begin
                buf_we  <= 1'b1;
                step    <= 1'b1;             // адрес сменится после записи
            end
            if (iowr_reg && on && in_block) case (port[2:0])
                3'd2: cnt    <= din;
                3'd3: sec    <= din;
                3'd4: cyl_lo <= din;
                3'd5: cyl_hi <= din;
                3'd6: devh   <= din;
                3'd7: if (!(devh[4] & ~slave)) begin
                          cmd <= din; st <= 8'h80; pend <= 1'b1;
                          done <= 1'b0; drq <= 1'b0;
                      end
                default: ;
            endcase
            if (step) begin
                ptr <= ptr + 8'd1;
                if (ptr == 8'hFF) begin
                    drq <= 1'b0; st <= 8'h80; done <= 1'b1;
                end
            end
        end

        // ---- ESP
        if (e_stb && e_wr) case (e_addr)
            3'd1: err    <= e_wdata[7:0];
            3'd7: begin
                      st     <= e_wdata[7:0];
                      master <= e_wdata[12];
                      slave  <= e_wdata[13];
                      // pend снимает только свой разряд 14: ESP пишет его в
                      // начале исполнения команды. ACK после дочитанного
                      // сектора снимал и команду, пришедшую за эти
                      // микросекунды, — машина ждала её вечно (07.11.2026).
                      if (e_wdata[11]) begin
                          done <= 1'b0; rst_seen <= 1'b0;
                      end
                      if (e_wdata[14]) pend <= 1'b0;
                      if (e_wdata[8]) begin
                          drq <= 1'b1; dir <= e_wdata[9]; bn <= e_wdata[10];
                          ptr <= 8'h00;
                      end
                  end
            default: ;
        endcase
    end
end
endmodule
`default_nettype wire
