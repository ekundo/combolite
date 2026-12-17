; Рисование знаков группами по восемь (seg), курсор. Прокрутка — text.inc. Общее
; у TERM.COM и IRC.COM. Сам развёрнутый код — sw/draw.inc (все цвета) или
; sw/drawirc.inc (только свои), программа включает его рядом.

; ---------------------------------------------------------------- знаки
; Кусок строки: dn знаков с (dr, dc), цвет dat {фон 3..2, буква 1..0}, коды
; знаков — с HL. Восемь знаков подряд — 24 позиции, ровно три байта
; плоскости: кусок рисуется группами по восемь. Строка группы собирается в
; регистрах и пишется сразу в обе плоскости стороны (sw/draw.inc, его делает
; tools/mkdraw.py, там же устройство). Неполная группа (край куска) считает
; только свои позиции и пишет через маску, остальные знаки группы остаются
; как были; группа из одних пустых знаков только заливается фоном. Хвосты
; записи выбираются на кусок по режимам разрядов цвета, заплатки (адреса
; плоскостей, маски, коды знаков, вход и выход) — на группу.
seg:    shld sg_src
        lda dat                 ; режим разряда 0: (буква0 << 1) | фон0
        ani 1
        add a
        mov c,a
        lda dat
        rrc
        rrc
        ani 1
        ora c
        add a
        add a
        mov b,a
        lda dat                 ; разряда 1: (буква1 << 1) | фон1
        ani 2
        mov c,a
        lda dat
        rrc
        rrc
        rrc
        ani 1
        ora c
        add b                   ; хвост: режим0 * 4 + режим1, по 4 байта
        add a
        add a
        mov e,a
        mvi d,0
        lxi h,TABLN
        dad d
        lxi b,sg_tln
        call tsel
        lxi h,TABLM
        dad d
        lxi b,sg_tlm
        call tsel
        lxi h,TABRN
        dad d
        lxi b,sg_trn
        call tsel
        lxi h,TABRM
        dad d
        lxi b,sg_trm
        call tsel
        lda dr                  ; y0 = scroll - TOPGAP - 10r
        add a
        mov b,a
        add a
        add a
        add b
        mov b,a
        lda scroll
        .if TOPGAP
        sui TOPGAP
        .endif
        sub b
        sta sg_y
sg_lp:  lda dn
        ora a
        rz
        lda dc                  ; позиция в группе j и сколько знаков c
        ani 7
        sta sg_j
        mov b,a
        mvi a,8
        sub b
        mov c,a
        lda dn
        cmp c
        jc sg1
        mov a,c
sg1:    sta sg_c
        add b
        sta sg_e                ; e = j + c
        mov c,a                 ; маска группы: MSTART[j] and MEND[e]
        add a
        add c
        mov e,a
        mvi d,0
        lxi h,MEND
        dad d
        xchg
        mov a,b
        add a
        add b
        mov c,a
        mvi b,0
        lxi h,MSTART
        dad b
        lxi b,sg_k
        ldax d
        ana m
        stax b
        inx h
        inx d
        inx b
        ldax d
        ana m
        stax b
        inx h
        inx d
        inx b
        ldax d
        ana m
        stax b
        lda dc                  ; bx = 1 + 3 * (dc / 8)
        rrc
        rrc
        rrc
        ani 1Fh
        mov b,a
        add a
        add b
        inr a
        sta sg_bx
        lda sg_j                ; коды знаков -> в MVI L обеих сторон
        add a
        mov e,a
        mvi d,0
        lxi h,PCHT
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        shld pcall+1
        lhld sg_src
        lda sg_c
        mov c,a
        mvi b,1
        mvi d,BLANKT/256
pcall:  call 0
        shld sg_src
        mov a,b
        sta sg_bl
        lda sg_c                ; хвосты: целая группа — целыми байтами
        cpi 8
        lxi h,sg_tln
        lxi d,sg_trn
        jz sg2
        lxi h,sg_tlm
        lxi d,sg_trm
sg2:    push d
        mov a,m                 ; сторона L: хвост -> в конец расчёта
        sta CL_E8+1
        inx h
        mov a,m
        sta CL_E8+2
        inx h
        mov a,m
        inx h
        mov h,m
        mov l,a
        lda sg_bx
        mov c,a
        adi 0E0h
        mov b,a
        mov a,c
        adi 0C0h
        mov c,a
        call tpatch
        pop h                   ; сторона R
        mov a,m
        sta CR_E8+1
        inx h
        mov a,m
        sta CR_E8+2
        inx h
        mov a,m
        inx h
        mov h,m
        mov l,a
        lda sg_bx
        mov c,a
        adi 0A0h
        mov b,a
        mov a,c
        adi 80h
        mov c,a
        call tpatch
        lda sg_bl               ; вход
        ora a
        jz sg3
        lxi h,CL_BL             ; одни пустые: только фон
        shld CL_T+1
        lxi h,CR_BL
        shld CR_T+1
        jmp sg5
sg3:    lda sg_j
        ora a
        jnz sg4
        lxi h,CL_E0             ; с позиции 0: B, C, D задаёт сам расчёт
        shld CL_T+1
        lxi h,CR_E0
        shld CR_T+1
        jmp sg5
sg4:    add a                   ; с позиции j: через обнуление
        mov e,a
        mvi d,0
        lxi h,ENTL
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        shld CL_ZJ+1
        lxi h,ENTR
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        shld CR_ZJ+1
        lxi h,CL_Z
        shld CL_T+1
        lxi h,CR_Z
        shld CR_T+1
