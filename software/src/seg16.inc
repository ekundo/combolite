; Знаки 8x16 (шрифт IBM VGA, sw/fontvga.inc) в режиме 512: экран 64 колонки x 16 строк, 4 цвета.
; Общее для SETUP.COM; нужны от программы: dr, dc, dn, dat (как у seg TERM.COM: строка, колонка, число знаков,
; цвет {фон 3..2, буква 1..0}), HL - коды знаков, scroll, FONTV, переменные s16_* и теневой экран sh_c, sh_a, pd.
;
; УСТРОЙСТВО. Байт-колонка плоскости (32 штуки) - 16 точек экрана: левые точки пар - плоскости E000h (разряд 0
; цвета) и C000h (разряд 1), правые - A000h и 8000h; знак 8 точек = полбайта. Поэтому знаки рисуются парами:
; два знака - целый байт, читать старое не надо. Теневой экран (код и цвет каждой клетки) нужен, чтобы дорисовать
; соседа пары, если в куске только один знак, и чтобы не трогать видеопамять, если клетка не изменилась.
;
; ПАРА. Шрифт: страница FONTV/256 + 16 * сторона + строка, в странице код знака, четыре точки сторон в разрядах 7..4.
; Цикл по 16 строкам правится на пару: коды знаков, команды над разрядами цвета (AND 0 / XOR FF / AND FF / OR FF -
; "ничего", "наоборот", "как есть", "все единицы"), страницы плоскостей, страница конца.

; Кусок строки: dn знаков с (dr, dc), цвет dat, коды - с HL.
seg:    shld sg_src
        lda dn
        ora a
        rz
        sta sg_cnt
        lda dc
        sta sg_col
        call sg_row             ; HL = 64 * dr
        lda dc
        mov e,a
        mvi d,0
        dad d
        shld sg_idx
; Этап 1: кусок - в теневой экран, пары с изменениями - в pd.
sg1:    lhld sg_src
        mov b,m
        inx h
        shld sg_src
        lhld sg_idx
        xchg                    ; DE - клетка
        mvi c,0
        lxi h,sh_c
        dad d
        mov a,m
        cmp b
        mov m,b
        jz sg1a
        mvi c,1
sg1a:   lxi h,sh_a
        dad d
        lda dat
        cmp m
        mov m,a
        jz sg1b
        mvi c,1
sg1b:   mov a,c
        ora a
        jz sg1c
        lda sg_col
        ora a
        rar
        mov e,a
        mvi d,0
        lxi h,pd
        dad d
        mvi m,1
sg1c:   lhld sg_idx
        inx h
        shld sg_idx
        lda sg_col
        inr a
        sta sg_col
        lda sg_cnt
        dcr a
        sta sg_cnt
        jnz sg1
; Этап 2: пары от dc/2 до (dc + dn - 1)/2.
        lda dc
        ora a
        rar
        sta sg_p
        lda dc
        mov b,a
        lda dn
        add b
        dcr a
        ora a
        rar
        inr a                   ; за последней парой
        sta sg_pe
sg2:    lda sg_p
        mov e,a
        mvi d,0
        lxi h,pd
        dad d
        mov a,m
        ora a
        jz sg2n
        mvi m,0
        call dpair
sg2n:   lda sg_p
        inr a
        sta sg_p
        mov b,a
        lda sg_pe
        cmp b
        jnz sg2
        ret

; HL = 64 * dr.
sg_row: lda dr
        rrc
        rrc
        mov b,a
        ani 3Fh
        mov h,a
        mov a,b
        ani 0C0h
        mov l,a
        ret

; Пара sg_p строки dr: две клетки теневого экрана - на экран.
dpair:  call sg_row
        lda sg_p
        add a
        mov e,a
        mvi d,0
        dad d
        xchg                    ; DE - клетка A пары
        lxi h,sh_c
        dad d
        mov a,m
        sta dp_ca+1
        inx h
        mov a,m
        sta dp_cb+1
        lxi h,sh_a
        dad d
        mov a,m
        push h
        lxi h,dp_a1
        lxi d,dp_a2
        call cellops
        pop h
        inx h
        mov a,m
        lxi h,dp_b1
        lxi d,dp_b2
        call cellops
        lda dr                  ; E = scroll - 16 * dr
        add a
        add a
        add a
        add a
        mov b,a
        lda scroll
        sub b
        sta dp_y
        lda sg_p
        mov b,a                 ; B - байт-колонка
        adi 0E0h
        sta dp_p1+1
        mov a,b
        adi 0C0h
        sta dp_p2+1
        mvi a,FONTV/256+16
        sta dp_end+1
        mvi h,FONTV/256
        lda dp_y
        mov e,a
        push b
        call dp_ln
        pop b
        mov a,b
        adi 0A0h
        sta dp_p1+1
        mov a,b
        adi 80h
        sta dp_p2+1
        mvi a,FONTV/256+32
        sta dp_end+1
        mvi h,FONTV/256+16
        lda dp_y
        mov e,a
        jmp dp_ln

; A - цвет клетки, HL - место команды для разряда 0 цвета, DE - для разряда 1.
cellops:push d
        push h
        mov b,a
        ani 1                   ; буква, разряд 0
        add a
        mov c,a
        mov a,b
        rrc
        rrc
        ani 1                   ; фон, разряд 0
        ora c
        pop h
        call setop
        mov a,b
        ani 2                   ; буква, разряд 1
        mov c,a
        mov a,b
        rrc
        rrc
        rrc
        ani 1                   ; фон, разряд 1
        ora c
        pop h
