; Текст на экране 80x25: знаки цепочками (runbuf -> seg), стирание, прокрутка
; области (top..bot) регистром или копированием строк, курсор. Общее у TERM.COM
; и IRC.COM. Нужны от программы: row, col, wrapn, attr, battr, top, bot, FIXROWS
; и fixbuf (FIXROWS*1280 байт: столько строк под областью — картинкой),
; TOPGAP (0 — запасные 6 строк растра под строкой 24, 6 — над строкой 0),
; rlast (последняя строка терминала: ниже курсор не уходит), pchook и lfhook
; (знак встал, строка кончилась; TERM — ret), run_*, runbuf,
; bl_*, sct, scb, cur_r, cur_c, cvis. Строки 0..24 здесь — строки экрана: что
; ниже rlast, прокрутка области переставляет вместе с остальным «вне».

; Верхняя строка памяти строки экрана A: scroll - TOPGAP - 10A (A до 26:
; строки 25 и 26 — под экраном, для прокрутки). Портит B, C.
rowy:   add a
        mov c,a
        add a
        add a
        add c
        mov c,a
        lda scroll
        .if TOPGAP
        sui TOPGAP
        .endif
        sub c
        ret

; Накопленная цепочка знаков — на экран.
rflush: lda run_n
        ora a
        rz
        call cuoff
        lda run_r
        sta dr
        lda run_c
        sta dc
        lda run_n
        sta dn
        sta sg_n
        lda run_a
        sta dat
        xra a
        sta run_n
        lxi h,runbuf
        jmp seg

; Строка A, колонки B..C — пробелами цвета battr.
blank:  sta bl_r
        mov a,b
        sta bl_c
        mov a,c
        sub b
        inr a
        sta bl_n
        call rflush
        call cuoff
        lxi h,runbuf            ; цепочки уже нет — runbuf под пробелы
        mvi b,80
        mvi a,' '
        call fillb
        lda bl_r
        sta dr
        lda bl_c
        sta dc
        lda bl_n
        sta dn
        sta sg_n
        lda battr
        sta dat
        lxi h,runbuf
        jmp seg

; Строка A целиком пустая. Фон чёрный — нулями (быстрее), иначе пробелами.
blankrow:
        mov b,a
        lda battr
        ani 0Ch
        mov a,b
        mvi b,0
        mvi c,79
        jnz blank
; Строка экрана A — нулями во всех плоскостях.
vzero:  push psw
        call rflush
        call cuoff
        pop psw
        call rowy
        mov e,a
vzc:    mvi h,80h               ; E — верхняя строка памяти
vz1:    mov l,e
        mvi b,10
        xra a
vz2:    mov m,a
        dcr l
        dcr b
        jnz vz2
        inr h
        jnz vz1
        ret

; Строку экрана A — в буфер HL (1280 байт: 128 страниц по 10), HL — за ним.
vsave:  push h
        call rowy
        pop d
        mov c,a
        mvi h,80h
vs1:    mov l,c
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        mov a,m
        stax d
        inx d
        dcr l
        inr h
        jnz vs1
        xchg
        ret
; Строку экрана A -> в строку C, все плоскости.
vcopy:  push b
        call rowy
        pop b
        mov e,a
        mov a,c
        push d
        call rowy
        pop d
        mov d,a                 ; E — откуда, D — куда (верхние строки памяти)
        mvi h,80h
vcp1:   mvi b,10
        push d
vcp2:   mov l,e
        mov a,m
        mov l,d
        mov m,a
        dcr e
        dcr d
        dcr b
        jnz vcp2
        pop d
        inr h
        jnz vcp1
        ret

; Весь экран пустым. Фон чёрный — видеопамять нулями разом.
cls:    xra a
        sta run_n               ; недорисованное всё равно стирается
        lda battr
        ani 0Ch
        jnz cls2
        sta cvis                ; курсора больше нет
        di
        lxi h,0
        lxi b,4000h
        call clrstk
        ei
        ret
cls2:   xra a
cls3:   push psw
        call blankrow
        pop psw
        inr a
        cpi 25
        jc cls3
        ret

