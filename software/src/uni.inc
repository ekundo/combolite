; Знаки юникода и 8-битные кодировки -> шрифт CP866 (таблицы — sw/cs.inc,
; их делает tools/mkcs.py из fw/vt.c). Общее у TERM.COM и IRC.COM.

; HL — знак юникода (до FFFFh) -> A — знак шрифта. Куски — URANGE (sw/cs.inc).
fromuni:
        mov a,h
        ora a
        jnz fu1
        mov a,l
        cpi 80h
        rc
fu1:    xchg                    ; DE — знак
        lxi h,URANGE
fu2:    mov c,m                 ; начало
        inx h
        mov b,m
        inx h
        mov a,b
        ora c
        mvi a,'?'
        rz
        mov a,e                 ; знак < начала — дальше
        sub c
        mov a,d
        sbb b
        jc fu3
        mov a,m                 ; конец < знака — дальше
        sub e
        inx h
        mov a,m
        sbb d
        dcx h
        jc fu3
        inx h                   ; таблица + (знак - начало)
        inx h
        mov a,m
        inx h
        mov h,m
        mov l,a
        mov a,e
        sub c
        mov e,a
        mov a,d
        sbb b
        mov d,a
        dad d
        mov a,m
        ret
fu3:    inx h
        inx h
        inx h
        inx h
        jmp fu2


        .include cs.inc
