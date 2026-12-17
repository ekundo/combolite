; Сделано tools/mkvidmod.py из vidtest.asm и vidstr.inc. Не править руками.
v_STK   equ 7F00h
v_VV_CTL  equ 00h
v_VV_B    equ 02h
v_KVAZ1   equ 10h
v_KVAZ2   equ 11h
v_VV_A    equ 03h
v_PALPORT equ 0Ch
v_HSCR    equ 3Bh
v_VMODE   equ 10h                 ; режим 512 (разряд 4 порта 02h): меню и описания 64 колонки; проверки - 256
v_DLY0    equ 161                 ; выдержка до первой видимой строки, по 32 такта: запись

t_vid:  lxi h,0
        dad sp
        shld v_sp
        call v_start
v_back: lhld v_sp
        sphl
        xra a                   ; глазами: вердикта нет, строка списка остается пустой
        lxi h,0
        ret
v_sp:   ds 2

v_start: di
        lxi sp,v_STK
        mvi a,88h
        out v_VV_CTL
        xra a                   ; окно квазидиска закрыть: иначе A000-DFFF (две плоскости
        out v_KVAZ1               ; экрана) уйдут в квазидиск, а не на экран
        out v_KVAZ2
        mvi a,0C3h              ; RST 7 -> isr, сброс через 0 -> start
        sta 38h
        sta 0
        lxi h,v_isr
        shld 39h
        lxi h,start
        shld 1

        lxi h,v_vars              ; переменные кодом: при перезапуске через 0 в образе
        mvi b,v_NVARS             ; остались бы прежние
v_zv:     mvi m,0
        inx h
        dcr b
        jnz v_zv
        mvi a,1
        sta v_need                ; меню нарисовать
        mvi a,0FFh
        sta v_sv
        sta v_kp0                 ; держали клавишу при старте - не переключать
        sta v_kp1
        sta v_kp2
        sta v_kp3

; ---------------------------------------------------------------- кадр
v_frame:  ei
        hlt
        lda v_state
        cpi 2
        lxi h,v_palmenu
        jc v_frm                  ; меню и описание: режим 512, свои setpal5 и kbd5
        lxi h,v_palbuf            ; палитра проверки (pal16 или спокойная), заливается в redraw
v_fr0:    call v_setpal             ; в обратном ходе, пока луч не пошел по картинке
        call v_kbd
v_frt:    lda v_state               ; тот же путь инструкций, что и без режима 512: DLY0 подобран по тактам
        ora a
        jz v_st0
        dcr a
        jz v_st1
        jmp v_st2

v_frm:    call v_setpal5
        call v_kbd5
        jmp v_frt

v_isr:    ret                     ; разбудить HLT, прерывания остаются запрещены

; --- меню
v_st0:    lda v_need
        ora a
        jz v_s0k
        xra a
        sta v_need
        call v_rstscr
        call v_blank
        call v_drawmenu
        jmp v_frame
v_s0k:    lda v_nk1                 ; АР2 - сброс
        ani 4
        jz v_s0a
        jmp v_back
v_s0a:    lda v_nk0                 ; вверх
        ani 20h
        jz v_s0b
        lda v_sel
        ora a
        jz v_frame
        dcr a
        jmp v_s0mv
v_s0b:    lda v_nk0                 ; вниз
        ani 80h
        jz v_s0c
        lda v_sel
        cpi 5
        jz v_frame
        inr a
v_s0mv:   sta v_vm_n                ; маркер: стереть старый, поставить новый
        mvi a,' '
        call v_vm_put
        lda v_vm_n
        sta v_sel
        mvi a,'>'
        call v_vm_put
        jmp v_frame
v_s0c:    lda v_nk0                 ; ВК - выбранный пункт
        ani 4
        jz v_frame
        lda v_sel
        mov e,a
        mvi d,0
        lxi h,v_mmap
        dad d
        mov a,m                 ; пункт меню -> номер проверки внутри
        sta v_mode
        mvi a,1
        sta v_state
        sta v_need
        jmp v_frame

; --- описание
v_st1:    lda v_need
        ora a
        jz v_s1k
        xra a
        sta v_need
        call v_blank
        call v_drawdesc
        jmp v_frame
