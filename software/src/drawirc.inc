; Сделано tools/mkdraw.py. Не править руками. Устройство - в шапке
; tools/mkdraw.py и в sw/term.asm (раздел «знаки»).

; Сторона L: строка группы -> B, C, D.
CL_E0:  mvi l,0
        mov b,m
CL_E1:  mvi l,0
        mov a,m
        rrc
        rrc
        rrc
        ora b
        mov b,a
CL_E2:  mvi l,0
        mov a,m
        rlc
        rlc
        mov c,a
        ani 03h
        ora b
        mov b,a
        mov a,c
        ani 80h
        mov c,a
CL_E3:  mvi l,0
        mov a,m
        rrc
        ora c
        mov c,a
CL_E4:  mvi l,0
        mov a,m
        rrc
        rrc
        rrc
        rrc
        ora c
        mov c,a
CL_E5:  mvi l,0
        mov a,m
        rlc
        mov d,a
        ani 01h
        ora c
        mov c,a
        mov a,d
        ani 0C0h
        mov d,a
CL_E6:  mvi l,0
        mov a,m
        rrc
        rrc
        ora d
        mov d,a
CL_E7:  mvi l,0
        mov a,m
        rlc
        rlc
        rlc
        ora d
        mov d,a
CL_E8:  jmp 0
CL_Z:   lxi b,0
        mvi d,0
CL_ZJ:  jmp 0
CL_BL:  lxi b,0
        mvi d,0
        jmp CL_E8
CL_T:   jmp 0

; Сторона R: строка группы -> B, C, D.
CR_E0:  mvi l,0
        mov b,m
CR_E1:  mvi l,0
        mov a,m
        rrc
        rrc
        rrc
        ora b
        mov b,a
CR_E2:  mvi l,0
        mov a,m
        rlc
        rlc
        mov c,a
        ani 03h
        ora b
        mov b,a
        mov a,c
        ani 80h
        mov c,a
CR_E3:  mvi l,0
        mov a,m
        rrc
        ora c
        mov c,a
CR_E4:  mvi l,0
        mov a,m
        rrc
        rrc
        rrc
        rrc
        ora c
        mov c,a
CR_E5:  mvi l,0
        mov a,m
        rlc
        mov d,a
        ani 01h
        ora c
        mov c,a
        mov a,d
        ani 0C0h
        mov d,a
CR_E6:  mvi l,0
        mov a,m
        rrc
        rrc
        ora d
        mov d,a
CR_E7:  mvi l,0
        mov a,m
        rlc
        rlc
        rlc
        ora d
        mov d,a
CR_E8:  jmp 0
CR_Z:   lxi b,0
        mvi d,0
CR_ZJ:  jmp 0
CR_BL:  lxi b,0
        mvi d,0
        jmp CR_E8
CR_T:   jmp 0

; 10 строк группы: E - строка экрана сверху.
DRAW:   
        mvi h,FONTT/256+0
        call CL_T
        mvi h,FONTT/256+10
        call CR_T
        dcr e
        mvi h,FONTT/256+1
        call CL_T
        mvi h,FONTT/256+11
        call CR_T
        dcr e
        mvi h,FONTT/256+2
        call CL_T
        mvi h,FONTT/256+12
        call CR_T
        dcr e
        mvi h,FONTT/256+3
        call CL_T
        mvi h,FONTT/256+13
        call CR_T
        dcr e
        mvi h,FONTT/256+4
        call CL_T
        mvi h,FONTT/256+14
        call CR_T
        dcr e
        mvi h,FONTT/256+5
        call CL_T
        mvi h,FONTT/256+15
        call CR_T
        dcr e
        mvi h,FONTT/256+6
        call CL_T
        mvi h,FONTT/256+16
        call CR_T
        dcr e
        mvi h,FONTT/256+7
        call CL_T
        mvi h,FONTT/256+17
        call CR_T
        dcr e
        mvi h,FONTT/256+8
        call CL_T
        mvi h,FONTT/256+18
        call CR_T
        dcr e
        mvi h,FONTT/256+9
        call CL_T
        mvi h,FONTT/256+19
        call CR_T
        ret