; B байт A с HL.
fillb:  mov m,a
        inx h
        dcr b
        jnz fillb
        ret

; Перевод строки: на нижней строке области — прокрутка области.
lf:     call lfhook             ; строка кончилась (IRC — в историю ленты)
        lda bot
        mov b,a
        lda rlast
        mov c,a
        lda row
        cmp b
        jz lf1
        cmp c
        rnc
        inr a
        sta row
        ret
lf1:    lda top
        mov b,a
        lda bot
        mov c,a
        jmp sup

; Знак шрифта A — на место курсора: в цепочку, если она продолжается (та же
; строка, следующая колонка, тот же цвет), иначе прежнюю — на экран.
putc:   mov c,a
        lda wrapn
        ora a
        jz pu1
        xra a
        sta wrapn
        sta col
        push b
        call lf
        pop b
pu1:    lda run_n
        ora a
        jz pu3
        mov b,a
        lda run_r
        mov d,a
        lda row
        cmp d
        jnz pu2
        lda run_c
        add b
        mov d,a
        lda col
        cmp d
        jnz pu2
        lda run_a
        mov d,a
        lda attr
        cmp d
        jz pu4
pu2:    push b
        call rflush
        pop b
pu3:    lda row
        sta run_r
        lda col
        sta run_c
        lda attr
        sta run_a
        xra a
        sta run_n
pu4:    lda run_n
        mov e,a
        mvi d,0
        lxi h,runbuf
        dad d
        mov m,c
        inr a
        sta run_n
        call pchook             ; знак C в строке row, колонке col (IRC — копия)
        lda col
        cpi 79
        jz pu5
        inr a
        sta col
        ret
pu5:    mvi a,1
        sta wrapn
        ret

; ---------------------------------------------------------------- прокрутка области
; Вверх на строку: B — верх, C — низ. Регистром, если строк вне области
; меньше, чем в ней: строки над областью переставить копированием, строки под
; ней (не больше FIXROWS: строка состояния, ввода) — под лучом (bsup). Строк
; под областью больше (vim на BBS держит под ней строку файла и команд): свои
; FIXROWS — под лучом, а строки приложения — копированием после сдвига, и на
; кадр-другой они съезжают. Под лучом их не успеть: каждая — ещё 31 тыс.
; тактов в том же окне (2 строки приложения + своя + стирание = 114 тыс. на
; ~62), а заранее в старом кадре их новую память не тронуть — её показывает
; луч до самого конца кадра. Нет — копированием строк самой области.
sup:    mov a,b
        sta sct
        mov a,c
        sta scb
        call rflush
        call cuoff
        lda sct
        ora a
        jnz rsu1
        lda scb
        cpi 24
        jz rsf                  ; весь экран: под областью строк нет
rsu1:   call scost
        jnc rsu5
        lda sct                 ; до прокрутки: над областью — на строку ниже
rsu2:   ora a
        jz rsu3
        dcr a
        mov c,a
        inr c
        push psw
        call vcopy
        pop psw
        jmp rsu2
rsu3:   lda scb                 ; под областью до FIXROWS строк — под лучом
        cpi 24-FIXROWS
        jnc rsf
        push psw                ; больше (vim: строка состояния и команд над
        mvi a,24-FIXROWS        ; строкой TERM): свои FIXROWS — под лучом, как
        sta scb                 ; будто область до 24-FIXROWS, а строки между —
        call bsup               ; копированием после сдвига. Всё под лучом не
        pop psw                 ; успеть: 3-4 строки по 31 тыс. на 62 тыс. окна
        sta scb
        mvi a,23-FIXROWS        ; после: между — на строку ниже
rsu4:   mov b,a
        lda scb
        dcr a
        cmp b
        jz rsu4a                ; дошли до scb-1
        mov a,b
        mov c,a
        inr c
        push psw
        call vcopy
        pop psw
        dcr a
        jmp rsu4
rsu4a:  lda scb
        jmp blankrow
rsf:    call bsup
        lda battr               ; новая строка scb уже пустая, если фон чёрный
        ani 0Ch
        rz
        lda scb
        jmp blankrow
