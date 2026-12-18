//
// IanPo/zx-pk.ru, 2016
// Модуль управления для HDL-модели КР1818ВГ93/WD1793
//
`default_nettype wire
//
module Main_CTRL (
input				iCLK,
input				iRESETn,
input				iWR_EN,
input		[7:0]	iDATA,		// адрес записи
input		[1:0]	iADR,		// адрес с шины процессора (для чтения)
output	[7:0]	oDATA,
//
output			oTG43,
output			oSTEP,
output 			oDIRC,
input				iHRDY,
output 			oHLD,
input				iTR00,
input				iIP,
input				iWRPT,
output	reg	oWG,
output 			oDRQ,
output 			oINTRQ,
output			oBUSY,		// (мое) разряд ЗАНЯТО прямо из автомата, мимо шины
output			oRDTRK,		// (мое) идёт Read Track и индекс уже прошёл: декодеру собирать байты и до метки
//
output	reg	[3:0]	oIP_CNT,	// счетчик индексных импульсов во время выполнения команд
input		[7:0]			iBYTE_2_MAIN,
input						iBYTE_2_READ,
output	reg	[7:0]	oMAIN_2_BYTE,
output	reg			oBYTE_2_WRITE,
output	reg			oTRANSLATE,	//  байт записывать с искажением (Адр.Мет.)
input						iNEXT_BYTE,
input						iSYNC,
input		[10:0]		iBYTE_CNT,	// (мое) не счёт, а признаки «счёт = BC_n» из CRC16_D8.v, см. BC_* ниже
input		[15:0]		iCRC16_D8,
output	reg			oRESET_CRC,
output					oVFOE,
//
input				iDRQ_R_DREG,	// сброс DRQ при обращении к регистру данных
input				i2RQ_R_SREG		// сброс INTRQ и DRQ при чтении регистра статуса
);
//
reg				rDRQ_R_DREG, rDRQ_R_DREG0;
reg				r2RQ_R_SREG, r2RQ_R_SREG0;
//
reg				rRESETn1, rRESETn2;
reg				rWR_EN, rWR_EN0;
//
reg				rHRDY1, rHRDY2;
reg				rTR001, rTR002;
reg				rIP1, rIP2, rIP3;
reg				rWRPT1, rWRPT2;
//
//
reg		[7:0]	rREG_CMD, rREG_TRK, rREG_SEC, rREG_DAT;	// 0, 1, 2, 3
reg		[7:0]	REG_STA;	// 0
reg				rBUSY;
reg				rCRC_ERROR;
reg				rSEEK_ERROR;
reg		[5:0]	rDAM_CNT;	// (мое) байтов после CRC поля адреса до метки данных: паспорт -- не больше 43 в MFM
							// (ужимка 01.11.2026) не двоичный, а LFSR Галуа по x^6 + x^5 + 1 (как rSTEP_CNT
							// ниже): 0 байт -- 1 (x^0), 43 байта -- x^43 = 11h; x^0..x^43 различны (период 63)
reg				rLOST_DATA;
reg				rREC_NOT_FOUND;
reg				rWRITE_FAULT;
reg				rREC_TYPE;
//
reg				rDIRC;
reg				rHLD;
reg				rDRQ;
reg				rINTRQ;
//
reg				rHEAD_IN_POS;	// 1 = головка спозиционирована и можно начинать считать индексные импульсы
//
reg		[7:0]	rREG_SHF;
reg		[7:0]	rDATA_OUT;
reg		[7:0]	rDATA_IN;
reg		[2:0]	rCURR_STATE;
reg		[6:0]	rSTEP_CNT;		// (мое) 64 такта = 4 мкс: TSTP паспорта на CLK 1 МГц (было 15 тактов, 0,94 мкс)
// (мое, ужимка 01.11.2026) rSTEP_CNT и rPREDELAY_CNT -- не двоичные счётчики, а
// сдвиговые регистры с обратной связью: значение наружу не идёт, важны только
// «осталось 1», «ноль» и «все единицы», а двоичный счёт Synplify строит на цепочке
// CCU2D. По тактам то же самое (доказано yosys индукцией, последовательности
// проверены перебором).
//   rSTEP_CNT -- LFSR Галуа по x^7 + x^6 + 1 (умножение на x): загрузка «64» --
//     это 1 (= x^0), шаг за тактом, x^63 = 6Ch -- «осталось 1», x^64 = 19h --
//     «ноль», в нём и стоит. Состояния x^0..x^64 различны (период 127).
//   rPREDELAY_CNT -- последовательность де Брёйна: LFSR Фибоначчи по
//     x^11 + x^9 + 1, дополненный нулевым состоянием (обратная связь ещё и от
//     «младшие 10 разрядов -- нули»), проходит все 2048 состояний: от 0 через
//     2047 шагов -- 400h (как «все единицы» у двоичного), следующим -- снова 0.
localparam		[6:0]	STEP_1 = 7'h6C, STEP_0 = 7'h19;
localparam		[10:0]	PRE_LAST = 11'h400;
// Счёт байтов iBYTE_CNT от CRC16_D8 -- та же последовательность де Брёйна (от 0),
// и число n байтов -- это её n-е состояние. (ужимка 13.11.2026) Сравнения
// счёта с BC_n (девять по 11 разрядов) делает теперь сам CRC16_D8.v -- цепочкой
// признаков, которая сдвигается вместе со счётчиком, -- и по iBYTE_CNT приходят
// уже они: iBC[n] ниже -- то же, что было «iBYTE_CNT == BC_n». Постоянные
// оставлены для справки:
localparam		[10:0]	BC_2 = 11'h002, BC_4 = 11'h008, BC_5 = 11'h010, BC_8 = 11'h080,
						BC_9 = 11'h100, BC_10 = 11'h201, BC_12 = 11'h005, BC_13 = 11'h00A,
						BC_33 = 11'h42A;
wire		[33:0]	iBC;	// (мое) iBC[n] -- «счёт = BC_n», разряды iBYTE_CNT -- как в CRC16_D8.v
assign iBC = { iBYTE_CNT[8], 19'd0, iBYTE_CNT[7], iBYTE_CNT[6], 1'b0, iBYTE_CNT[5], iBYTE_CNT[4], iBYTE_CNT[3],
			2'b00, iBYTE_CNT[2], iBYTE_CNT[1], 1'b0, iBYTE_CNT[0], 2'b00 };
reg				rSTEP_SET;		// изменение - загрузка счетчика, иначе - счет
reg				rSTEP_SET0;
reg		[10:0]	rPREDELAY_CNT;	// 2048 тактов iCLK (предделитель)
reg		[7:0]	rCNT_AMNT;		// сюда загружается задержка счетчика
reg		[7:0]	rDELAY_CNT;		// задержка (30 мс)..(6 мс)
reg				rDELAY_SET;		// (мое) импульс -- загрузка счетчика, иначе - счет
// (мое, ужимка 01.11.2026) rDELAY_SET и три признака INTRQ ниже -- импульсы на
// такт. У автора это были переключатели и их копии тактом позже, событие --
// их неравенство; оно и есть импульс, а копия -- лишний триггер. Сброс у обоих
// одинаковый, так что и после сброса то же самое (доказано yosys индукцией).
// rSTEP_SET оставлен переключателем: его копия rSTEP_SET0 без сброса, и после
// сброса на один такт неравенство помнит прежнее значение переключателя.
// (мое, 01.11.2026) Переходы этапов постоянными (N + 1 вместо rSTAGE + 1)
// пробовали: yosys -178 LUT4, а Synplify +208 LUT4 (Diamond rev5-15 против
// rev5-15c, README.md, «Ужимка 01.11.2026»). Оставлен сумматор.
// (мое, 13.11.2026) full_case на разборе этапов (недостижимые этапы -- безразличие
// синтезу) пробовали: Synplify +47 LUT4. Оставлен default.
reg		[5:0]	rSTAGE;			// этап прохождения команды
reg		[7:0]	rREAD_H_CRC;	// сюда читается CRC с диска (из адресной метки, сектора)
reg		[15:0]	rSAVED_CRC;		// сюда читается вычисленное значение CRC (КК) в определенный момент
reg		[10:0]	rSEC_LEN;		// длина сектора в байтах
// (мое, ужимка 01.11.2026) остаток байтов сектора -- LFSR Галуа по x^11 + x^9 + 1:
// остаток n -- состояние x^(1024 - n), шаг -- минус байт, x^1024 = 060h -- ноль
// (x^0..x^1024 различны, период 2047). Ниже нуля не считает: вычитание стоит
// только там, где остаток не меньше 1 (доказано yosys индукцией).
localparam		[10:0]	SEC_0 = 11'h060;
reg				rLAST_MAIN_2_BYTE;	// последний байт был А1 (для сброса CRC)
//
reg				rINTRQ_R_CMD;	// сброс INTRQ при загрузке команды
reg				rINTRQ_S_CMD;	// установка INTRQ при выполнении команды
reg				rINTRQ_S_FINT;	// установка INTRQ при прерывании команды
//
reg				rDRQ_S_CMD;		// установка DRQ командой (поступление/ожидание байта)
reg				rDRQ_R_CMD;		// сброс DRQ командой
//
reg				rIPTRG, rIPTRG0;
//
wire				wCPRDY;
//
// (мое, ужимка 01.11.2026) Сравнения с постоянной -- по разрядам: Synplify строит
// на «<» и «>=» цепочку переноса из CCU2D, а с постоянной k остаются «и»/«или»
// (как lt_k в hdl/vid_play.v). То же значение для любых входов; доказано yosys.
function lt_k;
	input [7:0] x;
	input [7:0] k;
	integer i;
	reg l;
	begin
		l = 1'b0;
		for ( i = 0; i < 8; i = i + 1 )
			l = ( ~x[i] & k[i] ) | ( ~( x[i] ^ k[i] ) & l );
		lt_k = l;
	end
endfunction
// (мое, ужимка 13.11.2026) «oIP_CNT >= 5» -- не сравнением счётчика, а термометром:
// разряд k rIP_TH -- «индексов с oVFOE не меньше k + 1». Двоичный счётчик
// насыщается на 15, так что «>= 5» -- ровно «было 5 импульсов», то есть rIP_TH[4].
// Сам oIP_CNT оставлен как был (вывод модуля), AMD его не читает -- синтез
// выбрасывает. Термометр -- голые триггеры с разрешением и синхронным сбросом.
reg		[4:0]	rIP_TH;
wire				wIP5 = rIP_TH[4];	// oIP_CNT >= 5
// То же вместо rIP_CNT_IDLE -- счётчика импульсов IP в ожидании команд (чтобы
// выключить мотор после 15 оборотов), он насыщался на 15: «== 15» -- rIDLE_TH[14].
reg		[14:0]	rIDLE_TH;
wire				wDAM43 = ( rDAM_CNT == 6'h11 );	// 43 байта (больше счёт не идёт)
// (мое, ужимка 13.11.2026) Сравнения на равенство -- свёрткой «исключающих или»:
// оператор «==» Synplify кладёт на цепочку переноса (CCU2D, MF179 в отчёте), а
// свёртка ложится в LUT4 -- на 9 LUT-экв. меньше (Diamond, синтез). Значение то
// же для любых входов.
wire				wTRK_EQ_SHF = ~|( rREG_TRK ^ rREG_SHF );
wire				wTRK_EQ_B = ~|( rREG_TRK ^ iBYTE_2_MAIN );
wire				wSEC_EQ_B = ~|( rREG_SEC ^ iBYTE_2_MAIN );
wire				wCRC_EQ = ~|( rSAVED_CRC ^ { rREAD_H_CRC, iBYTE_2_MAIN } );
// (мое, ужимка 13.11.2026) Один сумматор на дорожку (+1 / -1, этап 9 типа I) и
// сектор (+1, этап 28 типа II): в одном такте нужен только один из них, а какой
// -- видно по типу команды (TYPE1 = 001, TYPE2 = 010, разряд 0). Сумма вне этих
// двух этапов никуда не идёт.
wire				wADD_SEC = ~rCURR_STATE[0];
wire		[7:0]	wSUM = ( wADD_SEC ? rREG_SEC : rREG_TRK ) + { {7{~rDIRC & ~wADD_SEC}}, 1'b1 };
wire		[10:0]	wSEC_NEXT = { rSEC_LEN[9:0], 1'b0 } ^ ( { 11{ rSEC_LEN[10] } } & 11'h201 );	// минус байт
//
parameter
	DELAY30	= 8'h01,	// (мое) 234 отсчёта -- в коде rDELAY_CNT, см. ниже
	DELAY20	= 8'hA9,	// 156
	DELAY12	= 8'h37,	// 94
	DELAY6	= 8'hF0;	// 47
// (мое, ужимка 01.11.2026) rDELAY_CNT (и rCNT_AMNT, откуда он грузится) --
// LFSR Галуа по x^8 + x^6 + x^5 + x^4 + 1: остаток n отсчётов -- состояние
// x^(234 - n), отсчёт -- умножение на x, x^234 = 18h -- ноль (x^0..x^234
// различны, период 255). Ниже нуля не считает, как и двоичный. Доказано yosys
// индукцией.
localparam	[7:0]	DLY_3 = 8'h03, DLY_2 = 8'h06, DLY_1 = 8'h0C, DLY_0 = 8'h18;
//
parameter
	IDLE	= 3'd0,
	TYPE1	= 3'd1,
	TYPE2	= 3'd2,
	TYPE3RD	= 3'd3,
	TYPE3WR	= 3'd4,
	FRC_INT	= 3'd5;
//
// (мое, ужимка 01.11.2026) Тип последней команды для регистра состояния -- прямо
// из регистра команды (имя прежнее, его читает стенд tb_fdc1793.v). У автора это
// был свой регистр, но писался он только вместе с rREG_CMD и тем же разбором
// старших разрядов (сброс -- команда 03h, тип I). До первого сброса там стоял
// IDLE, а у команды 00h -- тип I: для состояния это одно и то же (ветка default =
// ветка TYPE1). Доказано yosys индукцией.
wire		[2:0]	rLAST_CURR_STATE = ( rREG_CMD[7] == 1'b0 ) ? TYPE1 :
						( rREG_CMD[6] == 1'b0 ) ? TYPE2 :
						( rREG_CMD[4] == 1'b0 ) ? TYPE3RD :
						( rREG_CMD[5] == 1'b0 ) ? FRC_INT : TYPE3WR;
//
initial
	begin
		rCURR_STATE = IDLE;
		rREG_CMD = 8'd0;
		rREG_TRK = 8'b0;
		rREG_SEC = 8'b1;
		rREG_DAT = 8'b0;
		rRESETn1 = 1'b1;
		rRESETn2 = 1'b0;
		rIP1 = 1'b0;
		rIP2 = 1'b1;
		rSTEP_CNT = STEP_0;
		rDAM_CNT = 6'd1;	// (мое) до первого счёта не читается; x^0, как ноль у двоичного
		rSEC_LEN = SEC_0;	// (мое) до первой загрузки не читается; ноль, как у двоичного
		rDELAY_CNT = DLY_0;
		rCNT_AMNT = DLY_0;	// (мое) у автора без начального значения: ноль, как у ПЛИС
		rBUSY = 1'b0;
		rLOST_DATA = 1'b0;
		rDRQ = 1'b0;
		rINTRQ = 1'b0;
		rCRC_ERROR = 1'b0;
		rSEEK_ERROR = 1'b0;
		rWRITE_FAULT = 1'b0;
		rREC_TYPE = 1'b0;
		rREC_NOT_FOUND = 1'b0;
		rSTEP_SET = 1'b0;
		rSTEP_SET0 = 1'b0;
		rDELAY_SET = 1'b0;
		rDELAY_SET = 1'b0;
		oRESET_CRC = 1'b0;
		oIP_CNT = 4'b0;
		rINTRQ_R_CMD = 1'b0;
		rINTRQ_S_CMD = 1'b0;
		rINTRQ_S_FINT = 1'b0;
		rDRQ_S_CMD = 1'b0;
		rDRQ_R_CMD = 1'b0;
		rHEAD_IN_POS = 1'b0;
		oWG = 1'b0;
		rIP_TH = 5'b0;		// (мое) вровень с oIP_CNT = 0
		rIDLE_TH = 15'b0;	// (мое) ноль импульсов, как было у rIP_CNT_IDLE
		rIPTRG = 1'b0;		// (мое) без этого ~X = X, признак индекса не меняется
		rIPTRG0 = 1'b0;
	end
//
always @( posedge iCLK )
begin
	rRESETn1 <= iRESETn;
	rRESETn2 <= rRESETn1;
//
	rHRDY1 <= iHRDY;
	rHRDY2 <= rHRDY1;
//
	rTR001 <= iTR00;
	rTR002 <= rTR001;
//
	rWRPT1 <= iWRPT;
	rWRPT2 <= rWRPT1;
//
	rWR_EN0 <= iWR_EN;
	rWR_EN <= ~rWR_EN0;
//
	rSTEP_SET0 <= rSTEP_SET;
end
//
always @( posedge iCLK )
begin
	rIP1 <= iIP;
	rIP2 <= ~rIP1;
//
	if ( ( rIP1 & rIP2 ) == 1'b1 )
		rIPTRG <= ~rIPTRG;
end
//
always @( posedge iCLK )
begin
	if ( ( ( rRESETn1 | rRESETn2 ) == 1'b0 ) || rDELAY_SET || ( rSTEP_SET0 != rSTEP_SET ) )
		rPREDELAY_CNT <= 11'b0;
	else
		rPREDELAY_CNT <= { rPREDELAY_CNT[9:0], rPREDELAY_CNT[10] ^ rPREDELAY_CNT[8] ^ ~|rPREDELAY_CNT[9:0] };
end
//
always @( posedge iCLK )
begin
	if ( ( rRESETn1 | rRESETn2 ) == 1'b0 )
		begin
			rDELAY_CNT <= DLY_0;
		end
	else
		begin
			if ( rDELAY_SET || ( rSTEP_SET0 != rSTEP_SET ) )
				rDELAY_CNT <= rCNT_AMNT;
			else
				if ( ( rDELAY_CNT != DLY_0 ) && ( rPREDELAY_CNT == PRE_LAST ) )
					rDELAY_CNT <= { rDELAY_CNT[6:0], 1'b0 } ^ ( { 8{ rDELAY_CNT[7] } } & 8'h71 );
		end
end
//
always @( posedge iCLK )
begin
	if ( ( rRESETn1 | rRESETn2 ) == 1'b0 )
		rSTEP_CNT <= STEP_0;
	else
		if ( rSTEP_SET0 != rSTEP_SET )
			rSTEP_CNT <= 7'd1;	// (мое) 4 мкс: x^0, через 64 шага -- STEP_0
		else
			if ( rSTEP_CNT != STEP_0 )
				rSTEP_CNT <= { rSTEP_CNT[5:0], 1'b0 } ^ ( { 7{ rSTEP_CNT[6] } } & 7'h41 );
end
//
always @( posedge iCLK )
if ( oVFOE == 1'b1 )
	oIP_CNT <= 4'b0;
else
	if ( ( rIP1 & rIP2 ) == 1'b1 )
		if ( ~&oIP_CNT )
			oIP_CNT <= oIP_CNT + 1'b1;
//
always @( posedge iCLK )
if ( oVFOE == 1'b1 )
	rIP_TH <= 5'b0;
else
	if ( ( rIP1 & rIP2 ) == 1'b1 )
		rIP_TH <= { rIP_TH[3:0], 1'b1 };
//
always @( posedge iCLK )
if ( rCURR_STATE != IDLE )
	rIDLE_TH <= 15'b0;
else
	if ( ( rIP1 & rIP2 ) == 1'b1 )
		rIDLE_TH <= { rIDLE_TH[13:0], 1'b1 };

//
always @( posedge iCLK )
if ( ( rRESETn1 | rRESETn2 ) == 1'b0 )
	begin
		r2RQ_R_SREG <= 1'b0;
		r2RQ_R_SREG0 <= 1'b0;
		rDRQ_R_DREG <= 1'b0;
		rDRQ_R_DREG0 <= 1'b0;
	end
else
	begin
		r2RQ_R_SREG0 <= i2RQ_R_SREG;	// чтение регистра статуса
		r2RQ_R_SREG <= r2RQ_R_SREG0;
		//
		rDRQ_R_DREG0 <= iDRQ_R_DREG;	// чтение-запись регистра данных
		rDRQ_R_DREG <= rDRQ_R_DREG0;
	end
//
always @( posedge iCLK )
if ( ( rRESETn1 | rRESETn2 ) == 1'b0 )
	rDRQ <= 1'b0;
else
//	if ( r2RQ_R_SREG == 1'b1 || rDRQ_R_DREG == 1'b1 || rDRQ_R_CMD == 1'b1 )
	if ( rDRQ_R_DREG == 1'b1 || rDRQ_R_CMD == 1'b1 )
		rDRQ <= 1'b0;
else
	if ( rDRQ_S_CMD == 1'b1 )
		rDRQ <= 1'b1;
//
always @( posedge iCLK )
if ( ( rRESETn1 | rRESETn2 ) != 1'b0 )
	begin
		if ( rINTRQ_S_FINT || rINTRQ_S_CMD )
			rINTRQ <= 1'b1;
		else
			//if ( ( rRESETn1 | rRESETn2 ) == 1'b0 || r2RQ_R_SREG == 1'b1 || rINTRQ_R_CMD1 != rINTRQ_R_CMD )
			if ( r2RQ_R_SREG == 1'b1 || rINTRQ_R_CMD )
				rINTRQ <= 1'b0;
	end
//
always @( posedge iCLK )
begin
// (мое) импульсы -- на один такт
rDELAY_SET <= 1'b0;
rINTRQ_R_CMD <= 1'b0;
rINTRQ_S_CMD <= 1'b0;
rINTRQ_S_FINT <= 1'b0;
if ( ( rRESETn1 | rRESETn2 ) == 1'b0 )
	begin
		rREG_TRK <= 8'b0;
		rREG_SEC <= 8'b1;
		rREG_DAT <= 8'b0;
		rREG_SHF <= 8'b0;
		rREG_CMD <= 8'd3;
		rDIRC <= 1'b0;
		rHLD <= 1'b0;
		rSTAGE <= 6'b0;
		rBUSY <= 1'b0;
		rLOST_DATA <= 1'b0;
		rCRC_ERROR <= 1'b0;
		rSEEK_ERROR <= 1'b0;
		rREC_NOT_FOUND <= 1'b0;
		rWRITE_FAULT <= 1'b0;
		rREC_TYPE <= 1'b0;
		rSTEP_SET <= 1'b0;
		rDELAY_SET <= 1'b0;
		rCURR_STATE <= TYPE1;
		oRESET_CRC <= 1'b0;
		rHEAD_IN_POS <= 1'b0;
		oWG <= 1'b0;
		rINTRQ_R_CMD <= 1'b0;
		rINTRQ_S_CMD <= 1'b0;
		rINTRQ_S_FINT <= 1'b0;
	end
else
	if ( ( rWR_EN & rWR_EN0 ) == 1'b1 )
		case ( iADR )
			// (мое) Пока занят, команду не принимаем -- кроме прерывания (1101_xxxx),
			// как у живой ВГ93 (паспорт: «not loaded when busy unless Force
			// Interrupt»). Было -- новая команда рвала идущую на середине: RESTORE
			// после сброса бросался на шаге, и регистр дорожки оставался 252 вместо
			// 0 -- следующая запись не находила сектор (hdl/tb_fdc_esp.v, 31.10.2026).
			2'b00:	if ( ( rBUSY == 1'b0 ) || ( iDATA[7:4] == 4'b1101 ) ) begin
						rREG_CMD <= iDATA;
						if ( iDATA[7] == 1'b0 )
							begin
								rCURR_STATE <= TYPE1;	// 0xxx_xxxx позиционирования
							end
						else
							if ( iDATA[6] == 1'b0 )
								begin
									rCURR_STATE <= TYPE2;	// 10xx_xxxx секторы - чтение, запись
								end
							else
								if ( iDATA[4] == 1'b0 )
									begin
										rCURR_STATE <= TYPE3RD;	// 11x0_xxxx  чтение адреса, дорожки
									end
								else
									if ( iDATA[5] == 1'b0 )
										begin
											rCURR_STATE <= FRC_INT;	// 1101_xxxx прерывания
										end
									else
										begin
											rCURR_STATE <= TYPE3WR;	// 1111_xxxx форматирование дорожки
										end
//						casez ( iDATA[7:4] )
//							4'b0???:	rCURR_STATE <= TYPE1;
//							4'b10??:	rCURR_STATE <= TYPE2;
//							4'b11?0:	rCURR_STATE <= TYPE3RD;
//							4'b1111:	rCURR_STATE <= TYPE3WR;
//							4'b1101:	rCURR_STATE <= FRC_INT;
//						endcase
						rSTAGE <= 6'b0;
					end
			2'b01:	rREG_TRK <= iDATA;
			2'b10:	rREG_SEC <= iDATA;
			2'b11:	rREG_DAT <= iDATA;
		endcase
	else
		case ( rCURR_STATE )
			IDLE:	begin
						if ( rHLD == 1'b1 && rIDLE_TH[14] )	rHLD <= 1'b0;	// (мое) 15 оборотов
						rHEAD_IN_POS <= 1'b0;
					end
			TYPE1:	case ( rSTAGE )
						0:	begin
								rSEEK_ERROR <= 1'b0;	// (мое) «updated or cleared for the new command»
								rCRC_ERROR <= 1'b0;	// (мое)
								rBUSY <= 1'b1;	// установка ЗАНЯТО
								rDRQ_R_CMD <= 1'b1;	// сброс DRQ
								rINTRQ_R_CMD <= 1'b1;	// сброс INTRQ
								rSTAGE <= rSTAGE + 1'b1;
							end
						1:	begin
								rDRQ_R_CMD <= 1'b0;
								rHLD <= rREG_CMD[3];
								rSTAGE <= rSTAGE + 1'b1;
							end
						2:	if ( rREG_CMD[6] == 1'b1 )	// шаг вперед или шаг назад
								begin
									rDIRC <= ~rREG_CMD[5];
									rSTAGE <= ( ~rREG_CMD[5] != rDIRC ) ? 6'd34 : 6'd31;	// (мое) выдержка, если направление меняется
								end
							else
								rSTAGE <= rSTAGE + 1'b1;
						3:	if ( rREG_CMD[7:5] == 3'b001 )	// шаг: направление прежнее, выдержка не нужна
								rSTAGE <= 31;
							else
								rSTAGE <= rSTAGE + 1'b1;
						4:	if ( rREG_CMD[7:4] == 4'b0001 )	// поиск
								rSTAGE <= 6;
							else
								rSTAGE <= rSTAGE + 1'b1;
						5:	begin
								rREG_TRK <= 8'hFF;
								rREG_DAT <= 8'b0;
								rSTAGE <= rSTAGE + 1'b1;
							end
						6:	begin
								rREG_SHF <= rREG_DAT;
								rSTAGE <= rSTAGE + 1'b1;
							end
						7:	if ( wTRK_EQ_SHF )
								if ( rREG_CMD[7:4] == 4'b0000 )	// (мое) Restore дошёл до 0 счётом, TR00 так и нет:
									begin						// 255 шагов -- ошибка поиска, конец (паспорт, с. 9)
										rSEEK_ERROR <= 1'b1;
										rINTRQ_S_CMD <= 1'b1;
										rSTAGE <= 30;
									end
								else
									rSTAGE <= 16;
							else
								rSTAGE <= rSTAGE + 1'b1;
						8:	begin
								rDIRC <= rREG_TRK < rREG_SHF;
								//rSTAGE <= rSTAGE + 1'b1;
								// (мое) выдержка направления -- только если оно меняется: иначе
								// она ложилась на каждый шаг поиска и темп был на 0,25 мс длиннее
								if ( ( rREG_TRK < rREG_SHF ) != rDIRC )
									rSTAGE <=  32;
								else
									rSTAGE <= 9;
							end
						9: 	begin
								// (мое, ужимка 01.11.2026) один сумматор на оба направления: +1 или +FF
								rREG_TRK <= wSUM;
								rSTAGE <= rSTAGE + 1'b1;
							end
						10: if ( rTR002 == 1'b1 && rDIRC == 1'b0 )	// инверсия
								begin
									rREG_TRK <= 8'b0;
									rSTAGE <= 16;
								end
							else
								rSTAGE <= rSTAGE + 1'b1;
						11: begin
								rSTEP_SET <= ~rSTEP_SET;
								rSTAGE <= rSTAGE + 1'b1;
							end
						12: if ( rSTEP_CNT == STEP_1 )
								rSTAGE <= rSTAGE + 1'b1;
						13: begin
								rDELAY_SET <= 1'b1;
								case ( rREG_CMD[1:0] )
									2'b00:	rCNT_AMNT <= DELAY6;
									2'b01:	rCNT_AMNT <= DELAY12;
									2'b10:	rCNT_AMNT <= DELAY20;
									default:	rCNT_AMNT <= DELAY30;
								endcase
								rSTAGE <= rSTAGE + 1'b1;
							end
						14: if ( rDELAY_CNT == DLY_1 )
								rSTAGE <= rSTAGE + 1'b1;
						15: if ( rREG_CMD[7:5] != 3'b000 )	// не восстановление или поиск
								rSTAGE <= rSTAGE + 1'b1;
							else
								rSTAGE <= 6;
						16: if ( rREG_CMD[2] != 1'b1 )	// v != 1
								begin
									rINTRQ_S_CMD <= 1'b1;
									rSTAGE <= 30;
								end
							else
								rSTAGE <= rSTAGE + 1'b1;
						17: begin
								rHLD <= 1'b1;
								rSTAGE <= rSTAGE + 1'b1;
							end
						18: begin
								rCNT_AMNT <= DELAY30;	// 30 мс на успокоение головок после всех перемещений
								rDELAY_SET <= 1'b1;
								rSTAGE <= rSTAGE + 1'b1;
							end
						19: if ( rDELAY_CNT == DLY_0 )
								begin
									rHEAD_IN_POS <= 1'b1;
									rSTAGE <= rSTAGE + 1'b1;
								end
						20: if ( wIP5 )	// (мое) паспорт: «within 5 revolutions» (было 9)
								begin
									rINTRQ_S_CMD <= 1'b1;
									rSEEK_ERROR <= 1'b1;
									rSTAGE <= 30;
								end
							else
								rSTAGE <= rSTAGE + 1'b1;
						21:	if ( iSYNC == 1'b1 )
								begin
									oRESET_CRC <= 1'b1;
									rSTAGE <= rSTAGE + 1'b1;
								end
							else
								rSTAGE <= 20;
						22:	begin
								oRESET_CRC <= 1'b0;
								if ( iBC[4] )
									if ( iCRC16_D8 == 16'hB230 )	// A1,A1,A1,FE - ИАМ
										rSTAGE <= rSTAGE + 1'b1;
									else
										rSTAGE <= 20;
							end
						23:	if ( iBYTE_2_READ == 1'b1 )
								if ( wTRK_EQ_B )	// номер дорожки совпадает
									rSTAGE <= rSTAGE + 1'b1;
								else
									rSTAGE <= 20;
						24:	if ( iBYTE_2_READ == 1'b1 )	rSTAGE <= rSTAGE + 1'b1;	// пропустим номер стороны
						25:	if ( iBYTE_2_READ == 1'b1 )	rSTAGE <= rSTAGE + 1'b1;	// пропустим номер сектора
						26:	if ( iBYTE_2_READ == 1'b1 )	rSTAGE <= rSTAGE + 1'b1;	// пропустим код длины сектора
						27:	begin
								rSAVED_CRC <= iCRC16_D8;
								rSTAGE <= rSTAGE + 1'b1;
							end
						28:	if ( iBYTE_2_READ == 1'b1 )	// сохраняет первый байт КК
								begin
									rREAD_H_CRC <= iBYTE_2_MAIN;
									rSTAGE <= rSTAGE + 1'b1;
								end
						29:	if ( iBYTE_2_READ == 1'b1 )	// сразу сравниваем, считав второй байт КК
								if ( wCRC_EQ )
									begin
										rCRC_ERROR <= 1'b0;
										rSEEK_ERROR <= 1'b0;
										rINTRQ_S_CMD <= 1'b1;
										rSTAGE <= rSTAGE + 1'b1;
									end
								else
									begin
										rCRC_ERROR <= 1'b1;
										rSTAGE <= 20;
									end
						30:	begin
								rBUSY <= 1'b0;
								rCURR_STATE <= IDLE;
							end
						31: begin
								if ( rREG_CMD[4] == 1'b1 )
									rSTAGE <= 9;
								else
									rSTAGE <= 10;
							end
						//
						32: begin
								rDELAY_SET <= 1'b1;
								rCNT_AMNT <= DLY_3;
								rSTAGE <= 37;	// (мое) через проходную стадию, было 33
							end
						33: if ( rDELAY_CNT == DLY_1 )	rSTAGE <= 9;
						37: rSTAGE <= 33;	// (мое) счётчик задержки загружается тактом позже, иначе
											// старая единица в нём проскакивала выдержку сразу
						// (мое) Step, Step-In, Step-Out: направление ставится за 2-3 отсчёта
						// (0,25-0,4 мс) до первого импульса, как у поиска (32-33). Паспорт:
						// TDIR 12 мкс, на CLK 1 МГц -- 24. Было -- импульс через 0,4 мкс.
						34: begin
								rDELAY_SET <= 1'b1;
								rCNT_AMNT <= DLY_3;
								rSTAGE <= rSTAGE + 1'b1;
							end
						35: rSTAGE <= rSTAGE + 1'b1;	// счётчик задержки загружается тактом позже
						36: if ( rDELAY_CNT == DLY_1 )	rSTAGE <= 31;
						//
						default:	rCURR_STATE <= IDLE;
					endcase
			TYPE2:	case ( rSTAGE )
						0:	begin
								rCRC_ERROR <= 1'b0;					// (мое) «updated or cleared for the new command»
								rBUSY <= 1'b1;							// установка ЗАНЯТО
								rDRQ_R_CMD <= 1'b1;					// сброс DRQ
								rINTRQ_R_CMD <= 1'b1;	// сброс INTRQ
								rLOST_DATA <= 1'b0;					// сброс Потеря данных
								rREC_NOT_FOUND <= 1'b0;				// сброс Запись не найдена
								rWRITE_FAULT <= 1'b0;				// сброс Ошибка записи
								rSTAGE <= rSTAGE + 1'b1;
							end
						1:	begin
								rDRQ_R_CMD <= 1'b0;
								if ( wCPRDY == 1'b1 )
									begin
										rHLD <= 1'b1;
										rHEAD_IN_POS <= 1'b1;
										rSTAGE <= rSTAGE + 1'b1;
									end
								else
									begin
										rINTRQ_S_CMD <= 1'b1;
										rSTAGE <= 60;
									end
							end
						2:	if ( rREG_CMD[2] == 1'b1 )	// E==1
								begin
									rDELAY_SET <= 1'b1;
									rCNT_AMNT <= DELAY30;
									rSTAGE <= rSTAGE + 1'b1;
								end
							else
								rSTAGE <= 5;
						3:	rSTAGE <= rSTAGE + 1'b1;
						4:	if ( rDELAY_CNT == DLY_1 )
								rSTAGE <= rSTAGE + 1'b1;
						5:	if ( rREG_CMD[5] == 1'b0 )	// чтение ?
								rSTAGE <= 7;
							else
								rSTAGE <= rSTAGE + 1'b1;
						6:	if ( rWRPT2 == 1'b1 )	// WPRT 
								begin
									rINTRQ_S_CMD <= 1'b1;
									rSTAGE <= 60;
								end
							else
								rSTAGE <= rSTAGE + 1'b1;
						7:	if ( wIP5 )
								begin
									rINTRQ_S_CMD <= 1'b1;
									rREC_NOT_FOUND <= 1'b1;
									rSTAGE <= 60;
								end
							else
								rSTAGE <= rSTAGE + 1'b1;
						8:	if ( iSYNC == 1'b1 )
								begin
									oRESET_CRC <= 1'b1;
									rSTAGE <= rSTAGE + 1'b1;
								end
							else
								rSTAGE <= 7;
						9:	begin
								oRESET_CRC <= 1'b0;
								if ( iBC[4] )
									if ( iCRC16_D8 == 16'hB230 )	// A1,A1,A1,FE - ИАМД
										rSTAGE <= rSTAGE + 1'b1;
									else
										rSTAGE <= 7;
							end
						10:	if ( iBYTE_2_READ == 1'b1 )
								if ( wTRK_EQ_B )	// номер дорожки совпадает
									rSTAGE <= rSTAGE + 1'b1;
								else
									rSTAGE <= 7;
						11:	if ( iBYTE_2_READ == 1'b1 )
								if ( ( rREG_CMD[3] == iBYTE_2_MAIN[0] ) || ( rREG_CMD[1] == 1'b0 ) )	// номер стороны совпадает или не проверяется (C==0)
									rSTAGE <= rSTAGE + 1'b1;
								else
									rSTAGE <= 7;									
						12:	if ( iBYTE_2_READ == 1'b1 )
								if ( wSEC_EQ_B )	// номер сектора совпадает
									rSTAGE <= rSTAGE + 1'b1;
								else
									rSTAGE <= 7;
						13:	if ( iBYTE_2_READ == 1'b1 )
								begin
									case ( iBYTE_2_MAIN[1:0] )
										2'b00:	rSEC_LEN <= 11'h7A2;	// 128: x^896
										2'b01:	rSEC_LEN <= 11'h6D0;	// 256: x^768
										2'b10:	rSEC_LEN <= 11'h188;	// 512: x^512
										default:	rSEC_LEN <= 11'h001;	// 1024: x^0
									endcase
									rSTAGE <= rSTAGE + 1'b1;
								end
						14:	begin
								rSAVED_CRC <= iCRC16_D8;
								rSTAGE <= rSTAGE + 1'b1;
							end
						15:	if ( iBYTE_2_READ == 1'b1 )	// сохраняет первый байт КК
								begin
									rREAD_H_CRC <= iBYTE_2_MAIN;
									rSTAGE <= rSTAGE + 1'b1;
								end
						16:	if ( iBYTE_2_READ == 1'b1 )	// сразу сравниваем, считав второй байт КК
								if ( wCRC_EQ )
									begin
										rCRC_ERROR <= 1'b0;
										rSTAGE <= rSTAGE + 1'b1;
									end
								else
									begin
										rCRC_ERROR <= 1'b1;
										rSTAGE <= 7;
									end
						17:	if ( rREG_CMD[5] == 1'b0 )	// чтение сектора(ов)
								begin
									rDAM_CNT <= 6'd1;	// (мое) x^0 -- ноль байт
									rSTAGE <= rSTAGE + 1'b1;
								end
							else
								rSTAGE <= 29;	// к записи сектора
						18:	if ( iSYNC == 1'b1 )
								begin
									oRESET_CRC <= 1'b1;
									rSTAGE <= rSTAGE + 1'b1;
								end
							else if ( iBYTE_2_READ == 1'b1 )	// (мое) метка данных -- не дальше 43 байт
								begin							// от CRC поля адреса (паспорт, с. 10):
									if ( wDAM43 )	// иначе «сектор не найден» и конец.
										begin					// Было -- ждал любую следующую метку и
											rREC_NOT_FOUND <= 1'b1;	// читал чужой сектор как свой
											rINTRQ_S_CMD <= 1'b1;
											rSTAGE <= 60;
										end
									else
										rDAM_CNT <= { rDAM_CNT[4:0], 1'b0 } ^ ( { 6{ rDAM_CNT[5] } } & 6'h21 );
								end
						19:	begin
								oRESET_CRC <= 1'b0;
								if ( iCRC16_D8 == 16'hE295 )	// A1,A1,A1,FB - AMD
									begin
										rREC_TYPE <= 1'b0;
										rSTAGE <= rSTAGE + 1'b1;
									end
								else
									if ( iCRC16_D8 == 16'hD2F6 )	// A1,A1,A1,F8 - AMD deleted type
										begin
											rREC_TYPE <= 1'b1;
											rSTAGE <= rSTAGE + 1'b1;
										end
									else
										if ( iBC[4] )	// (мое) за синхромаркером не метка данных
											begin				// (например FE следующего поля адреса) --
												rREC_NOT_FOUND <= 1'b1;	// «сектор не найден» и конец
												rINTRQ_S_CMD <= 1'b1;
												rSTAGE <= 60;
											end
							end
						20:	if ( iBYTE_2_READ == 1'b1 )
								begin
									if ( rDRQ == 1'b1 )
										rLOST_DATA <= 1'b1;
									else
										rDRQ_S_CMD <= 1'b1;
									rREG_DAT <= iBYTE_2_MAIN;
									rSTAGE <= rSTAGE + 1'b1;
								end
						21:	begin
								rDRQ_S_CMD <= 1'b0;
								rSTAGE <= rSTAGE + 1'b1;
							end
						22:	begin
								rSEC_LEN <= wSEC_NEXT;
								rSTAGE <= rSTAGE + 1'b1;
							end
						23:	if ( rSEC_LEN == SEC_0 )
								rSTAGE <= rSTAGE + 1'b1;
							else	
								rSTAGE <= 20;
						24:	begin
								rSAVED_CRC <= iCRC16_D8;
								rSTAGE <= rSTAGE + 1'b1;
							end
						25:	if ( iBYTE_2_READ == 1'b1 )	// сохраняет первый байт КК
								begin
									rREAD_H_CRC <= iBYTE_2_MAIN;
									rSTAGE <= rSTAGE + 1'b1;
								end
						26:	if ( iBYTE_2_READ == 1'b1 )	// сразу сравниваем, считав второй байт КК
								if ( wCRC_EQ )
									begin
										rCRC_ERROR <= 1'b0;
										rSTAGE <= rSTAGE + 1'b1;
									end
								else
									begin
										rINTRQ_S_CMD <= 1'b1;
										rCRC_ERROR <= 1'b1;
										rSTAGE <= 60;
									end
						27:	if ( rREG_CMD[4] == 1'b1 )	// M==1 несколько секторов
								rSTAGE <= rSTAGE + 1'b1;
							else
								begin
									rINTRQ_S_CMD <= 1'b1;
									rSTAGE <= 60;
								end
						28:	begin
								rREG_SEC <= wSUM;	// (мое) + 1, общий сумматор
								rSTAGE <= 5;
							end
						29:	begin	// запись сектора
								rDRQ_S_CMD <= 1'b1;
								rSTAGE <= rSTAGE + 1'b1;
							end
						30:	begin
								rDRQ_S_CMD <= 1'b0;
								rSTAGE <= rSTAGE + 1'b1;
							end
						31:	if ( iBC[13] )
								rSTAGE <= rSTAGE + 1'b1;
						32:	begin
								if ( rDRQ != 1'b0 )
									begin
										rINTRQ_S_CMD <= 1'b1;
										rLOST_DATA <= 1'b1;
										rSTAGE <= 60;
									end
								else
									rSTAGE <= rSTAGE + 1'b1;
							end
						33:	begin
								if ( iBC[33] )
									rSTAGE <= rSTAGE + 1'b1;
							end
						34:	begin
								oMAIN_2_BYTE <= 8'b0;
								oTRANSLATE <= 1'b0;
								rSTAGE <= rSTAGE + 1'b1;
							end
						35:	begin
								oWG <= 1'b1;
								oRESET_CRC <= 1'b1;
								rSTAGE <= rSTAGE + 1'b1;
							end
						36:	begin
								oRESET_CRC <= 1'b0;
								oBYTE_2_WRITE <= 1'b1;	// только для подсчета кол-ва записанных байт
								rSTAGE <= rSTAGE + 1'b1;
							end
						37:	begin
								oBYTE_2_WRITE <= 1'b0;
								rSTAGE <= rSTAGE + 1'b1;
							end
						38:	if ( iBC[12] )
								rSTAGE <= rSTAGE + 1'b1;
							else
								if ( iNEXT_BYTE == 1'b1 )
									rSTAGE <= 36;
						39:	begin
								oRESET_CRC  <= 1'b1;
								rSTAGE <= rSTAGE + 1'b1;
							end
						40:	begin
								oRESET_CRC  <= 1'b0;
								rSTAGE <= rSTAGE + 1'b1;
							end
						41:	begin
								if ( iNEXT_BYTE == 1'b1 )
									begin
										oMAIN_2_BYTE <= 8'hA1;
										oTRANSLATE <= 1'b1;
										oBYTE_2_WRITE <= 1'b1;
										rSTAGE <= rSTAGE + 1'b1;
									end
							end
						42:	begin
								oBYTE_2_WRITE <= 1'b0;
								if ( iBC[2] )
									rSTAGE <= rSTAGE + 1'b1;
								else
									rSTAGE <= 41;
							end
						43:	begin
								if ( iNEXT_BYTE == 1'b1 )
									begin
										if ( rREG_CMD[0] == 1'b0 )	// a0 == 0?
											oMAIN_2_BYTE <= 8'hFB;
										else
											oMAIN_2_BYTE <= 8'hF8;
										oTRANSLATE <= 1'b0;
										oBYTE_2_WRITE <= 1'b1;	// ^										
										rSTAGE <= rSTAGE + 1'b1;
									end
							end
						44:	begin
								oBYTE_2_WRITE <= 1'b0;	// v
								//rSTAGE <= rSTAGE + 1'b1;
								rSTAGE <= 48;
							end
						// (мое, ужимка 13.11.2026) этапы 45-47 недостижимы: 44 сразу идёт в 48;
						// убраны (в них был только переход к следующему)
						48:	if ( iNEXT_BYTE == 1'b1 )
								begin
									oBYTE_2_WRITE <= 1'b1;	// ^
									oMAIN_2_BYTE <= rREG_DAT;
									rSEC_LEN <= wSEC_NEXT;
									rSTAGE <= rSTAGE + 1'b1;
								end
						49:	begin
								oBYTE_2_WRITE <= 1'b0;	// v
								rDRQ_S_CMD <= 1'b1;	// ^ DRQ
								rSTAGE <= rSTAGE + 1'b1;
							end
						50:	begin
								rDRQ_S_CMD <= 1'b0;	// v DRQ
								rSTAGE <= rSTAGE + 1'b1;
							end
						51:	if ( iNEXT_BYTE == 1'b1 )
								begin
									oBYTE_2_WRITE <= 1'b1;
									if ( rDRQ == 1'b0 )
										oMAIN_2_BYTE <= rREG_DAT;
									else
										begin
											oMAIN_2_BYTE <= 8'b0;
											rLOST_DATA <= 1'b1;	// (мое) паспорт: ноль и «потеря данных»
										end
									rSEC_LEN <= wSEC_NEXT;
									rSTAGE <= rSTAGE + 1'b1;
								end
						52:	begin
								oBYTE_2_WRITE <= 1'b0;	// v
								if ( rSEC_LEN == SEC_0 )
									rSTAGE <= rSTAGE + 1'b1;
								else
									rSTAGE <= 49;
							end
						53:	if ( iNEXT_BYTE == 1'b1 )
								begin
									oBYTE_2_WRITE <= 1'b1;	// ^
									rSAVED_CRC <= iCRC16_D8;
									oMAIN_2_BYTE <= iCRC16_D8[15:8];
									rSTAGE <= rSTAGE + 1'b1;
								end
						54:	begin
								oBYTE_2_WRITE <= 1'b0;	// v
								rSTAGE <= rSTAGE + 1'b1;
							end
						55:	if ( iNEXT_BYTE == 1'b1 )
								begin
									oBYTE_2_WRITE <= 1'b1;	// ^
									oMAIN_2_BYTE <= rSAVED_CRC[7:0];
									rSTAGE <= rSTAGE + 1'b1;
								end
						56:	begin
								oBYTE_2_WRITE <= 1'b0;	// v
								rSTAGE <= rSTAGE + 1'b1;
							end
						57:	if ( iNEXT_BYTE == 1'b1 )
								begin
									oBYTE_2_WRITE <= 1'b1;	// ^
									oMAIN_2_BYTE <= 8'hFF;
									rSTAGE <= rSTAGE + 1'b1;
								end
						58:	begin
								oBYTE_2_WRITE <= 1'b0;	// v
								rSTAGE <= rSTAGE + 1'b1;
							end
						59:	if ( iNEXT_BYTE == 1'b1 )
								begin
									oWG <= 1'b0;
									rSTAGE <= 27;
								end
						60:	begin
								rBUSY <= 1'b0;
								rCURR_STATE <= IDLE;
							end
						default:	rCURR_STATE <= IDLE;
					endcase
			TYPE3RD:	case ( rSTAGE )
							0:	begin
									rCRC_ERROR <= 1'b0;					// (мое) «updated or cleared for the new command»
									rBUSY <= 1'b1;							// установка ЗАНЯТО
									rDRQ_R_CMD <= 1'b1;					// сброс DRQ
									rINTRQ_R_CMD <= 1'b1;	// сброс INTRQ
									rLOST_DATA <= 1'b0;					// сброс Потеря данных
									rREC_NOT_FOUND <= 1'b0;				// сброс Запись не найдена
									rWRITE_FAULT <= 1'b0;				// сброс Ошибка записи
									rSTAGE <= rSTAGE + 1'b1;
								end
							1:	begin
									rDRQ_R_CMD <= 1'b0;
									if ( wCPRDY == 1'b1 )
										begin
											rHLD <= 1'b1;
											rHEAD_IN_POS <= 1'b1;
											rSTAGE <= rSTAGE + 1'b1;
										end
									else
										begin
											rINTRQ_S_CMD <= 1'b1;
											rSTAGE <= 18;	// выход
										end
								end
							2:	if ( rREG_CMD[2] == 1'b1 )	// E==1
									begin
										rDELAY_SET <= 1'b1;
										rCNT_AMNT <= DELAY30;
										rSTAGE <= rSTAGE + 1'b1;
									end
								else
									rSTAGE <= 5;
							3:	rSTAGE <= rSTAGE + 1'b1;
							4:	if ( rDELAY_CNT == DLY_1 )
									rSTAGE <= rSTAGE + 1'b1;
							5:	if ( rREG_CMD[5] == 1'b1 )
									begin
										rIPTRG0 <= rIPTRG;
										rSTAGE <= 14;	// чтение дорожки
									end
								else
									rSTAGE <= rSTAGE + 1'b1;
							6:	if ( wIP5 )	// чтение адреса
									begin
										rINTRQ_S_CMD <= 1'b1;
										rREC_NOT_FOUND <= 1'b1;
										rSTAGE <= 18;	// выход
									end
								else
									rSTAGE <= rSTAGE + 1'b1;
							7:	if ( iSYNC == 1'b1 )
									begin
										oRESET_CRC <= 1'b1;
										rSTAGE <= rSTAGE + 1'b1;
									end
								else
									rSTAGE <= 6;
							8:	begin
									oRESET_CRC <= 1'b0;
									if ( iBC[4] )
										if ( iCRC16_D8 == 16'hB230 )	// A1,A1,A1,FE - ИАМД
											rSTAGE <= rSTAGE + 1'b1;
										else
											rSTAGE <= 6;
								end
							9:	if ( iBYTE_2_READ == 1'b1 )
									begin
										if ( rDRQ == 1'b1 )
											rLOST_DATA <= 1'b1;
										else
											rDRQ_S_CMD <= 1'b1;
										rREG_DAT <= iBYTE_2_MAIN;
										rSTAGE <= rSTAGE + 1'b1;
									end
							10:	begin
									rDRQ_S_CMD <= 1'b0;
									rSTAGE <= rSTAGE + 1'b1;
								end
							11:	if ( iBC[10] )
									rSTAGE <= rSTAGE + 1'b1;
								else
									begin
										if ( iBC[8] )	// перед 2-мя последними байтами CRC
											rSAVED_CRC <= iCRC16_D8;
										else
											if ( iBC[9] )
												rREAD_H_CRC <= iBYTE_2_MAIN;
											else
												if ( iBC[5] )
													rREG_SEC <= iBYTE_2_MAIN;
										rSTAGE <= 9;
									end
							12:	begin
									rCRC_ERROR <= ~wCRC_EQ;
									rSTAGE <= rSTAGE + 1'b1;
								end
							13:	if ( iBYTE_2_READ == 1'b1 )	//  ждем  еще 1 байт, иначе процессор не успеет считать шестой байт
									begin
										rINTRQ_S_CMD <= 1'b1;
										rSTAGE <= 18;	// выход
									end
							14: begin	// чтение дорожки
									if ( rIPTRG0 != rIPTRG )
										rSTAGE <= rSTAGE + 1'b1;
								end
							15:	if ( iBYTE_2_READ == 1'b1 )
									begin
										if ( rDRQ != 1'b0 )
											rLOST_DATA <= 1'b1;
										else
											begin
												rREG_DAT <= iBYTE_2_MAIN;
												rDRQ_S_CMD <= 1'b1;
											end
										rSTAGE <= rSTAGE + 1'b1;	// moved down
									end
							16: begin
									rDRQ_S_CMD <= 1'b0;
									rSTAGE <= rSTAGE + 1'b1;
								end
							17:	begin
									if ( rIPTRG0 == rIPTRG )
										begin
											rINTRQ_S_CMD <= 1'b1;
											rSTAGE <= rSTAGE + 1'b1;	// выход
										end
									else
										rSTAGE <= 15;
								end
							18:	begin
									rBUSY <= 1'b0;
									rCURR_STATE <= IDLE;
								end
								default:	rCURR_STATE <= IDLE;
						endcase
			TYPE3WR:	case ( rSTAGE )
							0:	begin
									rBUSY <= 1'b1;							// установка ЗАНЯТО
									rDRQ_R_CMD <= 1'b1;					// сброс DRQ
									rINTRQ_R_CMD <= 1'b1;	// сброс INTRQ
									rLOST_DATA <= 1'b0;					// сброс Потеря данных
									rREC_NOT_FOUND <= 1'b0;				// сброс Запись не найдена
									rWRITE_FAULT <= 1'b0;				// сброс Ошибка записи
									rSTAGE <= rSTAGE + 1'b1;
								end
							1:	begin
									rDRQ_R_CMD <= 1'b0;
									if ( wCPRDY == 1'b1 )
										begin
											rHLD <= 1'b1;
											rHEAD_IN_POS <= 1'b1;
											rSTAGE <= rSTAGE + 1'b1;
										end
									else
										begin
											rINTRQ_S_CMD <= 1'b1;
											rSTAGE <= 16;	// выход
										end
								end
							2:	if ( rREG_CMD[2] == 1'b1 )	// E==1
									begin
										rDELAY_SET <= 1'b1;
										rCNT_AMNT <= DELAY30;
										rSTAGE <= rSTAGE + 1'b1;
									end
								else
									rSTAGE <= 5;
							3:	rSTAGE <= rSTAGE + 1'b1;
							4:	if ( rDELAY_CNT == DLY_1 )
									rSTAGE <= rSTAGE + 1'b1;
							5:	if ( rWRPT2 == 1'b1 )	// WPRT 
									begin
										rINTRQ_S_CMD <= 1'b1;
										rSTAGE <= 19;	// (мое) выход; было 17 -- там сравнение с устаревшим rIPTRG0
									end
								else
									rSTAGE <= rSTAGE + 1'b1;
							6:	begin
									rDRQ_S_CMD <= 1'b1;
									rDELAY_SET <= 1'b1;
									rCNT_AMNT <= DLY_2;
									rIPTRG0 <= rIPTRG;	// (мое) для ожидания первого байта до индекса
									rSTAGE <= rSTAGE + 1'b1;
								end
							7: begin
									rDRQ_S_CMD <= 1'b0;
									rSTAGE <= rSTAGE + 1'b1;
								end
							// (мое) первый байт ждём до индекса, а не 3 байта (паспорт, с. 13:
							// «If the DR has not been loaded by the time the index pulse is
							// encountered the operation is terminated»); было -- 96 мкс
							8: if ( rDRQ == 1'b0 )
									rSTAGE <= rSTAGE + 1'b1;
								else if ( rIPTRG0 != rIPTRG )
									begin
										rINTRQ_S_CMD <= 1'b1;
										rLOST_DATA <= 1'b1;
										rSTAGE <= 19;	// выход
									end
							9:	if ( rDRQ != 1'b0 )
									begin
										rINTRQ_S_CMD <= 1'b1;
										rLOST_DATA <= 1'b1;
										rSTAGE <= 19;	// (мое) выход; было 17
									end
								else
									begin
										rIPTRG0 <= rIPTRG;
										rSTAGE <= rSTAGE + 1'b1;
									end
							10:	begin
									if ( rIPTRG0 != rIPTRG )
										begin
											oWG <= 1'b1;
											rLAST_MAIN_2_BYTE <= 1'b0;
											oMAIN_2_BYTE <= rREG_DAT;
											oTRANSLATE <= 1'b0;
											rDRQ_S_CMD <= 1'b1;
											rSTAGE <= rSTAGE + 1'b1;
										end
								end
							11:	begin
									rDRQ_S_CMD <= 1'b0;
									rSTAGE <= 16;
								end
							12:	begin
									if ( ( rREG_DAT == 8'hF5 ) && ( rLAST_MAIN_2_BYTE == 1'b0 ) )	oRESET_CRC <= 1'b1;
									rDRQ_S_CMD <= 1'b0;
									rSTAGE <= rSTAGE + 1'b1;
								end
							13:	begin
									oRESET_CRC <= 1'b0;
									oBYTE_2_WRITE <= 1'b1;
									case ( rREG_DAT )
										8'hF5:	begin
													oMAIN_2_BYTE <= 8'hA1;
													rLAST_MAIN_2_BYTE <= 1'b1;
													oTRANSLATE <= 1'b1;
													rDRQ_S_CMD <= 1'b1;
													rSTAGE <= 16;
												end
										8'hF6:	begin
													oMAIN_2_BYTE <= 8'hC2;
													rLAST_MAIN_2_BYTE <= 1'b0;
													oTRANSLATE <= 1'b1;
													rDRQ_S_CMD <= 1'b1;
													rSTAGE <= 16;
												end
										8'hF7:	begin
													oMAIN_2_BYTE <= iCRC16_D8[15:8];
													rLAST_MAIN_2_BYTE <= 1'b0;
													rSAVED_CRC[7:0] <= iCRC16_D8[7:0];
													oTRANSLATE <= 1'b0;
													rSTAGE <= rSTAGE + 1'b1;
												end
										default:	begin
														oMAIN_2_BYTE <= rREG_DAT;
														rLAST_MAIN_2_BYTE <= 1'b0;
														oTRANSLATE <= 1'b0;
														rDRQ_S_CMD <= 1'b1;
														rSTAGE <= 16;
													end
									endcase
								end
							14: begin
									oBYTE_2_WRITE <= 1'b0;
									if ( iNEXT_BYTE == 1'b0 )	rSTAGE <= rSTAGE + 1'b1;
								end
							15:	begin
									if ( iNEXT_BYTE == 1'b1 )
										begin
											oMAIN_2_BYTE <= rSAVED_CRC[7:0];
											oTRANSLATE <= 1'b0;
											rDRQ_S_CMD <= 1'b1;
											oBYTE_2_WRITE <= 1'b1;
											rSTAGE <= rSTAGE + 1'b1;
										end
								end
							16: begin
									oBYTE_2_WRITE <= 1'b0;
									rDRQ_S_CMD <= 1'b0;
									rSTAGE <= rSTAGE + 1'b1;
								end
							17:	begin
									if ( rIPTRG0 == rIPTRG )
										begin
											rINTRQ_S_CMD <= 1'b1;
											rSTAGE <= 19;	// выход
										end
									else
										rSTAGE <= rSTAGE + 1'b1;
								end
							18:	if ( iNEXT_BYTE == 1'b1 )
									if ( rDRQ != 1'b0 )
										begin
											rLOST_DATA <= 1'b1;
											oMAIN_2_BYTE <= 8'b0;
											oTRANSLATE <= 1'b0;
											oBYTE_2_WRITE <= 1'b1;
											rSTAGE <= 16;
										end
									else
										rSTAGE <= 12;
							19:	begin
									oWG <= 1'b0;
									rBUSY <= 1'b0;
									rCURR_STATE <= IDLE;
								end
							default:	rCURR_STATE <= IDLE;
						endcase
			FRC_INT:	begin
							rBUSY <= 1'b0;
							// (наше) Прерывание посреди записи: WG снимается (иначе висит до конца
							// следующей записи: головка пишет без команды, VFOE заперт и чтение
							// не идёт, мотор не гаснет); признак DRQ команды -- в покой (в окне в один
							// такт он оставался единицей и давал ложный DRQ после следующей команды)
							oWG <= 1'b0;
							rDRQ_S_CMD <= 1'b0;
							if ( rREG_CMD[3:0] != 0 )
								rINTRQ_S_FINT <= 1'b1;
							else
								rINTRQ_R_CMD <= 1'b1;
							rCURR_STATE <= IDLE;
						end
			default:	rCURR_STATE <= IDLE;
		endcase
end
//
always @( iADR, REG_STA, rREG_TRK, rREG_SEC, rREG_DAT )
case ( iADR )
	2'b00:	rDATA_OUT <= REG_STA;
	2'b01:	rDATA_OUT <= rREG_TRK;
	2'b10:	rDATA_OUT <= rREG_SEC;
	2'b11:	rDATA_OUT <= rREG_DAT;
endcase
//
always @( rHRDY2, rLAST_CURR_STATE, rREG_CMD[5], rBUSY, wCPRDY, rIP2, rTR002, rCRC_ERROR, rSEEK_ERROR, rHLD, rWRPT2, rDRQ, rLOST_DATA, rREC_NOT_FOUND, rREC_TYPE, rWRITE_FAULT )
begin
	REG_STA[0] = rBUSY;
	REG_STA[7] = ~wCPRDY;
	case ( rLAST_CURR_STATE )
		TYPE1:	begin
					REG_STA[1] = ~rIP2;
					REG_STA[2] = rTR002;
					REG_STA[3] = rCRC_ERROR;
					REG_STA[4] = rSEEK_ERROR;
					REG_STA[5] = rHLD & rHRDY2;
					REG_STA[6] = rWRPT2;
				end
		TYPE2:	begin
					REG_STA[1] = rDRQ;
					REG_STA[2] = rLOST_DATA;
					REG_STA[3] = rCRC_ERROR;
					REG_STA[4] = rREC_NOT_FOUND;
					if ( rREG_CMD[5] == 0 )
						begin	// read sector
							REG_STA[5] = rREC_TYPE;
							REG_STA[6] = 1'b0;
						end
					else
						begin	// write sector
							REG_STA[5] = rWRITE_FAULT;
							REG_STA[6] = rWRPT2;
						end
				end
		TYPE3RD:	begin
						REG_STA[1] = rDRQ;
						REG_STA[2] = rLOST_DATA;
						if ( rREG_CMD[5] == 0 )
							begin	// read address
								REG_STA[3] = rCRC_ERROR;
								REG_STA[4] = rREC_NOT_FOUND;
							end
						else
							begin	// read track
								REG_STA[3] = 1'b0;
								REG_STA[4] = 1'b0;
							end
						REG_STA[5] = 1'b0;
						REG_STA[6] = 1'b0;
					end
		TYPE3WR:	begin	// write track
						REG_STA[1] = rDRQ;
						REG_STA[2] = rLOST_DATA;
						REG_STA[3] = 1'b0;
						REG_STA[4] = 1'b0;
						REG_STA[5] = rWRITE_FAULT;
						REG_STA[6] = rWRPT2;
					end
		default:	begin
						REG_STA[1] = ~rIP2;
						REG_STA[2] = rTR002;
						REG_STA[3] = rCRC_ERROR;
						REG_STA[4] = rSEEK_ERROR;
						REG_STA[5] = rHLD & rHRDY2;
						REG_STA[6] = rWRPT2;
					end
	endcase
end
//
assign wCPRDY = 1'b1;
assign oDATA = rDATA_OUT;
assign oSTEP = rSTEP_CNT != STEP_0;
assign oDIRC = rDIRC;
assign oHLD = rHLD;
assign oDRQ = rDRQ;
assign oBUSY = rBUSY;
assign oRDTRK = ( rCURR_STATE == TYPE3RD ) && rREG_CMD[5] && ( ( rSTAGE == 6'd15 ) || ( rSTAGE[5:1] == 5'b01000 ) );	// (мое) этапы 15..17
assign oINTRQ = rINTRQ;
assign oVFOE = ~( rHLD & rHRDY2 & rHEAD_IN_POS & ~oWG );
assign oTG43 = ~lt_k( rREG_TRK, 8'd44 );
//
endmodule
