; Клавиатура «Вектора» -> очередь кодов (keyq): ASCII, F8h..FEh — стрелки,
; ↖, СТР, F1; FFh n — F2..F5. УС+1..УС+5 — uireq (окна), УС+EXITKEY —
; quit, УС+HUPKEY — hupreq, УС+XMKEY — xmreq. Общее у TERM.COM и IRC.COM.

; ---------------------------------------------------------------- клавиши
; Новые нажатия по матрице из обработчика кадра, автоповтор через полсекунды.
; Защёлка пуста — снимок без DI: у «Вектора» кадр, пришедший при запрещённых
; прерываниях, пропадает (запрос D65.2 сбрасывается запретом), а с ним и опрос
; клавиатуры. Частый keys в цикле ожидания иначе терял бы каждый третий кадр.
keys:   lxi h,kblat
        mvi b,9
        xra a
kyq:    ora m
        inx h
        dcr b
        jnz kyq
        ora a
        jnz kyl
        lxi h,kbsnap            ; новых нет: снимок пуст, СС/УС — нынешние
        mvi b,9
kyz:    mov m,a
        inx h
        dcr b
        jnz kyz
        mov b,a                 ; B — СС/УС из защёлки: нет
        jmp kyl0
kyl:    lxi d,0                 ; защёлку и СС/УС при ней — снимком, разом: иначе
        di                      ; кадр между ними дал бы нажатие без УС
        lhld kblat
        shld kbsnap
        xchg
        shld kblat
        xchg
        lhld kblat+2
        shld kbsnap+2
        xchg
        shld kblat+2
        xchg
        lhld kblat+4
        shld kbsnap+4
        xchg
        shld kblat+4
        xchg
        lhld kblat+6
        shld kbsnap+6
        xchg
        shld kblat+6
        lda kblat+8
        sta kbsnap+8
        xra a
        sta kblat+8
        lda kbmod
        mov b,a
        xra a
        sta kbmod
        ei
kyl0:   lda kbsnap+8            ; РУС/ЛАТ — по нажатию
        ani 80h
        jz ky0
        lda rus
        xri 1
        sta rus
ky0:    lda kbmat+8             ; СС/УС: и защёлкнутые с нажатием, и нынешние
        ani 60h
        ora b
        sta kmods
        lxi h,kbmat
        lxi d,kbsnap
        mvi c,0                 ; строка матрицы
ky1:    ldax d                  ; новые в этой строке
        mov b,a
        ora a
        jz ky4
        push h
        push d
        mvi d,0                 ; столбец
ky2:    ora a               ; вправо, ноль в старший: перенос — этот столбец
        rar
        jnc ky3
        push psw
        push b
        push d
        mov a,c
        sta lastr
        mov a,d
        sta lastc
        lda frames
        adi 25
        sta lastt
        call keydown
        pop d
        pop b
        pop psw
ky3:    inr d
        ora a
        jnz ky2
        pop d
        pop h
ky4:    inx h
        inx d
        inr c
        mov a,c
        cpi 8
        jnz ky1
        lda lastr               ; автоповтор
        cpi 0FFh
        rz
        mov e,a
        mvi d,0
        lxi h,kbmat
        dad d
        lda lastc
        mov b,a
        mov a,m
ky5:    rrc
        dcr b
        jp ky5
        jnc kyoff
        lda frames
        mov b,a
        lda lastt
        sub b
        rp                      ; ещё не пора (окно 128 кадров)
        mov a,b
        adi 3
        sta lastt
        lda lastr
        mov c,a
        lda lastc
        mov d,a
        jmp keydown
kyoff:  mvi a,0FFh
        sta lastr
        ret

; C — строка, D — столбец. В очередь — код: ASCII, F8h..FEh — стрелки, ↖,
; СТР, F1; FFh n — F2..F5 (dokeys).
keydown:
        mov a,c
        ora a
        jz kd_r0
        dcr a
        jz kd_r1
        mov a,c                 ; 20h + 8r + c
        rlc
        rlc
        rlc
        add d
        adi 20h
        cpi 5Fh
        jnz kd1
        mvi a,' '
        jmp kput
