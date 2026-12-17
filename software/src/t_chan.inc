; Проверка: канал кадров «Вектор» - ESP (fw/vchan.h) и SD-карта.
; Порядок как у машины: очистка очередей (FCR = 6) - модем; AT*CL<CR> - канал в кадры. Кадр: A5, номер,
; код, длина, данные, сумма (сумма - все байты после A5 по модулю 256). Ответ: A5, номер, код, длина,
; данные (первый байт - статус VS_*), сумма.
;  1. INFO (01): статус 0.
;  2. DIAG (04): статус 0, не короче 18 байт (регистр 10h, палитра).
;  3. неизвестный код 7Eh: статус 1 (VS_OP) - канал отвечает на ошибки.
;  4. FILE (11h) kind 1, i 0: образы дискет на SD (папка fdd): статус 0 (имя) или 4 (число образов,
;     если их нет). Другой ответ - карта не читается.
;  5. FILE kind 0, i 0: образы квазидисков (.edd в корне): то же.
; Потом очистка - канал обратно в модем. Сбой: L - номер шага, 1 - на INFO нет ответа (нет канала
; или ESP не отвечает), 2 - INFO с ошибкой, 3 - DIAG, 4 - код 7Eh, 5 - FILE 1, 6 - FILE 0.

c_seq:  ds 1
c_s:    ds 1
c_op:   ds 1
c_len:  ds 1
c_dp:   ds 2
c_rl:   ds 1
c_rb:   ds 33
c_dat:  ds 2

t_chan: in PLSR
        ani 9Eh
        mvi a,R_NO
        lxi h,0
        rnz                     ; модема (а с ним и ESP) нет
        xra a
        out PIER
        mvi a,3
        out PLCR
        out PMCR
        mvi a,6
        out PFCR
        call u_fl
        lxi h,u_atcl
        call u_tx
        mvi l,1
        jc tc_bad
        mvi a,1                 ; INFO
        mvi b,0
        call c_req
        mvi l,1
        jc tc_bad
        lda c_rb
        ora a
        mvi l,2
        jnz tc_bad
        mvi a,4                 ; DIAG
        mvi b,0
        call c_req
        mvi l,3
        jc tc_bad
        lda c_rb
        ora a
        jnz tc_bad
        lda c_rl
        cpi 18
        jc tc_bad
        mvi a,7Eh
        mvi b,0
        call c_req
        mvi l,4
        jc tc_bad
        lda c_rb
        cpi 1
        jnz tc_bad
        mvi a,1                 ; FILE kind 1
        mvi l,5
        call tc_file
        jc tc_bad
        xra a                   ; FILE kind 0
        mvi l,6
        call tc_file
        jc tc_bad
        mvi a,6                 ; назад в модем
        out PFCR
        mvi a,R_OK
        lxi h,0
        ret
tc_bad: mvi h,0
        mvi a,6
        out PFCR
        mvi a,R_BAD
        ret

; A - kind, i = 0. CF - ответ не тот (L сохранен).
tc_file: sta c_dat
        xra a
        sta c_dat+1
        push h
        lxi h,c_dat
        mvi a,11h
        mvi b,2
        call c_req
        pop h
        rc
        lda c_rb
        ora a
        rz
        cpi 4
        rz
        stc
        ret

u_atcl: db 'A','T','*','C','L',0Dh,0

; Запрос: A - код, B - длина, HL - данные. Выход: CF - ответа нет; c_rl - длина ответа, c_rb - ответ.
c_req:  sta c_op
        mov a,b
        sta c_len
        shld c_dp
        lda c_seq
        inr a
        sta c_seq
        mvi a,0A5h
        call c_t
        lda c_seq
        sta c_s
        call c_t
        lda c_op
        call c_ts
        lda c_len
        call c_ts
        lda c_len
        mov b,a
        lhld c_dp
cq1:    mov a,b
        ora a
        jz cq2
        mov a,m
        inx h
        push h
        push b
        call c_ts
        pop b
        pop h
        dcr b
        jmp cq1
cq2:    lda c_s
        call c_t
cq3:    call c_r                ; ждать A5
        rc
        cpi 0A5h
        jnz cq3
        call c_r
        rc
        mov b,a                 ; номер
        sta c_s
        call c_r
        rc
        call c_rs               ; код
        call c_r
        rc
        cpi 33
        jnc cq3                 ; не наш кадр
        sta c_rl
        call c_rs
        lxi h,c_rb
        lda c_rl
        mov c,a
cq4:    mov a,c
        ora a
        jz cq5
        push h
        push b
        call c_r
        pop b
        pop h
        rc
        mov m,a
        inx h
        push h
        push b
        call c_rs
        pop b
        pop h
        dcr c
        jmp cq4
cq5:    call c_r
        rc
        mov d,a
        lda c_s
        cmp d
        jnz cq3
        lda c_seq
        cmp b
        jnz cq3
        xra a
        ret

; Байт A модему, место ждать ~1 с. Для суммы - c_ts.
c_t:    push psw
        push b
        lxi b,0
ct1:    in PLSR
        ani 20h
        jnz ct2
        dcx b
        mov a,b
        ora c
        jnz ct1
ct2:    pop b
        pop psw
        out PDATA
        ret
c_ts:   push psw
        lxi h,c_s
        add m
        mov m,a
        pop psw
        jmp c_t

; Байт от модема в A, ждать ~1 с. CF - тишина.
c_to:   db 1                    ; сколько секунд ждать байт (скан сетей: до ~8)
c_r:    push b
        push d
        lda c_to
        mov d,a
        lxi b,0
cr1:    in PLSR
        rar
        jc cr2
        dcx b
        mov a,b
        ora c
        jnz cr1
        dcr d
        jnz cr1
        pop d
        pop b
        stc
        ret
cr2:    in PDATA
        pop d
        pop b
        ora a
        ret
; A (только что принятый байт) - в сумму. Регистры целы.
c_rs:   push psw
        push h
        lxi h,c_s
        add m
        mov m,a
        pop h
        pop psw
        ret