v_s1k:    lda v_nk1                 ; АР2 - в меню
        ani 4
        jz v_s1a
        xra a
        sta v_state
        mvi a,1
        sta v_need
        jmp v_frame
v_s1a:    lda v_nk0                 ; ВК - начать
        ani 4
        jz v_frame
        mvi a,2
        sta v_state
        mvi a,1
        sta v_need
        jmp v_frame

; --- проверка
v_st2:    lda v_need
        ora a
        jz v_s2k
        xra a
        sta v_need
        call v_redraw
        jmp v_frame
v_s2k:    lda v_nk1                 ; АР2 - в меню
        ani 4
        jz v_s2a
        xra a
        sta v_state
        mvi a,1
        sta v_need
        jmp v_frame
v_s2a:
        lda v_mode
        dcr a
        mov e,a
        mvi d,0
        lxi h,v_stepv
        dad d
        mov b,m
        lxi h,v_steph
        dad d
        mov c,m
        lda v_sv
        sub b
        sta v_sv
        out v_VV_A
        lda v_hv
        add c
        sta v_hv
        out v_HSCR
        lda v_mc                  ; тип мультиколора: 8 идет как 6, путь к циклу по тактам тот же
        cpi 6
        jz v_mc6
        cpi 7
        jz v_mc7
        jmp v_frame

; Шаги прокрутки по номеру проверки: вертикаль вычитается, горизонталь прибавляется.
v_stepv:  db 1,3,0,0,1,0,0,1
v_steph:  db 0,0,1,3,1,0,0,1

; ---------------------------------------------------------------- клавиши
; Ряды матрицы: 0 - ТАБ ПС ВК ЗБ влево вверх вправо вниз; 1 - ... СТР АР2 F1; 2 - 0..7.
; Порт A - он же регистр прокрутки, поэтому сразу после опроса прокрутка
; возвращается на место. Новые нажатия - в nk0..nk2.
v_kbd:    mvi a,8Ah
        out v_VV_CTL
        mvi a,0FEh
        out v_VV_A
        in v_VV_B
        cma
        mov b,a
        mvi a,0FDh
        out v_VV_A
        in v_VV_B
        cma
        mov c,a
        mvi a,0FBh
        out v_VV_A
        in v_VV_B
        cma
        mov d,a
        mvi a,0F7h
        out v_VV_A
        in v_VV_B
        cma
        mov e,a
        mvi a,88h
        out v_VV_CTL
        lda v_sv
        out v_VV_A
        xra a
        out v_VV_B
        lda v_kp0
        cma
        ana b
        sta v_nk0
        mov a,b
        sta v_kp0
        lda v_kp1
        cma
        ana c
        sta v_nk1
        mov a,c
        sta v_kp1
        lda v_kp2
        cma
        ana d
        sta v_nk2
        mov a,d
        sta v_kp2
        lda v_kp3
        cma
        ana e
        sta v_nk3
        mov a,e
        sta v_kp3
        ret

; То же для меню и описания: режим 512 (разряд 4 порта 02h). Отдельная копия: kbd для проверок должен остаться по тактам прежним.
v_kbd5:   mvi a,8Ah
        out v_VV_CTL
        mvi a,0FEh
        out v_VV_A
        in v_VV_B
        cma
        mov b,a
        mvi a,0FDh
        out v_VV_A
        in v_VV_B
        cma
        mov c,a
        mvi a,0FBh
        out v_VV_A
        in v_VV_B
        cma
        mov d,a
        mvi a,0F7h
        out v_VV_A
        in v_VV_B
        cma
        mov e,a
        mvi a,88h
        out v_VV_CTL
        lda v_sv
        out v_VV_A
        mvi a,v_VMODE
        out v_VV_B
        lda v_kp0
        cma
        ana b
        sta v_nk0
        mov a,b
        sta v_kp0
        lda v_kp1
        cma
        ana c
        sta v_nk1
        mov a,c
        sta v_kp1
        lda v_kp2
        cma
        ana d
        sta v_nk2
        mov a,d
        sta v_kp2
        lda v_kp3
        cma
        ana e
        sta v_nk3
        mov a,e
        sta v_kp3
        ret

