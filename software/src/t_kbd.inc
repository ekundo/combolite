; Проверка (ручная): клавиатура. Карта клавиш 8 строк x 8: нажатая хоть раз показана своим именем, ненажатая -
; точкой, нажатая сейчас - со звездочкой. Ниже СС, УС, РУС (порт C: разряды 5, 6, 7). Строки карты - столбцы
; опроса ВВ55 (порт A 03h выбирает столбец нулем, порт B 02h читает, активны нулем), см. sw/keys.inc.
; Сначала ждет, пока все клавиши отпущены (до ~3 с): иначе сбой "залипла", L = 1.
; АР2 заканчивает. ОК - не залипла; что не нажималось, видно на карте.

kc:     ds 8                    ; сейчас нажато (1 - да)
ks:     ds 8                    ; нажималось
kpc:    ds 8                    ; что нарисовано: нажато
kps:    ds 8                    ; что нарисовано: нажималось
kcc:    ds 1
ksc:    ds 1
kpcc:   ds 1
kpsc:   ds 1
kstk:   ds 1
kr:     ds 1
kdd:    ds 1
kbit:   ds 1
kseen:  ds 1
kcur:   ds 1

; Опрос: kc[0..7] = нажатые (1), kcc = СС, УС, РУС в разрядах 5..7 (1 - нажата).
kb_scan: mvi a,8Ah
        out VV_CTL
        lxi h,kc
        mvi b,0FEh
        mvi c,8
kbs1:   mov a,b
        out VV_A
        in VV_B
        cma
        mov m,a
        inx h
        mov a,b
        rlc
        mov b,a
        dcr c
        jnz kbs1
        in VV_C
        cma
        ani 0E0h
        sta kcc
        mvi a,88h
        out VV_CTL
        lda sv
        out VV_A
        mvi a,VMODE
        out VV_B
        ret

; Все ли отпущены. Z - да.
kb_idle: lxi h,kc
        mvi b,8
        xra a
kbi1:   ora m
        inx h
        dcr b
        jnz kbi1
        mov b,a
        lda kcc
        ora b
        ret

; Клетка карты: kr - строка, kdd - разряд, kseen и kcur - 0/1.
kb_cell: lda kr
        adi 2
        sta crow
        lda kdd
        mov b,a
        add a
        add a
        add b
        inr a
        sta ccol
        lda kseen
        ora a
        lxi h,kb_dot
        jz kbc1
        lda kr
        add a
        add a
        add a
        mov b,a
        lda kdd
        add b
        mov l,a
        mvi h,0
        dad h
        dad h
        lxi d,kbnames
        dad d
kbc1:   call puts
        lda kcur
        ora a
        mvi a,' '
        jz kbc2
        mvi a,'*'
kbc2:   jmp putc
kb_dot: db ' ','.',' ',0

; Клетка модификатора: kdd - 0..2 (СС, УС, РУС), kseen, kcur.
kb_mcell: mvi a,11
        sta crow
        lda kdd
        mov b,a
        add a
        add a
        add b
        inr a
        sta ccol
        lda kseen
        ora a
        lxi h,kb_dot
        jz kbm1
        lda kdd
        mov l,a
        mvi h,0
        dad h
        dad h
        lxi d,kbmods
        dad d
kbm1:   call puts
        lda kcur
        ora a
        mvi a,' '
        jz kbm2
        mvi a,'*'
kbm2:   jmp putc
kbmods: db 145, 145, 32, 0, 147, 145, 32, 0, 144, 147, 145, 0

; Обновить на экране то, что изменилось.
kb_upd: xra a
        sta kr
