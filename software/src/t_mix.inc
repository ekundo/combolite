; Проверка: смеситель громкости, порт 3Dh (hdl/mixer.v, doc/REV5.md). Запись: {0, источник (3 разряда),
; громкость (4 разряда)}; с разрядом 7 - только выбрать источник для чтения; чтение отдает
; {0, источник, громкость}. Восемь источников: AY A, B, C, ВИ53, PC0, PCM L, PCM R, запас.
;  1. Прочитать все восемь (запомнить): формат {0, s, v}.
;  2. Записать разные громкости (s + 5), прочитать - те же.
;  3. Вернуть запомненные, прочитать - те же.
; 3Dh = FFh - смесителя нет, "нет". Сбой: H - источник, L - причина: 1 - чтение не в формате,
; 2 - записанное не вернулось, 3 - запомненное не вернулось.

mx_s:   ds 8                    ; запомненные громкости
mx_i:   ds 1
mx_ok:  ds 1                    ; 1 - громкости запомнены (шаг 1 прошел): при сбое вернуть их

t_mix:  in 3Dh
        cpi 0FFh
        mvi a,R_NO
        lxi h,0
        rz
        xra a
        sta mx_ok
        sta mx_i
mx1:    call mx_rd              ; A - прочитанное
        mov b,a
        ani 80h
        jnz mx_e1
        mov a,b
        ani 70h
        mov c,a
        lda mx_i
        add a
        add a
        add a
        add a
        cmp c
        jnz mx_e1
        mov a,b
        ani 0Fh
        mov c,a
        lda mx_i
        mov e,a
        mvi d,0
        lxi h,mx_s
        dad d
        mov m,c
        lda mx_i
        inr a
        sta mx_i
        cpi 8
        jnz mx1
        mvi a,1
        sta mx_ok
        xra a
        sta mx_i
mx2:    lda mx_i                ; записать s + 5
        mov b,a
        adi 5
        mov c,a                 ; громкость
        mov a,b
        add a
        add a
        add a
        add a
        ora c
        out 3Dh
        lda mx_i
        inr a
        sta mx_i
        cpi 8
        jnz mx2
        xra a
        sta mx_i
mx3:    call mx_rd              ; прочитать, ждали s + 5
        mov b,a
        lda mx_i
        mov c,a
        add a
        add a
        add a
        add a
        mov d,a
        mov a,c
        adi 5
        ora d
        cmp b
        mvi l,2
        jnz mx_bad
        lda mx_i
        inr a
        sta mx_i
        cpi 8
        jnz mx3
        xra a
        sta mx_i
mx4:    lda mx_i                ; вернуть запомненные
        mov e,a
        mvi d,0
        lxi h,mx_s
        dad d
        mov c,m
        lda mx_i
        add a
        add a
        add a
        add a
        ora c
        out 3Dh
        lda mx_i
        inr a
        sta mx_i
        cpi 8
        jnz mx4
        xra a
        sta mx_i
mx5:    call mx_rd
        mov b,a
        lda mx_i
        mov e,a
        mvi d,0
        lxi h,mx_s
        dad d
        mov c,m
        lda mx_i
        add a
        add a
        add a
        add a
        ora c
        cmp b
        mvi l,3
        jnz mx_bad
        lda mx_i
        inr a
        sta mx_i
        cpi 8
        jnz mx5
        mvi a,R_OK
        lxi h,0
        ret
mx_e1:  mvi l,1
mx_bad: lda mx_i
        mov h,a
        push h
        lda mx_ok
        ora a
        cnz mx_rest             ; сбой после шага 1: громкости обратно, как были до проверки
        pop h
        mvi a,R_BAD
        ret

; Записать запомненные громкости всех восьми источников.
mx_rest: xra a
        sta mx_i
mxr1:   lda mx_i
        mov e,a
        mvi d,0
        lxi h,mx_s
        dad d
        mov c,m
        lda mx_i
        add a
        add a
        add a
        add a
        ora c
        out 3Dh
        lda mx_i
        inr a
        sta mx_i
        cpi 8
        jnz mxr1
        ret

; Выбрать источник mx_i и прочитать: A - значение.
mx_rd:  lda mx_i
        add a
        add a
        add a
        add a
        ori 80h
        out 3Dh
        in 3Dh
        ret