; Входы позиций и места кодов знаков (код - в S_E<j>+1).
ENTL:   dw CL_E0, CL_E1, CL_E2, CL_E3, CL_E4, CL_E5, CL_E6, CL_E7, CL_E8
ENTR:   dw CR_E0, CR_E1, CR_E2, CR_E3, CR_E4, CR_E5, CR_E6, CR_E7, CR_E8

; Коды знаков группы -> в MVI L обеих сторон, и пустота: HL - коды,
; C - сколько, B - И по BLANKT, D - страница BLANKT. Вход - PCHT[j].
PCH0:   mov a,m
        inx h
        sta CL_E0+1
        sta CR_E0+1
        mov e,a
        ldax d
        ana b
        mov b,a
        dcr c
        rz
PCH1:   mov a,m
        inx h
        sta CL_E1+1
        sta CR_E1+1
        mov e,a
        ldax d
        ana b
        mov b,a
        dcr c
        rz
PCH2:   mov a,m
        inx h
        sta CL_E2+1
        sta CR_E2+1
        mov e,a
        ldax d
        ana b
        mov b,a
        dcr c
        rz
PCH3:   mov a,m
        inx h
        sta CL_E3+1
        sta CR_E3+1
        mov e,a
        ldax d
        ana b
        mov b,a
        dcr c
        rz
PCH4:   mov a,m
        inx h
        sta CL_E4+1
        sta CR_E4+1
        mov e,a
        ldax d
        ana b
        mov b,a
        dcr c
        rz
PCH5:   mov a,m
        inx h
        sta CL_E5+1
        sta CR_E5+1
        mov e,a
        ldax d
        ana b
        mov b,a
        dcr c
        rz
PCH6:   mov a,m
        inx h
        sta CL_E6+1
        sta CR_E6+1
        mov e,a
        ldax d
        ana b
        mov b,a
        dcr c
        rz
PCH7:   mov a,m
        inx h
        sta CL_E7+1
        sta CR_E7+1
        mov e,a
        ldax d
        ana b
        mov b,a
        dcr c
        rz
        ret
PCHT:   dw PCH0, PCH1, PCH2, PCH3, PCH4, PCH5, PCH6, PCH7

TLN00:  mov l,e
TLN00_1:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
TLN00_2:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
        ret
TLN00_P:
        dw TLN00_1+1
        db 0
        dw TLN00_2+1
        db 1
        dw 0
TLN20:  mov l,e
TLN20_1:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
TLN20_2:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
        ret
TLN20_P:
        dw TLN20_1+1
        db 0
        dw TLN20_2+1
        db 1
        dw 0
TLN02:  mov l,e
TLN02_1:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
TLN02_2:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
        ret
TLN02_P:
        dw TLN02_1+1
        db 0
        dw TLN02_2+1
        db 1
        dw 0
TLN22:  mov l,e
TLN22_1:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
TLN22_2:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
        ret
TLN22_P:
        dw TLN22_1+1
        db 0
        dw TLN22_2+1
        db 1
        dw 0
TLN32:  mov l,e
TLN32_1:mvi h,0
        mvi m,0FFh
        inr h
        mvi m,0FFh
        inr h
        mvi m,0FFh
TLN32_2:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
        ret
TLN32_P:
        dw TLN32_1+1
        db 0
        dw TLN32_2+1
        db 1
        dw 0
TLN31:  mov l,e
TLN31_1:mvi h,0
        mvi m,0FFh
        inr h
        mvi m,0FFh
        inr h
        mvi m,0FFh
TLN31_2:mvi h,0
        mov a,b
        cma
        mov m,a
        inr h
        mov a,c
        cma
        mov m,a
        inr h
        mov a,d
        cma
        mov m,a
        ret
TLN31_P:
        dw TLN31_1+1
        db 0
        dw TLN31_2+1
        db 1
        dw 0
