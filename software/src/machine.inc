; Машина — программе: захват и возврат ОС, обработчик кадра, палитра.
; Общее у TERM.COM и IRC.COM. ОС (9400h-9FFFh, E000h-FFFFh) на это время —
; на квазидиске в куске kdosp/kdosa (kd.inc). Нужны от программы: oldrst,
; oldkvaz, oldpal, pal16, paldirty, scroll, frames, kbmat/kbisr/kblat, kbmod,
; rus, cvis, COLS4, cs_top, cs_sp; для oscheck — dgok, m_badso, fatal.

; ---------------------------------------------------------------- чья ОС
; ОС не в видеопамяти? Программа рисует во всей 8000h-FFFFh, а сохраняет на
; время только 9400h-9FFFh и E000h-FFFFh. Вход BDOS (слово в 0006h) в
; A000h-DFFFh: у T-72 и RDS этот кусок — в квазидиске (окно порта 10h,
; экран его не трогает), у T-34 — в основной памяти, и экран его затёр бы:
; после выхода ОС мертва. Проверка: окно на миг закрыть и прочитать основную
; память по входу; те же три байта — ОС в ней. Без ответа DIAG регистр ОС
; неизвестен (вернуть его нечем) — не проверять.
oscheck:
        lda dgok
        ora a
        rz
        lhld 6
        mov a,h
        cpi 0A0h
        rc
        cpi 0E0h
        rnc
        mov c,m                 ; что видит ОС
        inx h
        mov d,m
        inx h
        mov e,m
        dcx h
        dcx h
        di
        xra a
        out KVAZ1               ; окно закрыто: основная память
        mov a,m
        cmp c
        jnz osc1
        inx h
        mov a,m
        cmp d
        jnz osc1
        inx h
        mov a,m
        cmp e
osc1:   push psw
        lda oldkvaz
        out KVAZ1
        ei
        pop psw
        rnz
        lxi h,m_badso
        jmp fatal

; ---------------------------------------------------------------- захват
takeover:
        di
        xra a
        out KVAZ1               ; окна квазидисков закрыты: пишем в ОЗУ
        out KVAZ2
        lxi h,38h               ; вектор RST 7 — запомнить и заменить
        lxi d,oldrst
        mvi b,3
        call copyb
        mvi a,0C3h
        sta 38h
        lxi h,isr
        shld 39h
        lda kdosp               ; 9400h-9FFFh и E000h-FFFFh — на квазидиск (kd.inc)
        sta kdbank
        lhld kdosa
        xchg
        lxi h,9400h
        lxi b,0C00h
        call kdput
        lhld kdosa
        lxi d,0C00h
        dad d
        xchg
        lxi h,0E000h
        lxi b,2000h
        call kdput
        lxi h,0                 ; весь экран — в ноль
        lxi b,4000h
        call clrstk
        mvi a,0FFh
        sta scroll
        xra a
        sta cvis                ; экран чистый: курсора на нём нет
        lxi h,COLS4
        call mkpal
        lxi h,kbisr             ; прошлый кадр и защёлка клавиш — в ноль
        mvi b,18
        xra a
tk1:    mov m,a
        inx h
        dcr b
        jnz tk1
        ei
        ret

; Вернуть всё ОС. Палитру ставит свой обработчик кадра: у «Вектора» запись в
; палитру идёт в ячейку той точки, что сейчас на экране, и только в обратном
; ходе и бордюре — в ячейку из порта B. Поэтому сперва старая палитра и два
; кадра ожидания, потом всё остальное.
giveback:
        lxi h,oldpal
        lxi d,pal16
        mvi b,16
        call copyb
gbpal:  mvi a,1                 ; вход со своей палитрой в pal16 (GOPHER: тёмной)
        sta paldirty
        lda frames
        adi 2
        mov b,a
lv1:    lda frames
        cmp b
        jnz lv1
        di
        lxi h,0E000h            ; 8000h-DFFFh — в ноль (консоль и чужое)
        lxi b,3000h
        call clrstk
        lda kdosp               ; ОС — с квазидиска
        sta kdbank
        lhld kdosa
        xchg
        lxi h,9400h
        lxi b,0C00h
        call kdget
        lhld kdosa
        lxi d,0C00h
        dad d
        xchg
        lxi h,0E000h
        lxi b,2000h
        call kdget
        mvi a,88h
        out VV_CTL
        lxi h,oldrst
        lxi d,38h
        mvi b,3
        call copyb
        xra a
        out KVAZ2
        lda oldkvaz
        out KVAZ1
        ei
        ret

        .include frame.inc