; A - маска (не нуль): D - номер младшего установленного разряда.
v_bitidx: mvi d,0
v_bi1:    rar
        rc
        inr d
        jmp v_bi1

; ---------------------------------------------------------------- картинка
v_redraw: call v_rstscr
        lda v_mode                ; палитра проверки: для прокрутки (1-5) спокойная, для мультиколора pal16
        cpi 6
        lxi d,v_pal16
        jnc v_rdp
        lxi d,v_palcalm
v_rdp:    lxi h,v_palbuf
        mvi b,16
v_rdq:    ldax d
        mov m,a
        inx d
        inx h
        dcr b
        jnz v_rdq
        lda v_mode
        sta v_mc
        cpi 8
        jnz v_rd1
        mvi a,6
        sta v_mc
        jmp v_pic8
v_rd1:
        cpi 6
        jnc v_blank

; Спокойная картинка: шахматка 8 на 8 точек (плоскость 8000: байт - 8 точек, 8 строк), серые клетки на
; темном фоне. Рывки и швы видны по краям клеток. Адрес байта: страница 80h+плоскость*20h+колонка,
; младший байт - строка.
        lxi h,8000h
v_p8:     mov a,l
        rrc
        rrc
        rrc
        ani 1                   ; строка / 8, четность
        mov b,a
        mov a,h
        ani 1                   ; колонка, четность
        xra b
        mvi b,0
        jz v_p8s
        mvi b,0FFh
v_p8s:    mov m,b
        inr l
        jnz v_p8
        inr h
        mov a,h
        cpi 0A0h
        jnz v_p8
v_pc:     mvi m,0                 ; A000-FFFF пусто
        inr l
        jnz v_pc
        inr h
        jnz v_pc
        ret

; Проверка 8: фон нулевой (градиент по ячейке 0), поверх шахматка 8 на 8 точек в плоскости E000 (ячейка 1).
v_pic8:   call v_blank
        lxi h,0E000h
v_p8a:    mov a,h
        ani 1
        mov c,a                 ; четность колонки (байт - 8 точек)
v_p8b:    mov a,l
        rrc
        rrc
        rrc
        ani 1                   ; четность блока из 8 строк
        xra c
        mvi a,0                 ; флаги от xra остаются
        jz v_p8c
        mvi a,0FFh
v_p8c:    mov m,a
        inr l
        jnz v_p8b
        inr h
        jnz v_p8a
        ret

v_blank:  lxi h,8000h
        mvi b,0
v_bl1:    mov m,b
        inx h
        mov a,h
        ora a
        jnz v_bl1
        ret

; ---------------------------------------------------------------- палитра
; Медленно, как МикроДОС: ячейка пишется по ходу луча, нужна выдержка.
v_setpal: mvi b,0
v_sp1:    mov a,b
        out v_VV_B
        mov a,m
        out v_PALPORT
        xthl
        xthl
        inx h
        inr b
        mov a,b
        cpi 16
        jnz v_sp1
        xra a
        out v_VV_B
        ret

; То же для меню и описания: режим 512 (индекс палитры | VMODE).
v_setpal5: mvi b,0
v_sq1:    mov a,b
        ori v_VMODE
        out v_VV_B
        mov a,m
        out v_PALPORT
        xthl
        xthl
        inx h
        inr b
        mov a,b
        cpi 16
        jnz v_sq1
        mvi a,v_VMODE
        out v_VV_B
        ret

v_palmenu: db 080h,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh
        db 0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh

; Прокрутка: темный фон, клетки серые (одна плоскость).
v_palcalm: db 080h,092h,092h,0DBh,092h,0DBh,0DBh,0DBh
        db 092h,0DBh,0DBh,0DBh,0DBh,0DBh,0DBh,0DBh

; Цвет BBGGGRRR, все 16 разные.
v_pal16:  db 000h,0C0h,038h,0F8h,007h,0C7h,03Fh,0FFh
        db 052h,0A4h,02Dh,089h,0E9h,015h,07Bh,0B6h