TLN01:  mov l,e
TLN01_1:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
TLN01_2:mvi h,0
        mov a,b
        cma
        mov m,a
        inr h
        mov a,c
        cma
        mov m,a
        inr h
        mov a,d
        cma
        mov m,a
        ret
TLN01_P:
        dw TLN01_1+1
        db 0
        dw TLN01_2+1
        db 1
        dw 0
TLN11:  mov l,e
TLN11_1:mvi h,0
        mov a,b
        cma
        mov m,a
        inr h
        mov a,c
        cma
        mov m,a
        inr h
        mov a,d
        cma
        mov m,a
TLN11_2:mvi h,0
        mov a,b
        cma
        mov m,a
        inr h
        mov a,c
        cma
        mov m,a
        inr h
        mov a,d
        cma
        mov m,a
        ret
TLN11_P:
        dw TLN11_1+1
        db 0
        dw TLN11_2+1
        db 1
        dw 0
TLM00:  mov l,e
TLM00_1:mvi h,0
        mov a,m
TLM00_2:ani 0
        mov m,a
        inr h
        mov a,m
TLM00_3:ani 0
        mov m,a
        inr h
        mov a,m
TLM00_4:ani 0
        mov m,a
TLM00_5:mvi h,0
        mov a,m
TLM00_6:ani 0
        mov m,a
        inr h
        mov a,m
TLM00_7:ani 0
        mov m,a
        inr h
        mov a,m
TLM00_8:ani 0
        mov m,a
        ret
TLM00_P:
        dw TLM00_1+1
        db 0
        dw TLM00_2+1
        db 5
        dw TLM00_3+1
        db 6
        dw TLM00_4+1
        db 7
        dw TLM00_5+1
        db 1
        dw TLM00_6+1
        db 5
        dw TLM00_7+1
        db 6
        dw TLM00_8+1
        db 7
        dw 0
TLM20:  mov l,e
TLM20_1:mvi h,0
        mov a,m
        xra b
TLM20_2:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TLM20_3:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TLM20_4:ani 0
        xra m
        mov m,a
TLM20_5:mvi h,0
        mov a,m
TLM20_6:ani 0
        mov m,a
        inr h
        mov a,m
TLM20_7:ani 0
        mov m,a
        inr h
        mov a,m
TLM20_8:ani 0
        mov m,a
        ret
TLM20_P:
        dw TLM20_1+1
        db 0
        dw TLM20_2+1
        db 2
        dw TLM20_3+1
        db 3
        dw TLM20_4+1
        db 4
        dw TLM20_5+1
        db 1
        dw TLM20_6+1
        db 5
        dw TLM20_7+1
        db 6
        dw TLM20_8+1
        db 7
        dw 0
TLM02:  mov l,e
TLM02_1:mvi h,0
        mov a,m
TLM02_2:ani 0
        mov m,a
        inr h
        mov a,m
TLM02_3:ani 0
        mov m,a
        inr h
        mov a,m
TLM02_4:ani 0
        mov m,a
TLM02_5:mvi h,0
        mov a,m
        xra b
TLM02_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TLM02_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TLM02_8:ani 0
        xra m
        mov m,a
        ret
TLM02_P:
        dw TLM02_1+1
        db 0
        dw TLM02_2+1
        db 5
        dw TLM02_3+1
        db 6
        dw TLM02_4+1
        db 7
        dw TLM02_5+1
        db 1
        dw TLM02_6+1
        db 2
        dw TLM02_7+1
        db 3
        dw TLM02_8+1
        db 4
        dw 0
TLM22:  mov l,e
TLM22_1:mvi h,0
        mov a,m
        xra b
TLM22_2:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TLM22_3:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TLM22_4:ani 0
        xra m
        mov m,a
TLM22_5:mvi h,0
        mov a,m
        xra b
TLM22_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TLM22_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TLM22_8:ani 0
        xra m
        mov m,a
        ret
TLM22_P:
        dw TLM22_1+1
        db 0
        dw TLM22_2+1
        db 2
        dw TLM22_3+1
        db 3
        dw TLM22_4+1
        db 4
        dw TLM22_5+1
        db 1
        dw TLM22_6+1
        db 2
        dw TLM22_7+1
        db 3
        dw TLM22_8+1
        db 4
        dw 0