kbu1:   lda kr
        mov e,a
        mvi d,0
        lxi h,kc
        dad d
        mov b,m                 ; B - нажато сейчас
        lxi h,ks
        dad d
        mov c,m                 ; C - нажималось
        lxi h,kpc
        dad d
        mov a,m
        xra b
        mov d,a                 ; D - различия по "сейчас"
        lda kr
        mov e,a
        push d
        mvi d,0
        lxi h,kps
        dad d
        mov a,m
        xra c
        pop d
        ora d
        jz kbu9                 ; в строке нет изменений
        mov d,a                 ; D - где различия
        mov a,b                 ; запомнить нарисованное
        push d
        lda kr
        mov e,a
        mvi d,0
        lxi h,kpc
        dad d
        mov m,b
        lxi h,kps
        dad d
        lxi h,kps
        dad d
        mov m,c
        pop d
        xra a
        sta kdd
        mvi a,1
        sta kbit
kbu2:   lda kbit
        ana d
        jz kbu3
        push b
        push d
        mov a,c
        mov b,a
        lda kbit
        ana b
        mvi a,0
        jz kbu4
        mvi a,1
kbu4:   sta kseen
        pop d
        pop b
        push b
        push d
        mov a,b
        mov c,a
        lda kbit
        ana c
        mvi a,0
        jz kbu5
        mvi a,1
kbu5:   sta kcur
        call kb_cell
        pop d
        pop b
kbu3:   lda kbit
        add a
        sta kbit
        lda kdd
        inr a
        sta kdd
        cpi 8
        jnz kbu2
kbu9:   lda kr
        inr a
        sta kr
        cpi 8
        jnz kbu1
        ret

t_kbd:  xra a
        sta kstk
        sta ksc
        sta kpcc
        mvi a,0FFh              ; нарисовать модификаторы с нуля
        sta kpsc
        xra a
        lxi h,ks
        lxi d,kpc
        mvi b,8
kbz:    mvi m,0
        inx h
        xra a
        stax d
        inx d
        dcr b
        jnz kbz
        lxi h,kps               ; "нарисовано нажималось": все единицы, чтобы первый проход нарисовал всю карту
        mvi b,8
kbz2:   mvi m,0FFh
        inx h
        dcr b
        jnz kbz2
        call blank
        xra a
        sta ccol
        sta crow
        lxi h,t_ktitle
        call puts
        mvi a,13
        mvi b,0
        call at
        lxi h,t_khelp
        call puts
        lxi b,180               ; ждать отпускания: ~3 с
kbw:    push b
        ei
        hlt
        call kb_scan
        call kb_idle
        pop b
        jz kbw0
        dcx b
        mov a,b
        ora c
        jnz kbw
        mvi a,1                 ; залипла
        sta kstk
kbw0:
kbl:    ei
        hlt
        call kb_scan
        lxi h,kc                ; накопить
        lxi d,ks
        mvi b,8
kba:    ldax d
        ora m
        stax d
        inx h
        inx d
        dcr b
        jnz kba
        lda kcc
        mov b,a
        lda ksc
        ora b
        sta ksc
        call kb_upd
        call kb_umod
        lda kc+1                ; АР2 - столбец 1, разряд 2
        ani 4
        jz kbl
        call blank
        lda kstk
        ora a
        mvi a,R_OK
        rz
        mvi h,0
        mvi l,1
        mvi a,R_BAD
        ret

; СС, УС, РУС: разряды 5, 6, 7 из kcc/ksc.
kb_umod: lda kcc
        mov b,a
        lda kpcc
        xra b
        mov c,a
        lda ksc
        mov d,a
        lda kpsc
        xra d
        ora c
        rz
        lda kcc
        sta kpcc
        lda ksc
        sta kpsc
        xra a
        sta kdd
        mvi a,20h
        sta kbit
kum1:   lda ksc
        mov b,a
        lda kbit
        ana b
        mvi a,0
        jz kum2
        mvi a,1
kum2:   sta kseen
        lda kcc
        mov b,a
        lda kbit
        ana b
        mvi a,0
        jz kum3
        mvi a,1
kum3:   sta kcur
        call kb_mcell
        lda kbit
        add a
        sta kbit
        lda kdd
        inr a
        sta kdd
        cpi 3
        jnz kum1
        ret
        .include t_kbnames.inc
