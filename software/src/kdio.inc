; Обмен с квазидиском подменой стека: kdsel, kdput, kdget (описание — в kd.inc). Нужны: kd_v1, kd_v2, kd_sp,
; kd_t, kd_d, kdbank, KVAZ1, KVAZ2. Общее у kd.inc и программ, которым нужен только обмен (SETUP.COM).

; Байт куска kdbank -> kd_v1, kd_v2: что писать в 10h и 11h на время
; подмены стека. Звать до подмены: потом стек — на квазидиске. Портит A.
kdsel:  lda kdbank
        ora a
        jm kdsl2
        sta kd_v1
        xra a
        sta kd_v2
        ret
kdsl2:  ani 7Fh
        sta kd_v2
        xra a
        sta kd_v1
        ret

; HL — откуда (основная память), DE — куда (банк kdbank квазидиска), BC —
; сколько (чётное). Прерывания запрещены.
kdput:  call kdsel
        push h
        xchg
        dad b
        shld kd_t               ; конец на квазидиске
        pop h
        dad b
        xchg                    ; DE — конец источника
        lxi h,0
        dad sp
        shld kd_sp
        lhld kd_t
        sphl
        xchg
        lda kd_v1               ; подмена стека, банк: один из двух
        out KVAZ1
        lda kd_v2
        out KVAZ2
kdkp1:    dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcx b
        dcx b
        mov a,b
        ora c
        jnz kdkp1
        xra a
        out KVAZ1
        out KVAZ2
        lhld kd_sp
        sphl
        ret

; DE — откуда (банк kdbank квазидиска), HL — куда, BC — сколько (можно
; нечётное).
; Прерывания запрещены.
kdget:  call kdsel
        shld kd_d
        xchg
        shld kd_t
        lxi h,0
        dad sp
        shld kd_sp
        lhld kd_t
        sphl
        lhld kd_d
        lda kd_v1
        out KVAZ1
        lda kd_v2
        out KVAZ2
kdkg1:  mov a,b                 ; по два, пока есть два
        ora a
        jnz kdkg2
        mov a,c
        cpi 2
        jc kdkg3
kdkg2:  pop d
        mov m,e
        inx h
        mov m,d
        inx h
        dcx b
        dcx b
        jmp kdkg1
kdkg3:  ora a                   ; нечётный хвост — один байт
        jz kdkg4
        pop d
        mov m,e
kdkg4:  xra a
        out KVAZ1
        out KVAZ2
        lhld kd_sp
        sphl
        ret
