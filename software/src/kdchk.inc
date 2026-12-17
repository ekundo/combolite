; Поиск места на квазидисках C: и D: (kdcheck и всё, что ему нужно) — к
; kd.inc, описание там. Работает раз, до захвата машины, поэтому отдельно:
; программа может держать этот код в буфере, который до захвата не нужен
; (GOPHER.COM — в начале истории «назад», hist), и он не занимает памяти.

KDBLK   equ 236

; Рабочее kdcheck — за каталогом в DIRBUF: нужно только до захвата, когда
; 8000h-93FFh ничьи, и память программы не занимает. На диск — карта занятых
; блоков (30 байт) и свободных КБ (байт): C: с KDM, D: с KDM + 31.
KDM     equ DIRBUF+820h
kdfree  equ KDM+30
kdfre2  equ KDM+61
kdd     equ KDM+62              ; диск kdscan и kdfind: 0 — C:, 1 — D:
kd2st   equ KDM+63              ; D:: 0 — не читали, 1 — МикроДОС, 2 — нет
kf_k    equ KDM+64
kf_n    equ KDM+65

; Каталог диска kdd -> занятые блоки -> kdfree (C:) или kdfre2 (D:). CY —
; квазидиска нет или не МикроДОС (у D: ещё — не сошлись суммы каталога).
kdscan: di
        lxi h,0
        dad sp
        shld kd_sp
        lda kdd
        ora a
        mvi a,1Ch               ; подмена стека, банк 3
        jz kdks0                ; C: — в 10h
        out KVAZ2               ; D: — в 11h, а 10h — 0: на цикл стека он
        xra a                   ; главнее (стековых циклов между OUT нет)
kdks0:  out KVAZ1
        lxi sp,0E800h
        lxi h,DIRBUF
        lxi b,1024+16           ; каталог и суммы его записей (F000h-F01Fh)
kdks1:    pop d
        mov m,e
        inx h
        mov m,d
        inx h
        dcx b
        mov a,b
        ora c
        jnz kdks1
        xra a                   ; 11h — как у ОС в покое: 0
        out KVAZ2
        lda oldkvaz             ; ОС — её квазидиск: T-72 и RDS держат в окне
        out KVAZ1               ; A000h-DFFFh свой код, с нулём BDOS не вернётся
        lhld kd_sp
        sphl
        ei
        call kdmp               ; занятые: пока только каталог
        mvi b,31
        xra a
        call fillb
        call kdmp
        mvi m,3
        lda kdd                 ; D: — ещё и суммы
        ora a
        cnz kdsum
        rc
        lxi h,DIRBUF
        mvi c,64
kdks2:    mov a,m
        cpi 0E5h
        jz kdks5
        cpi 32
        cmc
        rc                      ; не пользователь 0..31 — не каталог МикроДОС
        push h
        lxi d,16
        dad d
        mvi b,16
kdks3:    mov a,m
        ora a
        jz kdks4
        cpi KDBLK
        cmc
        jc kdks9                  ; блок за диском — не каталог
        push h
        push b
        call kdmark
        pop b
        pop h
kdks4:    inx h
        dcr b
        jnz kdks3
        pop h
kdks5:    lxi d,32
        dad d
        dcr c
        jnz kdks2
        mvi b,KDBLK-1           ; свободные — все, не только подряд
        mvi c,0
kdks6:    mov a,b
        call kdused
        jnz kdks7
        inr c
kdks7:    dcr b
        mov a,b
        cpi 1
        jnz kdks6
        call kdmp               ; КБ свободных — за картой
        lxi d,30
        dad d
        mov m,c
        ora a                   ; CY = 0
        ret
kdks9:    pop h
        stc
        ret

; Суммы 16 записей каталога (DIRBUF): у записи r (DIRBUF + 780h - 80h*r) —
; два одинаковых байта в DIRBUF + 800h + 2r, равных сумме её 128 байт. CY —
; не сошлись.
kdsum:  lxi d,DIRBUF+800h          ; DE — суммы, HL — запись
        lxi h,DIRBUF+780h
        mvi c,16
kdsm1:  mvi b,128
        xra a
kdsm2:  add m
        inx h
        dcr b
        jnz kdsm2
        xchg                    ; HL — суммы, DE — конец записи
        cmp m
        stc
        rnz
        inx h
        cmp m
        stc
        rnz
        inx h
        push h
        lxi h,-100h             ; следующая запись — ниже этой
        dad d
        pop d
        dcr c
        jnz kdsm1
        ora a                   ; CY = 0
        ret

; Блок A — занят.
kdmark: call kdbit
        ora m
        mov m,a
        ret
