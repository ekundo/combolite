; Проверка: квазидиск, порт 10h или 11h (256 КБ в четырех банках по 64 КБ).
;
; Устройство (hdl/kvaz_sram.v). Регистр порта: [1:0] банк окон, [3:2] банк стека, [4] подмена
; стека, [5] окно A000-DFFF, [6] окно 8000-9FFF, [7] окно E000-FFFF. Стековые обращения
; (PUSH, POP, CALL, RET) при [4] идут в банк [3:2] по адресу SP, все 64 КБ; окна - только 8000-FFFF
; того же банка (банк [1:0]).
;
; Что проверяется. Наличие (иначе стековая запись залила бы ОЗУ с самой программой). Потом:
;  1. стековая запись во все четыре банка, у каждого свой ключ;
;  2. стековое чтение всех банков: ловит наложение банков и залипшие разряды;
;  3. чтение окнами 8000-FFFF всех банков: окна и стек видят одни ячейки;
;  4. запись окнами с другим ключом и чтение окнами.
; Байт по адресу A: (A мл.) XOR (A ст.) XOR ключ банка. Сбой: HL - адрес.
; Стековые циклы - без CALL и RET (стек в это время в квазидиске), прерывания запрещены.
; Операнды OUT правятся при запуске: порт 10h или 11h.

kd_dk:  ds 1
kd_sp:  ds 2
kd_b:   ds 1
kd_key: ds 1

t_kd10: mvi a,KVAZ1
        mvi b,0
        jmp kd_go
t_kd11: mvi a,KVAZ2
        mvi b,1Dh
kd_go:  sta kdr+1
        sta kdo1+1
        sta kdo2+1
        sta kdo3+1
        sta kdo4+1
        sta kdo5+1
        mov a,b
        sta kd_dk
        lxi h,0                 ; стек запомнить: в циклах он живет в квазидиске
        dad sp
        shld kd_sp
; наличие: окно 8000-9FFF, банк 0. Запись через открытое окно не должна менять ОЗУ.
        lxi h,8000h
        mvi m,55h
        mvi a,40h
        call kdr
        mvi m,0AAh
        xra a
        call kdr
        mov a,m
        cpi 55h
        jz kd_pr
        mvi a,R_NO
        lxi h,0
        ret
kd_pr:  xra a                   ; 1. стековая запись
        sta kd_b
        sta kd_x
kd_1:   call kd_k
        mov c,a
        lda kd_b
        add a
        add a
        ori 10h
        mov b,a
kdo1:   out 10h                 ; подмена стека
        lxi sp,0
        lxi h,0FFFEh
kd_w1:  mov a,l
        xra h
        xra c
        mov e,a
        xri 1
        mov d,a
        push d
        mov a,h
        ora l
        jz kd_w2
        dcx h
        dcx h
        jmp kd_w1
kd_w2:  xra a
kdo2:   out 10h
        lhld kd_sp
        sphl
        lda kd_b
        inr a
        sta kd_b
        cpi 4
        jnz kd_1
        xra a                   ; 2. стековое чтение
        sta kd_b
kd_2:   call kd_k
        mov c,a
        lda kd_b
        add a
        add a
        ori 10h
kdo3:   out 10h
        lxi sp,0
        lxi h,0
kd_r1:  pop d
        mov a,l
        xra h
        xra c
        cmp e
        jnz kd_rb
        xri 1
        cmp d
        jnz kd_rb
        inx h
        inx h
        mov a,h
        ora l
        jnz kd_r1
        xra a
kdo4:   out 10h
        lhld kd_sp
        sphl
        lda kd_b
        inr a
        sta kd_b
        cpi 4
        jnz kd_2
        jmp kd_win
kd_rb:  xra a                   ; сбой чтения: стек вернуть, HL - адрес
kdo5:   out 10h
        xchg
        lhld kd_sp
        sphl
        xchg
        mvi a,R_BAD
        ret

; 3, 4. Окна. Банк kd_b, ключ из kd_k (xor mask в kd_x).
kd_win: xra a
        sta kd_x
        sta kd_b
        call kd_wvall           ; 3
        jc kd_bad
        mvi a,5Ah
        sta kd_x
        xra a
        sta kd_b
kd_w4:  call kd_k
        mov c,a
        lda kd_b
        ori 0E0h
        call kdr
        lxi h,8000h
kd_ww:  mov a,l
        xra h
        xra c
        mov m,a
        inx h
        mov a,h
        ora l
        jnz kd_ww
        xra a
        call kdr
        lda kd_b
        inr a
        sta kd_b
        cpi 4
        jnz kd_w4
        xra a
        sta kd_b
        call kd_wvall           ; 4
        jc kd_bad
        mvi a,R_OK
        lxi h,0
        ret
kd_bad: mvi a,R_BAD
        ret

; Чтение окнами всех банков с маской kd_x. Выход: CF - сбой, HL - адрес.
kd_wvall:
        xra a
        sta kd_b
kd_v1:  call kd_k
        mov c,a
        lda kd_b
        ori 0E0h
        call kdr
        lxi h,8000h
kd_vv:  mov a,l
        xra h
        xra c
        cmp m
        jnz kd_vbad
        inx h
        mov a,h
        ora l
        jnz kd_vv
        xra a
        call kdr
        lda kd_b
        inr a
        sta kd_b
        cpi 4
        jnz kd_v1
        xra a
        ret
kd_vbad: push h
        xra a
        call kdr
        pop h
        stc
        ret

; Ключ банка kd_b: таблица + номер диска, xor kd_x.
kd_hb:  ds 1
kd_k:   push psw                ; пульс: бордюр мигает при каждом шаге, видно, что тест идет
        lda kd_hb
        xri 1
        sta kd_hb
        ori VMODE
        out VV_B
        pop psw
        lda kd_b
        mov e,a
        mvi d,0
        lxi h,kd_kt
        dad d
        lda kd_dk
        add m
        lxi h,kd_x
        xra m
        ret
kd_kt:  db 5Ch,93h,0CAh,01h
kd_x:   ds 1

kdr:    out 10h
        ret