TLM32:  mov l,e
TLM32_1:mvi h,0
        mov a,m
TLM32_2:ori 0
        mov m,a
        inr h
        mov a,m
TLM32_3:ori 0
        mov m,a
        inr h
        mov a,m
TLM32_4:ori 0
        mov m,a
TLM32_5:mvi h,0
        mov a,m
        xra b
TLM32_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TLM32_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TLM32_8:ani 0
        xra m
        mov m,a
        ret
TLM32_P:
        dw TLM32_1+1
        db 0
        dw TLM32_2+1
        db 2
        dw TLM32_3+1
        db 3
        dw TLM32_4+1
        db 4
        dw TLM32_5+1
        db 1
        dw TLM32_6+1
        db 2
        dw TLM32_7+1
        db 3
        dw TLM32_8+1
        db 4
        dw 0
TLM31:  mov l,e
TLM31_1:mvi h,0
        mov a,m
TLM31_2:ori 0
        mov m,a
        inr h
        mov a,m
TLM31_3:ori 0
        mov m,a
        inr h
        mov a,m
TLM31_4:ori 0
        mov m,a
TLM31_5:mvi h,0
        mov a,m
        xra b
        cma
TLM31_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
        cma
TLM31_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
        cma
TLM31_8:ani 0
        xra m
        mov m,a
        ret
TLM31_P:
        dw TLM31_1+1
        db 0
        dw TLM31_2+1
        db 2
        dw TLM31_3+1
        db 3
        dw TLM31_4+1
        db 4
        dw TLM31_5+1
        db 1
        dw TLM31_6+1
        db 2
        dw TLM31_7+1
        db 3
        dw TLM31_8+1
        db 4
        dw 0
TLM01:  mov l,e
TLM01_1:mvi h,0
        mov a,m
TLM01_2:ani 0
        mov m,a
        inr h
        mov a,m
TLM01_3:ani 0
        mov m,a
        inr h
        mov a,m
TLM01_4:ani 0
        mov m,a
TLM01_5:mvi h,0
        mov a,m
        xra b
        cma
TLM01_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
        cma
TLM01_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
        cma
TLM01_8:ani 0
        xra m
        mov m,a
        ret
TLM01_P:
        dw TLM01_1+1
        db 0
        dw TLM01_2+1
        db 5
        dw TLM01_3+1
        db 6
        dw TLM01_4+1
        db 7
        dw TLM01_5+1
        db 1
        dw TLM01_6+1
        db 2
        dw TLM01_7+1
        db 3
        dw TLM01_8+1
        db 4
        dw 0
TLM11:  mov l,e
TLM11_1:mvi h,0
        mov a,m
        xra b
        cma
TLM11_2:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
        cma
TLM11_3:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
        cma
TLM11_4:ani 0
        xra m
        mov m,a
TLM11_5:mvi h,0
        mov a,m
        xra b
        cma
TLM11_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
        cma
TLM11_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
        cma
TLM11_8:ani 0
        xra m
        mov m,a
        ret
TLM11_P:
        dw TLM11_1+1
        db 0
        dw TLM11_2+1
        db 2
        dw TLM11_3+1
        db 3
        dw TLM11_4+1
        db 4
        dw TLM11_5+1
        db 1
        dw TLM11_6+1
        db 2
        dw TLM11_7+1
        db 3
        dw TLM11_8+1
        db 4
        dw 0

; Хвосты стороны L, целыми байтами: индекс - режим1 * 4 + режим2; dw хвост, dw заплатки.
TABLN:
        dw TLN00, TLN00_P
        dw TLN01, TLN01_P
        dw TLN02, TLN02_P
        dw TLN00, TLN00_P
        dw TLN00, TLN00_P
        dw TLN11, TLN11_P
        dw TLN00, TLN00_P
        dw TLN00, TLN00_P
        dw TLN20, TLN20_P
        dw TLN00, TLN00_P
        dw TLN22, TLN22_P
        dw TLN00, TLN00_P
        dw TLN00, TLN00_P
        dw TLN31, TLN31_P
        dw TLN32, TLN32_P
        dw TLN00, TLN00_P
