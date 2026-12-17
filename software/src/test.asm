; TEST - проверка устройств платы ComboLite.
;
; Без ОС, с 0100h: из BIOS платы или как .COM. Нужна чистая машина: без ОС и
; квазидиска с данными (тесты их затирают). Портит экран, палитру, квазидиски.
;
; Управление (всё на экране): стрелки вверх и вниз - выбрать строку, ВК - запустить
; ее проверку, F1 - все по порядку (ручные пропускаются), АР2 - сброс.
; Результат в строке: ОК, ОШ и четыре цифры (код, чаще всего адрес сбоя), нет
; (устройства или ответа нет), пусто (еще не запускалась).
;
; Отладка: ячейка 00F0h (вне образа и вне проверки ОЗУ) = номер проверки + 1 запускает ее сама,
; FFh - все.
;
; Проверка - подпрограмма: выход A = 1 (ОК) / 2 (ошибка) / 3 (нет), HL = код.
; Таблица проверок - testtab, по шесть байт: имя, подпрограмма, флаги (разряд 0 -
; ручная: ждет человека, в "все" не входит; разряд 1 - портит экран, список рисуется заново).
;
; Подпрограммы модулей лежат в sw/t_*.inc.
;
; Сборка: npm run devtest -> sw/TEST.COM

VV_CTL  equ 00h
VV_C    equ 01h
VV_B    equ 02h
VMODE   equ 10h                 ; режим 512: разряд 4 порта 02h (знаки 8x16 без растяжки, 64 колонки)
VV_A    equ 03h
PALPORT equ 0Ch
KVAZ1   equ 10h
KVAZ2   equ 11h

AUTO    equ 00F0h
STK     equ 7FF0h               ; стек и переменные сверху; ОЗУ проверяется до MEMTOP
MEMTOP  equ 7C00h

R_OK    equ 1
R_BAD   equ 2
R_NO    equ 3

VROWS   equ 14                  ; строк списка на экране

        .org 100h

        jmp start
        ds 200h-$               ; шрифт 6x10 - с начала страницы (страница на строку)
        .include fontvga.inc

start:  di
        lxi sp,STK
        call hwinit
        mvi a,0C3h              ; RST 7 -> isr, сброс через 0 -> start
        sta 38h
        sta 0
        lxi h,isr
        shld 39h
        lxi h,start
        shld 1

        lxi h,vars              ; переменные кодом: при перезапуске через 0 в образе
        mvi b,NVARS             ; остались бы прежние
zv:     mvi m,0
        inx h
        dcr b
        jnz zv
        lxi h,tres
        mvi b,NT
zr:     mvi m,0
        inx h
        dcr b
        jnz zr
        xra a
        sta AUTO                ; на плате страница 0 после включения не нулевая
        mvi a,1
        sta need
        mvi a,0FFh
        sta sv
        sta kp0                 ; держали клавишу при старте - не переключать
        sta kp1
        sta kp2
        sta kp3

; ---------------------------------------------------------------- кадр
frame:  ei
        hlt
        lxi h,palmenu
        call setpal             ; в обратном ходе, пока луч не пошел по картинке
        call kbd
        lda need
        ora a
        jz fa
        xra a
        sta need
        call draw
fa:     lda AUTO                ; служебный вход для отладки в эмуляторе: ячейка 00F0h
        ora a                   ; = номер проверки + 1 (FFh - все)
        jz fk
        mov b,a
        xra a
        sta AUTO
        mov a,b
        cpi 0FFh
        jz fa1
        cpi NT+1
        jnc fk
        dcr a
        sta cur
        call fixtop
        lda cur
        call runone
        jmp frame
fa1:    call runall
        jmp frame
fk:     lda nk1                 ; АР2 - сброс
        ani 4
        jz fk1
        jmp 0
fk1:    lda nk1                 ; F1 - все
        ani 8
        jz fk2
        call runall
        jmp frame
fk2:    lda nk0                 ; ВК - выбранную
        ani 4
        jz fk3
        lda cur
        call runone
        jmp frame