; A - режим (буква << 1 | фон), HL - место: команда и операнд.
setop:  add a
        mov e,a
        mvi d,0
        xchg
        push d
        lxi d,dp_mop
        dad d
        pop d
        mov a,m
        stax d
        inx h
        inx d
        mov a,m
        stax d
        ret
dp_mop: db 0E6h, 00h            ; 0: ни буква, ни фон - ноль (ANI 0)
        db 0EEh, 0FFh           ; 1: только фон - наоборот (XRI FF)
        db 0E6h, 0FFh           ; 2: только буква - как есть (ANI FF)
        db 0F6h, 0FFh           ; 3: оба - единицы (ORI FF)

; Цикл по строкам знака: H - страница шрифта, E - строка экрана; правки - dpair.
dp_ln:
dp_ca:  mvi l,0
        mov b,m                 ; точки знака A, старший полубайт
dp_cb:  mvi l,0
        mov a,m
        rrc
        rrc
        rrc
        rrc
        mov c,a                 ; знак B - в младшем
        mov a,b
dp_a1:  ani 0FFh
        ani 0F0h
        mov l,a
        mov a,c
dp_b1:  ani 0FFh
        ani 0Fh
        ora l
dp_p1:  mvi d,0
        stax d
        mov a,b
dp_a2:  ani 0FFh
        ani 0F0h
        mov l,a
        mov a,c
dp_b2:  ani 0FFh
        ani 0Fh
        ora l
dp_p2:  mvi d,0
        stax d
        inr h
        dcr e
        mov a,h
dp_end: cpi 0
        jnz dp_ln
        ret

; Теневой экран и pd - в ноль, как и сама видеопамять после hwinit.
s16clr: lxi h,sh_c
        lxi b,2048+32
        xra a
s16c1:  mov m,a
        inx h
        dcx b
        mov d,a
        mov a,b
        ora c
        mov a,d
        jnz s16c1
        ret

fillb:  mov m,a
        inx h
        dcr b
        jnz fillb
        ret

; blit.inc (в SETUP мертвый: bb_on всегда 0) ждет rowy от text.inc.
rowy:   ret

; ---------------------------------------------------------------- блиттер (VGA)
; Цепочка знаков для блиттера, как bbwput1 (blit.inc): A - строка, C - колонка, B - сколько, D - цвет, HL - коды.
; Знаки - из атласа r = 0 (RES при bbstart): колонка атласа - 16 точек, знак code в (code & 31) колонке,
; верхняя строка 127 - 16 * (code >> 5); заливается PUTR (формат 3: четыре плана, 64 байта) при первом показе.
; Потом одна команда TEXT: r, x (точки), y, ширина 8, шаг 8, высота 16, цвета, флаги, число знаков, коды.
bb16put:
        shld bb16_s
        mov e,a
        mov a,b
        ora a
        rz
        sta bb16_k
        mov a,c
        sta bb16_c
        mov a,d
        sta bb16_a
        mov a,e
        sta bb16_r
        mvi a,1
        sta bb_dirty
        lhld bb16_s
        lda bb16_k
        mov b,a
b16a:   mov a,m
        inx h
        push h
        push b
        call b16have
        pop b
        pop h
        dcr b
        jnz b16a
        mvi a,08h               ; TEXT
        call bbp
        xra a                   ; атлас 0
        call bbp
        lda bb16_c              ; x = 8 * колонка, с 256 - флаг X_HI
        mov l,a
        mvi h,0
        dad h
        dad h
        dad h
        mvi b,0
        mov a,h
        ora a
        jz b16x
        mvi b,80h
b16x:   mov a,l
        call bbp
        lda bb16_r              ; y = scroll - 16 * строка
        add a
        add a
        add a
        add a
        mov c,a
        lda scroll
        sub c
        call bbp
        mvi a,8
        call bbp
        mvi a,8
        call bbp
        mvi a,16
        call bbp
        lda bb16_a
        call bbcol
        lda bb16_a
        rrc
        rrc
        call bbcol
        mov a,b
        call bbp
        lda bb16_k
        call bbp
        lhld bb16_s
        lda bb16_k
        mov b,a
b16t:   mov a,m
        inx h
        call bbp
        dcr b
        jnz b16t
        ret

; Знак A - в атлас, если его там ещё нет.
b16have:mov c,a
        ani 7
        mov b,a
        mov a,c
        rrc
        rrc
        rrc
        ani 1Fh
        mov e,a
        mvi d,0
        lxi h,bb_have
        dad d
        mvi d,1                 ; D = 1 << (код & 7)
        inr b
b16m:   dcr b
        jz b16m2
        mov a,d
        add a
        mov d,a
        jmp b16m
b16m2:  mov a,m
        ana d
        rnz                     ; уже есть
        mov a,m
        ora d
        mov m,a
        mvi a,12h               ; PUTR: r 0, формат 3, 1 колонка, 16 строк, x, y, 64 байта
        call bbp
        xra a
        call bbp
        mvi a,3
        call bbp
        mvi a,1
        call bbp
        mvi a,16
        call bbp
        mov a,c                 ; x в парах = (code & 31) * 8
        ani 1Fh
        add a
        add a
        add a
        call bbp
        mov a,c                 ; y = 127 - 16 * (code >> 5)
        ani 0E0h
        rrc
        xri 7Fh
        call bbp
        mvi a,64
        call bbp
        xra a
        call bbp
        mov l,c                 ; планы 8000h, A000h - правые точки, C000h, E000h - левые
        mvi e,4
b16p:   mvi h,FONTV/256+16
        mov a,e
        cpi 3
        jnc b16q
        mvi h,FONTV/256
b16q:   mvi b,16
b16l:   mov a,m
        call bbp
        inr h
        dcr b
        jnz b16l
        dcr e
        jnz b16p
        ret