kd1:    mov b,a
        lda kmods
        mov e,a                 ; E — модификаторы
        mov a,b
        cpi 40h
        jnc kdlet
        mov a,e                 ; УС+1..УС+5 — окна программы (uireq 1..5)
        ani 40h
        jz kd4
        mov a,b
        sui '1'
        cpi 5
        jnc kd4
        inr a
        sta uireq
        ret
kd4:    mov a,e                 ; цифры и знаки: СС меняет разряд 4. Без СС места
        ani 20h                 ; 30h..3Bh дают свой код (0..9 : ;), а места
        mov a,b                 ; 3Ch..3Fh — 2Ch..2Fh (, - . /): у «Вектора»
        jz kd5                  ; с СС у них < = > ?
        cpi 3Ch
        jnc kput
        xri 10h
        jmp kput
kd5:    cpi 3Ch
        jc kput
        xri 10h
        jmp kput
kdlet:  mov a,e
        ani 40h
        jz kd2
        mov a,b                 ; УС+буква
        ani 1Fh
        cpi EXITKEY
        jz kquit
        cpi HUPKEY
        jz khup
        cpi XMKEY
        jnz kput
        sta xmreq
        ret
khup:   sta hupreq          ; положить трубку — hupstep
        ret
kquit:  sta quit
        ret
kd2:    lda rus
        ora a
        jnz kdrus
        mov a,e
        ani 20h
        mov a,b
        jnz kput                ; СС — заглавная
        ori 20h
        jmp kput
kdrus:  mov a,b                 ; русская: строчная CP866 из таблицы
        sui 40h
        mov c,a
        mvi b,0
        lxi h,rustab
        dad b
        mov a,m
        mov b,a
        mov a,e
        ani 20h
        mov a,b
        jz kput
        cpi 0E0h                ; заглавная
        jc kd3
        sui 50h
        jmp kput
kd3:    sui 20h
        jmp kput

kd_r0:  mov a,d                 ; УС+стрелки — B0h..B3h (←, ↑, →, ↓): клавиатура
        cpi 4                   ; этих кодов не даёт, они — листать ленту (IRC)
        jc kdr0a
        lda kmods
        ani 40h
        jz kdr0a
        mov a,d
        adi 0B0h-4
        jmp kput
kdr0a:  lxi h,keys0
        jmp kdtab
kd_r1:  mov a,d
        cpi 4
        jnc kdfn
        lxi h,keys1
kdtab:  mov e,d
        mvi d,0
        dad d
        mov a,m
        jmp kput
kdfn:   sui 2                   ; F2..F5: FFh, 2..5
        mov b,a
        mvi a,0FFh
        call kput
        mov a,b
kput:   push h
        push psw
        lda keyn
        cpi 16
        jnc kp1
        mov e,a
        mvi d,0
        lxi h,keyq
        dad d
        pop psw
        mov m,a
        lda keyn
        inr a
        sta keyn
        pop h
        ret
kp1:    pop psw
        pop h
        ret

keys0:  db 09h, 0Ah, 0Dh, 08h, 0FBh, 0F8h, 0FAh, 0F9h  ; ТАБ ПС ВК ЗБ <- вверх -> вниз
keys1:  db 0FCh, 0FDh, 1Bh, 0FEh                       ; ↖ СТР АР2 F1
rustab: db 0EEh, 0A0h, 0A1h, 0E6h, 0A4h, 0A5h, 0E4h, 0A3h  ; ю а б ц д е ф г
        db 0E5h, 0A8h, 0A9h, 0AAh, 0ABh, 0ACh, 0ADh, 0AEh  ; х и й к л м н о
        db 0AFh, 0EFh, 0E0h, 0E1h, 0E2h, 0E3h, 0A6h, 0A2h  ; п я р с т у ж в
        db 0ECh, 0EBh, 0A7h, 0E8h, 0EDh, 0E9h, 0E7h, 0EAh  ; ь ы з ш э щ ч ъ