fk3:    lda nk0                 ; вверх
        ani 20h
        jz fk4
        lda cur
        ora a
        jz frame
        dcr a
        sta cur
        call fixtop
        jmp frame
fk4:    lda nk0                 ; вниз
        ani 80h
        jz fk5
        lda cur
        inr a
        cpi NT
        jnc frame
        sta cur
        call fixtop
        jmp frame
fk5:    lda nk0                 ; влево: в первую колонку
        ani 10h
        jz fk6
        lda cur
        cpi COLH
        jc frame
        sui COLH
        sta cur
        call fixtop
        jmp frame
fk6:    lda nk0                 ; вправо: во вторую
        ani 40h
        jz frame
        lda cur
        cpi COLH
        jnc frame
        adi COLH
        cpi NT
        jc fk7
        mvi a,NT-1
fk7:    sta cur
        call fixtop
        jmp frame

isr:    ret                     ; разбудить HLT, прерывания остаются запрещены

; Железо в исходное: управляющее слово ВВ55, окна квазидисков закрыты, экран без прокрутки.
hwinit: mvi a,0C3h              ; RST 7 -> isr (видео-модуль ставит свой)
        sta 38h
        lxi h,isr
        shld 39h
        mvi a,88h
        out VV_CTL
        mvi a,9Bh               ; разъем ПУ (проверка ВВ55 оставляла режим 80h, выходы AAh)
        out 04h
        xra a
        out 3Bh                 ; горизонтальная прокрутка VGA
        out KVAZ1
        out KVAZ2
        mvi a,0FFh
        out VV_A
        xra a
        sta bdr
        mvi a,VMODE
        out VV_B
        mvi a,30h               ; ВИ53: режим 0 на всех трех счетчиках без счета - выходы молчат
        out 08h                 ; (проверки ВИ53 и звука оставляли режим 2: меандр в динамике)
        mvi a,70h
        out 08h
        mvi a,0B0h
        out 08h
        ret

; Две колонки по COLH строк (весь список виден, прокрутки нет). Позиция пункта A: crow, ibase (0 или 32).
COLH    equ 12
ipos:   mvi b,0
        cpi COLH
        jc ip1
        sui COLH
        mvi b,32
ip1:    adi 2                   ; строка 0 - заголовок, 1 - пусто
        sta crow
        mov a,b
        sta ibase
        sta ccol
        ret

; Курсор переставлен: перерисовать маркеры.
fixtop: jmp drawmark

redraw: mvi a,1
        sta need
        ret

; Маркер ">" у выбранного пункта, у остальных пробел (список целиком не перерисовывается: знак дорог).
drawmark: xra a
dm1:    sta dri
        call ipos
        lda cur
        mov b,a
        lda dri
        cmp b
        mvi a,' '
        jnz dm2
        mvi a,'>'
dm2:    call putc
        lda dri
        inr a
        cpi NT
        jnz dm1
        ret

; ---------------------------------------------------------------- запуск
; Результат у строки A: стереть поле результата (11 знаков, чтобы не залезть на вторую колонку и не выйти за 63-й
; знак: запись правее него попала бы в нулевую страницу ОЗУ), курсор в начало поля.
clrres: call ipos
        lda ibase
        adi 20
        sta ccol
        mvi b,11
clrl1:    push b
        mvi a,' '
        call putc
        pop b
        dcr b
        jnz clrl1
        lda ibase
        adi 20
        sta ccol
        ret

; Подпись "идет" вместо результата у строки rn (длинные проверки: квазидиск 35 с, память 15 с).
showrun: lda rn
        call clrres
        lxi h,s_run
        jmp puts

; Результат строки A из tres/tinf: только эта строка, остальной экран не трогается.
drawres: sta dr_n
        call clrres
        lda dr_n
        mov e,a
        mvi d,0
        lxi h,tres
        dad d
        mov a,m
        cpi R_OK
        jz dr_ok
        cpi R_BAD
        jz dr_bad
        cpi R_NO
        jz dr_no
        ret
dr_ok:  lxi h,s_ok
        jmp puts