; Хвосты стороны L, через маску: индекс - режим1 * 4 + режим2; dw хвост, dw заплатки.
TABLM:
        dw TLM00, TLM00_P
        dw TLM01, TLM01_P
        dw TLM02, TLM02_P
        dw TLM00, TLM00_P
        dw TLM00, TLM00_P
        dw TLM11, TLM11_P
        dw TLM00, TLM00_P
        dw TLM00, TLM00_P
        dw TLM20, TLM20_P
        dw TLM00, TLM00_P
        dw TLM22, TLM22_P
        dw TLM00, TLM00_P
        dw TLM00, TLM00_P
        dw TLM31, TLM31_P
        dw TLM32, TLM32_P
        dw TLM00, TLM00_P

TRN00:  mov l,e
TRN00_1:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
TRN00_2:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
        ret
TRN00_P:
        dw TRN00_1+1
        db 0
        dw TRN00_2+1
        db 1
        dw 0
TRN20:  mov l,e
TRN20_1:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
TRN20_2:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
        ret
TRN20_P:
        dw TRN20_1+1
        db 0
        dw TRN20_2+1
        db 1
        dw 0
TRN02:  mov l,e
TRN02_1:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
TRN02_2:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
        ret
TRN02_P:
        dw TRN02_1+1
        db 0
        dw TRN02_2+1
        db 1
        dw 0
TRN22:  mov l,e
TRN22_1:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
TRN22_2:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
        ret
TRN22_P:
        dw TRN22_1+1
        db 0
        dw TRN22_2+1
        db 1
        dw 0
TRN32:  mov l,e
TRN32_1:mvi h,0
        mvi m,0FFh
        inr h
        mvi m,0FFh
        inr h
        mvi m,0FFh
TRN32_2:mvi h,0
        mov m,b
        inr h
        mov m,c
        inr h
        mov m,d
        ret
TRN32_P:
        dw TRN32_1+1
        db 0
        dw TRN32_2+1
        db 1
        dw 0
TRN31:  mov l,e
TRN31_1:mvi h,0
        mvi m,0FFh
        inr h
        mvi m,0FFh
        inr h
        mvi m,0FFh
TRN31_2:mvi h,0
        mov a,b
        cma
        mov m,a
        inr h
        mov a,c
        cma
        mov m,a
        inr h
        mov a,d
        cma
        mov m,a
        ret
TRN31_P:
        dw TRN31_1+1
        db 0
        dw TRN31_2+1
        db 1
        dw 0
TRN01:  mov l,e
TRN01_1:mvi h,0
        mvi m,0
        inr h
        mvi m,0
        inr h
        mvi m,0
TRN01_2:mvi h,0
        mov a,b
        cma
        mov m,a
        inr h
        mov a,c
        cma
        mov m,a
        inr h
        mov a,d
        cma
        mov m,a
        ret
TRN01_P:
        dw TRN01_1+1
        db 0
        dw TRN01_2+1
        db 1
        dw 0
TRN11:  mov l,e
TRN11_1:mvi h,0
        mov a,b
        cma
        mov m,a
        inr h
        mov a,c
        cma
        mov m,a
        inr h
        mov a,d
        cma
        mov m,a
TRN11_2:mvi h,0
        mov a,b
        cma
        mov m,a
        inr h
        mov a,c
        cma
        mov m,a
        inr h
        mov a,d
        cma
        mov m,a
        ret
TRN11_P:
        dw TRN11_1+1
        db 0
        dw TRN11_2+1
        db 1
        dw 0
TRM00:  mov l,e
TRM00_1:mvi h,0
        mov a,m
TRM00_2:ani 0
        mov m,a
        inr h
        mov a,m
TRM00_3:ani 0
        mov m,a
        inr h
        mov a,m
