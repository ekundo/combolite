; Кадровая часть машины: копирование, очистка стеком, обработчик кадра RST 7
; (isr), опрос клавиатуры (kbscan), палитра (setpal, mkpal). Выделена из
; machine.inc, чтобы SETUP.COM (программа настройки без ОС, sw/setup.asm) брала
; её отдельно от захвата и возврата ОС. Нужны от программы: pal16, paldirty,
; scroll, frames, kbmat/kbisr/kblat, kbmod, rus, cs_top, cs_sp.

; HL -> DE, B байт.
copyb:  mov a,m
        stax d
        inx h
        inx d
        dcr b
        jnz copyb
        ret

; HL -> DE, BC байт.
copyw:  mov a,m
        stax d
        inx h
        inx d
        dcx b
        mov a,b
        ora c
        jnz copyw
        ret

; Нули стеком вниз от HL, BC слов. Прерывания должны быть запрещены.
clrstk: shld cs_top
        lxi h,0
        dad sp
        shld cs_sp
        lhld cs_top
        sphl
        lxi h,0
cs2:    push h
        dcx b
        mov a,b
        ora c
        jnz cs2
        lhld cs_sp
        sphl
        ret

; ---------------------------------------------------------------- кадр
; RST 7, раз в кадр. Как у МикроДОС: сначала режим и прокрутка (счётчик строк
; берёт порт A в начале кадра), потом палитра, если менялась, потом опрос
; клавиатуры и снова прокрутка в порт A.
;
; Быстрый кадр (isrq <> 0, ставит прокрутка под лучом, text.inc): только
; прокрутка в порт A и счёт кадров, ~200 тактов вместо ~3000. Прокрутке сразу
; после прерывания нужен каждый такт: строку памяти, которая станет верхней,
; надо стереть раньше, чем до неё дойдёт луч (40 строк растра). Клавиатуру она
; опросит сама (kbscan), когда допишет, а палитра (paldirty) подождёт кадр.
isr:    push psw
        lda isrq
        ora a
        jnz isrf
        push b
        push d
        push h
        mvi a,88h
        out VV_CTL
        lda scroll
        out VV_A
        mvi a,MODE512
        out VV_B
        lda paldirty
        ora a
        jz isr1
        xra a
        sta paldirty
        call setpal
isr1:   call kbscan
        lxi h,frames
        inr m
        pop h
        pop d
        pop b
        pop psw
        ei
        ret
isrf:   xra a
        sta isrq
        lda scroll
        out VV_A
        push h
        lxi h,frames
        inr m
        pop h
        pop psw
        ei
        ret
isrq:   db 0

; Опрос клавиатуры: матрица — в kbmat, новые нажатия — в защёлку. Порт A
; на это время — строки клавиатуры, в конце — снова прокрутка. Прерывания
; запрещены; не на строке 40 растра от кадра (там порт A уходит в счётчик).
kbscan: mvi a,8Ah               ; порт B на ввод: строки клавиатуры
        out VV_CTL
        lxi h,kbmat
        mvi c,0FEh
        mvi b,8
isr2:   mov a,c
        out VV_A
        in VV_B
        cma
        mov m,a
        inx h
        mov a,c
        rlc
        mov c,a
        dcr b
        jnz isr2
        in VV_C                 ; СС, УС, РУС/ЛАТ — разряды 5, 6, 7, нулём
        cma
        ani 0E0h
        mov m,a
        lxi h,kbmat             ; новые нажатия — в защёлку: главный цикл, занятый
        mvi b,9                 ; рисованием, иначе пропустил бы короткое нажатие
isr4:   mov c,m
        push h
        lxi d,9
        dad d                   ; kbisr: что было в прошлом кадре
        mov a,m
        cma
        ana c
        mov m,c
        dad d                   ; kblat: новые с прошлого опроса keys
        ora m
        mov m,a
        pop h
        inx h
        dcr b
        jnz isr4
        lxi h,kblat             ; есть необработанные нажатия — запомнить и СС/УС:
        mvi b,8                 ; к разбору их могут уже отпустить
        xra a
isr5:   ora m
        inx h
        dcr b
        jnz isr5
        ora a
        jz isr6
        lda kbmat+8
        ani 60h
        lxi h,kbmod
        ora m
        mov m,a
isr6:
        mvi a,88h
        out VV_CTL
        lda scroll
        out VV_A
        mvi a,MODE512
        out VV_B
        lda rus                 ; индикатор РУС/ЛАТ — PC3
        ora a
        mvi a,06h
        jz isr3
        mvi a,07h
isr3:   out VV_CTL
        ret

; 16 ячеек палитры из pal16. Порт B на выводе.
setpal: lxi h,pal16
        mvi b,0
sp1:    mov a,b
        ori MODE512
        out VV_B
        mov a,m
        out PALPORT
        xthl                    ; выдержка: ячейка пишется по ходу луча
        xthl
        inx h
        inr b
        mov a,b
        cpi 16
        jnz sp1
        mvi a,MODE512
        out VV_B
        ret

; 4 цвета терминала по HL -> 16 ячеек: левая точка берёт ячейки 0..3,
; правая — 0, 4, 8, 12, поэтому ячейка i — цвет (i or i/4) and 3. Ставит
; обработчик кадра.
mkpal:  shld mp_src
        lxi h,pal16
        mvi b,0
mp1:    mov a,b
        rrc
        rrc
        ora b
        ani 3
        mov e,a
        mvi d,0
        push h
        lhld mp_src
        dad d
        mov a,m
        pop h
        mov m,a
        inx h
        inr b
        mov a,b
        cpi 16
        jnz mp1
        mvi a,1
        sta paldirty
        ret