dr_no:  lxi h,s_no
        jmp puts
dr_bad: lxi h,s_bad
        call puts
        lda dr_n
        add a
        mov e,a
        mvi d,0
        lxi h,tinf
        dad d
        mov e,m
        inx h
        mov d,m
        xchg
        jmp phex4

; A - номер: выполнить, записать результат, перерисовать только его строку (а экран целиком - только
; если проверка его испортила: флаг 2 - память, флаг 1 - ручные рисуют свой экран).
runone: sta rn
        call showrun            ; "идет" в строке пункта
        lda rn
        call entry              ; HL - запись таблицы
        mov e,m
        inx h
        mov d,m                 ; DE - имя (на экране не используется)
        inx h
        mov e,m
        inx h
        mov d,m                 ; DE - подпрограмма
        xchg
        lxi d,ro1
        push d
        pchl
ro1:    di                      ; ручные проверки возвращаются с EI, кадр до hwinit пошел бы чужим вектором
        push psw
        push h
        call hwinit
        xra a
        sta 8000h               ; проверка квазидиска оставляет там 55h/AAh: четыре точки в углу экрана
        mvi a,0FFh              ; клавиши, которые держали при выходе (АР2 из ручной проверки), не считать новыми
        sta kp0
        sta kp1
        sta kp2
        sta kp3
        lda rn
        add a
        mov e,a
        mvi d,0
        lxi h,tinf
        dad d
        mov b,h
        mov c,l
        pop h
        mov a,l
        stax b
        inx b
        mov a,h
        stax b
        pop psw
        lxi h,tres
        lxi d,0
        push psw
        lda rn
        mov e,a
        dad d
        pop psw
        ani 3                   ; результат только 0..3: иначе summary выйдет за счетчики
        jz ro_k                 ; 0 - отмена или проверка без вердикта: прежний результат остается
        mov m,a
ro_k:
        lda rn
        call entry
        inx h
        inx h
        inx h
        inx h
        mov a,m
        ani 3
        jz ro2
        ani 2                   ; флаг 2 (память): экран испорчен, список заново сразу
        jz ro3
        xra a
        sta need
        jmp draw
ro3:    mvi a,1                 ; ручная: список заново в кадре
        sta need
        ret
ro2:    lda rn
        call drawres
        jmp summary

; Все по порядку, кроме ручных. Маркер идет за проверкой, в конце встает на прежнее место, под списком итог.
runall: lda cur
        sta ra_cur
        call sumclr
        xra a
ra1:    sta ra
        call entry
        inx h
        inx h
        inx h
        inx h
        mov a,m                 ; флаги
        ani 1
        jnz ra2
        lda ra
        sta cur
        call drawmark
        lda ra
        call runone
        call ra_ab              ; АР2, зажатая во время проверки, прерывает "все"
        jnz ra_end
ra2:    lda ra
        inr a
        cpi NT
        jnz ra1
ra_end: lda ra_cur
        sta cur
        call drawmark
        jmp summary

; Z сброшен - АР2 сейчас нажата (прямой опрос ряда 1, без фронтов kbd).
ra_ab:  mvi a,8Ah
        out VV_CTL
        mvi a,0FDh
        out VV_A
        in VV_B
        cma
        mov b,a
        mvi a,88h
        out VV_CTL
        lda sv
        out VV_A
        mvi a,VMODE
        out VV_B
        mov a,b
        ani 4
        ret

; A - номер -> HL - запись таблицы (шесть байт).
entry:  mov l,a
        mvi h,0
        mov d,h
        mov e,l
        dad h                   ; 2n
        dad d                   ; 3n
        dad h                   ; 6n
        lxi d,testtab
        dad d
        ret