; ---------------------------------------------------------------- мультиколор 6
; Цвет ячейки 0 - счетчик строки. Запись в палитру на видимой части попадает
; в ячейку той точки, которую луч рисует в этот момент: экран пуст, все точки
; нулевые. Строка - 192 такта: 56 на тело, 6 раз по 20 на выдержку, 4 NOP.
v_mc6:    nop                     ; добор времени: запись палитры уходит в гашение строки
        nop
        nop                     ; 5 NOP = 20 тактов = 80 точек: первая запись с 564-й точки от начала картинки
        nop                     ; (правый бордюр, излом градиента у края) на 644-ю, то есть на точку 28 из
        nop                     ; 0..47 невидимых (гашение 768 - 720 видимых = 48 точек между правым и левым
        nop                     ; бордюром платы, 720x900 с картинкой с X0 = 104; mc7 не затронут)
        nop
        lxi h,v_DLY0
v_mc6d:   dcx h
        mov a,h
        ora l
        jnz v_mc6d
        mvi b,0
        mvi c,0                 ; 256 строк
v_mc6l:   mov a,b
        out v_PALPORT
        inr b
        mvi d,6
v_mc6w:   dcr d
        jnz v_mc6w
        nop
        nop
        nop
        nop
        dcr c
        jnz v_mc6l
        xra a
        out v_PALPORT
        jmp v_frame

; ---------------------------------------------------------------- мультиколор 7
; Слева синий (C0), справа зеленый (38). Между записями 96 тактов.
v_mc7:    nop
        nop
        lxi h,v_DLY0-24           ; на 4 строки раньше: 256 записей ложатся на строки картинки 0..255, не в нижний бордюр
v_mc7d:   dcx h
        mov a,h
        ora l
        jnz v_mc7d
        mvi e,0C0h
        mvi d,038h
        mvi c,0
v_mc7l:   mov a,e
        out v_PALPORT
        mvi b,3
v_mc7a:   dcr b
        jnz v_mc7a
        nop
        nop
        mov a,d
        out v_PALPORT
        mvi b,2
v_mc7b:   dcr b
        jnz v_mc7b
        nop
        nop
        dcr c
        jnz v_mc7l
        xra a
        out v_PALPORT
        jmp v_frame

; ---------------------------------------------------------------- текст
v_rstscr: mvi a,0FFh
        sta v_sv
        out v_VV_A
        xra a
        sta v_hv
        out v_HSCR
        ret


; Строка HL (CP866, 0 - конец, 0Ah - в начало следующей строки) с места (ccol, crow).
v_puts:   mov a,m
        inx h
        ora a
        rz
        cpi 0Ah
        jz v_pnl
        push h
        call putc
        pop h
        jmp v_puts
v_pnl:    xra a
        sta ccol
        lda crow
        inr a
        sta crow
        jmp v_puts

v_drawmenu:
        xra a
        sta ccol
        sta crow
        lxi h,v_t_title
        call v_puts
        lxi h,v_mtab
        mvi b,6
        mvi a,3
        sta crow
v_dm1:    push b
        mov e,m
        inx h
        mov d,m
        inx h
        push h
        xchg
        mvi a,1                 ; колонка 0 - для маркера
        sta ccol
        call v_puts
        lda crow
        inr a
        sta crow
        pop h
        pop b
        dcr b
        jnz v_dm1
        mvi a,'>'
        call v_vm_put
        mvi a,13
        sta crow
        xra a
        sta ccol
        lxi h,v_t_mhintb
        jmp v_puts

v_drawdesc:
        lda v_mode
        dcr a
        add a
        mov e,a
        mvi d,0
        lxi h,v_dtab
        dad d
        mov e,m
        inx h
        mov d,m
        xchg
        xra a
        sta ccol
        sta crow
        call v_puts
        mvi a,14
        sta crow
        xra a
        sta ccol
        lxi h,v_t_dhint
        jmp v_puts

; Шаг прокрутки 3 из меню убран (проверки 2 и 4 остались в коде, в меню их нет).
v_mmap:   db 1,3,5,6,7,8

; Знак A в колонку 0 строки пункта sel (3 + sel).
v_vm_put: push psw
        lda v_sel
        adi 3
        sta crow
        xra a
        sta ccol
        pop psw
        jmp putc
