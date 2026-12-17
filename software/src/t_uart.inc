; Проверка: UART 16550 модема (порты 28h-2Dh, doc/MODEM.md). Петли в схеме нет (MCR
; пропускается), поэтому проверка идет с самим модемом платы (ESP): он отвечает на AT.
;  1. LSR & 9Eh == 0 (пустая шина дает FFh: "нет");
;  2. порт в исходное (IER 0, LCR 3, MCR 3, FCR 6), очереди пусты, есть место (LSR разряд 5);
;  3. AT -> в ответе OK;
;  4. при DLAB = 1 запись в 28h и 29h (делитель) модему не уходит: AT снова дает OK;
;  5. ATZ -> OK (модем сбросился и отвечает).
; Сбой: L - причина: 1 - LSR с лишними разрядами, 2 - нет места, 3 - нет OK на AT (модем молчит),
; 4 - делитель ушел в модем, 5 - нет OK на ATZ.

PDATA   equ 28h
PIER    equ 29h
PFCR    equ 2Ah
PLCR    equ 2Bh
PMCR    equ 2Ch
PLSR    equ 2Dh

u_p:    ds 1

t_uart: in PLSR
        ani 9Eh
        jz tu1
        cpi 9Eh
        mvi a,R_NO              ; шина молчит: FFh
        lxi h,0
        rz
        mvi a,R_BAD
        mvi l,1
        mvi h,0
        ret
tu1:    xra a
        out PIER
        mvi a,3
        out PLCR
        out PMCR
        mvi a,6
        out PFCR
        call u_fl
        lxi b,0
tu2:    in PLSR                 ; место (разряд 5)
        ani 20h
        jnz tu3
        dcx b
        mov a,b
        ora c
        jnz tu2
        mvi l,2
        jmp tu_bad
tu3:    lxi h,u_at
        call u_tx
        mvi l,3
        jc tu_bad
        call u_ok
        mvi l,3
        jc tu_bad
        mvi a,83h               ; DLAB = 1: делитель
        out PLCR
        mvi a,'Z'               ; запись делителя не должна дойти до модема: утечка дала бы ZAT = ERROR
        out PDATA
        xra a
        out PIER
        mvi a,3
        out PLCR
        call u_fl
        lxi h,u_at
        call u_tx
        mvi l,4
        jc tu_bad
        call u_ok
        mvi l,4
        jc tu_bad
        lxi h,u_atz
        call u_tx
        mvi l,5
        jc tu_bad
        call u_ok
        mvi l,5
        jc tu_bad
        mvi a,R_OK
        lxi h,0
        ret
tu_bad: mvi h,0
        mvi a,R_BAD
        ret

u_at:   db 'A','T',0Dh,0
u_atz:  db 'A','T','Z',0Dh,0

; Строка HL, 0 - конец: каждый байт после "есть место". CF - места не дождались (~1 с).
u_tx:   mov a,m
        ora a
        rz
        lxi b,0
        mvi d,3
tx1:    in PLSR
        ani 20h
        jnz tx2
        dcx b
        mov a,b
        ora c
        jnz tx1
        dcr d
        jnz tx1
        stc
        ret
tx2:    mov a,m
        out PDATA
        inx h
        jmp u_tx

; Принять и ждать подряд "OK" (до ~2 с без байта). CF - не дождались.
u_ok:   xra a
        sta u_p
        mvi d,6
        lxi b,0
uo1:    in PLSR
        rar
        jc uo2
        dcx b
        mov a,b
        ora c
        jnz uo1
        dcr d
        jnz uo1
        stc
        ret
uo2:    in PDATA
        mov e,a
        lda u_p
        cpi 'O'
        jnz uo3
        mov a,e
        cpi 'K'
        jnz uo3
        xra a
        ret
uo3:    mov a,e
        sta u_p
        mvi d,6
        lxi b,0
        jmp uo1

; Выбросить принятое: пока есть байты (не больше 64К чтений).
u_fl:   lxi b,0
uf1:    in PLSR
        rar
        rnc
        in PDATA
        dcx b
        mov a,b
        ora c
        jnz uf1
        ret