; ---------------------------------------------------------------- клавиши
; Ряды матрицы: 0 - ТАБ ПС ВК ЗБ влево вверх вправо вниз; 1 - ... СТР АР2 F1; 2, 3 - цифры.
; Порт A - он же регистр прокрутки, поэтому сразу после опроса прокрутка возвращается
; на место. Новые нажатия - в nk0..nk3.
kbd:    mvi a,8Ah
        out VV_CTL
        mvi a,0FEh
        out VV_A
        in VV_B
        cma
        mov b,a
        mvi a,0FDh
        out VV_A
        in VV_B
        cma
        mov c,a
        mvi a,0FBh
        out VV_A
        in VV_B
        cma
        mov d,a
        mvi a,0F7h
        out VV_A
        in VV_B
        cma
        mov e,a
        mvi a,88h
        out VV_CTL
        lda sv
        out VV_A
        lda bdr                 ; бордюр, который держит проверка (kbd обнулял его, на экране были линии)
        ori VMODE
        out VV_B
        lda kp0
        cma
        ana b
        sta nk0
        mov a,b
        sta kp0
        lda kp1
        cma
        ana c
        sta nk1
        mov a,c
        sta kp1
        lda kp2
        cma
        ana d
        sta nk2
        mov a,d
        sta kp2
        lda kp3
        cma
        ana e
        sta nk3
        mov a,e
        sta kp3
        ret

; ---------------------------------------------------------------- палитра
; Медленно, как МикроДОС: ячейка пишется по ходу луча, нужна выдержка.
setpal: mvi b,0
sp1:    mov a,b
        ori VMODE               ; индекс палитры, разряд 4 - режим 512
        out VV_B
        mov a,m
        out PALPORT
        xthl
        xthl
        inx h
        inr b
        mov a,b
        cpi 16
        jnz sp1
        mvi a,VMODE
        out VV_B
        ret

; Фон синий, все остальные цвета белые (текст - во всех четырех плоскостях).
palmenu: db 080h,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh
        db 0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh

; ---------------------------------------------------------------- экран
; Экран в ноль: 16 тысяч слов через стек (быстрее раз в пять). Прерывания запрещены.
blank:  lxi h,0
        dad sp
        shld bl_sp
        lxi sp,0
        lxi h,0
        lxi b,2048
bl1:    push h
        push h
        push h
        push h
        push h
        push h
        push h
        push h
        dcx b
        mov a,b
        ora c
        jnz bl1
        lhld bl_sp
        sphl
        ret
bl_sp:  ds 2

; Знак A в ячейку (ccol, crow): шрифт IBM VGA 8x16 (FONTV, tools/mkvgafont.py), режим 512: 63 колонки x 16 строк.
; Позиция плоскости - две точки (левая из E000h/C000h, правая из A000h/8000h), знак из 8 точек - 4 позиции, то
; есть полубайт плоскости: колонка c занимает позиции 4c + 4 .. 4c + 7, слева поле в 4 позиции. Сторона знака
; (левые точки 0, 2, 4, 6 или правые 1, 3, 5, 7) - полубайт на строку шрифта, он ложится в байт плоскости
; B = c / 2 + 0 ... целиком (без перехода через байт), в старший полубайт при четной позиции, иначе в младший.
; Цвет фиксирован: знак 3 (обе плоскости пары), фон 0. Верхняя строка памяти ряда r - 255 - 16 r.
pc_code: ds 1
pc_b:   ds 1
pc_nib: ds 1                    ; 0 - старший полубайт байта, 1 - младший
pc_y:   ds 1
pc_side: ds 1
pc_k:   ds 1
pc_fp:  ds 1
pc_h1:  ds 1
pc_h2:  ds 1

putc:   sta pc_code
        lda ccol                ; позиция p = 4 c + 4 -> байт p / 8 = (c + 1) / 2, полубайт (c + 1) & 1
        inr a
        mov b,a
        rrc
        ani 7Fh
        sta pc_b
        mov a,b
        ani 1
        sta pc_nib
        lda crow
        add a
        add a
        add a
        add a
        cma
        sta pc_y
        xra a
        sta pc_side
pcs:    lda pc_side
        ora a
        jnz pcr
        mvi a,0E0h
        sta pc_h1
        mvi a,0C0h
        sta pc_h2
        mvi a,FONTV/256
        jmp pcg