v_mtab:   dw v_m1,v_m3,v_m5,v_m6,v_m7,v_m8
v_dtab:   dw v_d1,v_d1,v_d3,v_d3,v_d5,v_d6,v_d7,v_d8      ; 2 и 4 (шаг 3) в меню нет

; Сделано tools/mkstr.py из sw/vidstr.txt. Не править руками.
v_t_title:
        db 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h, 065h, 03Ah, 020h, 0AFh, 0E0h, 0AEh, 0A2h, 0A5h
        db 0E0h, 0AAh, 0A0h, 020h, 0A2h, 0A8h, 0A4h, 0A5h, 0AEh, 000h
v_t_mhint:
        db 018h, 019h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0A1h, 0E0h, 0A0h, 0E2h, 0ECh, 020h, 020h, 020h, 082h
        db 08Ah, 020h, 02Dh, 020h, 0AEh, 0E2h, 0AAh, 0E0h, 0EBh, 0E2h, 0ECh, 00Ah, 080h, 090h, 032h, 020h
        db 02Dh, 020h, 0E1h, 0A1h, 0E0h, 0AEh, 0E1h, 000h
v_t_mhintb:
        db 018h, 019h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0A1h, 0E0h, 0A0h, 0E2h, 0ECh, 020h, 020h, 020h, 082h
        db 08Ah, 020h, 02Dh, 020h, 0AEh, 0E2h, 0AAh, 0E0h, 0EBh, 0E2h, 0ECh, 00Ah, 080h, 090h, 032h, 020h
        db 02Dh, 020h, 0ADh, 0A0h, 0A7h, 0A0h, 0A4h, 020h, 0A2h, 020h, 0E1h, 0AFh, 0A8h, 0E1h, 0AEh, 0AAh
        db 000h
v_t_dhint:
        db 082h, 08Ah, 020h, 02Dh, 020h, 0ADh, 0A0h, 0E7h, 0A0h, 0E2h, 0ECh, 020h, 020h, 020h, 080h, 090h
        db 032h, 020h, 02Dh, 020h, 0A2h, 020h, 0ACh, 0A5h, 0ADh, 0EEh, 000h
v_m1:
        db 08Fh, 0E0h, 0AEh, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0A0h, 020h, 0A2h, 0A2h, 0A5h, 0E0h, 0E5h, 000h
v_m3:
        db 08Fh, 0E0h, 0AEh, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0A0h, 020h, 0A2h, 0ABh, 0A5h, 0A2h, 0AEh, 000h
v_m5:
        db 08Fh, 0E0h, 0AEh, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0A0h, 020h, 0AFh, 0AEh, 020h, 0A4h, 0A8h, 0A0h
        db 0A3h, 0AEh, 0ADh, 0A0h, 0ABh, 0A8h, 000h
v_m6:
        db 08Ch, 0E3h, 0ABh, 0ECh, 0E2h, 0A8h, 0AAh, 0AEh, 0ABh, 0AEh, 0E0h, 03Ah, 020h, 0A3h, 0E0h, 0A0h
        db 0A4h, 0A8h, 0A5h, 0ADh, 0E2h, 000h
v_m7:
        db 08Ch, 0E3h, 0ABh, 0ECh, 0E2h, 0A8h, 0AAh, 0AEh, 0ABh, 0AEh, 0E0h, 03Ah, 020h, 0E8h, 0AEh, 0A2h
        db 020h, 0A2h, 020h, 0E1h, 0E2h, 0E0h, 0AEh, 0AAh, 0A5h, 000h