rsu5:   lda sct                 ; копированием: строки t+1..b — на строку выше
rsu6:   mov b,a
        lda scb
        cmp b
        jz rsu7
        mov a,b
        mov c,a
        inr a
        push psw
        call vcopy
        pop psw
        jmp rsu6
rsu7:   lda scb
        jmp blankrow

; Вниз на строку: B — верх, C — низ.
sdn:    mov a,b
        sta sct
        mov a,c
        sta scb
        call rflush
        call cuoff
        lda sct
        ora a
        jnz rsd1
        lda scb
        cpi 24
        jz rsdf                 ; весь экран
rsd1:   call scost
        jnc rsd5
        lda scb                 ; под областью до FIXROWS строк — под лучом
        cpi 24-FIXROWS
        jnc rsdf
        lda scb                 ; до прокрутки: строки между областью и своими
rsd2:   inr a                   ; FIXROWS — на строку выше (копированием)
        cpi 25-FIXROWS
        jnc rsd3
        mov c,a
        dcr c
        push psw
        call vcopy
        pop psw
        jmp rsd2
rsd3:   lda scb                 ; свои FIXROWS — под лучом
        push psw
        mvi a,24-FIXROWS
        sta scb
        call bsdn
        pop psw
        sta scb
rsd3a:  xra a                   ; после: над областью — на строку выше
rsd4:   mov b,a
        lda sct
        cmp b
        jz rsd4a
        mov a,b
        mov c,a
        inr a
        push psw
        call vcopy              ; строка a+1 -> a
        pop psw
        jmp rsd4
rsd4a:  lda sct
        jmp blankrow
rsdf:   call bsdn
        lda sct
        ora a
        jnz rsd3a               ; над областью строки есть — их на строку выше
        lda battr               ; новая строка 0 уже пустая, если фон чёрный
        ani 0Ch
        rz
        xra a
        jmp blankrow
rsd5:   lda scb                 ; копированием: строки b-1..t — на строку ниже
rsd6:   mov b,a
        lda sct
        cmp b
        jz rsd7
        mov a,b
        mov c,a
        dcr a
        push psw
        call vcopy
        pop psw
        jmp rsd6
rsd7:   lda sct
        jmp blankrow

; ---------------------------------------------------------------- прокрутка под лучом
; Регистр прокрутки сдвигает весь экран, а строки под областью (scb+1..24, не
; больше FIXROWS) и запасные 6 строк растра должны стоять на месте ни на одном
; кадре не дрогнув. Их картинку (fixbuf, снимок перед прокруткой) кладём на
; новое место, открывшуюся строку ленты стираем — и каждую такую запись
; делаем, когда луч уже прошёл её память в старом кадре, но ещё не дошёл до неё
; в новом. Счётчик строк берёт порт A один раз на кадр (за 6 тактов до строки
; 0 картинки, v06x и vector06cc), так что половина экрана со своей прокруткой
; машине недоступна.
;
; Время — от прерывания кадра: строка картинки v — через 7674 + 192v тактов
; (40 строк обратного хода и бордюра). Строки текста 0..24 — со строки
; TOPGAP; запасные 6 строк — под строкой 24 (TOPGAP = 0) или над строкой 0
; (TOPGAP = 6).
;
; Вверх (прокрутка -10): строка r встаёт в память строки r+1. Под лучом
; нового кадра (быстрый обработчик, сразу после прерывания, ~200 тактов):
; стереть память первой неподвижной (станет строкой scb) — 12,5 тыс. тактов,
; положить неподвижные — по 30,7 тыс. на строку, поле — 8,4 тыс. Строке scb
; луч нужен через 7674 + 192 x 10scb тактов, следующим — на 1920 позже. Так
; влезает одна неподвижная строка (TERM, GOPHER, MP3: 51,6 тыс. из 53,7). Две
; (IRC, CLAUDE) — только с полем сверху: последняя неподвижная встаёт тогда в
; память старых строк 0..9, их луч прошёл в начале старого кадра, и её кладём
; ещё в старом кадре (bwait) — в новом остаётся 12,5 + 30,7 тыс.
;
; Вниз (прокрутка +10): строка r встаёт в память строки r-1, верх экрана — в
; память старых строк 246..255. С полем снизу там 4 строки строки 24 и 6
; пустых: 4 стереть до строки 0 картинки (6,6 тыс. из 7,4 за быстрым
; обработчиком), потом неподвижные и поле. С полем сверху стирать там 10 строк
; (12,5 тыс. — до строки 0 не успеть), и две неподвижные не влезают тоже:
; 74 тыс. работы на 62 тыс. окна, считая и начало ещё в старом кадре; одно
; стирание 10 строк (12,3 тыс.) не влезает в своё окно (10,7 тыс. от прохода
; лучом строки 255 до строки 0). Выход — пустая строка 24 (bslz = 1, ручается
; программа): её память и так нули, стирать наверху нечего, а на её новое
; место — стирание вместо картинки: 31 + 12,5 тыс., к 43,5 при сроках 53,0 и
; 54,9. IRC и CLAUDE так листают историю назад: строка ввода на это время
; пустая (набирать в истории нельзя — клавиша возвращает к живой ленте).
; Без bslz — как получится: строка ввода вовремя, верх экрана (~40% страниц)
; и строка состояния (~30%) на кадр с остатками старого.