pcr:    mvi a,0A0h
        sta pc_h1
        mvi a,80h
        sta pc_h2
        mvi a,FONTV/256+16
pcg:    sta pc_fp
        xra a
        sta pc_k
pcl:    lda pc_fp               ; байт строки шрифта: страница fp + k, код
        mov h,a
        lda pc_k
        add h
        mov h,a
        lda pc_code
        mov l,a
        mov b,m                 ; B - четыре точки в старшем полубайте
        lda pc_nib
        ora a
        mvi c,0Fh               ; C - маска оставляемого, D - ... считаем ниже
        jz pc_hi
        mov a,b                 ; младший полубайт: сдвинуть вправо на 4
        rrc
        rrc
        rrc
        rrc
        ani 0Fh
        mov b,a
        mvi c,0F0h              ; оставить старший полубайт
        jmp pc_wr
pc_hi:  mvi c,0Fh               ; оставить младший полубайт
pc_wr:  lda pc_y
        mov e,a
        lda pc_k
        mov d,a
        mov a,e
        sub d
        mov e,a                 ; E - строка памяти
        lda pc_h1
        mov h,a
        lda pc_b
        add h
        mov h,a
        mov l,e
        mov a,m
        ana c
        ora b
        mov m,a
        mov d,a
        lda pc_h2
        mov h,a
        lda pc_b
        add h
        mov h,a
        mov m,d
        lda pc_k
        inr a
        sta pc_k
        cpi 16
        jnz pcl
        lda pc_side
        inr a
        sta pc_side
        cpi 2
        jnz pcs
        lda ccol
        inr a
        sta ccol
        ret

; Строка HL (CP866, 0 - конец, 0Ah - в начало следующей строки) с места (ccol, crow).
puts:   mov a,m
        inx h
        ora a
        rz
        cpi 0Ah
        jz pnl
        push h
        call putc
        pop h
        jmp puts
pnl:    xra a
        sta ccol
        lda crow
        inr a
        sta crow
        jmp puts

; Два шестнадцатеричных знака из A.
phex2:  push psw
        rrc
        rrc
        rrc
        rrc
        call phex1
        pop psw
phex1:  ani 0Fh
        adi 30h
        cpi 3Ah
        jc phx
        adi 7
phx:    push h
        call putc
        pop h
        ret

; Четыре знака из HL (в HL после вызова - прежнее).
phex4:  push h
        mov a,h
        call phex2
        pop h
        push h
        mov a,l
        call phex2
        pop h
        ret

; A - строка, B - столбец -> курсор текста.
at:     sta crow
        mov a,b
        sta ccol
        ret

; ---------------------------------------------------------------- список
draw:   call blank
        xra a
        sta ccol
        sta crow
        lxi h,t_title
        call puts
        mvi a,15
        sta crow
        xra a
        sta ccol
        lxi h,t_hint
        call puts
        xra a
dr1:    sta drn
        call ipos
        lda cur
        mov b,a
        lda drn
        cmp b
        mvi a,' '
        jnz dr2
        mvi a,'>'
dr2:    call putc
        lda drn
        call entry
        mov e,m
        inx h
        mov d,m
        xchg
        call puts               ; имя
        lda drn
        call drawres
dr9n:   lda drn
        inr a
        cpi NT
        jnz dr1
        jmp summary

; Итог под списком (строка 14): сколько проверок ОК, ошибок и "нет"; пока ничего не запускали - пусто.
sumclr: mvi a,14
        sta crow
        xra a
        sta ccol
        mvi b,63
scl1:    push b
        mvi a,' '
        call putc
        pop b
        dcr b
        jnz scl1
        ret

summary: xra a
        sta sm_c
        sta sm_c+1
        sta sm_c+2
        lxi h,tres
        mvi b,NT
smq1:    mov a,m
        inx h
        ora a
        jz smq2
        dcr a
        mov e,a
        mvi d,0
        push h
        lxi h,sm_c
        dad d
        inr m
        pop h