v_d1:
        db 08Fh, 0E0h, 0AEh, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0A0h, 020h, 0A2h, 0A2h, 0A5h, 0E0h, 0E5h, 00Ah
        db 00Ah, 08Fh, 0AEh, 0ABh, 0AEh, 0E1h, 0EBh, 020h, 0A8h, 020h, 0AAh, 0ABh, 0A5h, 0E2h, 0AAh, 0A8h
        db 020h, 0A5h, 0A4h, 0E3h, 0E2h, 020h, 0A2h, 0A2h, 0A5h, 0E0h, 0E5h, 020h, 0ADh, 0A0h, 020h, 0AEh
        db 0A4h, 0ADh, 0E3h, 020h, 0E1h, 0E2h, 0E0h, 0AEh, 0AAh, 0E3h, 020h, 0A7h, 0A0h, 020h, 0AAh, 0A0h
        db 0A4h, 0E0h, 02Eh, 020h, 084h, 0AEh, 0ABh, 0A6h, 0ADh, 0AEh, 00Ah, 0A1h, 0EBh, 0E2h, 0ECh, 020h
        db 0AFh, 0ABh, 0A0h, 0A2h, 0ADh, 0AEh, 03Ah, 020h, 0A1h, 0A5h, 0A7h, 020h, 0E0h, 0EBh, 0A2h, 0AAh
        db 0AEh, 0A2h, 02Ch, 020h, 0E0h, 0A0h, 0A7h, 0E0h, 0EBh, 0A2h, 0AEh, 0A2h, 020h, 0AFh, 0AEh, 020h
        db 0A3h, 0AEh, 0E0h, 0A8h, 0A7h, 0AEh, 0ADh, 0E2h, 0A0h, 0ABh, 0A8h, 020h, 0A8h, 020h, 0E1h, 0E2h
        db 0E3h, 0AFh, 0A5h, 0ADh, 0A5h, 0AAh, 02Eh, 000h
v_d3:
        db 08Fh, 0E0h, 0AEh, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0A0h, 020h, 0A2h, 0ABh, 0A5h, 0A2h, 0AEh, 00Ah
        db 00Ah, 08Ah, 0A0h, 0E0h, 0E2h, 0A8h, 0ADh, 0AAh, 0A0h, 020h, 0A5h, 0A4h, 0A5h, 0E2h, 020h, 0A2h
        db 0ABh, 0A5h, 0A2h, 0AEh, 020h, 0ADh, 0A0h, 020h, 0AEh, 0A4h, 0ADh, 0E3h, 020h, 0E2h, 0AEh, 0E7h
        db 0AAh, 0E3h, 020h, 0A7h, 0A0h, 020h, 0AAh, 0A0h, 0A4h, 0E0h, 020h, 028h, 0AFh, 0AEh, 0E0h, 0E2h
        db 020h, 033h, 042h, 068h, 029h, 02Eh, 020h, 084h, 0AEh, 0ABh, 0A6h, 0ADh, 0AEh, 00Ah, 0A1h, 0EBh
        db 0E2h, 0ECh, 020h, 0AFh, 0ABh, 0A0h, 0A2h, 0ADh, 0AEh, 02Ch, 020h, 0A1h, 0A5h, 0A7h, 020h, 0E0h
        db 0EBh, 0A2h, 0AAh, 0AEh, 0A2h, 020h, 0A8h, 020h, 0A1h, 0A5h, 0A7h, 020h, 0E0h, 0A0h, 0A7h, 0E0h
        db 0EBh, 0A2h, 0AEh, 0A2h, 020h, 0AFh, 0AEh, 020h, 0A2h, 0A5h, 0E0h, 0E2h, 0A8h, 0AAh, 0A0h, 0ABh
        db 0A8h, 02Eh, 000h
v_d5:
        db 08Fh, 0E0h, 0AEh, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0A0h, 020h, 0AFh, 0AEh, 020h, 0A4h, 0A8h, 0A0h
        db 0A3h, 0AEh, 0ADh, 0A0h, 0ABh, 0A8h, 00Ah, 00Ah, 08Ah, 0A0h, 0E0h, 0E2h, 0A8h, 0ADh, 0AAh, 0A0h
        db 020h, 0A5h, 0A4h, 0A5h, 0E2h, 020h, 0A2h, 0A2h, 0A5h, 0E0h, 0E5h, 020h, 0A8h, 020h, 0A2h, 0ABh
        db 0A5h, 0A2h, 0AEh, 020h, 0E1h, 0E0h, 0A0h, 0A7h, 0E3h, 02Ch, 020h, 0ADh, 0A0h, 020h, 0AEh, 0A4h
        db 0ADh, 0E3h, 020h, 0E1h, 0E2h, 0E0h, 0AEh, 0AAh, 0E3h, 020h, 0A8h, 020h, 0AEh, 0A4h, 0ADh, 0E3h
        db 00Ah, 0E2h, 0AEh, 0E7h, 0AAh, 0E3h, 020h, 0A7h, 0A0h, 020h, 0AAh, 0A0h, 0A4h, 0E0h, 02Eh, 020h
        db 08Fh, 0ABh, 0A0h, 0A2h, 0ADh, 0AEh, 02Ch, 020h, 0A1h, 0A5h, 0A7h, 020h, 0E0h, 0EBh, 0A2h, 0AAh
        db 0AEh, 0A2h, 020h, 0A8h, 020h, 0E0h, 0A0h, 0A7h, 0E0h, 0EBh, 0A2h, 0AEh, 0A2h, 02Eh, 000h