; Вверх на строку: область sct..scb, под ней f = 24 - scb строк.
bsup:   call bsnap
        lda scb
        inr a
        call rowy
        sta bs_z                ; память строки scb+1 — новая строка scb
        lda scb
        adi 2
        call rowy
        sta bs_l                ; новое место первой неподвижной: память строки scb+2
        lda scroll
        .if TOPGAP
        sui 10                  ; новое поле: память старых строк 10..15
        sta bs_m
        ei
        hlt                     ; старый кадр: луч — в обратном ходе
        call bwait              ; ... и прошёл строку 9 картинки
        di
        lda bs_f
        ora a
        jz bsu1
        call bslast             ; последняя неподвижная — в память старых 0..9
        mov c,a
        call vloadt
        jmp bsu2
bsu1:   lda bs_z                ; f = 0: открывшаяся строка 24 — там же
        mvi b,10
        call zrun
bsu2:   lda bs_m
        mvi b,6
        call zrun
        .else
        sui 4                   ; новое поле: память S-260 — старых 4..9
        sta bs_m
        .endif
        di
        lda scroll
        sui 10
        sta scroll
        lda bs_z
        mvi b,10
        call zprep
        call bsync              ; новый кадр
        lda bs_f
        .if TOPGAP
        ora a
        jz bsdone               ; f = 0: всё уже на месте
        call zgo
        lda bs_f
        dcr a                   ; последняя — уже на месте
        .else
        call zgo
        lda bs_f
        .endif
        lxi h,fixbuf
        call bsload
        .if TOPGAP
        .else
        lda bs_m
        mvi b,6
        call zrun
        .endif
bsdone: call kbscan
        ei
        ret

; Вниз на строку: область sct..scb (строки над ней переставит вызывающий).
bsdn:   call bsnap
        lda scb
        call rowy
        sta bs_l                ; новое место первой неподвижной: память строки scb
        .if TOPGAP
        .else
        mvi a,24
        call rowy
        sta bs_m                ; новое поле: память строк 240..245 (верх строки 24)
        .endif
        di
        lda scroll
        adi 10
        sta scroll
        .if TOPGAP
        lda bslz                ; строка 24 пуста (программа ручается)?
        ora a
        jz bsd1
        lda bs_f
        ora a
        jz bsd1
        call bslast             ; тогда её память (новый верх) уже нули: стирать
        mvi b,10                ; нечего, а её новое место — просто стереть
        call zprep
        call bsync
        lda bs_f                ; сперва строка состояния: 31 тыс. к 53,0
        dcr a
        lxi h,fixbuf
        call bsload
        call zgo                ; строка 24: 12,5 тыс. к 54,9
        jmp bsdone