TRM00_4:ani 0
        mov m,a
TRM00_5:mvi h,0
        mov a,m
TRM00_6:ani 0
        mov m,a
        inr h
        mov a,m
TRM00_7:ani 0
        mov m,a
        inr h
        mov a,m
TRM00_8:ani 0
        mov m,a
        ret
TRM00_P:
        dw TRM00_1+1
        db 0
        dw TRM00_2+1
        db 5
        dw TRM00_3+1
        db 6
        dw TRM00_4+1
        db 7
        dw TRM00_5+1
        db 1
        dw TRM00_6+1
        db 5
        dw TRM00_7+1
        db 6
        dw TRM00_8+1
        db 7
        dw 0
TRM20:  mov l,e
TRM20_1:mvi h,0
        mov a,m
        xra b
TRM20_2:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TRM20_3:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TRM20_4:ani 0
        xra m
        mov m,a
TRM20_5:mvi h,0
        mov a,m
TRM20_6:ani 0
        mov m,a
        inr h
        mov a,m
TRM20_7:ani 0
        mov m,a
        inr h
        mov a,m
TRM20_8:ani 0
        mov m,a
        ret
TRM20_P:
        dw TRM20_1+1
        db 0
        dw TRM20_2+1
        db 2
        dw TRM20_3+1
        db 3
        dw TRM20_4+1
        db 4
        dw TRM20_5+1
        db 1
        dw TRM20_6+1
        db 5
        dw TRM20_7+1
        db 6
        dw TRM20_8+1
        db 7
        dw 0
TRM02:  mov l,e
TRM02_1:mvi h,0
        mov a,m
TRM02_2:ani 0
        mov m,a
        inr h
        mov a,m
TRM02_3:ani 0
        mov m,a
        inr h
        mov a,m
TRM02_4:ani 0
        mov m,a
TRM02_5:mvi h,0
        mov a,m
        xra b
TRM02_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TRM02_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TRM02_8:ani 0
        xra m
        mov m,a
        ret
TRM02_P:
        dw TRM02_1+1
        db 0
        dw TRM02_2+1
        db 5
        dw TRM02_3+1
        db 6
        dw TRM02_4+1
        db 7
        dw TRM02_5+1
        db 1
        dw TRM02_6+1
        db 2
        dw TRM02_7+1
        db 3
        dw TRM02_8+1
        db 4
        dw 0
TRM22:  mov l,e
TRM22_1:mvi h,0
        mov a,m
        xra b
TRM22_2:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TRM22_3:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TRM22_4:ani 0
        xra m
        mov m,a
TRM22_5:mvi h,0
        mov a,m
        xra b
TRM22_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TRM22_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TRM22_8:ani 0
        xra m
        mov m,a
        ret
TRM22_P:
        dw TRM22_1+1
        db 0
        dw TRM22_2+1
        db 2
        dw TRM22_3+1
        db 3
        dw TRM22_4+1
        db 4
        dw TRM22_5+1
        db 1
        dw TRM22_6+1
        db 2
        dw TRM22_7+1
        db 3
        dw TRM22_8+1
        db 4
        dw 0
TRM32:  mov l,e
TRM32_1:mvi h,0
        mov a,m
TRM32_2:ori 0
        mov m,a
        inr h
        mov a,m
TRM32_3:ori 0
        mov m,a
        inr h
        mov a,m
TRM32_4:ori 0
        mov m,a
TRM32_5:mvi h,0
        mov a,m
        xra b
TRM32_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
TRM32_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
TRM32_8:ani 0
        xra m
        mov m,a
        ret
TRM32_P:
        dw TRM32_1+1
        db 0
        dw TRM32_2+1
        db 2
        dw TRM32_3+1
        db 3
        dw TRM32_4+1
        db 4
        dw TRM32_5+1
        db 1
        dw TRM32_6+1
        db 2
        dw TRM32_7+1
        db 3
        dw TRM32_8+1
        db 4
        dw 0
TRM31:  mov l,e
TRM31_1:mvi h,0
        mov a,m