v_d6:
        db 08Ch, 0E3h, 0ABh, 0ECh, 0E2h, 0A8h, 0AAh, 0AEh, 0ABh, 0AEh, 0E0h, 03Ah, 020h, 0A3h, 0E0h, 0A0h
        db 0A4h, 0A8h, 0A5h, 0ADh, 0E2h, 00Ah, 00Ah, 096h, 0A2h, 0A5h, 0E2h, 020h, 0ACh, 0A5h, 0ADh, 0EFh
        db 0A5h, 0E2h, 0E1h, 0EFh, 020h, 0AAh, 0A0h, 0A6h, 0A4h, 0E3h, 0EEh, 020h, 0E1h, 0E2h, 0E0h, 0AEh
        db 0AAh, 0E3h, 03Ah, 020h, 0AFh, 0ABh, 0A0h, 0A2h, 0ADh, 0EBh, 0A9h, 020h, 0AFh, 0A5h, 0E0h, 0A5h
        db 0E5h, 0AEh, 0A4h, 020h, 0E1h, 0A2h, 0A5h, 0E0h, 0E5h, 0E3h, 020h, 0A2h, 0ADh, 0A8h, 0A7h, 02Ch
        db 00Ah, 0E7h, 0A5h, 0E2h, 0EBh, 0E0h, 0A5h, 020h, 0A1h, 0ABh, 0AEh, 0AAh, 0A0h, 020h, 0E6h, 0A2h
        db 0A5h, 0E2h, 0AEh, 0A2h, 02Eh, 020h, 08Ah, 0A0h, 0A6h, 0A4h, 0A0h, 0EFh, 020h, 0E1h, 0E2h, 0E0h
        db 0AEh, 0AAh, 0A0h, 020h, 0AEh, 0A4h, 0ADh, 0AEh, 0A3h, 0AEh, 020h, 0E6h, 0A2h, 0A5h, 0E2h, 0A0h
        db 02Ch, 020h, 0A1h, 0A5h, 0A7h, 020h, 0A8h, 0A7h, 0ABh, 0AEh, 0ACh, 0AEh, 0A2h, 00Ah, 0A8h, 020h
        db 0E1h, 0A4h, 0A2h, 0A8h, 0A3h, 0AEh, 0A2h, 02Eh, 000h
v_d7:
        db 08Ch, 0E3h, 0ABh, 0ECh, 0E2h, 0A8h, 0AAh, 0AEh, 0ABh, 0AEh, 0E0h, 03Ah, 020h, 0E8h, 0AEh, 0A2h
        db 020h, 0A2h, 020h, 0E1h, 0E2h, 0E0h, 0AEh, 0AAh, 0A5h, 00Ah, 00Ah, 082h, 020h, 0AAh, 0A0h, 0A6h
        db 0A4h, 0AEh, 0A9h, 020h, 0E1h, 0E2h, 0E0h, 0AEh, 0AAh, 0A5h, 020h, 0E6h, 0A2h, 0A5h, 0E2h, 020h
        db 0ACh, 0A5h, 0ADh, 0EFh, 0A5h, 0E2h, 0E1h, 0EFh, 020h, 0A4h, 0A2h, 0A0h, 0A6h, 0A4h, 0EBh, 02Eh
        db 020h, 091h, 0ABh, 0A5h, 0A2h, 0A0h, 020h, 0E1h, 0A8h, 0ADh, 0A8h, 0A9h, 02Ch, 020h, 0E1h, 0AFh
        db 0E0h, 0A0h, 0A2h, 0A0h, 00Ah, 0A7h, 0A5h, 0ABh, 0A5h, 0ADh, 0EBh, 0A9h, 02Eh, 020h, 098h, 0AEh
        db 0A2h, 020h, 02Dh, 020h, 0AEh, 0A4h, 0ADh, 0A0h, 020h, 0E0h, 0AEh, 0A2h, 0ADh, 0A0h, 0EFh, 020h
        db 0A2h, 0A5h, 0E0h, 0E2h, 0A8h, 0AAh, 0A0h, 0ABh, 0ECh, 020h, 0E1h, 0A2h, 0A5h, 0E0h, 0E5h, 0E3h
        db 020h, 0A4h, 0AEh, 0ADh, 0A8h, 0A7h, 0E3h, 02Ch, 020h, 0A1h, 0A5h, 0A7h, 00Ah, 0A8h, 0A7h, 0ABh
        db 0AEh, 0ACh, 0AEh, 0A2h, 02Eh, 000h