; Блок A занят? NZ — да.
kdused: call kdbit
        ana m
        ret
; Карта занятых диска kdd -> HL. A, DE — портятся.
kdmp:   lxi h,KDM
        lda kdd
        ora a
        rz
        lxi d,31
        dad d
        ret
; Блок A -> HL — байт карты диска kdd, A — разряд. BC цел.
kdbit:  push b
        mov c,a
        call kdmp
        mov a,c
        rrc
        rrc
        rrc
        ani 1Fh
        mov e,a
        mvi d,0
        dad d
        mov a,c
        ani 7
        mov c,a
        mvi a,1
kdkb1:  dcr c
        jm kdkb2
        add a
        jmp kdkb1
kdkb2:  pop b
        ret

; Хватает ли места: куски — экран (32 КБ), копия ОС (11 КБ) и KDHIST, если
; нужен; каждый — на C:, не нашёлся — на D:. Нет — сказать и выйти.
kdcheck:
        xra a
        sta kdd
        sta kd2st
        call kdscan
        lxi h,m_nokd
        jc fatal
        mvi a,32
        call kdtake
        sta kdscp
        shld kdsca
        mvi a,11
        call kdtake
        sta kdosp
        shld kdosa
        mvi a,KDHIST            ; и третий кусок (история IRC, документ...)
        ora a
        rz
        call kdtake
        sta kdhp
        shld kdha
        ret

; Кусок в A КБ: сперва на C:, нет — на D: (его каталог читается при первой
; нужде, kd2st: 0 — ещё не читали, 1 — МикроДОС, 2 — нет). A — байт куска
; (kdloc), HL — адрес в банке. Нет ни там, ни там — сказать и выйти.
kdtake: lxi h,kdd
        mvi m,0
        call kdfind
        jnc kdloc
        lda kd2st
        ora a
        jnz kdtk1
        inr a
        sta kdd
        call kdscan
        mvi a,1
        jnc kdtk0
        inr a
kdtk0:  sta kd2st
kdtk1:  sta kdd
        dcr a
        jnz kdc9
        lda kf_n                ; kdfind его помнит
        call kdfind
        jnc kdloc
; «Quasi-disks: C: 79 KB free, D: 120 KB free, needed 75 KB: ...»; D: без
; каталога МикроДОС — m_kdno.
kdc9:   lxi h,m_kdfree
        call puts
        lda kdfree
        call kdc8
        lxi h,m_kdd
        call puts
        lda kd2st
        dcr a
        lxi h,m_kdno
        cnz puts
        lda kd2st
        dcr a
        lda kdfre2
        cz kdc8
        lxi h,m_kdneed
        call puts
        lxi h,KDNEED
        call pdec
        lxi h,m_kdkb
        jmp fatal
kdc8:   mov l,a
        mvi h,0
        call pdec
        lxi h,m_kdfr
        jmp puts
; A блоков свободных подряд и в одном банке диска kdd — с конца диска (адреса
; с 0): A — адрес в КБ, блоки помечены занятыми (следующий кусок их не
; возьмёт). CY — нет.
kdfind: sta kf_n
        xra a
        sta kf_k
kf1:    lda kf_k
        mov b,a
        lda kf_n
        add b
        dcr a                   ; последний КБ куска
        cpi 232                 ; блок 4 — 231-й КБ
        jnc kfno
        ani 0C0h                ; первый и последний — в одном банке
        mov d,a
        mov a,b
        ani 0C0h
        cmp d
        jnz kfnx
        lda kf_n
        mov c,a
kf2:    mvi a,KDBLK-1           ; КБ B — блок 235 - B
        sub b
        call kdused
        jnz kfnx
        inr b
        dcr c
        jnz kf2
        lda kf_n
        mov c,a
        lda kf_k
        mov b,a
kf3:    mvi a,KDBLK-1
        sub b
        call kdmark
        inr b
        dcr c
        jnz kf3
        lda kf_k
        ora a                   ; CY = 0
        ret
kfnx:   lda kf_k
        inr a
        sta kf_k
        jmp kf1
kfno:   stc
        ret
; Адрес A (КБ) диска kdd -> A — байт куска (подмена стека, банк; D: —
; разряд 7), HL — адрес в банке.
kdloc:  mov b,a
        ani 3Fh
        add a
        add a
        mov h,a
        mvi l,0
        mov a,b
        ani 0C0h
        rrc
        rrc
        rrc
        rrc
        ori 10h
        mov b,a
        lda kdd
        rrc                     ; 1 -> 80h
        ora b
        ret
