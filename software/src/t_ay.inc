; Проверка: регистры AY-3-8910 (порт 14h - данные, 15h - номер регистра).
; Регистр 7 (смеситель) ставится в FFh - все каналы выключены, тихо. Остальные регистры 0-13 (кроме 7)
; получают 55h, потом AAh с учетом числа значащих разрядов (маска ay_m); сначала записываются все,
; потом читаются все: ловит залипание разрядов, сцепление регистров, неверный адрес. Чтение
; регистров должно отдать записанное под маской. В конце все громкости в 0.
; Сбой: H - номер регистра, L - что прочитано.

ay_r:   ds 1
ay_v:   ds 1

t_ay:   mvi a,7
        out 15h
        mvi a,0FFh
        out 14h
        mvi a,55h
        call ay_pass
        jc ay_bad
        mvi a,0AAh
        call ay_pass
        jc ay_bad
        call ay_quiet
        mvi a,R_OK
        lxi h,0
        ret
ay_bad: push psw
        push h
        call ay_quiet
        pop h
        pop psw
        mvi a,R_BAD
        ret

; A - узор: записать во все регистры (под маской), прочитать все. CF - сбой (H - регистр, L - прочитано).
ay_pass: sta ay_v
        xra a
        sta ay_r
ap1:    lda ay_r
        cpi 7
        jz ap2
        out 15h
        call ay_mask
        mov b,a
        lda ay_v
        ana b
        out 14h
ap2:    lda ay_r
        inr a
        sta ay_r
        cpi 14
        jnz ap1
        xra a
        sta ay_r
ap3:    lda ay_r
        cpi 7
        jz ap4
        out 15h
        call ay_mask
        mov b,a
        lda ay_v
        ana b
        mov c,a
        in 14h
        cmp c
        jz ap4
        mov l,a
        lda ay_r
        mov h,a
        stc
        ret
ap4:    lda ay_r
        inr a
        sta ay_r
        cpi 14
        jnz ap3
        xra a
        ret

; Маска значащих разрядов регистра ay_r -> A.
ay_mask: lda ay_r
        mov e,a
        mvi d,0
        lxi h,ay_m
        dad d
        mov a,m
        ret
ay_m:   db 0FFh,0Fh,0FFh,0Fh,0FFh,0Fh,1Fh,0FFh,1Fh,1Fh,1Fh,0FFh,0FFh,0Fh

ay_quiet: mvi a,8
        out 15h
        xra a
        out 14h
        mvi a,9
        out 15h
        xra a
        out 14h
        mvi a,10
        out 15h
        xra a
        out 14h
        ret
