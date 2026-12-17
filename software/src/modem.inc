; Модем за портами 28h-2Dh (UART 16550, doc/MODEM.md): поиск, DIAG платы,
; байты туда и обратно. Общее у TERM.COM и IRC.COM. Нужны от программы:
; m_nobrd, m_noesp, m_atcl, fatal; oldkvaz, oldpal, dgok, dgon, seq, reqop, rsplen, rspdat.

; ---------------------------------------------------------------- модем
; Модем есть, если (LSR & 9Eh) == 0: пустая шина даёт FFh. Порт — без
; прерываний, 8N1, DTR и RTS (что бы ни оставила прошлая программа), очереди
; — очистить, потом ждать «есть место»: так видно, что модем жив, около
; секунды.
detect: in PLSR
        ani 9Eh
        jz det1
        lxi h,m_nobrd
        jmp fatal
det1:   xra a
        out PIER
        mvi a,3
        out PLCR
        out PMCR
        mvi a,6
        out PFCR
        lxi b,0
det2:   in PLSR
        ani 20h
        rnz
        dcx b
        mov a,b
        ora c
        jnz det2
        lxi h,m_noesp
        jmp fatal

; Что вернуть ОС на выходе. Плата ComboLite: AT*CL сразу после очистки — канал
; в кадры, запрос DIAG — регистр квазидиска и палитра. Нет ответа (эмулятор
; с одним модемом) — регистр 0 и палитра консоли. Потом очистка — снова
; модем.
diag:   xra a
        sta oldkvaz
        sta dgok
        sta dgon
        lxi h,oldpal
        mvi b,0
dg1:    mov a,b                 ; консоль: ячейки с разрядами 1..2 — белый
        ani 6
        jz dg2
        mvi a,0F6h
dg2:    mov m,a
        inx h
        inr b
        mov a,b
        cpi 16
        jnz dg1
        lxi h,m_atcl
        call txs
        mvi a,OP_DIAG
        mvi b,0
        call request
        jc dg9
        lda rspdat
        ora a
        jnz dg9
        lda rsplen
        cpi 18
        jc dg9
        lda rspdat+1
        sta oldkvaz
        lxi h,rspdat+2
        lxi d,oldpal
        mvi b,16
        call copyb
        mvi a,1
        sta dgok
        lda rsplen              ; новая плата: ещё байт — модем на линии
        cpi 19
        jc dg9
        lda rspdat+18
        sta dgon
dg9:    mvi a,6                 ; очистка — снова модем
        out PFCR
        ret

; Запрос: A — код, B — длина (данных нет, только 0). Ответ: rsplen, rspdat.
; CY — ответа нет. Чужой номер, неверная сумма и длинный ответ — мимо.
request:
        sta reqop
        lda seq
        inr a
        sta seq
        mvi a,SYNC
        call tx
        lda seq
        mov c,a
        call tx
        lda reqop
        call txsum
        xra a
        call txsum
        mov a,c
        call tx
rx0:    call rxb
        rc
        cpi SYNC
        jnz rx0
        call rxb
        rc
        mov d,a
        mov c,a
        call rxb                ; код ответа — не проверяем, номер важнее
        rc
        add c
        mov c,a
        call rxb
        rc
        cpi 33
        jnc rx0                 ; длиннее rspdat — не наш кадр
        sta rsplen
        mov b,a
        add c
        mov c,a
        lxi h,rspdat
        mov a,b
        ora a
        jz rx2
rx1:    call rxb
        rc
        mov m,a
        inx h
        add c
        mov c,a
        dcr b
        jnz rx1
rx2:    call rxb
        rc
        cmp c
        jnz rx0
        lda seq
        cmp d
        jnz rx0
        ora a
        ret

; Модем остался на линии (прошлая программа вышла, не положив трубку; DIAG
; это знает) — секунда тишины, +++, секунда, ATH, ответы модема — прочь.
; Обработчика кадра ещё нет — паузы циклом.
mreset: call mdelay
        lxi h,mr_plus
        call txs
        call mdelay
        lxi h,mr_ath
        call txs
        mvi c,1
        call mdel1
        lxi b,4096              ; что модем наговорил — прочь
mr1:    in PLSR
        rrc
        rnc
        in PDATA
        dcx b
        mov a,b
        ora c
        jnz mr1
        ret
mr_plus: db "+++",0
mr_ath:  db 13,"ATH",13,0
; Около секунды: 2 x 65536 x 24 такта (у «Вектора» с ожиданием памяти — дольше).
mdelay: mvi c,2
mdel1:  lxi d,0
md2:    dcx d
        mov a,d
        ora e
        jnz md2
        dcr c
        jnz mdel1
        ret

txsum:  push psw
        add c
        mov c,a
        pop psw
; Байт модему. Места нет около секунды — байт теряется. Регистры целы.
tx:     push d
        push psw
        lxi d,0
tx1:    in PLSR
        ani 20h
        jnz tx2
        dcx d
        mov a,d
        ora e
        jnz tx1
tx2:    pop psw
        out PDATA
        pop d
        ret

; Строка с HL до нуля — модему.
txs:    mov a,m
        ora a
        rz
        call tx
        inx h
        jmp txs

; Байт от модема в A. CY — около секунды ничего.
rxb:    push d
        lxi d,0
rxb1:   in PLSR
        rrc
        jc rxb2
        dcx d
        mov a,d
        ora e
        jnz rxb1
        pop d
        stc
        ret
rxb2:   in PDATA
        pop d
        ora a
        ret

