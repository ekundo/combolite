; IRC.COM — IRC-клиент «Вектора» через Wi-Fi модем.
;
;   IRC           подключиться по IRC.INI
;   IRC ?         справка
;
; МОДЕМ — за портами 28h-2Dh (UART 16550, doc/MODEM.md), как у TERM.COM.
; Модем — только модем: соединение TCP; регистрация, PING, разбор сообщений,
; кодировки — здесь.
;
; ЭКРАН (режим 512, 80x25, шрифт и рисование — общие с TERM.COM):
;   строки 0..22 — лента сообщений всех каналов и приватов: чужие помечены
;                   [#канал]; прокрутка — регистром;
;   строка 23    — состояние: ник, цели (каналы и приваты) с номерами, где
;                   ново — со звёздочкой, текущая — в скобках;
;   строка 24    — ввод: «цель> текст».
; Своей копии ленты нет (памяти нет), как и у TERM.
;
; ВВОД. Текст без «/» уходит в текущую цель. Команды: /join, /part, /msg,
; /query, /me, /nick, /topic, /names, /quit, /server, /close, /cs, /raw,
; /help; прочие «/КОМАНДА ...» уходят серверу как есть. Клавиши: стрелки
; влево и вправо, ↖ — в начало, ЗБ, СТР — удалить, вверх и вниз — история,
; ТАБ — дополнить ник, АР2 — стереть строку, F1..F5 и УС+N, УС+P — цели,
; УС+L — очистить ленту, УС+1..УС+5 — окна (УС+5 — меню), УС+Q — в ОС
; (соединение остаётся, но сервер отключит, не дождавшись ответа на PING).
;
; КОДИРОВКА. Входящая строка: правильный UTF-8 — UTF-8, иначе 8 бит:
; CP1251, KOI8-R или CP866 по настройке (при UTF-8 — CP1251). Исходящее — в
; кодировке настройки (CHARSET, /cs).
;
; ФАЙЛЫ на текущем диске. IRC.INI — настройка, читается при входе:
;   SERVER irc.lucky.net:7777   (RusNet: кодировку выбирает порт, 7777 — UTF-8)
;   NICK vector
;   NAME Vector-06C
;   CHARSET UTF          (UTF, 1251, KOI8, 866)
;   /join #vector        строки с «/» — команды после входа на сервер
; IRC.HIS — состояние (соединение, ник, цели) и история ввода, пишется при
; выходе, читается при входе.
;
; Сборка: npm run irc (asm80, I8080) -> sw/IRC.COM. Проверка —
; tools/test_irc.py: эмулятор 8080, модем и IRC-сервер в одном процессе.

BDOS    equ 5
TAIL    equ 80h
        .include vector.inc

EXITKEY equ 11h                 ; УС+Q (по месту клавиши: на РУС это Я)
HUPKEY  equ 0FFh                ; УС+\ и УС+R — обычные коды
XMKEY   equ 0FFh
HISTMAX equ 16
NTARG   equ 6                   ; целей: каналы и приваты
TLEN    equ 24                  ; имя цели с нулём
RMAX    equ 512                 ; строка от сервера
IMAX    equ 200                 ; строка ввода
NRNICK  equ 8                   ; недавние ники для ТАБ
fbuf    equ 8000h               ; запись файла — при ОС, 8000h-93FFh ничьи
lb      equ 8080h               ; строка файла — тоже при ОС
HBUFSZ  equ 384                 ; история ввода
KDHIST  equ 32                  ; КБ под историю ленты (200 строк по 160 байт)
KDNEED  equ 75                  ; КБ квазидисков C: и D: (kd.inc): копия ОС, экран под окнами, история
DIRBUF  equ 8000h               ; каталог квазидиска с суммами — при ОС, 8000h-93FFh ничьи
MSGBOT  equ 22                  ; низ ленты
FIXROWS equ 2                   ; под лентой — строка состояния и ввода
TOPGAP  equ 6                   ; запасные 6 строк растра — над строкой 0: две неподвижные
                                ; строки под лентой при прокрутке не дрогнут (text.inc)
A_TEXT  equ 02h                 ; серый на чёрном
A_NICK  equ 03h                 ; белый
A_INFO  equ 01h                 ; бирюзовый
A_HI    equ 07h                 ; белый на бирюзовом: упомянули меня
A_BAR   equ 07h

        .org 100h

        jmp start
        ds 200h-$               ; шрифт — с начала страницы (страница на строку)
        .include font6x10.inc

start:  lxi h,0
        dad sp
        shld oldsp
        lxi sp,stack
        lda TAIL                ; IRC ? — справка и в ОС
        mov b,a
        lxi h,TAIL+1
st0:    mov a,b
        ora a
        jz st1
        mov a,m
        cpi '?'
        jz sthelp
        inx h
        dcr b
        jmp st0
sthelp: lxi h,m_help
        jmp fatal
st1:    call detect
        call diag
        lda dgon                ; модем остался на линии — трубку
        ora a
        cnz mreset
        call oscheck            ; ОС не в видеопамяти (T-34 — в ней)
        call iniload            ; файлы — до kdcheck: без ответа DIAG регистр
        call hload              ; квазидиска ОС неизвестен, а BDOS T-72 в нём
        call kdcheck
        call minit
        call takeover
        call uiinit
        lda cstate
        ora a
        jnz mainlp              ; соединение живо — продолжаем
        lda server
        ora a
        jz st2
        call dial
        jmp mainlp
st2:    lxi h,m_noini
        call info
        jmp mainlp

fatal:  call puts
        lhld oldsp
        sphl
        ret

        .include modem.inc
        .include kd.inc
        .include os.inc

; Выход (УС+Q, меню, /quit): на сервере — QUIT, потом трубка; в ОС — когда
; модем снова в командах. Соединение в модеме не остаётся.
qstep:  lda cstate
        ora a
        jz leave                ; модем в командах
        lda qtry
        ora a
        rnz                     ; QUIT ушёл, трубку кладём — ждать
        inr a
        sta qtry
        lda cstate
        cpi 3
        jnz qs1
        lxi h,s_quitc
        call txs
        lxi h,s_quitmsg
        call txs
        call txcrlf
qs1:    mvi a,1
        sta hupreq
        ret
leave:  call mexit
        call giveback
        call hsave
        lxi h,m_bye
        call puts
        jmp 0                   ; тёплый старт: ОС поднимет CCP сама

        .include machine.inc

; ---------------------------------------------------------------- цикл
BATCH   equ 200

mainlp: call keys
        lda quit
        ora a
        cnz qstep
        call dokeys
        call mterm              ; правая кнопка мыши — меню
        lda uireq               ; окна — когда очередь клавиш разобрана
        ora a
        cnz uirun
        call hupstep
        lda sboff               ; листаем ленту — модем ждёт
        ora a
        jnz ml2
        mvi a,BATCH
        sta bcnt
ml1:    in PLSR
        rrc
        jnc ml2
        in PDATA
        call rxbyte
        lda bcnt
        dcr a
        sta bcnt
        jnz ml1
ml2:    call iflush
        jmp mainlp

; Байты кончились: цепочку — на экран, строку состояния и ввода — если
; менялись, курсор — в строку ввода.
iflush: call rflush
        lda cstate              ; связь поменялась — строку состояния заново
        lxi h,bstate
        cmp m
        jz if2
        mov m,a
        mvi a,1
        sta bardirty
if2:    lda bardirty
        ora a
        cnz drawbar
        lda sboff               ; листаем историю: строки ввода и курсора нет
        ora a
        jnz inhide
        lda bslz                ; снова живая лента — строку ввода заново
        ora a
        jz if3
        xra a
        sta bslz
        inr a
        sta indirty
if3:    lda indirty
        ora a
        cnz drawin
        lda cvis
        ora a
        jz if1
        lda cur_r
        cpi 24
        jnz if0
        lda icol
        mov b,a
        lda cur_c
        cmp b
        rz
if0:    call cuoff
if1:    mvi a,24
        sta cur_r
        lda icol
        sta cur_c
        mvi a,1
        sta cvis
        jmp curxor

; Листаем историю: строка ввода пустая (нули), курсора нет — тогда прокрутка
; назад (text.inc, bsdn, bslz) успевает и строку состояния, и верх экрана.
; Набирать в истории всё равно нельзя: клавиша возвращает к живой ленте.
inhide: lda bslz
        ora a
        rnz
        mvi a,24                ; vzero гасит и курсор
        call vzero
        mvi a,1
        sta bslz
        ret

uiinit: call rbclr
        xra a
        sta row
        sta col
        sta wrapn
        sta top
        mvi a,MSGBOT
        sta bot
        mvi a,A_TEXT
        sta attr
        sta battr
        mvi a,1
        sta bardirty
        sta indirty
        ret

; ---------------------------------------------------------------- лента
; С начала строки ленты (если на ней что-то есть — с новой).
mline:  lda wrapn
        mov b,a
        lda col
        ora b
        rz
        xra a
        sta col
        sta wrapn
        jmp lf

; Строка с HL до нуля, знаки шрифта.
pstr:   mov a,m
        ora a
        rz
        push h
        call putc
        pop h
        inx h
        jmp pstr

; Строка цветом A.
pstrc:  sta attr
        jmp pstr

; Строка «*** » и HL — бирюзовым, с новой строки.
info:   push h
        call mline
        mvi a,A_INFO
        sta attr
        lxi h,s_stars
        call pstr
        pop h
        jmp pstr
s_stars: db "*** ",0

; Знак A, регистры целы.
pch:    push h
        push d
        push b
        mov c,a
        lda pcap                ; перехват (фильтр /list): знак — в capbuf
        ora a
        mov a,c
        jnz pcp1
        call putc
pcp9:   pop b
        pop d
        pop h
        ret
pcp1:   lda capn
        cpi 120
        jnc pcp9
        mov e,a
        mvi d,0
        lxi h,capbuf
        dad d
        mov m,c
        inr a
        sta capn
        jmp pcp9

; Текст IRC: HL — байты, DE — сколько. Управляющие IRC (цвет ^C с цифрами,
; жирный, курсив, подчёркивание, сброс) — мимо. 8 бит — UTF-8 (lutf) или
; кодировка cs8.
ptext:  mov a,d
        ora e
        rz
        mov a,m
        cpi 80h
        jnc pt8
        cpi 20h
        jc ptctl
        call pch
ptn:    inx h
        dcx d
        jmp ptext
ptctl:  cpi 3
        jnz ptn
        inx h                   ; ^C: до двух цифр, запятая и ещё до двух
        dcx d
        call skdig
        mov a,d
        ora e
        rz
        mov a,m
        cpi ','
        jnz ptext
        inx h
        dcx d
        call skdig
        jmp ptext
pt8:    push psw
        lda lutf
        ora a
        jnz pt8u
        pop psw
        call dec8
        call pch
        jmp ptn
pt8u:   pop psw                 ; UTF-8: по ведущему — продолжений и маска
        mov b,a
        mvi c,1
        mvi a,1Fh
        sta u8m
        mov a,b
        cpi 0E0h
        jc upu1
        mvi c,2
        mvi a,0Fh
        sta u8m
        mov a,b
        cpi 0F0h
        jc upu1
        mvi c,3
        mvi a,07h
        sta u8m
upu1:    mov a,c
        sta u8c
        lda u8m
        ana b
        push h
        mov l,a
        mvi h,0
        shld u8v
        pop h
upu2:    inx h
        dcx d
        mov a,d
        ora e
        rz                      ; оборвалась на конце строки
        mov a,m
        mov b,a
        ani 0C0h
        cpi 80h
        jnz upu_bad
        mov a,b
        ani 3Fh
        mov c,a
        push h                  ; u = u*64 + (b & 3Fh)
        lhld u8v
        dad h
        dad h
        dad h
        dad h
        dad h
        dad h
        mov a,l
        ora c
        mov l,a
        shld u8v
        pop h
        lda u8c
        dcr a
        sta u8c
        jnz upu2
        lda u8m                 ; четыре байта — значки и картинки
        cpi 07h
        jz upu_star
        push h
        push d
        lhld u8v
        call fromuni
        pop d
        pop h
        call pch
        jmp ptn
upu_star:
        mvi a,'*'
        call pch
        jmp ptn
upu_bad: mvi a,'?'               ; оборвалась: этот байт — заново
        call pch
        jmp ptext

; Пропустить до двух цифр.
skdig:  mvi b,2
sk1:    mov a,d
        ora e
        rz
        mov a,m
        cpi '0'
        rc
        cpi '9'+1
        rnc
        inx h
        dcx d
        dcr b
        jnz sk1
        ret

; 8-битный байт A -> знак шрифта в кодировке cs8 (1 — 1251, 2 — KOI8,
; 3 - 866).
dec8:   mov c,a
        lda cs8
        cpi 3
        mov a,c
        rz
        push h
        push d
        lxi h,T1251-80h
        lda cs8
        cpi 2
        jnz d8a
        lxi h,TKOI-80h
d8a:    mov e,c
        mvi d,0
        dad d
        mov a,m
        pop d
        pop h
        ret

; Строка rline — правильный UTF-8 с хоть одним 8-битным? -> lutf. Кодировка
; 8 бит — cs8: настройка, а при UTF-8 — CP1251.
lscan:  lda icset
        ora a
        mvi a,1
        jz ls0
        lda icset
ls0:    sta cs8
        xra a
        sta lutf
        lhld rpos
        xchg                    ; DE — конец
        lxi h,rline
        mvi b,0                 ; были ли 8-битные
ls1:    mov a,l
        cmp e
        jnz ls2
        mov a,h
        cmp d
        jz ls9
ls2:    mov a,m
        inx h
        cpi 80h
        jc ls1
        mvi b,1
        cpi 0C2h                ; ведущий
        rc
        cpi 0F5h
        rnc
        mvi c,1
        cpi 0E0h
        jc ls3
        mvi c,2
        cpi 0F0h
        jc ls3
        mvi c,3
ls3:    mov a,l                 ; продолжения
        cmp e
        jnz ls4
        mov a,h
        cmp d
        rz                      ; оборвалась
ls4:    mov a,m
        ani 0C0h
        cpi 80h
        rnz
        inx h
        dcr c
        jnz ls3
        jmp ls1
ls9:    mov a,b
        sta lutf
        ret

; ---------------------------------------------------------------- от модема
rxbyte: cpi 13
        rz
        cpi 10
        jz rxl
        mov c,a
        lhld rpos
        lxi d,rline+RMAX-1
        mov a,l
        sub e
        mov a,h
        sbb d
        rnc                     ; полна — лишнее мимо
        mov m,c
        inx h
        shld rpos
        ret
rxl:    call rxline
        lxi h,rline
        shld rpos
        ret

; Строка целиком. Пока не на сервере (cstate < 2) — это модем.
rxline: lhld rpos
        mvi m,0                 ; нуль за строкой — для сравнений
        lxi d,rline
        mov a,l
        sub e
        mov c,a
        mov a,h
        sbb d
        ora c
        rz                      ; пустая
        lda cstate
        cpi 2
        jnc rxirc
        lxi h,w_conn            ; модем
        call lpref
        jz rx_con
        lxi h,w_noans
        call lpref
        jz rx_fail
        lxi h,w_err
        call lpref
        jz rx_fail
        lxi h,w_nocar
        call lpref
        jz rx_fail
        lda cstate              ; прочее от модема — показать (эхо набора)
        ora a
        rz
        call mline
        mvi a,A_INFO
        sta attr
        lxi h,rline
        jmp pstr
rx_con: mvi a,2
        sta cstate
        lxi h,m_conn
        call info
        jmp register
rx_fail:
        xra a
        sta cstate
        lxi h,m_fail
        call info
        lxi h,rline
        jmp pstr
rxirc:  lxi h,w_nocar           ; модем: сервер закрыл
        call lpref
        jnz rxi1
        xra a
        sta cstate
        mvi a,1
        sta bardirty
        lxi h,m_disc
        jmp info
rxi1:   call lscan
        call parse
        jmp dispatch

; rline начинается словом HL? Z — да.
lpref:  lxi d,rline
lp1:    mov a,m
        ora a
        rz
        ldax d
        cmp m
        rnz
        inx h
        inx d
        jmp lp1

w_conn:  db "CONNECT",0
w_noans: db "NO ANSWER",0
w_err:   db "ERROR",0
w_nocar: db "NO CARRIER",0

; ---------------------------------------------------------------- разбор строки IRC
; [:префикс ]КОМАНДА параметры [:хвост]. pfx — ник из префикса (до «!»),
; cmdp — команда, pp/pl — до 8 параметров (хвост — последний).
parse:  lxi h,0
        shld pfxl
        shld pfx
        xra a
        sta np
        lhld rpos
        shld rend
        lxi h,rline
        mov a,m
        cpi ':'
        jnz pa2
        inx h
        shld pfx
        lxi b,0
pa1:    call atend
        jz pa9
        mov a,m
        cpi ' '
        jz pa1b
        cpi '!'
        jz pa1a
        inx h
        inx b
        jmp pa1
pa1a:   inx h                   ; до пробела — мимо
        call atend
        jz pa9
        mov a,m
        cpi ' '
        jnz pa1a
pa1b:   mov a,c
        sta pfxl
pa2:    call skipsp
        shld cmdp
        lxi b,0
pa3:    call atend
        jz pa4
        mov a,m
        cpi ' '
        jz pa4
        inx h
        inx b
        jmp pa3
pa4:    mov a,c
        sta cmdl
pa5:    call skipsp
        call atend
        rz
        lda np
        cpi 8
        rnc
        mov a,m
        cpi ':'
        jnz pa6
        inx h                   ; хвост — до конца
        call ppush
        xchg
        lhld rend
        call hlsubde            ; HL = конец - начало
        jmp plset
pa6:    call ppush
        lxi b,0
pa7:    call atend
        jz pa8
        mov a,m
        cpi ' '
        jz pa8
        inx h
        inx b
        jmp pa7
pa8:    push h
        mov h,b
        mov l,c
        call plset
        pop h
        jmp pa5
pa9:    ret

; Начало параметра HL — в pp[np].
ppush:  push h
        xchg
        lda np
        add a
        mov c,a
        mvi b,0
        lxi h,pp
        dad b
        mov m,e
        inx h
        mov m,d
        xchg
        pop h
        ret
; Длина HL — в pl[np], np++.
plset:  xchg
        lda np
        add a
        mov c,a
        mvi b,0
        lxi h,pl
        dad b
        mov m,e
        inx h
        mov m,d
        lda np
        inr a
        sta np
        ret

; HL — конец строки? Z — да.
atend:  push d
        xchg
        lhld rend
        mov a,l
        cmp e
        jnz ae1
        mov a,h
        cmp d
ae1:    xchg
        pop d
        ret

skipsp: call atend
        rz
        mov a,m
        cpi ' '
        rnz
        inx h
        jmp skipsp

hlsubde:
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a
        ret

; Параметр A -> HL — начало, DE — длина. Нет — DE = 0.
gpar:   mov c,a
        lda np
        cmp c
        lxi d,0
        rz
        rc
        mov a,c
        add a
        mov c,a
        mvi b,0
        lxi h,pl
        dad b
        mov e,m
        inx h
        mov d,m
        lxi h,pp
        dad b
        mov a,m
        inx h
        mov h,m
        mov l,a
        ret

; Команда — слово HL (с нулём)? Z — да.
cmdis:  push h
        lhld cmdp
        xchg
        pop h
        lda cmdl
        mov b,a
ci1:    mov a,m
        ora a
        jz ci2
        mov a,b
        ora a
        jz ci9
        ldax d
        cmp m
        rnz
        inx h
        inx d
        dcr b
        jmp ci1
ci2:    mov a,b                 ; слово кончилось: и команда тоже?
        ora a
        ret
ci9:    ori 1
        ret

; ---------------------------------------------------------------- команды сервера
dispatch:
        lxi h,ctab
dp1:    mov a,m
        ora a
        jz dpnum
        push h
        call cmdis
        pop h
        jz dp3
dp2:    mov a,m                 ; к следующему: за нулём — адрес
        inx h
        ora a
        jnz dp2
        inx h
        inx h
        jmp dp1
dp3:    mov a,m
        inx h
        ora a
        jnz dp3
        mov a,m
        inx h
        mov h,m
        mov l,a
        pchl

ctab:   db "PING",0
        dw c_ping
        db "PRIVMSG",0
        dw c_priv
        db "NOTICE",0
        dw c_notice
        db "JOIN",0
        dw c_join
        db "PART",0
        dw c_part
        db "QUIT",0
        dw c_quit
        db "NICK",0
        dw c_nick
        db "KICK",0
        dw c_kick
        db "TOPIC",0
        dw c_topic
        db "MODE",0
        dw c_mode
        db "001",0
        dw c_001
        db "433",0
        dw c_433
        db "332",0
        dw c_332
        db "353",0
        dw c_353
        db "ERROR",0
        dw c_error
        db 0

; Прочее: число — параметры после первого (это наш ник) бирюзовым; не
; число — строка как есть.
dpnum:  lhld cmdp
        mov a,m
        cpi '0'
        jc dpraw
        cpi '9'+1
        jnc dpraw
        lda cmdl
        cpi 3
        jnz dpraw
        call numskip            ; 366, 315, 318 — концы списков, мимо
        rz
        call lfcheck            ; 322 при фильтре /list слово: нет слова — мимо
        rnz
        call mline
        mvi a,A_INFO
        sta attr
dnall:  mvi a,1
dn1:    push psw
        call gpar
        mov a,d
        ora e
        jz dn2
        call ptext
        mvi a,' '
        call pch
        pop psw
        inr a
        jmp dn1
dn2:    pop psw
        ret
dpraw:  call mline
        mvi a,A_INFO
        sta attr
        lhld rend
        lxi d,rline
        call hlsubde
        xchg                    ; DE — длина
        lxi h,rline
        jmp ptext

; Фильтр /list: ответ 322 (канал, сколько, тема) — через разбор в capbuf, и
; слово lfilt — без учёта регистра (латиница, кириллица CP866). NZ — мимо.
lfcheck:
        lda lfilt
        ora a
        rz
        lhld cmdp
        mov a,m
        cpi '3'
        rnz
        inx h
        mov a,m
        cpi '2'
        jnz lfc323
        inx h
        mov a,m
        cpi '2'
        rnz
        xra a
        sta capn
        inr a
        sta pcap
        call dnall
        xra a
        sta pcap
        lxi h,capbuf            ; слово — где-нибудь в capbuf?
        lda capn
        mov c,a
lfc1:   push h
        push b
        lxi d,lfilt
lfc2:   ldax d
        ora a
        jz lfc8                 ; слово кончилось — нашлось
        mov a,c
        ora a
        jz lfc7
        ldax d
        call fold
        mov b,a
        mov a,m
        call fold
        cmp b
        jnz lfc7
        inx h
        inx d
        dcr c
        jmp lfc2
lfc7:   pop b
        pop h
        inx h
        dcr c
        jnz lfc1
        ori 1                   ; NZ — нет
        ret
lfc8:   pop b
        pop h
        xra a                   ; Z — есть
        ret
lfc323: cpi '2'                 ; 323 — конец списка: фильтр снять
        rnz
        inx h
        mov a,m
        cpi '3'
        rnz
        xra a
        sta lfilt
        ret
; Знак A — строчным: латиница, кириллица CP866 (А-П, Р-Я, Ё).
fold:   cpi 'A'
        jc fo1
        cpi 'Z'+1
        jc fo2
        cpi 80h
        jc fo1
        cpi 90h
        jc fo2
        cpi 0A0h
        jc fo3
        cpi 0F0h
        rnz
        inr a
        ret
fo2:    adi 20h
fo1:    ora a                   ; и Z сбросить не надо: сравнение после
        ret
fo3:    adi 50h
        ret

; Конец списка (366 и подобные) — Z.
numskip:
        lhld cmdp
        inx h
        mov a,m
        inx h
        mov b,m
        dcx h
        dcx h
        mov c,a                 ; C — вторая цифра, B — третья
        mov a,m
        cpi '3'
        rnz
        mov a,c
        cpi '6'
        jnz ns1
        mov a,b
        cpi '6'                 ; 366
        ret
ns1:    cpi '1'
        rnz
        mov a,b
        cpi '5'                 ; 315
        rz
        cpi '8'                 ; 318
        ret

c_ping: lxi h,s_pong
        call txs
        mvi a,0
        call gpar
        call txraw
        jmp txcrlf
s_pong: db "PONG :",0

; Ник из префикса -> на экран.
pnick:  lhld pfxl
        mvi h,0
        xchg
        lhld pfx
        jmp ptext

; Префикс — это я?
fromme: lhld pfx
        lda pfxl
        mov b,a
        jmp isme

; HL, B — ник; Z — это мой ник (без учёта регистра).
isme:   lxi d,mynick
im1:    mov a,b
        ora a
        jz im2
        mov a,m
        call upc
        mov c,a
        ldax d
        call upc
        cmp c
        rnz
        inx h
        inx d
        dcr b
        jmp im1
im2:    ldax d
        ora a
        ret

upc:    cpi 'a'
        rc
        cpi 'z'+1
        rnc
        sui 20h
        ret

c_priv: mvi a,1
        call gpar
        mov a,d
        ora e
        rz
        mov a,m
        cpi 1
        jz c_ctcp
        call rnadd
        xra a                   ; кому
        call gpar
        call ischan
        jnz cp_me
        call chantag            ; [#канал], если не текущий; отметка
        mvi a,A_TEXT
        sta attr
        mvi a,'<'
        call pch
        mvi a,A_NICK
        sta attr
        call pnick
        mvi a,A_TEXT
        sta attr
        lxi h,s_gt
        call pstr
        mvi a,1
        call gpar
        call hiattr
        jmp ptext
cp_me:  call mline              ; мне: *ник* текст, цель-привату — отметка
        call privtarg
        mvi a,A_NICK
        sta attr
        mvi a,'*'
        call pch
        call pnick
        mvi a,'*'
        call pch
        mvi a,' '
        call pch
        mvi a,1
        call gpar
        mvi a,A_TEXT
        sta attr
        jmp ptext
s_gt:   db "> ",0

; Текст параметра 1 упоминает мой ник? Тогда — A_HI. HL/DE — целы.
hiattr: push h
        push d
        mvi a,A_TEXT
        sta attr
ha1:    mov a,d
        ora e
        jz ha9
        push h
        push d
        lda mylen
        mov b,a
        mov a,e                 ; хватит ли до конца
        sub b
        mov a,d
        sbi 0
        jc ha8
        call isme_p
        jnz ha8
        mvi a,A_HI
        sta attr
        pop d
        pop h
        jmp ha9
ha8:    pop d
        pop h
        inx h
        dcx d
        jmp ha1
ha9:    pop d
        pop h
        ret
; Мой ник с HL (префиксом, B знаков)? Z — да.
isme_p: lxi d,mynick
ip1:    ldax d
        ora a
        rz
        mov a,m
        call upc
        mov c,a
        ldax d
        call upc
        cmp c
        rnz
        inx h
        inx d
        jmp ip1

; CTCP: ACTION — «* ник текст»; VERSION и PING — ответ.
c_ctcp: inx h
        dcx d
        mov a,d                 ; хвостовой 01h — прочь
        ora e
        rz
        push h
        dad d
        dcx h
        mov a,m
        pop h
        cpi 1
        jnz ct0
        dcx d
ct0:    push h
        push d
        lxi d,s_action
        call wis
        pop d
        pop h
        jz ct_act
        push h
        push d
        lxi d,s_version
        call wis
        pop d
        pop h
        jz ct_ver
        push h
        push d
        lxi d,s_cping
        call wis
        pop d
        pop h
        rnz
        lxi h,s_notice          ; PING — назад как есть
        call txs
        call pnick_tx
        lxi h,s_ctpre
        call txs
        mvi a,1
        call gpar
        call txraw
        jmp txcrlf
ct_ver: lxi h,s_notice
        call txs
        call pnick_tx
        lxi h,s_verans
        call txs
        jmp txcrlf
ct_act: lxi b,7                 ; «ACTION »
        dad b
        call hlsubde_bc
        push h
        push d
        call mline
        xra a
        call gpar
        call ischan
        cz chantag
        mvi a,A_NICK
        sta attr
        lxi h,s_act
        call pstr
        call pnick
        mvi a,' '
        call pch
        pop d
        pop h
        call hiattr
        mvi a,A_TEXT
        sta attr
        jmp ptext
hlsubde_bc:                     ; DE -= BC (DE — длина)
        mov a,e
        sub c
        mov e,a
        mov a,d
        sbb b
        mov d,a
        rnc
        lxi d,0
        ret
s_action:  db "ACTION",0
s_version: db "VERSION",0
s_cping:   db "PING",0
s_notice:  db "NOTICE ",0
s_ctpre:   db " :",1,0
s_verans:  db " :",1,"VERSION IRC.COM for Vector-06C",1,0
s_act:     db "* ",0

; HL (DE байт) начинается словом с DE-строки? — нет, проще: DE — слово, HL —
; текст. Z — да (и за словом пробел, 01h или конец).
wis:    ldax d
        ora a
        jz wi9
        cmp m
        rnz
        inx h
        inx d
        jmp wis
wi9:    mov a,m
        cpi ' '
        rz
        cpi 1
        rz
        ora a
        ret

; Ник из префикса — модему (для ответов).
pnick_tx:
        lhld pfxl
        mvi h,0
        xchg
        lhld pfx
txraw:  mov a,d                 ; DE байт с HL — модему как есть
        ora e
        rz
        mov a,m
        call tx
        inx h
        dcx d
        jmp txraw
txcrlf: mvi a,13
        call tx
        mvi a,10
        jmp tx

; HL — имя канала (#, &, +, !)? Z — да.
ischan: mov a,d
        ora e
        jz ic9
        mov a,m
        cpi '#'
        rz
        cpi '&'
        rz
        cpi '+'
        rz
        cpi '!'
        rz
ic9:    ori 1
        ret

; С новой строки; канал (HL, DE) — не текущий: «[#канал] » и отметка.
chantag:
        push h
        push d
        call mline
        pop d
        pop h
        push h
        push d
        call cpname
        call tfind
        jc ctg1                 ; не наш — просто показать
        mov b,a
        lda tcur
        cmp b
        jz ctg9                 ; текущий — без пометки
        mov a,b
        call tmark
ctg1:   mvi a,A_INFO
        sta attr
        mvi a,'['
        call pch
        pop d
        pop h
        push h
        push d
        call ptext
        lxi h,s_brsp
        call pstr
ctg9:   pop d
        pop h
        ret
s_brsp: db "] ",0

; Привату — цель по нику (если её нет — завести) и отметка, если не текущая.
privtarg:
        call pnickde
        call cpname
        call tfind
        jnc pt1a
        call tadd
        rc
pt1a:   mov b,a
        lda tcur
        cmp b
        rz
        mov a,b
        jmp tmark
pnickde:
        lhld pfxl
        mvi h,0
        xchg
        lhld pfx
        ret

c_notice:
        call mline
        mvi a,A_NICK
        sta attr
        mvi a,'-'
        call pch
        lda pfxl
        ora a
        jz cn_srv
        call pnick
        jmp cn_1
cn_srv: lxi h,s_server
        call pstr
cn_1:   mvi a,'-'
        call pch
        mvi a,' '
        call pch
        mvi a,A_TEXT
        sta attr
        mvi a,1
        call gpar
        jmp ptext
s_server: db "server",0

c_join: call rnadd
        call fromme
        jnz cj1
        xra a                   ; я вошёл — цель и текущая
        call gpar
        call cpname
        call tadd
        jc cj1
        sta tcur
        mvi a,1
        sta indirty
        sta bardirty
cj1:    call evline
        lxi h,s_joined
        call pstr
        xra a
        call gpar
        jmp ptext
s_joined: db " joined ",0

; С новой строки «*** ник».
evline: call mline
        mvi a,A_INFO
        sta attr
        lxi h,s_stars
        call pstr
        jmp pnick

c_part: call fromme
        jnz cpa1
        xra a
        call gpar
        call cpname
        call tfind
        cnc tdel
cpa1:   call evline
        lxi h,s_left
        call pstr
        xra a
        call gpar
        call ptext
        mvi a,1
        call gpar
        jmp pparen
s_left: db " left ",0

; « (текст)», если он есть.
pparen: mov a,d
        ora e
        rz
        push h
        push d
        lxi h,s_lp
        call pstr
        pop d
        pop h
        call ptext
        mvi a,')'
        jmp pch
s_lp:   db " (",0

c_quit: call evline
        lxi h,s_quit
        call pstr
        xra a
        call gpar
        jmp pparen
s_quit: db " quit",0

c_nick: call fromme
        jnz cnk1
        xra a                   ; мой новый ник
        call gpar
        call setnick
        mvi a,1
        sta bardirty
cnk1:   call evline
        lxi h,s_isnow
        call pstr
        xra a
        call gpar
        jmp ptext
s_isnow: db " is now ",0

c_kick: mvi a,1                 ; меня выгнали — цель прочь
        call gpar
        mov b,e
        call isme
        jnz ck1
        xra a
        call gpar
        call cpname
        call tfind
        cnc tdel
ck1:    call evline
        lxi h,s_kicked
        call pstr
        mvi a,1
        call gpar
        call ptext
        lxi h,s_from
        call pstr
        xra a
        call gpar
        call ptext
        mvi a,2
        call gpar
        jmp pparen
s_kicked: db " kicked ",0
s_from:   db " from ",0

c_topic:
        call evline
        lxi h,s_topic
        call pstr
        xra a
        call gpar
        call ptext
        lxi h,s_colsp
        call pstr
        mvi a,1
        call gpar
        jmp ptext
s_topic: db " sets the topic of ",0
s_colsp: db ": ",0

c_mode: call evline
        lxi h,s_mode
        call pstr
        mvi a,0
mo1:    push psw
        call gpar
        mov a,d
        ora e
        jz mo2
        call ptext
        mvi a,' '
        call pch
        pop psw
        inr a
        jmp mo1
mo2:    pop psw
        ret
s_mode: db " sets mode ",0

c_error:
        lxi h,s_errw
        call info
        xra a
        call gpar
        jmp ptext
s_errw: db "ERROR: ",0

; 001: на сервере. Ник — какой дал сервер, команды из IRC.INI — в ход.
c_001:  mvi a,3
        sta cstate
        xra a
        call gpar
        call setnick
        mvi a,1
        sta bardirty
        call dpnum
        lxi h,autocmd           ; строки с нулями, пустая — конец
ca1:    mov a,m
        ora a
        rz
        push h
        call runcmd             ; HL — строка с «/», знаки = ASCII
        pop h
ca2:    mov a,m
        inx h
        ora a
        jnz ca2
        jmp ca1

; 433: ник занят. Пока не на сервере — ещё «_» и снова.
c_433:  call dpnum
        lda cstate
        cpi 3
        rnc
        lxi h,mynick
        lda mylen
        cpi TLEN-2
        rnc
        mov e,a
        mvi d,0
        dad d
        mvi m,'_'
        inx h
        mvi m,0
        inr a
        sta mylen
        lxi h,s_nickc
        call txs
        lxi h,mynick
        call txs
        jmp txcrlf
s_nickc: db "NICK ",0

c_332:  lxi h,s_tfor
        call info
        mvi a,1
        call gpar
        call ptext
        lxi h,s_colsp
        call pstr
        mvi a,2
        call gpar
        jmp ptext
s_tfor: db "Topic for ",0

c_353:  lxi h,s_names
        call info
        mvi a,2
        call gpar
        call ptext
        lxi h,s_colsp
        call pstr
        mvi a,3
        call gpar
        jmp ptext
s_names: db "Names ",0

; Ник HL, DE — в mynick.
setnick:
        mov a,e
        cpi TLEN-1
        jc sn1
        mvi e,TLEN-1
sn1:    mov a,e
        sta mylen
        lxi d,mynick
        mov b,a
        ora a
        jz sn3
sn2:    mov a,m
        stax d
        inx h
        inx d
        dcr b
        jnz sn2
sn3:    xra a
        stax d
        ret

; Ник из префикса — в начало недавних (для ТАБ).
rnadd:  lda pfxl
        ora a
        rz
        cpi 15
        rnc
        lxi h,rnick+(NRNICK-1)*16-1     ; сдвиг: последний пропадает
        lxi d,rnick+NRNICK*16-1
        lxi b,(NRNICK-1)*16
ra1:    mov a,m
        stax d
        dcx h
        dcx d
        dcx b
        mov a,b
        ora c
        jnz ra1
        lhld pfx
        lxi d,rnick
        lda pfxl
        mov b,a
ra2:    mov a,m
        stax d
        inx h
        inx d
        dcr b
        jnz ra2
        xra a
        stax d
        ret


; ---------------------------------------------------------------- цели
; Имя HL, DE (длина) -> tmpn с нулём, HL = tmpn.
cpname: push b
        mov a,d
        ora a
        jnz cpn0
        mov a,e
        cpi TLEN-1
        jc cpn1
cpn0:   mvi e,TLEN-1
cpn1:   mov b,e
        lxi d,tmpn
        mov a,b
        ora a
        jz cpn3
cpn2:   mov a,m
        stax d
        inx h
        inx d
        dcr b
        jnz cpn2
cpn3:   xra a
        stax d
        lxi h,tmpn
        pop b
        ret

; A — номер -> HL — имя цели.
tname:  push d
        mov e,a
        mvi d,0
        lxi h,tnames
        mov a,e
        ora a
        jz tn2
tn1:    push d
        lxi d,TLEN
        dad d
        pop d
        dcr e
        jnz tn1
tn2:    pop d
        ret

; Строки HL и DE равны без учёта регистра? Z — да.
streqi: ldax d
        call upc
        mov c,a
        mov a,m
        call upc
        cmp c
        rnz
        ora a
        rz
        inx h
        inx d
        jmp streqi

; Цель по имени tmpn (HL): A — номер; CY — нет.
tfind:  mvi b,0
tf1:    mov a,b
        cpi NTARG
        cmc
        rc
        push h
        push b
        call tname
        mov a,m
        ora a
        jz tf2
        pop b
        pop d                   ; DE — искомое
        push d
        push b
        call streqi
        jz tf3
tf2:    pop b
        pop h
        inr b
        jmp tf1
tf3:    pop b
        pop h
        mov a,b
        ora a                   ; CY = 0
        ret

; Завести цель tmpn (HL) (или найти): A — номер; CY — места нет.
tadd:   push h
        call tfind
        pop h
        rnc
        mvi b,0
ta1:    mov a,b
        cpi NTARG
        jnc ta9
        push h
        call tname
        mov a,m
        ora a
        pop d                   ; DE — имя
        jz ta2
        xchg
        inr b
        jmp ta1
ta2:    ldax d                  ; копия
        mov m,a
        inx h
        inx d
        ora a
        jnz ta2
        mvi a,1
        sta bardirty
        mov a,b
        ora a
        ret
ta9:    lxi h,m_full
        call info
        stc
        ret

; Цель A — прочь; текущая — первая оставшаяся.
tdel:   push psw
        call tname
        mvi m,0
        pop psw
        mov b,a
        lda tcur
        cmp b
        jnz td9
        mvi a,0FFh
        sta tcur
        mvi b,0
td1:    mov a,b
        cpi NTARG
        jnc td9
        call tname
        mov a,m
        ora a
        jnz td2
        inr b
        jmp td1
td2:    mov a,b
        sta tcur
td9:    mvi a,1
        sta bardirty
        sta indirty
        ret

; Отметить: в цели A новое.
tmark:  mov e,a
        mvi d,0
        lxi h,tact
        dad d
        mvi m,1
        mvi a,1
        sta bardirty
        ret

; Сделать текущей цель A (если она есть).
tsel_i:   cpi NTARG
        rnc
        mov b,a
        call tname
        mov a,m
        ora a
        rz
        mov a,b
        sta tcur
        mov e,a
        mvi d,0
        lxi h,tact
        dad d
        mvi m,0
        mvi a,1
        sta bardirty
        sta indirty
        ret

; Следующая (C = 1) или прежняя (C = FFh) непустая цель.
tstep:  lda tcur
        mvi b,NTARG
tsp1:   add c
        cpi NTARG
        jc tsp2
        cpi 0F0h
        jc tsp1a
        mvi a,NTARG-1
        jmp tsp2
tsp1a:  xra a
tsp2:   push psw
        push b
        call tname
        mov a,m
        pop b
        ora a
        jnz tsp3
        pop psw
        dcr b
        jnz tsp1
        ret
tsp3:   pop psw
        jmp tsel_i

; ---------------------------------------------------------------- строки внизу
; Строка состояния: ник и цели.
drawbar:
        xra a
        sta bardirty
        call rflush
        call cuoff
        call lbclr
        lxi h,lbuf+1
        lxi d,mynick
        call lbcat
        mvi a,' '
        mov m,a
        inx h
        mvi b,0
db1:    mov a,b
        cpi NTARG
        jnc db9
        push b
        push h
        mov a,b
        call tname
        xchg
        pop h
        pop b
        ldax d
        ora a
        jz db8
        mvi m,' '
        inx h
        lda tcur
        cmp b
        jnz db2
        mvi m,'['
        inx h
db2:    mov a,b
        adi '1'
        mov m,a
        inx h
        mvi m,':'
        inx h
        call lbcat
        push h
        mov e,b
        mvi d,0
        lxi h,tact
        dad d
        mov a,m
        pop h
        ora a
        jz db3
        mvi m,'*'
        inx h
db3:    lda tcur
        cmp b
        jnz db8
        mvi m,']'
        inx h
db8:    inr b
        jmp db1
db9:    lda sboff               ; листаем — «назад N»
        ora a
        jz db9n
        lxi h,v_back
        lxi d,sbtxt
        call strcp0
        xra a
        sta ddz
        lda sboff
        call dec3
        xra a
        stax d
        lxi h,sbtxt
        jmp db10
db9n:   lda cstate              ; справа — что со связью
        lxi h,v_snc
        ora a
        jz db10
        lxi h,v_sdial
        dcr a
        jz db10
        lxi h,v_slog
        dcr a
        jz db10
        lxi h,server
db10:   mvi b,0                 ; длина, не больше 24
        push h
db11:   mov a,m
        ora a
        jz db12
        inx h
        inr b
        mov a,b
        cpi 24
        jc db11
db12:   pop h
        mvi a,79
        sub b
        mov e,a
        mvi d,0
        push h
        lxi h,lbuf
        dad d
        xchg
        pop h
db13:   mov a,b
        ora a
        jz db14
        mov a,m
        stax d
        inx h
        inx d
        dcr b
        jmp db13
db14:   mvi a,24 - 1
        sta dr
        mvi a,A_BAR
        jmp lbdraw

; lbuf — пробелами.
lbclr:  lxi h,lbuf
        mvi b,80
        mvi a,' '
        jmp fillb

; Строку DE (с нулём) — в HL, не дальше конца lbuf.
lbcat:  ldax d
        ora a
        rz
        push d
        lxi d,lbuf+80
        mov a,l
        cmp e
        jnz lc1
        mov a,h
        cmp d
lc1:    pop d
        rz
        ldax d
        mov m,a
        inx h
        inx d
        jmp lbcat

; lbuf (80 знаков) — в строку dr цветом A.
lbdraw: sta dat
        xra a
        sta dc
        mvi a,80
        sta dn
        sta sg_n
        lxi h,lbuf
        jmp seg

; Строка ввода: «цель> » белым, текст — серым, видна часть с курсором.
drawin: xra a
        sta indirty
        call rflush
        call cuoff
        call lbclr
        lxi h,lbuf
        lda tcur
        cpi 0FFh
        jz di1
        call tname
        xchg
        lxi h,lbuf
        call lbcat
        jmp di2
di1:    mvi m,'-'
        inx h
di2:    mvi m,'>'
        inx h
        inx h
        lxi d,lbuf              ; длина подсказки
        call hlsubde
        mov a,l
        sta iplen
        lda ipos                ; вид: курсор внутри
        mov b,a
        lda iview
        cmp b
        jc di3
        jz di3
        mov a,b
        sta iview
di3:    lda iplen               ; места: 79 - подсказка
        mov c,a
        mvi a,79
        sub c
        mov c,a
        lda iview
        mov d,a
        lda ipos
        sub d
        cmp c
        jc di4
        lda ipos
        sub c
        sta iview
di4:    lda iview               ; копия ibuf[iview..]
        mov e,a
        mvi d,0
        lxi h,ibuf
        dad d
        xchg
        lda iplen
        mov c,a
        mvi b,0
        lxi h,lbuf
        dad b
        lda iview
        mov b,a
        lda ilen
        sub b
        mov b,a                 ; сколько есть
di5:    mov a,b
        ora a
        jz di6
        push h
        lxi h,lbuf+80
        mov a,l
        pop h
        cmp l
        jz di6
        ldax d
        mov m,a
        inx h
        inx d
        dcr b
        jmp di5
di6:    lda iview               ; столбец курсора
        mov b,a
        lda ipos
        sub b
        mov b,a
        lda iplen
        add b
        sta icol
        mvi a,24
        sta dr
        lda iplen               ; подсказка — белым, остальное — серым
        ora a
        jz di7
        sta dn
        sta sg_n
        xra a
        sta dc
        mvi a,A_NICK
        sta dat
        lxi h,lbuf
        call seg
di7:    lda iplen
        sta dc
        mov b,a
        mvi a,80
        sub b
        sta dn
        sta sg_n
        mvi a,A_TEXT
        sta dat
        lda iplen
        mov e,a
        mvi d,0
        lxi h,lbuf
        dad d
        jmp seg

; ---------------------------------------------------------------- окна
; Окна по заявке: 1 — справка, 2 — войти в канал, 3 — цели, 4 —
; отключиться, 5 — меню.
uirun:  mov b,a
        xra a
        sta uireq
        mov a,b
        cpi 5
        jz ui_menu
        cpi 4
        jz ui_off
        cpi 3
        jz ui_targ
        cpi 2
        jz ui_join
        cpi 1
        rnz
ui_keys:
        lxi h,v_tkeys
        lxi d,v_keys
ui_msg: call wmsg
        jmp uileave
ui_about:
        lxi h,v_tabout
        lxi d,v_about
        jmp ui_msg
ui_quit:
        mvi a,1
        sta quit
        ret
ui_cls: jmp k_cls
ui_close:
        lxi h,s_mclose
        jmp ui_run

ui_menu:
        lxi h,menus
        shld w_menus
        call wmenu
        rc
        cpi 00h
        jz ui_conn
        cpi 01h
        jz ui_off
        cpi 02h
        jz ui_quit
        cpi 10h
        jz ui_join
        cpi 11h
        jz ui_qry
        cpi 12h
        jz ui_targ
        cpi 13h
        jz ui_close
        cpi 20h
        jz ui_cs
        cpi 21h
        jz ui_cls
        cpi 30h
        jz ui_keys
        cpi 31h
        jz ui_about
        ret

menus:  dw v_bar1, mn1
        dw v_bar2, mn2
        dw v_bar3, mn3
        dw v_bar4, mn4
        dw 0, 0
mn1:    db 3
        dw v_m11, v_m12, v_m13
mn2:    db 4
        dw v_m21, v_m22, v_m23, v_m24
mn3:    db 2
        dw v_m31, v_m32
mn4:    db 2
        dw v_m41, v_m42

; Поле ввода с заголовком HL, пустое; потом команда DE + введённое.
ui_ask: push d
        xra a
        sta wbuf
ui_ask2:
        mvi a,50
        sta w_max
        call winput
        pop d
        jc uileave
        lda wbuf
        ora a
        jz uileave
        push d
        call uileave
        pop h
; Команда HL (ASCII) + wbuf — как набранная с «/» (в wline, ввод цел).
ui_cmd: lxi d,wline
ucm1:   mov a,m
        stax d
        inx h
        inx d
        ora a
        jnz ucm1
        dcx d
        lxi h,wbuf
ucm2:   mov a,m
        stax d
        inx h
        inx d
        ora a
        jnz ucm2
        lxi h,wline
        jmp runcmd
; Команда HL без слов пользователя.
ui_run: xra a
        sta wbuf
        jmp ui_cmd

ui_join:
        lxi h,v_tjoin
        lxi d,s_mjoin
        jmp ui_ask
ui_qry: lxi h,v_tqry
        lxi d,s_mqry
        jmp ui_ask
; Подключиться: адрес — тот, что был (можно поправить).
ui_conn:
        lxi h,server
        lxi d,wbuf
        call strcpy
        lxi d,s_msrv
        push d
        lxi h,v_tsrv
        jmp ui_ask2
; Отключиться: QUIT и трубка, IRC остаётся.
ui_off: call needcon
        rc
        lxi h,s_quitc
        call txs
        lxi h,s_quitmsg
        call txs
        call txcrlf
        mvi a,1
        sta hupreq
        ret
s_mjoin:  db "/join ",0
s_mqry:   db "/query ",0
s_msrv:   db "/server ",0
s_mclose: db "/close",0

; Кодировка исходящего: список, номер — в icset.
ui_cs:  mvi a,4
        sta w_n
        mvi a,12
        sta w_tw
        lxi h,csitem
        shld w_item
        lxi h,v_tcs
        call wlist
        push psw
        call uileave
        pop psw
        rc
        sta icset
        lxi h,m_csok
        jmp info
csitem: lxi h,cstab
witem:  add a
        mov e,a
        mvi d,0
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        ret
cstab:  dw v_cs0, v_cs1, v_cs2, v_cs3

; Цели: список непустых, выбор — текущая.
ui_targ:
        mvi b,0                 ; tlmap — номера непустых
        mvi c,0
utg1:   mov a,b
        cpi NTARG
        jnc utg3
        push b
        call tname
        mov a,m
        pop b
        ora a
        jz utg2
        mov e,c
        mvi d,0
        lxi h,tlmap
        dad d
        mov m,b
        inr c
utg2:   inr b
        jmp utg1
utg3:   mov a,c
        ora a
        jnz utg4
        lxi h,v_ttarg
        lxi d,v_none
        jmp ui_msg
utg4:   sta w_n
        mvi a,TLEN
        sta w_tw
        lxi h,tlitem
        shld w_item
        lxi h,v_ttarg
        call wlist
        push psw
        call uileave
        pop psw
        rc
        call tlnum
        jmp tsel_i
tlitem: call tlnum
        jmp tname
tlnum:  mov e,a
        mvi d,0
        lxi h,tlmap
        dad d
        mov a,m
        ret

; ---------------------------------------------------------------- история ленты
; Строки ленты — на квазидиске (третий кусок, KDHIST КБ), кольцом по HLEN:
; знак и цвет на колонку, 160 байт. Строку копит pchook (rowbuf), кончилась
; (lf) — lfhook кладёт её в кольцо. УС+стрелки листают: ↑ ↓ — по строке,
; ← → — по странице; пока листаем, модем не читается (строки ждут в нём),
; любая другая клавиша — назад к живой ленте.
HLEN    equ 200

pchook: lda row                 ; знак C в ленте — в копию строки
        mov b,a
        lda bot
        cmp b
        rc
        lda col
        mov e,a
        mvi d,0
        lxi h,rowbuf
        dad d
        mov m,c
        lxi d,80
        dad d
        lda attr
        mov m,a
        ret
lfhook: lda row                 ; строка ленты кончилась — в кольцо
        mov b,a
        lda bot
        cmp b
        rc
        lda kdhp
        sta kdbank
        lda sbhd
        call hslot
        lxi h,rowbuf
        lxi b,160
        di
        call kdput
        ei
        lda sbhd
        inr a
        cpi HLEN
        jc lfh1
        xra a
lfh1:   sta sbhd
        lda sbn
        cpi HLEN
        jnc rbclr
        inr a
        sta sbn
rbclr:  lxi h,rowbuf            ; копия строки — пустая
        mvi b,80
        mvi a,' '
        call fillb
        mvi b,80
        mvi a,A_TEXT
        jmp fillb
; Ячейка кольца A -> DE: kdha + 160A.
hslot:  mov l,a
        mvi h,0
        dad h
        dad h
        dad h
        dad h
        dad h                   ; 32A
        push h
        dad h
        dad h                   ; 128A
        pop d
        dad d
        xchg
        lhld kdha
        dad d
        xchg
        ret
; Строка истории A (0 — старшая из sbn) -> rowv.
qhget:   mov c,a
        lda sbn
        mov b,a
        lda sbhd
        sub b
        jnc qhg1
        adi HLEN
qhg1:    add c                   ; + номер, по модулю HLEN (сумма < 400)
        jc qhg2
        cpi HLEN
        jc hg3
        sui HLEN
        jmp hg3
qhg2:    adi 256-HLEN
hg3:    call hslot
        lxi h,rowv
        lxi b,160
        lda kdhp
        sta kdbank
        di
        call kdget
        ei
        ret

; Строка экрана vr из буфера vbuf (знаки, за ними цвета) — кусками одного
; цвета.
vrow:   call rflush
        call cuoff
        xra a
        sta vcol
vr1:    lda vcol
        cpi 80
        rnc
        mov c,a
        mvi b,0
        lhld vbuf
        dad b
        push h                  ; знаки куска
        lxi d,80
        dad d
        mov a,m                 ; цвет
        sta dat
        mvi e,0                 ; длина: пока цвет тот же
vr2:    inr e
        inx h
        mov a,c
        add e
        cpi 80
        jnc vr3
        lda dat
        cmp m
        jz vr2
vr3:    lda vr
        sta dr
        lda vcol
        sta dc
        add e
        sta vcol
        mov a,e
        sta dn
        sta sg_n
        pop h
        call seg
        jmp vr1
; Строка экрана A: строка истории B (D = 1 — её нет, строка пустая).
vhist:  sta vr
        dcr d
        jz vh9
        mov a,b
        call qhget
        lxi h,rowv
        shld vbuf
        jmp vrow
vh9:    lda vr
        jmp vzero

; Страница при sboff: строка r — история sbn - sboff - 22 + r.
vview:  xra a
vv1:    push psw
        mov c,a
        lda sboff
        mov b,a
        lda sbn
        sub b
        add c
        mvi d,0
        sui 22                  ; CY — раньше начала истории
        jnc vv2
        inr d
vv2:    mov b,a
        pop psw
        push psw
        call vhist
        pop psw
        inr a
        cpi 23
        jc vv1
        mvi a,1
        sta bardirty
        ret
; Живая лента: строки до row — из истории, row — копия, ниже — пусто.
vlive:  xra a
qvl1:    push psw
        mov c,a
        lda row
        cmp c
        jz vl3
        jc vl4
        sub c                   ; row - r
        mov b,a
        lda sbn
        mvi d,0
        sub b
        jnc qvl5
        inr d
qvl5:   mov b,a
        mov a,c
        call vhist
vl2:    pop psw
        inr a
        cpi 23
        jc qvl1
        mvi a,1
        sta bardirty
        ret
vl3:    mov a,c
        sta vr
        lxi h,rowbuf
        shld vbuf
        call vrow
        jmp vl2
vl4:    mov a,c
        call vzero
        jmp vl2

; УС+стрелки (B0h ←, B1h ↑, B2h →, B3h ↓).
k_sb:   cpi 0B1h
        jz sb_up
        cpi 0B3h
        jz sb_dn
        cpi 0B0h
        jz sb_pu
sb_pd:  lda sboff               ; страница вперёд
        sui 22
        jc sbexit
        jz sbexit
        sta sboff
        jmp vview
sb_pu:  lda sbn                 ; страница назад
        mov b,a
        lda sboff
        adi 22
        cmp b
        jc sbp1
        mov a,b
sbp1:   sta sboff
        ora a
        rz
        jmp vview
sb_up:  lda sbn                 ; строка назад
        mov b,a
        lda sboff
        cmp b
        rnc
        inr a
        sta sboff
        dcr a
        jnz sbu0
        lda row                 ; с живой ленты: полная — тот же сдвиг, иначе целиком
        mov b,a
        lda bot
        cmp b
        jnz vview
sbu0:   call inhide             ; строка ввода — пустая: прокрутка успеет всё
        mvi b,0
        mvi c,22
        call sdn
        lda sboff               ; сверху — sbn - sboff - 22
        mov b,a
        lda sbn
        sub b
        mvi d,0
        sui 22
        jnc sbu1
        inr d
sbu1:   mov b,a
        xra a
        call vhist
        mvi a,1
        sta bardirty
        ret
sb_dn:  lda sboff               ; строка вперёд
        ora a
        rz
        dcr a
        sta sboff
        jnz sbd0
        lda row                 ; к живой ленте: полная — сдвиг и копия строки
        mov b,a
        lda bot
        cmp b
        jnz sbexit
        mvi b,0
        mvi c,22
        call sup
        mvi a,22
        sta vr
        lxi h,rowbuf
        shld vbuf
        call vrow
        mvi a,1
        sta bardirty
        ret
sbd0:   mvi b,0
        mvi c,22
        call sup
        lda sboff               ; снизу — sbn - sboff
        mov b,a
        lda sbn
        sub b
        mov b,a
        mvi d,0
        mvi a,22
        call vhist
        mvi a,1
        sta bardirty
        ret
sbexit: xra a
        sta sboff
        jmp vlive
; HL -> DE до нуля (без него), DE — за последним.
strcp0: mov a,m
        ora a
        rz
        stax d
        inx h
        inx d
        jmp strcp0
; « N» (A, без нулей впереди) -> DE.
dec3:   mov c,a
        mvi a,' '
        stax d
        inx d
        mov a,c
        mvi b,100
        call dd1
        mvi b,10
        call dd1
        mov a,c
        adi '0'
        stax d
        inx d
        ret
dd1:    mvi l,'0'-1             ; цифра C / B, если она или старшие не ноль
dd2:    inr l
        mov a,c
        sub b
        mov c,a
        jnc dd2
        add b
        mov c,a
        mov a,l
        cpi '0'
        jnz dd3
        lda ddz
        ora a
        rz
dd3:    stax d
        inx d
        mvi a,1
        sta ddz
        ret

; ---------------------------------------------------------------- клавиши
dokeys: lda keyn
        ora a
        rz
        mov b,a
        lxi h,keyq
dk1:    mov a,m
        push h
        push b
        call key1
        pop b
        pop h
        inx h
        dcr b
        jnz dk1
        xra a
        sta keyn
        ret

key1:   mov c,a
        cpi 0B0h                ; УС+стрелки — листать ленту
        jc k1l
        cpi 0B4h
        jc k_sb
k1l:    lda sboff               ; прочее — сперва назад к живой ленте
        ora a
        jz k1m
        push b
        call sbexit
        pop b
k1m:    mvi a,1
        sta indirty
        lda fnp
        ora a
        jz k1a
        xra a
        sta fnp
        mov a,c                 ; F2..F5 — цели 2..5
        sui 1
        jmp tsel_i
k1a:    mov a,c
        cpi 0FFh
        jz k_fn
        cpi 0F8h
        jz hprev
        cpi 0F9h
        jz hnext
        cpi 0FAh
        jz k_rt
        cpi 0FBh
        jz k_lt
        cpi 0FCh
        jz k_home
        cpi 0FDh
        jz k_del
        cpi 0FEh
        jz k_f1
        cpi 13
        jz k_enter
        cpi 8
        jz k_bs
        cpi 7Fh
        jz k_bs
        cpi 9
        jz k_tab
        cpi 1Bh
        jz k_clr
        cpi 0Eh                 ; УС+N
        mvi c,1
        jz tstep
        cpi 10h                 ; УС+P
        mvi c,0FFh
        jz tstep
        cpi 0Ch                 ; УС+L
        jz k_cls
        cpi 05h                 ; УС+E — в конец
        jz k_end
        cpi 20h
        rc
        jmp insch
k_fn:   sta fnp
        ret
k_f1:   xra a
        jmp tsel_i
k_rt:   lda ilen
        mov b,a
        lda ipos
        cmp b
        rnc
        inr a
        sta ipos
        ret
k_lt:   lda ipos
        ora a
        rz
        dcr a
        sta ipos
        ret
k_home: xra a
        sta ipos
        ret
k_end:  lda ilen
        sta ipos
        ret
k_clr:  xra a
        sta ilen
        sta ipos
        sta iview
        ret
k_cls:  call rbclr
        mvi a,A_TEXT
        sta battr
        call cls
        xra a
        sta row
        sta col
        sta wrapn
        mvi a,1
        sta bardirty
        ret

; Знак A — в строку на место курсора.
insch:  mov c,a
        lda ilen
        cpi IMAX
        rnc
        mov b,a                 ; сдвиг вправо: ibuf[i] = ibuf[i-1], i = ilen..ipos+1
        lxi h,ibuf
        mov e,a
        mvi d,0
        dad d
        lda ipos
        mov d,a
is1:    mov a,b
        cmp d
        jz is2
        dcx h
        mov a,m
        inx h
        mov m,a
        dcx h
        dcr b
        jmp is1
is2:    mov m,c
        lda ilen
        inr a
        sta ilen
        lda ipos
        inr a
        sta ipos
        ret

k_bs:   lda ipos
        ora a
        rz
        dcr a
        sta ipos
k_del:  lda ilen                ; удалить ibuf[ipos]: сдвиг влево
        mov b,a
        lda ipos
        cmp b
        rnc
        mov e,a
        mvi d,0
        lxi h,ibuf
        dad d
        mov c,a
kd_1:   mov a,c
        inr a
        cmp b
        jnc kd_2
        inx h
        mov a,m
        dcx h
        mov m,a
        inx h
        inr c
        jmp kd_1
kd_2:   lda ilen
        dcr a
        sta ilen
        ret

; ТАБ: слово перед курсором — до ника из недавних (первый подходящий); в
; начале строки — ещё «: ».
k_tab:  lda ipos                ; начало слова
        mov b,a
        mov c,a
kt1:    mov a,c
        ora a
        jz kt2
        dcr c
        mov e,c
        mvi d,0
        lxi h,ibuf
        dad d
        mov a,m
        cpi ' '
        jnz kt1
        inr c
kt2:    mov a,b
        sub c
        rz                      ; пустое слово
        sta tw_n
        mov a,c
        sta tw_s
        lxi h,rnick
        mvi b,NRNICK
kt3:    mov a,m
        ora a
        jz kt5
        push h
        push b
        call twmatch
        pop b
        pop h
        jz kt6
kt5:    lxi d,16
        dad d
        dcr b
        jnz kt3
        ret
kt6:    push h                  ; слово — прочь, ник — вставить
        lda tw_n
        mov b,a
kt7:    push b
        call k_bs
        pop b
        dcr b
        jnz kt7
        pop h
kt8:    mov a,m
        ora a
        jz kt9
        push h
        call insch
        pop h
        inx h
        jmp kt8
kt9:    lda tw_s
        ora a
        rnz
        mvi a,':'
        call insch
        mvi a,' '
        jmp insch
; Ник HL начинается словом ibuf[tw_s], tw_n знаков? Z — да.
twmatch:
        lda tw_s
        mov e,a
        mvi d,0
        push h
        lxi h,ibuf
        dad d
        xchg
        pop h
        lda tw_n
        mov b,a
tm1:    mov a,m
        ora a
        jz tm9
        call upc
        mov c,a
        ldax d
        call upc
        cmp c
        rnz
        inx h
        inx d
        dcr b
        jnz tm1
        ret
tm9:    ori 1
        ret

; ВК: строка — в историю и в дело.
k_enter:
        lda ilen
        ora a
        rz
        call hadd
        lda ilen
        mov e,a
        mvi d,0
        lxi h,ibuf
        dad d
        mvi m,0
        xra a
        sta ilen
        sta ipos
        sta iview
        lda hcnt
        sta hidx
        lxi h,ibuf
        mov a,m
        cpi '/'
        jz runcmd
; Текст — в текущую цель.
say:    push h
        call needtarg
        pop h
        rc
        push h
        lxi h,s_privmsg
        call txs
        call curname
        call txs
        lxi h,s_spcol
        call txs
        pop h
        push h
        call sendg
        call txcrlf
        call mline
        mvi a,A_TEXT
        sta attr
        mvi a,'<'
        call pch
        mvi a,A_NICK
        sta attr
        lxi h,mynick
        call pstr
        mvi a,A_TEXT
        sta attr
        lxi h,s_gt
        call pstr
        pop h
        jmp pstr
s_privmsg: db "PRIVMSG ",0
s_spcol:   db " :",0

; Есть ли текущая цель и соединение? CY — нет (и сказано).
needtarg:
        call needcon
        rc
        lda tcur
        cpi 0FFh
        cmc
        rnc
        lxi h,m_notarg
        call info
        stc
        ret
needcon:
        lda cstate
        cpi 3
        rnc
        lxi h,m_nocon
        call info
        stc
        ret

curname:
        lda tcur
        jmp tname

; Знаки шрифта HL (до нуля) — модему в кодировке icset.
sendg:  mov a,m
        ora a
        rz
        push h
        call enc
        pop h
        inx h
        jmp sendg
; Знак A -> модему.
enc:    cpi 80h
        jc tx
        mov c,a
        lda icset
        cpi 3
        mov a,c
        jz tx                   ; CP866 как есть
        lda icset
        ora a
        jnz enc8
        mov a,c                 ; UTF-8: только кириллица
        cpi 0F0h
        jz eyo
        cpi 0F1h
        jz eyo2
        cpi 0B0h
        jc eA
        cpi 0E0h
        jc encq
        cpi 0F0h
        jnc encq
        sui 0E0h                ; р..я — D1h, 80h+
        adi 80h
        mov c,a
        mvi a,0D1h
        call tx
        mov a,c
        jmp tx
eA:     adi 10h                 ; А..п — D0h, 90h+
        mov c,a
        mvi a,0D0h
        call tx
        mov a,c
        jmp tx
eyo:    mvi a,0D0h
        call tx
        mvi a,81h
        jmp tx
eyo2:   mvi a,0D1h
        call tx
        mvi a,91h
        jmp tx
enc8:   lxi h,T1251             ; где этот знак в таблице
        cpi 1
        jz en1
        lxi h,TKOI
en1:    mvi b,0
en2:    mov a,m
        cmp c
        jz en3
        inx h
        inr b
        mov a,b
        cpi 128
        jnz en2
encq:   mvi a,'?'
        jmp tx
en3:    mov a,b
        ori 80h
        jmp tx

; ---------------------------------------------------------------- команды ввода
; HL — строка с «/» (знаки шрифта, команда — латиницей).
runcmd: inx h
        lxi d,cword             ; слово — заглавными, до 10
        mvi b,10
rc1:    mov a,m
        ora a
        jz rc2
        cpi ' '
        jz rc2
        call upc
        stax d
        inx d
        inx h
        dcr b
        jnz rc1
rc2:    xra a
        stax d
rc3:    mov a,m                 ; аргументы
        cpi ' '
        jnz rc4
        inx h
        jmp rc3
rc4:    shld cargs
        lxi h,utab
rc5:    mov a,m
        ora a
        jz u_other
        lxi d,cword
        push h
        call streqi
        pop h
        jz rc7
rc6:    mov a,m
        inx h
        ora a
        jnz rc6
        inx h
        inx h
        jmp rc5
rc7:    mov a,m
        inx h
        ora a
        jnz rc7
        mov a,m
        inx h
        mov h,m
        mov l,a
        pchl

utab:   db "JOIN",0
        dw u_join
        db "J",0
        dw u_join
        db "PART",0
        dw u_part
        db "MSG",0
        dw u_msg
        db "QUERY",0
        dw u_query
        db "Q",0
        dw u_query
        db "ME",0
        dw u_me
        db "NICK",0
        dw u_nick
        db "TOPIC",0
        dw u_topic
        db "NAMES",0
        dw u_names
        db "QUIT",0
        dw u_quit
        db "SERVER",0
        dw u_server
        db "CLOSE",0
        dw u_close
        db "CS",0
        dw u_cs
        db "RAW",0
        dw u_raw
        db "QUOTE",0
        dw u_raw
        db "HELP",0
        dw u_help
        db "LIST",0
        dw u_list
        db 0

; «КОМАНДА аргументы» — серверу.
; /list слово: серверу — голый LIST (шаблоны RusNet не понимает), в ленту —
; только 322, где слово есть в имени или теме. /list #имя[,#имя] без * и ? —
; серверу как есть: точные имена он понимает. /list — как было.
u_list: call needcon
        rc
        xra a
        sta lfilt
        lhld cargs
        mov a,m
        ora a
        jz u_other
        cpi '#'
        jnz ul2
ul1:    mov a,m                 ; #имя: * или ? — фильтр, нет — как есть
        ora a
        jz u_other
        cpi ' '
        jz u_other
        cpi '*'
        jz ul2
        cpi '?'
        jz ul2
        inx h
        jmp ul1
ul2:    lhld cargs              ; слово (без * и ?) — в lfilt
        lxi d,lfilt
        mvi b,30
ul3:    mov a,m
        ora a
        jz ul4
        cpi ' '
        jz ul4
        inx h
        cpi '*'
        jz ul3
        cpi '?'
        jz ul3
        stax d
        inx d
        dcr b
        jnz ul3
ul4:    xra a
        stax d
        lxi h,m_lfilt
        call info
        lxi h,s_list
        call txs
        jmp txcrlf
s_list: db "LIST",0

u_other:
        call needcon
        rc
        lxi h,cword
        call txs
        lhld cargs
        mov a,m
        ora a
        jz txcrlf
        mvi a,' '
        call tx
u_send: lhld cargs
        call sendg
        jmp txcrlf
u_raw:  call needcon
        rc
        jmp u_send

u_join: call needcon
        rc
        lxi h,s_join
        call txs
        jmp u_send
s_join: db "JOIN ",0

; Первое слово аргументов -> tmpn, cargs — на остаток.
argword:
        lhld cargs
        lxi d,tmpn
        mvi b,TLEN-1
aw1:    mov a,m
        ora a
        jz aw2
        cpi ' '
        jz aw2
        stax d
        inx h
        inx d
        dcr b
        jnz aw1
aw2:    xra a
        stax d
aw3:    mov a,m
        cpi ' '
        jnz aw4
        inx h
        jmp aw3
aw4:    shld cargs
        lxi h,tmpn
        ret

u_part: call needcon
        rc
        lxi h,s_part
        call txs
        lhld cargs
        mov a,m
        call ischr
        jz u_send               ; /part #канал [...]
        call curnameq
        rc
        call txs
        lhld cargs
        mov a,m
        ora a
        jz txcrlf
        lxi h,s_spcol
        call txs
        jmp u_send
s_part: db "PART ",0

; A — знак канала (#&+!)? Z — да.
ischr:  cpi '#'
        rz
        cpi '&'
        rz
        cpi '+'
        rz
        cpi '!'
        ret

; Имя текущей цели или «нет цели»: CY.
curnameq:
        lda tcur
        cpi 0FFh
        jz cnq1
        jmp tname
cnq1:   lxi h,m_notarg
        call info
        stc
        ret

u_msg:  call needcon
        rc
        call argword
        lxi h,s_privmsg
        call txs
        lxi h,tmpn
        call txs
        lxi h,s_spcol
        call txs
        lhld cargs
        call sendg
        call txcrlf
        call mline              ; «-> *ник* текст»
        mvi a,A_NICK
        sta attr
        lxi h,s_arrow
        call pstr
        lxi h,tmpn
        call pstr
        mvi a,'*'
        call pch
        mvi a,' '
        call pch
        mvi a,A_TEXT
        sta attr
        lhld cargs
        jmp pstr
s_arrow: db "-> *",0

u_query:
        call argword
        mov a,m
        ora a
        rz
        call tadd
        rc
        jmp tsel_i

u_me:   call needtarg
        rc
        lxi h,s_privmsg
        call txs
        call curname
        call txs
        lxi h,s_actpre
        call txs
        lhld cargs
        call sendg
        mvi a,1
        call tx
        call txcrlf
        call mline
        mvi a,A_NICK
        sta attr
        lxi h,s_act
        call pstr
        lxi h,mynick
        call pstr
        mvi a,' '
        call pch
        mvi a,A_TEXT
        sta attr
        lhld cargs
        jmp pstr
s_actpre: db " :",1,"ACTION ",0

u_nick: call argword
        mov a,m
        ora a
        rz
        lda cstate              ; не на сервере — просто запомнить
        cpi 2
        jnc un1
        call strlen
        call setnick
        mvi a,1
        sta bardirty
        ret
un1:    lxi h,s_nickc
        call txs
        lxi h,tmpn
        call txs
        jmp txcrlf
; HL (с нулём) -> DE — длина, HL цел.
strlen: push h
        lxi d,0
sl_1:   mov a,m
        ora a
        jz sl_2
        inx h
        inx d
        jmp sl_1
sl_2:   pop h
        ret

u_topic:
        call needcon
        rc
        lxi h,s_topicc
        call txs
        lhld cargs
        mov a,m
        call ischr
        jz u_send
        call curnameq
        rc
        call txs
        lhld cargs
        mov a,m
        ora a
        jz txcrlf
        lxi h,s_spcol
        call txs
        jmp u_send
s_topicc: db "TOPIC ",0

u_names:
        call needcon
        rc
        lxi h,s_namesc
        call txs
        lhld cargs
        mov a,m
        ora a
        jnz u_send
        call curnameq
        rc
        call txs
        jmp txcrlf
s_namesc: db "NAMES ",0

u_quit: lda cstate
        cpi 2
        jc uq9
        mvi a,1
        sta qexit
        lxi h,s_quitc
        call txs
        lhld cargs
        mov a,m
        ora a
        jnz uq1
        lxi h,s_quitmsg
        call txs
        jmp txcrlf
uq1:    call sendg
        jmp txcrlf
uq9:    mvi a,1                 ; соединения нет — сразу в ОС
        sta quit
        ret
s_quitc:   db "QUIT :",0
s_quitmsg: db "IRC.COM for Vector-06C",0

u_server:
        call argword
        mov a,m
        ora a
        rz
        lxi d,server
        call strcpy
        lda cstate
        ora a
        jz dial
        cpi 2                   ; на сервере — QUIT, трубку и потом набор
        jc us1
        lxi h,s_quitc
        call txs
        lxi h,s_quitmsg
        call txs
        call txcrlf
us1:    mvi a,1
        sta pdial
        sta hupreq
        ret
; HL -> DE до нуля, не длиннее 63.
strcpy: mvi b,63
scp1:   mov a,m
        stax d
        ora a
        rz
        inx h
        inx d
        dcr b
        jnz scp1
        xra a
        stax d
        ret

u_close:
        lda tcur
        cpi 0FFh
        rz
        call tname
        mov a,m
        call ischr
        jnz uc1
        lda cstate              ; канал — выйти
        cpi 3
        jc uc1
        push h
        lxi h,s_part
        call txs
        pop h
        call txs
        call txcrlf
uc1:    lda tcur
        jmp tdel

u_cs:   lhld cargs
        mov a,m
        call upc
        mvi b,0
        cpi 'U'
        jz ucs1
        inr b
        cpi '1'
        jz ucs1
        inr b
        cpi 'K'
        jz ucs1
        inr b
        cpi '8'
        jz ucs1
        lxi h,m_csbad
        jmp info
ucs1:   mov a,b
        sta icset
        lxi h,m_csok
        jmp info

u_help: call mline
        mvi a,A_INFO
        sta attr
        lxi h,m_help
uh1:    mov a,m
        ora a
        rz
        inx h
        cpi 13
        jz uh1
        cpi 10
        jz uh2
        push h
        call putc
        pop h
        jmp uh1
uh2:    push h
        call mline
        pop h
        jmp uh1

; ---------------------------------------------------------------- соединение
dial:   lxi h,m_dial
        call info
        lxi h,server
        call pstr
        lxi h,s_atdt
        call txs
        lxi h,server
        call txs
        mvi a,13
        call tx
        mvi a,1
        sta cstate
        xra a
        sta pdial
        ret
s_atdt: db "ATDT ",0

register:
        lxi h,s_nickc
        call txs
        lxi h,mynick
        call txs
        call txcrlf
        lxi h,s_user
        call txs
        lxi h,mynick
        call txs
        lxi h,s_user2
        call txs
        lxi h,realname
        call txs
        jmp txcrlf
s_user:  db "USER ",0
s_user2: db " 0 * :",0

; Трубку — секунда тишины, +++, секунда, ATH; потом, если просили, набор.
hupstep:
        lda qexit               ; /quit: сервер закрыл — в ОС
        ora a
        jz hs0
        lda cstate
        ora a
        jnz hs0
        mvi a,1
        sta quit
hs0:    lda hupreq
        ora a
        jz hs1
        xra a
        sta hupreq
        lda frames
        sta hupt
        mvi a,1
        sta hupst
        ret
hs1:    lda hupst
        ora a
        rz
        lda hupt
        mov b,a
        lda frames
        sub b
        cpi 60
        rc
        lda frames
        sta hupt
        lda hupst
        cpi 1
        jnz hs2
        lxi h,s_plus
        call txs
        mvi a,2
        sta hupst
        ret
hs2:    lxi h,s_ath
        call txs
        xra a
        sta hupst
        sta cstate
        lda pdial
        ora a
        rz
        jmp dial
s_plus: db "+++",0
s_ath:  db "ATH",13,0

; ---------------------------------------------------------------- история ввода
; hbuf — строки подряд с нулями; hcnt строк; hend — конец; hidx —
; вспомненная (hcnt — новая).
hadd:   lda ilen
        ora a
        rz
        cpi 120
        rnc                     ; длинные — не помним
ha2:    lda hcnt
        cpi HISTMAX
        jnc ha3
        lhld hend
        lda ilen
        mov e,a
        mvi d,0
        dad d
        inx h
        lxi d,hbuf+HBUFSZ
        mov a,l
        sub e
        mov a,h
        sbb d
        jc ha4
ha3:    call hdrop
        jmp ha2
ha4:    lhld hend
        lxi d,ibuf
        lda ilen
        mov b,a
ha5:    ldax d
        mov m,a
        inx h
        inx d
        dcr b
        jnz ha5
        mvi m,0
        inx h
        shld hend
        lda hcnt
        inr a
        sta hcnt
        ret

hdrop:  lxi h,hbuf
hd1:    mov a,m
        inx h
        ora a
        jnz hd1
        xchg
        lxi h,hbuf
hd2:    lda hend
        cmp e
        jnz hd3
        lda hend+1
        cmp d
        jz hd4
hd3:    ldax d
        mov m,a
        inx h
        inx d
        jmp hd2
hd4:    shld hend
        lda hcnt
        dcr a
        sta hcnt
        ret

hget:   lxi h,hbuf
        mov b,a
hg1:    mov a,b
        ora a
        rz
hg2:    mov a,m
        inx h
        ora a
        jnz hg2
        dcr b
        jmp hg1

hprev:  lda hidx
        ora a
        rz
        dcr a
        jmp hrec
hnext:  lda hcnt
        mov b,a
        lda hidx
        cmp b
        rz
        inr a
hrec:   sta hidx
        xra a
        sta ilen
        sta ipos
        sta iview
        lda hcnt
        mov b,a
        lda hidx
        cmp b
        rz
        call hget
        lxi d,ibuf
hr1:    mov a,m
        ora a
        jz hr2
        stax d
        inx h
        inx d
        lda ilen
        inr a
        sta ilen
        jmp hr1
hr2:    lda ilen
        sta ipos
        ret

; ---------------------------------------------------------------- файлы
; Файл (имя HL, 11 знаков) построчно: DE — обработчик строки (HL — строка
; с нулём в lb). Нет файла — ничего.
fload:  push d
        call fcbset
        pop d
        xchg
        shld fl_h
        xra a
        sta lbn
        lxi d,fcb
        call fopen              ; нет на текущем — на A:, если он в ходу
        inr a
        rz
fl1_i:    lxi d,fbuf
        mvi c,26
        call BDOS
        lxi d,fcb
        mvi c,20
        call BDOS
        ora a
        jnz fl9
        lxi h,fbuf
        mvi b,128
fl2:    mov a,m
        cpi 1Ah
        jz fl9
        push h
        push b
        call flb
        pop b
        pop h
        inx h
        dcr b
        jnz fl2
        jmp fl1_i
fl9:    lda lbn                 ; последняя без LF
        ora a
        rz
        mvi a,10
; Байт файла: строки до LF, CR — мимо.
flb:    cpi 13
        rz
        cpi 10
        jz fb1
        mov c,a
        lda lbn
        cpi 127
        rnc
        mov e,a
        mvi d,0
        lxi h,lb
        dad d
        mov m,c
        inr a
        sta lbn
        ret
fb1:    lda lbn
        mov e,a
        mvi d,0
        lxi h,lb
        dad d
        mvi m,0
        xra a
        sta lbn
        lhld fl_h
        xchg
        lxi h,lb
        push d
        ret                     ; в обработчик, HL — строка

; FCB: диск по умолчанию, имя HL (11 знаков).
fcbset: push h
        lxi h,fcb
        mvi b,36
        xra a
        call fillb
        pop h
        lxi d,fcb+1
        mvi b,11
        jmp copyb

; /cs без сообщения: при чтении IRC.INI экрана ещё нет.
u_cs_q: lhld cargs
        mov a,m
        call upc
        mvi b,0
        cpi 'U'
        jz ucq
        inr b
        cpi '1'
        jz ucq
        inr b
        cpi 'K'
        jz ucq
        inr b
        cpi '8'
        rnz
ucq:    mov a,b
        sta icset
        ret
n_his:  db "IRC     HIS"

; Состояние и история -> IRC.HIS.
hsave:  lxi h,n_his
        call fcbset
        lxi d,fcb
        mvi c,19
        call BDOS
        lxi d,fcb
        mvi c,22
        call BDOS
        inr a
        rz
        lxi d,fbuf
        mvi c,26
        call BDOS
        xra a
        sta fpos
        mvi a,'S'
        call fput
        lda cstate
        cpi 3
        mvi a,'0'
        jnz hv0
        mvi a,'3'
hv0:    call fput
        call fnl
        mvi a,'N'
        call fput
        lxi h,mynick
        call fputs
        call fnl
        mvi b,0
hv1:    mov a,b
        cpi NTARG
        jnc hv3
        push b
        call tname
        mov a,m
        ora a
        jz hv2
        push h
        mvi a,'T'
        call fput
        pop h
        call fputs
        call fnl
hv2:    pop b
        inr b
        jmp hv1
hv3:    lda tcur
        cpi NTARG
        jnc hv4
        push psw
        mvi a,'C'
        call fput
        pop psw
        adi '0'
        call fput
        call fnl
hv4:    lxi h,hbuf
hv5:    xchg
        lhld hend
        mov a,l
        cmp e
        jnz hv6
        mov a,h
        cmp d
        jz hv8
hv6:    xchg
        push h
        mvi a,'H'
        call fput
        pop h
        call fputs
        inx h
        push h
        call fnl
        pop h
        jmp hv5
hv8:    mvi a,1Ah
        call fput
        lda fpos
        ora a
        jnz hv8
        lxi d,fcb
        mvi c,16
        jmp BDOS

fputs:  mov a,m
        ora a
        rz
        push h
        call fput
        pop h
        inx h
        jmp fputs
fnl:    mvi a,13
        call fput
        mvi a,10
fput:   mov c,a
        lda fpos
        mov e,a
        mvi d,0
        lxi h,fbuf
        dad d
        mov m,c
        inr a
        ani 7Fh
        sta fpos
        rnz
        lxi d,fcb
        mvi c,21
        jmp BDOS


        .include keys.inc
        .include text.inc
        .include uni.inc
        .include glyph.inc
        .include drawirc.inc
BLITWIN equ 1                   ; окна через блиттер (blit.inc), если он есть; иначе копия экрана на квазидиск
BBCURSOR equ 1                  ; blit.inc: курсор мыши — стрелка блиттера
BBBUF   equ 80                  ; blit.inc: байт команд до записи в кольцо
bb_buf  equ runbuf              ; цепочка знаков main-экрана (80 байт) при окнах свободна: rflush сделан до uienter
        .include win.inc
        .include blit.inc
        .include ircstr.inc

m_nobrd:  db "No modem: no UART 16550 at port 28h",13,10,0
m_noesp:  db "The modem does not answer",13,10,0
m_bye:    db 13,10,"IRC: back to the OS, disconnected",13,10,0
m_atcl:   db "AT*CL",13,0
m_noini:  db "No server: put SERVER host:port and NICK name into IRC.INI, or /server host:port",0
m_conn:   db "Connected, logging in",0
m_fail:   db "Not connected: ",0
m_disc:   db "Disconnected",0
m_dial:   db "Dialing ",0
m_notarg: db "No target: /join #channel or /query nick",0
m_nocon:  db "Not on a server: /server host:port",0
m_full:   db "Too many channels and queries: /close one",0
m_csbad:  db "Charset: /cs utf, 1251, koi8 or 866",0
m_csok:   db "Charset set",0
m_lfilt:  db "LIST: only channels with this word in the name or topic",0
m_help:   db "IRC - IRC client for the modem at ports 28h-2Dh (16550)",13,10
          db "IRC.INI: SERVER host:port, NICK, NAME, CHARSET utf|1251|koi8|866, /commands",13,10
          db "/join #c  /part  /msg nick text  /query nick  /me text  /nick n  /topic",13,10
          db "/names  /list word  /close  /server host:port  /cs charset  /raw line",13,10
          db "/quit  /help",13,10
          db 93h,91h,"+up/down - feed back and forth by a line, ",93h,91h,"+left/right - by a page",13,10
          db "Other /COMMAND args go to the server. Keys: F1-F5, ",93h,91h,"+N, ",93h,91h,"+P - targets,",13,10
          db 92h,80h,81h," - nick, up/down - history, ",80h,90h,"2 - clear, ",93h,91h,"+L - clear screen,",13,10
          db 93h,91h,"+1 help, ",93h,91h,"+2 join, ",93h,91h,"+3 targets, ",93h,91h,"+4 disconnect, ",93h,91h,"+5 menu,",13,10
          db 93h,91h,"+Q exit",13,10,0

; Четыре цвета (BBGGGRRR): чёрный, тёмный бирюзовый, серый, белый.
COLS4:  db 00h, 0A0h, 0ADh, 0F6h

; ---------------------------------------------------------------- данные
oldsp:  dw 0
kd_sp:  dw 0
kd_t:   dw 0
kd_d:   dw 0
kd_v1:  db 0                    ; что писать в 10h и 11h при обмене (kdsel)
kd_v2:  db 0
kdbank: db 10h                  ; байт куска для kdput/kdget: регистр, D: — разряд 7 (kd.inc)
kdosp:  db 10h                  ; копия ОС: порт и адрес куска (kdcheck)
kdosa:  dw 0
kdscp:  db 10h                  ; экран под окнами: порт и адрес куска
kdsca:  dw 0
cs_sp:  dw 0
cs_top: dw 0
sg_src: dw 0
sg_tln: dw 0, 0
sg_tlm: dw 0, 0
sg_trn: dw 0, 0
sg_trm: dw 0, 0
sg_xl:  dw CL_E1
sg_xr:  dw CR_E1
mp_src: dw 0
oldrst: db 0, 0, 0
oldkvaz: db 0
dgok:   db 0
dgon:   db 0
oldpal: ds 16
pal16:  ds 16
paldirty: db 0
scroll: db 0FFh
frames: db 0
kbmat:  ds 9
kbisr:  ds 9                    ; сразу за kbmat: обработчик кадра ходит по ним с шагом 9
kblat:  ds 9
kbsnap: ds 9
kbmod:  db 0
kmods:  db 0
lastr:  db 0FFh
lastc:  db 0
lastt:  db 0
rus:    db 0
quit:   db 0
xmreq:  db 0
hupreq: db 0
hupst:  db 0
hupt:   db 0
fnp:    db 0
uireq:  db 0
tlmap:  ds NTARG
w_saved: db 0
w_mouse: db 0
m_r:    db 0
m_c:    db 0
m_b:    db 0
m_bold: db 0
m_pr:   db 0
m_pc:   db 0
m_vis:  db 0
w_kq:   db 0
w_r:    db 0
w_c:    db 0
w_h:    db 0
w_w:    db 0
w_a:    db 0
w_ttl:  dw 0
w_txt:  dw 0
w_tw:   db 0
w_n:    db 0
w_sel:  db 0
w_top:  db 0
w_vis:  db 0
w_item: dw 0
w_its:  dw 0
w_mi:   db 0
w_mcnt: db 0
w_mcol: ds 8
w_col:  db 0
w_r0:   db 0
w_r1:   db 0
w_n10:  db 0
w_lo:   db 0
w_pg:   db 0
w_len:  db 0
w_max:  db 50
w_cur:  db 0
w_menus: dw 0
w_tp:   dw 0
w_trow: db 0
w_tcol: db 0
w_tat:  db 0
w_twid: db 0
w_toff: db 0
w_dlen: db 0
w_bud:  db 0
qtry:   db 0
wline:  ds 81
wbuf:   ds 64
keyq:   ds 16
keyn:   db 0
bcnt:   db 0
cur_r:  db 0FFh
cur_c:  db 0
cvis:   db 0
dr:     db 0
dc:     db 0
dn:     db 0
dat:    db 0
cross:  db 0
cm1:    db 0
cm2:    db 0
sg_n:   db 0
sg_y:   db 0
sg_j:   db 0
sg_c:   db 0
sg_e:   db 0
sg_bl:  db 0
sg_k:   ds 3
sg_bx:  db 0
seq:    db 0
reqop:  db 0
rsplen: db 0
rspdat: ds 33
row:    db 0
col:    db 0
wrapn:  db 0
attr:   db 2
battr:  db 2
top:    db 0
bot:    db MSGBOT
rlast:  db 24
sct:    db 0
scb:    db 0
bl_r:   db 0
bl_c:   db 0
bl_n:   db 0
run_n:  db 0
run_r:  db 0
run_c:  db 0
run_a:  db 0
runbuf: ds 80
; IRC
cstate: db 0                    ; 0 — модем в командах, 1 — набор, 2 — на связи, 3 — на сервере
pdial:  db 0
qexit:  db 0
icset:  db 0                    ; 0 - UTF-8, 1 - CP1251, 2 - KOI8-R, 3 - CP866
cs8:    db 1
lutf:   db 0
u8m:    db 0
u8c:    db 0
u8v:    dw 0
bardirty: db 1
bstate: db 0FFh
indirty:  db 1
mynick: db "vector"
        ds TLEN-6
mylen:  db 6
realname: db "Vector-06C"
        ds 40
server: ds 64
tcur:   db 0FFh
tact:   ds NTARG
tnames: ds NTARG*TLEN
tmpn:   ds TLEN
rnick:  ds NRNICK*16
cword:  ds 11
cargs:  dw 0
sboff:  db 0                    ; на сколько строк листнули назад (0 — живая лента)
sbn:    db 0                    ; строк в истории
sbhd:   db 0                    ; куда класть следующую
vr:     db 0
vcol:   db 0
vbuf:   dw 0
kdhp:   db 10h
kdha:   dw 0
sbtxt:  ds 16
ddz:    db 0
pcap:   db 0
capn:   db 0
lfilt:  ds 31
tw_s:   db 0
tw_n:   db 0
pfx:    dw 0
pfxl:   dw 0
cmdp:   dw 0
cmdl:   db 0
np:     db 0
pp:     ds 16
pl:     ds 16
rend:   dw 0
rpos:   dw rline
ilen:   db 0
ipos:   db 0
iview:  db 0
iplen:  db 0
icol:   db 2
hcnt:   db 0
hidx:   db 0
hend:   dw hbuf
fl_h:   dw 0
lbn:    db 0
fpos:   db 0
acend:  dw autocmd
fcb:    ds 36
lbuf:   ds 81
        ds 192
stack:
; Без места в файле:
rline:  ds RMAX
ibuf:   ds IMAX+1
hbuf:   ds HBUFSZ
autocmd: ds 256
rowbuf: ds 160                  ; строка ленты, что пишется: знаки, цвета
rowv:   ds 160                  ; строка истории для экрана
capbuf: ds 120                  ; перехват разбора строки (фильтр /list)
fixbuf:                         ; строки под областью прокрутки — картинкой (text.inc); до захвата машины не нужен:
        .include kdchk.inc      ; в его начале — поиск места на квазидисках (kdcheck работает раз, памяти не занимает)
m_nokd:     db "No quasi-disk with a MicroDOS directory at port 10h",13,10,0
m_badso:    db "IRC needs MicroDOS T-72 or RDS: this OS lives in screen memory (C000h)",13,10,0
m_kdfree:   db "Quasi-disks: C: ",0
m_kdd:      db ", D: ",0
m_kdfr:     db " KB free",0
m_kdno:     db "no MicroDOS disk",0
m_kdneed:   db ", needed ",0
m_kdkb:     db " KB: 32, 32 and 11, each within one 64 KB bank",13,10,0
; Код запуска — раз, до захвата машины: чтение IRC.INI и IRC.HIS (в начале fixbuf, памяти программы не занимает).
; Строка IRC.INI.
iniline:
        mov a,m
        ora a
        rz
        cpi ';'
        rz
        cpi '/'
        jz ini_cmd
        lxi d,cword             ; ключ — заглавными
        mvi b,10
il1:    mov a,m
        ora a
        jz il2
        cpi ' '
        jz il2
        call upc
        stax d
        inx h
        inx d
        dcr b
        jnz il1
il2:    xra a
        stax d
il3:    mov a,m
        cpi ' '
        jnz il4
        inx h
        jmp il3
il4:    push h
        lxi h,k_server
        lxi d,cword
        call streqi
        pop h
        lxi d,server
        jz strcpy
        push h
        lxi h,k_nick
        lxi d,cword
        call streqi
        pop h
        jnz il5
        call strlen
        jmp setnick
il5:    push h
        lxi h,k_name
        lxi d,cword
        call streqi
        pop h
        lxi d,realname
        jz strcpy
        push h
        lxi h,k_charset
        lxi d,cword
        call streqi
        pop h
        rnz
        shld cargs
        jmp u_cs_q
ini_cmd:                        ; «/...» — в autocmd, если влезет
        call strlen
        push h
        lhld acend
        dad d
        inx h
        inx h
        lxi d,autocmd+255
        mov a,l
        sub e
        mov a,h
        sbb d
        pop h
        rnc
        xchg
        lhld acend
        xchg
ic1:    mov a,m
        stax d
        inx h
        inx d
        ora a
        jnz ic1
        xchg
        mvi m,0                 ; конец списка
        shld acend
        ret
k_server:  db "SERVER",0
k_nick:    db "NICK",0
k_name:    db "NAME",0
k_charset: db "CHARSET",0

iniload:
        lxi h,autocmd
        shld acend
        mvi m,0
        lxi h,n_ini
        lxi d,iniline
        jmp fload
n_ini:  db "IRC     INI"
; Строка IRC.HIS: S — было ли соединение, N — ник, T — цель, C — текущая,
; H — строка истории ввода.
hisline:
        mov a,m
        inx h
        cpi 'S'
        jz hl_s
        cpi 'H'
        jz hl_h
        mov c,a
        lda cstate
        ora a
        rz                      ; соединения не было — ник и цели из IRC.INI
        mov a,c
        cpi 'N'
        jz hl_n
        cpi 'T'
        jz hl_t
        cpi 'C'
        rnz
        mov a,m
        sui '0'
        cpi NTARG
        rnc
        sta tcur
        ret
hl_s:   mov a,m
        cpi '3'
        rnz
        mvi a,3
        sta cstate
        ret
hl_n:   call strlen
        jmp setnick
hl_t:   jmp tadd
hl_h:   xchg                    ; в ibuf — и в историю
        lxi h,ibuf
        mvi b,0
hh1:    ldax d
        ora a
        jz hh2
        mov m,a
        inx h
        inx d
        inr b
        mov a,b
        cpi IMAX
        jc hh1
hh2:    mov a,b
        sta ilen
        call hadd
        xra a
        sta ilen
        ret

hload:  lxi h,hbuf
        shld hend
        xra a
        sta hcnt
        lxi h,n_his
        lxi d,hisline
        call fload
        lda hcnt
        sta hidx
        ret

KDCHKN  equ $-fixbuf
        ds FIXROWS*1280-KDCHKN
PEND:                           ; конец программы: ниже 8000h