sg5:    lda sg_e                ; выход: e < 8 — JMP хвост на месте C?_E<e>
        cpi 8
        jnc sg6
        add a
        mov e,a
        mvi d,0
        lxi h,ENTL
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        shld sg_xl
        mvi m,0C3h
        inx h
        lda CL_E8+1
        mov m,a
        inx h
        lda CL_E8+2
        mov m,a
        lxi h,ENTR
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        shld sg_xr
        mvi m,0C3h
        inx h
        lda CR_E8+1
        mov m,a
        inx h
        lda CR_E8+2
        mov m,a
sg6:    lda sg_y
        mov e,a
        call DRAW
        lda sg_e                ; выход снять: MVI L,... / MOV A,M
        cpi 8
        jnc sg7
        lhld sg_xl
        mvi m,2Eh
        inx h
        inx h
        mvi m,7Eh
        lhld sg_xr
        mvi m,2Eh
        inx h
        inx h
        mvi m,7Eh
sg7:    lda sg_c                ; следующая группа
        mov b,a
        lda dc
        add b
        sta dc
        lda dn
        sub b
        sta dn
        jmp sg_lp

; 4 байта (HL) -> (BC).
tsel:   mov a,m
        stax b
        inx h
        inx b
        mov a,m
        stax b
        inx h
        inx b
        mov a,m
        stax b
        inx h
        inx b
        mov a,m
        stax b
        ret

; Заплатки хвоста по списку HL (tools/mkdraw.py): B — адрес плоскости 1,
; C — плоскости 2 (страница: база + bx), маски — sg_k.
tpatch: mov e,m
        inx h
        mov d,m
        inx h
        mov a,d
        ora e
        rz
        mov a,m
        inx h
        push h
        cpi 2
        jnc tp1
        ora a
        mov a,b
        jz tp9
        mov a,c
        jmp tp9
tp1:    lxi h,sg_k-2
        cpi 5
        jnc tp2
        add l
        mov l,a
        mvi a,0
        adc h
        mov h,a
        mov a,m
        jmp tp9
tp2:    sui 3
        add l
        mov l,a
        mvi a,0
        adc h
        mov h,a
        mov a,m
        cma
tp9:    stax d
        pop h
        jmp tpatch


; Маска группы — MSTART[j] and MEND[e]: позиции с j-й и до e-й (не включая).
MSTART: db 0FFh, 0FFh, 0FFh,  1Fh, 0FFh, 0FFh,  03h, 0FFh, 0FFh,  00h, 7Fh, 0FFh
        db 00h, 0Fh, 0FFh,    00h, 01h, 0FFh,   00h, 00h, 3Fh,    00h, 00h, 07h
MEND:   db 00h, 00h, 00h,     0E0h, 00h, 00h,   0FCh, 00h, 00h,   0FFh, 80h, 00h
        db 0FFh, 0F0h, 00h,   0FFh, 0FEh, 00h,  0FFh, 0FFh, 0C0h, 0FFh, 0FFh, 0F8h
        db 0FFh, 0FFh, 0FFh

; Геометрия ячейки (dr, dc) для курсора: HL = (80h+bx, y0), маски cm1 (байт
; bx), cm2 (bx+1) и cross (знак переходит в bx+1).
geom:   lda dc                  ; p = 8 + 3c
        mov b,a
        add a
        add b
        adi 8
        mov b,a
        ani 7
        mov c,a                 ; s
        mov a,b
        rrc
        rrc
        rrc
        ani 1Fh
        adi 80h
        mov h,a                 ; H = 80h + bx
        lda dr                  ; y0 = scroll - TOPGAP - 10r
        add a
        mov b,a
        add a
        add a
        add b
        mov b,a
        lda scroll
        .if TOPGAP
        sui TOPGAP
        .endif
        sub b
        mov l,a
        push h
        mov a,c                 ; s -> маска, маска, перенос
        add a
        add a
        mov e,a
        mvi d,0
        lxi h,stab
        dad d
        mov a,m
        sta cm1
        inx h
        mov a,m
        sta cm2
        inx h
        mov a,m
        sta cross
        pop h
        ret

; На s = 0..7: маска в байте bx, маска в bx+1, знак переходит в bx+1.
stab:   db 0E0h, 0, 0, 0
        db 70h, 0, 0, 0
        db 38h, 0, 0, 0
        db 1Ch, 0, 0, 0
        db 0Eh, 0, 0, 0
        db 07h, 0, 0, 0
        db 03h, 80h, 1, 0
        db 01h, 0C0h, 1, 0

; ---------------------------------------------------------------- курсор
; Нижняя строка ячейки курсора, младшие разряды обеих точек (A000h, E000h)
; — наоборот. Дважды — как не было.
curxor: lda cur_r
        cpi 25
        rnc
        sta dr
        lda cur_c
        cpi 80
        rnc
        sta dc
        call geom
        mov a,l
        sui 9
        mov l,a
        lda cm1
        mov b,a
        lda cm2
        mov c,a
        mov a,h
        adi 20h                 ; A000h
        mov h,a
        call cx1
        mov a,h
        adi 40h                 ; E000h
        mov h,a
cx1:    mov a,m
        xra b
        mov m,a
        lda cross
        ora a
        rz
        inr h
        mov a,m
        xra c
        mov m,a
        dcr h
        ret
