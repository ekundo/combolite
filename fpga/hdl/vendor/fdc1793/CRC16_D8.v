// Copyright (C) 1999-2008 Easics NV.
// Purpose : synthesizable CRC function
//   * polynomial: (0 5 12 16)
//   * data width: 8
//   * convention: the first serial bit is D[7]
// Info : tools@easics.be
//        http://www.easics.com
// Перевел в удобный мне вид IanPo/zx-pk.ru, 2016
//
`default_nettype wire
//
module CRC16_D8 (
input			iCLK,
input			iRESET_CRC,
input	[7:0]	iBYTE_2_MAIN,
input	[7:0]	iMAIN_2_BYTE,
input			iBYTE_2_READ,
input			iBYTE_2_WRITE,
output	[10:0]	oBYTE_CNT,	// (наше) не сам счёт, а признаки «байтов n», n = 2, 4, 5, 8, 9, 10, 12, 13, 33 -- см. ниже
output	[15:0]	oCRC16_D8
);
//
reg		[15:0]	rNEW_CRC;
reg		[10:0]	rBYTE_CNT;
reg					rLAST_2RW;
wire		[7:0]		wNEW_BYTE;
wire					wLOW0 = ~|rBYTE_CNT[9:0];	// (наше) младшие 10 разрядов счётчика -- нули
//
initial
begin
	rNEW_CRC = 16'hFFFF;
	rLAST_2RW = 1'b0;
end
//
always @( posedge iCLK )
if ( iRESET_CRC == 1'b1 )
	begin
		rNEW_CRC <= 16'hFFFF;
		rBYTE_CNT <= 11'd0;
		rLAST_2RW <= 1'b0;
	end
else
	if ( ( ( iBYTE_2_READ == 1'b1 ) || ( iBYTE_2_WRITE == 1'b1 ) ) && ( rLAST_2RW == 1'b0 ) )
		begin
			rNEW_CRC[0] <= wNEW_BYTE[4] ^ wNEW_BYTE[0] ^ rNEW_CRC[8] ^ rNEW_CRC[12];
			rNEW_CRC[1] <= wNEW_BYTE[5] ^ wNEW_BYTE[1] ^ rNEW_CRC[9] ^ rNEW_CRC[13];
			rNEW_CRC[2] <= wNEW_BYTE[6] ^ wNEW_BYTE[2] ^ rNEW_CRC[10] ^ rNEW_CRC[14];
			rNEW_CRC[3] <= wNEW_BYTE[7] ^ wNEW_BYTE[3] ^ rNEW_CRC[11] ^ rNEW_CRC[15];
			rNEW_CRC[4] <= wNEW_BYTE[4] ^ rNEW_CRC[12];
			rNEW_CRC[5] <= wNEW_BYTE[5] ^ wNEW_BYTE[4] ^ wNEW_BYTE[0] ^ rNEW_CRC[8] ^ rNEW_CRC[12] ^ rNEW_CRC[13];
			rNEW_CRC[6] <= wNEW_BYTE[6] ^ wNEW_BYTE[5] ^ wNEW_BYTE[1] ^ rNEW_CRC[9] ^ rNEW_CRC[13] ^ rNEW_CRC[14];
			rNEW_CRC[7] <= wNEW_BYTE[7] ^ wNEW_BYTE[6] ^ wNEW_BYTE[2] ^ rNEW_CRC[10] ^ rNEW_CRC[14] ^ rNEW_CRC[15];
			rNEW_CRC[8] <= wNEW_BYTE[7] ^ wNEW_BYTE[3] ^ rNEW_CRC[0] ^ rNEW_CRC[11] ^ rNEW_CRC[15];
			rNEW_CRC[9] <= wNEW_BYTE[4] ^ rNEW_CRC[1] ^ rNEW_CRC[12];
			rNEW_CRC[10] <= wNEW_BYTE[5] ^ rNEW_CRC[2] ^ rNEW_CRC[13];
			rNEW_CRC[11] <= wNEW_BYTE[6] ^ rNEW_CRC[3] ^ rNEW_CRC[14];
			rNEW_CRC[12] <= wNEW_BYTE[7] ^ wNEW_BYTE[4] ^ wNEW_BYTE[0] ^ rNEW_CRC[4] ^ rNEW_CRC[8] ^ rNEW_CRC[12] ^ rNEW_CRC[15];
			rNEW_CRC[13] <= wNEW_BYTE[5] ^ wNEW_BYTE[1] ^ rNEW_CRC[5] ^ rNEW_CRC[9] ^ rNEW_CRC[13];
			rNEW_CRC[14] <= wNEW_BYTE[6] ^ wNEW_BYTE[2] ^ rNEW_CRC[6] ^ rNEW_CRC[10] ^ rNEW_CRC[14];
			rNEW_CRC[15] <= wNEW_BYTE[7] ^ wNEW_BYTE[3] ^ rNEW_CRC[7] ^ rNEW_CRC[11] ^ rNEW_CRC[15];
			// (наше, ужимка 01.11.2026) счёт байтов -- последовательность де Брёйна
			// (LFSR Фибоначчи по x^11 + x^9 + 1 с нулевым состоянием): все 2048
			// состояний по кругу, как у двоичного, но без цепочки CCU2D. Наружу идёт
			// не он, а признаки «счёт = BC_n» (ужимка 13.11.2026), см. ниже.
			rBYTE_CNT <= { rBYTE_CNT[9:0], rBYTE_CNT[10] ^ rBYTE_CNT[8] ^ wLOW0 };
			rLAST_2RW <= 1'b1;
		end
	else
		rLAST_2RW <= 1'b0;
//
// (наше, ужимка 13.11.2026) Признаки «счётчик -- n-е состояние» для Main_CTRL.v:
// там счёт сравнивался с девятью постоянными BC_n, по 11 разрядов каждое
// сравнение, а больше ни для чего не читался. Теперь вместо счёта наружу идут
// сами признаки (порт и разрядность прежние -- fdc_emul.v и fdc_core.v не
// меняются; разряды -- в assign oBYTE_CNT ниже). Шаг счётчика -- взаимно
// однозначный, поэтому «следующее состояние -- (n+1)-е» -- то же, что «текущее --
// n-е»: признаки -- сдвиговый регистр, который шагает вместе со счётчиком. В
// него вдвигается «следующее -- нулевое», то есть «текущее -- 2047-е», а это
// 400h (за ним круг снова идёт в 0): 11 разрядов, но «младшие 10 -- нули» уже
// есть у обратной связи. Сброс CRC ставит счётчик в 0 -- признак 0, остальные
// гаснут. Признак 0 хранится инверсным: после включения ПЛИС счётчик -- 0, и
// нулевые триггеры дают ровно «0-е состояние». Так что wBC[n] равен
// (rBYTE_CNT == n-е состояние) всегда, и по 2048-му кругу тоже.
reg				rBC0_N;
reg		[33:1]	rBC /* synthesis syn_srlstyle = "registers" */;
initial
begin
	rBC0_N = 1'b0;
	rBC = 33'd0;
end
always @( posedge iCLK )
if ( iRESET_CRC == 1'b1 )
	begin
		rBC0_N <= 1'b0;
		rBC <= 33'd0;
	end
else
	if ( ( ( iBYTE_2_READ == 1'b1 ) || ( iBYTE_2_WRITE == 1'b1 ) ) && ( rLAST_2RW == 1'b0 ) )
		begin
			rBC0_N <= ~( rBYTE_CNT[10] & wLOW0 );
			rBC <= { rBC[32:1], ~rBC0_N };
		end
wire		[33:0]	wBC = { rBC, ~rBC0_N };
//
assign oCRC16_D8 = rNEW_CRC;
assign oBYTE_CNT = { 2'b00, wBC[33], wBC[13], wBC[12], wBC[10], wBC[9], wBC[8], wBC[5], wBC[4], wBC[2] };
assign wNEW_BYTE = iBYTE_2_READ == 1'b1 ? iBYTE_2_MAIN : iMAIN_2_BYTE;
//
endmodule
