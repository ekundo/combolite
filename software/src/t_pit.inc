; Проверка: ВИ53 (КР580ВИ53, порты 08h-0Bh), три счетчика по очереди. Адрес у «Вектора»
; инвертирован: 08h - управляющее слово, 0Bh - счетчик 0, 0Ah - счетчик 1, 09h - счетчик 2.
;
; Счетчики считают от 1,5 МГц (половина такта машины 3 МГц), затворы на единице.
;  1. Режим 0, двоичный, счет 1234h записан двумя байтами (младший, старший), защелка:
;     прочитанное в 11B4h..1234h (собралось из двух байтов, счет пошел).
;  2. Через 100 циклов DCR/JNZ (2008 тактов, 1004 отсчета) значение упало на 900..1300:
;     частота верная.
;  3. Режим 2, счет 40h: шесть чтений подряд всегда в 1..40h и не все равны (перезагрузка
;     работает, счет идет).
; Сбой: H - номер счетчика, L - причина: 1 - первое чтение вне диапазона, 2 - скорость, 3 - режим 2
; вне 1..40h, 4 - режим 2 стоит на месте.

pt_n:   ds 1
pt_sc:  ds 1
pt_c1:  ds 2
pt_p:   ds 1

t_pit:  xra a
        sta pt_n
pt_1:   lda pt_n
        cma
        adi 0Ch                 ; 0Bh - n
        sta pt_o1+1
        sta pt_o2+1
        sta pt_i1+1
        sta pt_i2+1
        sta pt_o3+1
        sta pt_o4+1
        lda pt_n
        rrc
        rrc
        sta pt_sc               ; номер счетчика в разрядах 7-6
        ori 30h
        out 08h                 ; режим 0, два байта
        mvi a,34h
pt_o1:  out 08h
        mvi a,12h
pt_o2:  out 08h
        call pt_get
        xchg
        shld pt_c1
        lxi b,0EE4Ch            ; -11B4h
        dad b
        jnc pt_e1
        lhld pt_c1
        lxi b,0EDCBh            ; -1235h
        dad b
        jc pt_e1
        mvi b,100
pt_d:   dcr b
        jnz pt_d
        call pt_get
        lhld pt_c1              ; DE - второе чтение
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a                 ; HL = первое - второе
        push h
        lxi b,0FC7Ch            ; -900
        dad b
        pop h
        jnc pt_e2
        lxi b,0FAEBh            ; -1301
        dad b
        jc pt_e2
        lda pt_sc               ; режим 2, два байта, счет 40h
        ori 34h
        out 08h
        mvi a,40h
pt_o3:  out 08h
        xra a
pt_o4:  out 08h
        mvi b,6
        mvi c,0                 ; C - накопленные различия между чтениями
        sta pt_p
pt_m:   push b
        call pt_get
        pop b
        mov a,d
        ora a
        jnz pt_e3
        mov a,e
        ora a
        jz pt_e3
        cpi 41h
        jnc pt_e3
        lda pt_p
        ora a
        jz pt_f                 ; первое чтение: сравнивать не с чем
        xra e
        ora c
        mov c,a
pt_f:   mov a,e
        sta pt_p
        push b
        mvi b,7
pt_w:   dcr b
        jnz pt_w
        pop b
        dcr b
        jnz pt_m
        mov a,c
        ora a
        jz pt_e4
        lda pt_n
        inr a
        sta pt_n
        cpi 3
        jnz pt_1
        mvi a,R_OK
        lxi h,0
        ret
pt_e1:  mvi l,1
        jmp pt_ee
pt_e2:  mvi l,2
        jmp pt_ee
pt_e3:  mvi l,3
        jmp pt_ee
pt_e4:  mvi l,4
pt_ee:  lda pt_n
        mov h,a
        mvi a,R_BAD
        ret

; Защелка счетчика pt_sc и чтение: DE - значение (старший байт в D).
pt_get: lda pt_sc
        out 08h
pt_i1:  in 08h
        mov e,a
pt_i2:  in 08h
        mov d,a
        ret