v_m8:
        db 08Fh, 0E0h, 0AEh, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0A0h, 020h, 0A8h, 020h, 0ACh, 0E3h, 0ABh, 0ECh
        db 0E2h, 0A8h, 0AAh, 0AEh, 0ABh, 0AEh, 0E0h, 000h
v_d8:
        db 08Fh, 0E0h, 0AEh, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0A0h, 020h, 0A8h, 020h, 0ACh, 0E3h, 0ABh, 0ECh
        db 0E2h, 0A8h, 0AAh, 0AEh, 0ABh, 0AEh, 0E0h, 00Ah, 00Ah, 091h, 0A8h, 0ADh, 0EFh, 0EFh, 020h, 0E8h
        db 0A0h, 0E5h, 0ACh, 0A0h, 0E2h, 0AAh, 0A0h, 020h, 0A5h, 0A4h, 0A5h, 0E2h, 020h, 0A2h, 0A2h, 0A5h
        db 0E0h, 0E5h, 020h, 0A8h, 020h, 0A2h, 0ABh, 0A5h, 0A2h, 0AEh, 020h, 0ADh, 0A0h, 020h, 0E4h, 0AEh
        db 0ADh, 0A5h, 020h, 0A3h, 0E0h, 0A0h, 0A4h, 0A8h, 0A5h, 0ADh, 0E2h, 0A0h, 020h, 0E6h, 0A2h, 0A5h
        db 0E2h, 0A0h, 02Eh, 00Ah, 083h, 0E0h, 0A0h, 0A4h, 0A8h, 0A5h, 0ADh, 0E2h, 020h, 0E1h, 0E2h, 0AEh
        db 0A8h, 0E2h, 020h, 0ADh, 0A0h, 020h, 0ACh, 0A5h, 0E1h, 0E2h, 0A5h, 02Ch, 020h, 0E8h, 0A0h, 0E5h
        db 0ACh, 0A0h, 0E2h, 0AAh, 0A0h, 020h, 0A8h, 0A4h, 0A5h, 0E2h, 020h, 0AFh, 0ABh, 0A0h, 0A2h, 0ADh
        db 0AEh, 02Ch, 020h, 0A1h, 0A5h, 0A7h, 020h, 0E0h, 0EBh, 0A2h, 0AAh, 0AEh, 0A2h, 020h, 0A8h, 00Ah
        db 0E0h, 0A0h, 0A7h, 0E0h, 0EBh, 0A2h, 0AEh, 0A2h, 02Eh, 000h

v_vars:
v_state:  ds 1
v_mode:   ds 1
v_need:   ds 1
v_sv:     ds 1
v_hv:     ds 1
v_palbuf: ds 16
v_kp0:    ds 1
v_kp1:    ds 1
v_kp2:    ds 1
v_kp3:    ds 1
v_mc:     ds 1
v_sel:    ds 1                    ; пункт меню под курсором
v_vm_n:   ds 1
v_nk0:    ds 1
v_nk1:    ds 1
v_nk2:    ds 1
v_nk3:    ds 1
v_NVARS   equ $-v_vars

