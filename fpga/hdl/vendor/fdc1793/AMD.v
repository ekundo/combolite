// IanPo/zx-pk.ru, 2016
// Модуль детектора адресного маркера (синхронизатора) для HDL-модели КР1818ВГ93/WD1793
// Включает 48-битную линию задержки ( регистр сдвига )
//
`default_nettype wire
//
module AMD (
input					iCLK,
input					iRCLK,
input					iRAWR,
input					iVFOE,
input			[3:0]	iIP_CNT,
output		[47:0]	o3WORDS,	// (наше) [46:0] -- линия задержки; [47] -- признак «в [46:31] -- 4489», см. ниже
output reg			oSTART,
output				oSYNC
);
//
reg					rBIT;
reg					rRCLK1;
reg			[46:0]	rWORDS /* synthesis syn_srlstyle = "registers" */;	// (наше) линия задержки; не в распределённую память
//
initial
begin
	oSTART = 1'b0;
	rWORDS = 47'd0;	// (наше) линия задержки: без этого синхромаркер не ловится
	rBIT = 1'b0;
end
//
always @( posedge iCLK )
//if ( ( iVFOE == 1'b1 ) || ( iIP_CNT == 4'b0 ) )
if ( iVFOE == 1'b1 )
	oSTART <= 1'b0;
else
	if ( ( oSTART == 1'b0 ) && ( oSYNC == 1'b1 ) )	oSTART <= 1'b1;
//
always @( posedge iCLK )
rRCLK1 <= iRCLK;
//
always @( posedge iCLK )
if ( iVFOE == 1'b0 )
	if ( rRCLK1 != iRCLK )
		begin
			rWORDS <= { rWORDS[45:0], rBIT };
			rBIT <= 1'b0;
		end
	else
		if ( iRAWR == 1'b1 )
			rBIT <= 1'b1;
//
// (наше, ужимка 13.11.2026) Тройка синхрослов -- не два сравнения по 48 разрядов,
// а одно 16-разрядное окно на входе линии и флаги совпадения, которые едут по
// линии вместе с битами. rF_C[k] / rF_A[k] -- «rWORDS[k+15:k] = 5224 / 4489»:
// флаг вдвигается тем же сдвигом, что и бит, и вдвигается в него как раз
// сравнение wLOW, которое после сдвига и есть rWORDS[15:0]. В начале линия
// нулевая, флаги -- тоже (0 не 5224 и не 4489), так что равенство держится
// всегда. Окно {rWORDS[46:0], rBIT} -- это wLOW, rWORDS[30:15] (k = 15) и
// rWORDS[46:31] (k = 31). По тактам то же самое.
wire		[15:0]	wLOW = { rWORDS[14:0], rBIT };
wire				wM_C = ( wLOW == 16'h5224 );
wire				wM_A = ( wLOW == 16'h4489 );
reg			[31:0]	rF_C /* synthesis syn_srlstyle = "registers" */;	// не в распределённую память: та дороже
reg			[31:0]	rF_A /* synthesis syn_srlstyle = "registers" */;
initial
begin
	rF_C = 32'd0;
	rF_A = 32'd0;
end
always @( posedge iCLK )
if ( ( iVFOE == 1'b0 ) && ( rRCLK1 != iRCLK ) )
	begin
		rF_C <= { rF_C[30:0], wM_C };
		rF_A <= { rF_A[30:0], wM_A };
	end
assign oSYNC = ( wM_C & rF_C[15] & rF_C[31] ) | ( wM_A & rF_A[15] & rF_A[31] );
// (наше, ужимка 13.11.2026) Разряд 47 линии наружу не нужен (MFMDEC.v его не
// читал, синтез его выбрасывал), а MFMDEC.v сравнивал i3WORDS[46:31] с 4489 --
// то же, что rF_A[31]. Поэтому o3WORDS[47] -- этот признак, а не 48-й разряд
// линии: порты модулей прежние, fdc_emul.v и fdc_core.v не меняются.
assign o3WORDS = { rF_A[31], rWORDS };
//
endmodule