bsd1:   mvi b,10                ; новые поле и верх строки 0: старые 246..255
        .else
        mvi b,4                 ; новый верх строки 0: старые 246..249
        .endif
        call zprep
        call bsync
        call zgo                ; до строки 0 картинки
        .if TOPGAP
        lda bs_f                ; не успеть: сперва строка ввода (24) — она стоит,
        ora a                   ; строка состояния над ней и так меняется
        jz bsdone
        call bslast
        mov c,a
        call vloadt
        lda bs_f
        dcr a
        lxi h,fixbuf
        call bsload
        .else
        lda bs_f
        lxi h,fixbuf
        call bsload
        lda bs_m
        mvi b,6
        call zrun
        .endif
        jmp bsdone

; Новая прокрутка — к следующему кадру: прерывания запрещены, scroll новый.
; Быстрый обработчик ставит её в порт A, а после него — сразу назад, тоже
; при запрещённых прерываниях. EI откладывает приём кадра до HLT; кадр,
; пришедший раньше, при DI пропадает, и порт A держит старую прокрутку —
; старый кадр целиком, без перекоса.
bsync:  mvi a,1
        sta isrq
        ei
        hlt
        di
        ret

; f = 24 - scb, строки scb+1..24 -> fixbuf.
bsnap:  lda scb
        cma
        adi 25
        sta bs_f
        lxi h,fixbuf
        lda scb
bsn1:   inr a
        cpi 25
        rnc
        push psw
        call vsave
        pop psw
        jmp bsn1

; A строк картинки с HL — в память bs_l, bs_l-10, ... (прерывания запрещены).
bsload: ora a
        rz
        push psw
        lda bs_l
        mov c,a
        sui 10
        sta bs_l
        call vloadt
        pop psw
        dcr a
        jmp bsload

        .if TOPGAP
; Последняя из f неподвижных: HL — её картинка, A — новое место.
bslast: lda bs_f
        mov b,a
        lxi h,fixbuf-1280
        lxi d,1280
        lda bs_l
        adi 10
bsl1:   dad d
        sui 10
        dcr b
        jnz bsl1
        ret

; После прерывания — пока луч не пройдёт строку 9 картинки (9530 тактов от
; прерывания); обработчик кадра с опросом клавиатуры сам берёт больше BWISR.
BWISR   equ 2400
bwait:  lxi d,(9700-BWISR)/32
bw1:    dcx d                   ; 32 такта
        mov a,d
        ora e
        jnz bw1
        ret
        .endif

; Буфер HL (как у vsave) -> 10 строк памяти сверху от строки C во всех
; плоскостях, HL — за буфером. Через POP: по 10 байт на страницу, сверху
; вниз; строка в странице кольцом (DCR L), край страницы не страшен.
; Прерывания запрещены. 30,7 тыс. тактов.
vloadt: xchg
        lxi h,0
        dad sp
        shld vf_sp
        xchg
        sphl                    ; SP — по буферу
        mvi h,80h
vlt1:   mov l,c
        pop d
        mov m,e
        dcr l
        mov m,d
        dcr l
        pop d
        mov m,e
        dcr l
        mov m,d
        dcr l
        pop d
        mov m,e
        dcr l
        mov m,d
        dcr l
        pop d
        mov m,e
        dcr l
        mov m,d
        dcr l
        pop d
        mov m,e
        dcr l
        mov m,d
        inr h
        jnz vlt1
        lxi h,0
        dad sp
        xchg                    ; DE — за буфером
        lhld vf_sp
        sphl
        xchg
        ret