smq2:    dcr b
        jnz smq1
        lda sm_c
        mov b,a
        lda sm_c+1
        ora b
        mov b,a
        lda sm_c+2
        ora b
        jz sumclr               ; ничего не запускали: строка пуста
        mvi a,14
        sta crow
        xra a
        sta ccol
        lxi h,t_sum1
        call puts
        lda sm_c
        call pdec2
        lxi h,t_sum2
        call puts
        lda sm_c+1
        call pdec2
        lxi h,t_sum3
        call puts
        lda sm_c+2
        jmp pdec2

; A (0..99) - два десятичных знака, старший нуль пробелом.
pdec2:  mvi b,0
pdq1:    cpi 10
        jc pdq2
        sui 10
        inr b
        jmp pdq1
pdq2:    push psw
        mov a,b
        ora a
        mvi a,' '
        jz pdq3
        mov a,b
        adi 30h
pdq3:    call putc
        pop psw
        adi 30h
        jmp putc
sm_c:   ds 3

; ---------------------------------------------------------------- таблица проверок
testtab:
        dw n_mem, t_mem
        db 2,0
        dw n_kd1, t_kd10
        db 0,0
        dw n_kd2, t_kd11
        db 0,0
        dw n_pit, t_pit
        db 0,0
        dw n_uart, t_uart
        db 0,0
        dw n_fdc, t_fdc
        db 0,0
        dw n_fdd, t_fdd
        db 0,0
        dw n_hdd, t_hdd
        db 0,0
        dw n_chan, t_chan
        db 0,0
        dw n_ppi, t_ppi
        db 0,0
        dw n_ay, t_ay
        db 0,0
        dw n_mix, t_mix
        db 0,0
        dw n_pcm, t_pcm
        db 0,0
        dw n_cpy, t_cpy
        db 0,0
        dw n_blit, t_blit
        db 0,0
        dw n_vid, t_vid
        db 1,0
        dw n_kbd, t_kbd
        db 1,0
        dw n_fdw, t_fdw
        db 1,0
        dw n_mouse, t_mouse
        db 1,0
        dw n_joy, t_joy
        db 1,0
        dw n_bl, t_bl
        db 1,0
        dw n_dbuf, t_dbuf
        db 1,0
        dw n_net, t_net
        db 1,0
        dw n_snd, t_snd
        db 1,0
NT      equ ($-testtab)/6
        .if NT/25
        .error "TEST: more than 24 items, the list needs a third column"
        .endif

        .include t_mem.inc
        .include t_kd.inc
        .include t_pit.inc
        .include t_uart.inc
        .include t_fdc.inc
        .include t_hdd.inc
        .include t_chan.inc
        .include t_ppi.inc
        .include t_ay.inc
        .include t_mix.inc
        .include t_pcm.inc
        .include t_blit.inc
        .include vidmod.inc
        .include t_hid.inc
        .include t_kbd.inc
        .include t_fdw.inc
        .include t_net.inc
        .include t_dbuf.inc
        .include t_bl.inc
        .include t_snd.inc

        .include teststr.inc

vars:
need:   ds 1
sv:     ds 1
kp0:    ds 1
kp1:    ds 1
kp2:    ds 1
kp3:    ds 1
nk0:    ds 1
nk1:    ds 1
nk2:    ds 1
nk3:    ds 1
ccol:   ds 1
crow:   ds 1
hi:     ds 1
lo0:    ds 1
gptr:   ds 2
cur:    ds 1
top:    ds 1
ibase:  ds 1
ticks:  ds 2
rn:     ds 1
ra:     ds 1
ra_cur: ds 1
dr_n:   ds 1
dri:    ds 1
drn:    ds 1
bdr:    ds 1                    ; цвет бордюра в разрядах 3..0 порта 02h, пока работает проверка
NVARS   equ $-vars
tres:   ds 40                   ; результат каждой проверки (до 40)
tinf:   ds 80                   ; код каждой проверки
imgend:
        .if imgend/7000h
        .error "TEST: image reached the buffers at 7000h"
        .endif
        ; буферы проверок (t_hdd, t_fdw) - с 7000h: образ должен кончаться ниже
