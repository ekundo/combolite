; Консоль ОС и открытие файлов через BDOS. Общее у TERM.COM и IRC.COM.

; Строка с HL до нуля.
puts:   mov a,m
        inx h
        ora a
        rz
        push h
        mov e,a
        mvi c,2
        call BDOS
        pop h
        jmp puts

; HL — число в десятичной записи.
pdec:   lxi d,10000
        mvi b,0
        call pd1
        lxi d,1000
        call pd1
        lxi d,100
        call pd1
        lxi d,10
        call pd1
        mov a,l
        adi '0'
        jmp conch
pd1:    mvi c,'0'-1
pd2:    inr c
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a
        jnc pd2
        dad d                   ; перебор — назад
        mov a,c
        cpi '0'
        jnz pd3
        mov a,b
        ora a
        rz                      ; ведущий ноль — не печатать
        mov a,c
pd3:    mvi b,1
conch:  push b
        push d
        push h
        mov e,a
        mvi c,2
        call BDOS
        pop h
        pop d
        pop b
        ret

; Открыть файл (DE — FCB, диск в нём 0 — текущий), как BDOS 15: A = FFh —
; нет. Нет на текущем — ещё на A:, если он не текущий и ОС к нему уже
; обращалась (BDOS 24, «вошедшие» диски): под T-72 текущий — квазидиск C:, а
; программы и настройки лежат на дискете. A:, к которому не обращались, не
; трогать: без дискеты дисковод ждал бы её без конца.
fopen:  push d
        mvi c,15
        call BDOS
        pop d
        cpi 0FFh
        rnz
        push d
        mvi c,25                ; текущий диск: 0 — A:
        call BDOS
        ora a
        jz fo9
        mvi c,24                ; вошедшие диски: разряд 0 — A:
        call BDOS
        mov a,l
        rrc
        jnc fo9
        pop d
        push d
        mvi a,1
        stax d
        mvi c,15
        call BDOS
        pop d
        ret
fo9:    pop d
        mvi a,0FFh
        ret