; Стереть B строк памяти (чётное, 2..10) сверху от строки A (нечётной: регистр
; прокрутки нечётный, строки текста — по 10) во всех 128 страницах. PUSH
; пишет пару (чётная, нечётная) — край страницы между FFh и 00h её не режет.
; Тело строит zprep (8 страниц подряд: SPHL, PUSH B x B/2, INR H; JNZ),
; проходит zgo (прерывания запрещены): 49,5 такта на страницу на 4 строки,
; 97,5 — на 10. Тело — в runbuf: цепочки знаков на время прокрутки нет.
;
; Перенос: строки идут через 00h к FFh той же страницы. PUSH с SP = H:(верх+1)
; пишет низ страницы H и, перейдя край, верх страницы H-1 — те же строки
; соседней. Проход тогда — со страницы 81h (вход в тело со второй), низ 80h
; — отдельно (zp_pre пар), верх FFh — с SP = 0000h (zp_post пар).
zrun:   call zprep
zgo:    lxi h,0
        dad sp
        shld zp_sp
        lxi b,0
        lda zp_l
        mov l,a
        lda zp_pre
        ora a
        jz zg2
        mvi h,80h
        sphl
zg1:    push b
        dcr a
        jnz zg1
zg2:    lda zp_h
        mov h,a
zjmp:   jmp runbuf              ; вход в тело (zprep)
zg3:    lda zp_post
        ora a
        jz zg5
        lxi h,0
        sphl
zg4:    push b
        dcr a
        jnz zg4
zg5:    lhld zp_sp
        sphl
        ret

zprep:  sta zp_t
        inr a
        sta zp_l
        mov a,b
        ora a
        rar
        mov c,a                 ; C — пар на страницу
        lxi h,runbuf
        mvi d,8
zpr1:   mvi m,0F9h              ; SPHL
        inx h
        mov e,c
zpr2:   mvi m,0C5h              ; PUSH B
        inx h
        dcr e
        jnz zpr2
        mvi m,24h               ; INR H
        inx h
        dcr d
        jnz zpr1
        mvi m,0C2h              ; JNZ runbuf
        inx h
        mvi m,runbuf & 0FFh
        inx h
        mvi m,runbuf / 256
        inx h
        mvi m,0C3h              ; JMP zg3
        inx h
        mvi m,zg3 & 0FFh
        inx h
        mvi m,zg3 / 256
        lxi h,runbuf
        lda zp_t
        cpi 0FFh
        jz zpr3                 ; верх FFh: всё — в странице под SP
        inr a                   ; строк ниже края: верх+1
        cmp b
        jc zpr4
        mvi a,80h               ; без переноса: со страницы 80h, вход — первая
        sta zp_h
        shld zjmp+1
        xra a
        sta zp_pre
        sta zp_post
        ret
zpr3:   xra a
zpr4:   mov d,a
        ora a
        rar
        sta zp_pre              ; низ страницы 80h
        mov a,b
        sub d
        ora a
        rar
        sta zp_post             ; верх страницы FFh
        mvi a,81h
        sta zp_h
        mov a,c
        adi 2
        mov e,a
        mvi d,0
        dad d                   ; вход — вторая страница тела
        shld zjmp+1
        ret

bslz:   db 0                    ; программа: строка 24 пуста (нули во всех плоскостях)
bs_f:   db 0                    ; неподвижных строк под областью
bs_z:   db 0                    ; стереть: открывшаяся строка
bs_l:   db 0                    ; положить: новое место первой неподвижной
bs_m:   db 0                    ; стереть: новое поле
zp_t:   db 0
zp_l:   db 0
zp_h:   db 0
zp_pre: db 0
zp_post: db 0
zp_sp:  dw 0
vf_sp:  dw 0

; CY — регистром выгоднее: вне области строк меньше, чем в ней.
scost:  lda sct
        mov b,a
        lda scb
        mov c,a
        sub b
        mov d,a                 ; в области, без одной
        mvi a,24
        sub c
        add b                   ; вне
        cmp d
        ret

; ---------------------------------------------------------------- на экран
; Байты кончились: цепочку — на экран, курсор — на место.
flush:  call rflush
        lda cvis
        ora a
        jz cuon
        lda row
        mov b,a
        lda cur_r
        cmp b
        jnz fl1
        lda col
        mov b,a
        lda cur_c
        cmp b
        rz
fl1:    call cuoff
cuon:   lda row
        sta cur_r
        lda col
        sta cur_c
        mvi a,1
        sta cvis
        jmp curxor
cuoff:  lda cvis
        ora a
        rz
        xra a
        sta cvis
        jmp curxor

