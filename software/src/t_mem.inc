; Проверка: ОЗУ. Нижнее: только от конца образа программы (около 6900h) до MEMTOP, остальное занято самой
; программой и стеком; плюс 8000h-FFFFh (экран, 4 плоскости).
; Шесть проходов: 00, FF, 55, AA, адрес (младший XOR старший) и его инверсия. Каждый - запись
; всего, потом чтение всего: ловит залипший разряд, сцепление соседних, наложение страниц.
; Сбой: HL - адрес первого расхождения. Окна квазидисков закрыты (hwinit).

t_mem:  lxi h,imgend
        mov a,l
        ora a
        mvi l,0
        jz mt1
        inr h
mt1:    mvi b,MEMTOP/256
        call mrun
        jc mt_bad
        lxi h,8000h
        mvi b,0
        call mrun
        jc mt_bad
        mvi a,R_OK
        lxi h,0
        ret
mt_bad: mvi a,R_BAD
        ret

; HL - начало, B - старший байт конца (не включая; 0 - до 10000h). Выход: CF - сбой, HL - адрес.
mrun:   shld mt_s
        mov a,b
        sta mt_e
        mvi c,0
        call mt_pat
        rc
        mvi c,0FFh
        call mt_pat
        rc
        mvi c,55h
        call mt_pat
        rc
        mvi c,0AAh
        call mt_pat
        rc
        mvi c,0
        call mt_adr
        rc
        mvi c,0FFh
        call mt_adr
        ret

mt_pat: lhld mt_s
        lda mt_e
        mov b,a
mp1:    mov m,c
        inx h
        mov a,h
        cmp b
        jnz mp1
        lhld mt_s
mp2:    mov a,m
        cmp c
        jnz mt_f
        inx h
        mov a,h
        cmp b
        jnz mp2
        xra a
        ret
mt_f:   stc
        ret

mt_adr: lhld mt_s
        lda mt_e
        mov b,a
ma1:    mov a,l
        xra h
        xra c
        mov m,a
        inx h
        mov a,h
        cmp b
        jnz ma1
        lhld mt_s
ma2:    mov a,l
        xra h
        xra c
        cmp m
        jnz mt_f
        inx h
        mov a,h
        cmp b
        jnz ma2
        xra a
        ret

mt_s:   ds 2
mt_e:   ds 1