TRM31_2:ori 0
        mov m,a
        inr h
        mov a,m
TRM31_3:ori 0
        mov m,a
        inr h
        mov a,m
TRM31_4:ori 0
        mov m,a
TRM31_5:mvi h,0
        mov a,m
        xra b
        cma
TRM31_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
        cma
TRM31_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
        cma
TRM31_8:ani 0
        xra m
        mov m,a
        ret
TRM31_P:
        dw TRM31_1+1
        db 0
        dw TRM31_2+1
        db 2
        dw TRM31_3+1
        db 3
        dw TRM31_4+1
        db 4
        dw TRM31_5+1
        db 1
        dw TRM31_6+1
        db 2
        dw TRM31_7+1
        db 3
        dw TRM31_8+1
        db 4
        dw 0
TRM01:  mov l,e
TRM01_1:mvi h,0
        mov a,m
TRM01_2:ani 0
        mov m,a
        inr h
        mov a,m
TRM01_3:ani 0
        mov m,a
        inr h
        mov a,m
TRM01_4:ani 0
        mov m,a
TRM01_5:mvi h,0
        mov a,m
        xra b
        cma
TRM01_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
        cma
TRM01_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
        cma
TRM01_8:ani 0
        xra m
        mov m,a
        ret
TRM01_P:
        dw TRM01_1+1
        db 0
        dw TRM01_2+1
        db 5
        dw TRM01_3+1
        db 6
        dw TRM01_4+1
        db 7
        dw TRM01_5+1
        db 1
        dw TRM01_6+1
        db 2
        dw TRM01_7+1
        db 3
        dw TRM01_8+1
        db 4
        dw 0
TRM11:  mov l,e
TRM11_1:mvi h,0
        mov a,m
        xra b
        cma
TRM11_2:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
        cma
TRM11_3:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
        cma
TRM11_4:ani 0
        xra m
        mov m,a
TRM11_5:mvi h,0
        mov a,m
        xra b
        cma
TRM11_6:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra c
        cma
TRM11_7:ani 0
        xra m
        mov m,a
        inr h
        mov a,m
        xra d
        cma
TRM11_8:ani 0
        xra m
        mov m,a
        ret
TRM11_P:
        dw TRM11_1+1
        db 0
        dw TRM11_2+1
        db 2
        dw TRM11_3+1
        db 3
        dw TRM11_4+1
        db 4
        dw TRM11_5+1
        db 1
        dw TRM11_6+1
        db 2
        dw TRM11_7+1
        db 3
        dw TRM11_8+1
        db 4
        dw 0

; Хвосты стороны R, целыми байтами: индекс - режим1 * 4 + режим2; dw хвост, dw заплатки.
TABRN:
        dw TRN00, TRN00_P
        dw TRN01, TRN01_P
        dw TRN02, TRN02_P
        dw TRN00, TRN00_P
        dw TRN00, TRN00_P
        dw TRN11, TRN11_P
        dw TRN00, TRN00_P
        dw TRN00, TRN00_P
        dw TRN20, TRN20_P
        dw TRN00, TRN00_P
        dw TRN22, TRN22_P
        dw TRN00, TRN00_P
        dw TRN00, TRN00_P
        dw TRN31, TRN31_P
        dw TRN32, TRN32_P
        dw TRN00, TRN00_P
; Хвосты стороны R, через маску: индекс - режим1 * 4 + режим2; dw хвост, dw заплатки.
TABRM:
        dw TRM00, TRM00_P
        dw TRM01, TRM01_P
        dw TRM02, TRM02_P
        dw TRM00, TRM00_P
        dw TRM00, TRM00_P
        dw TRM11, TRM11_P
        dw TRM00, TRM00_P
        dw TRM00, TRM00_P
        dw TRM20, TRM20_P
        dw TRM00, TRM00_P
        dw TRM22, TRM22_P
        dw TRM00, TRM00_P
        dw TRM00, TRM00_P
        dw TRM31, TRM31_P
        dw TRM32, TRM32_P
        dw TRM00, TRM00_P

