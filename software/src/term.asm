; TERM.COM — терминал «Вектора» в сеть через Wi-Fi модем.
;
;   TERM          кодировку BBS TERM определяет сам
;   TERM /437     CP437 (англоязычные BBS, ANSI-арт)
;   TERM /866     CP866 (русские BBS)
;   TERM /1251    CP1251
;   TERM /KOI8    KOI8-R
;   TERM /UTF     UTF-8
;   TERM ?        справка
;
; МОДЕМ — за портами 28h-2Dh в раскладке UART 16550 (doc/MODEM.md): 28h —
; данные, 2Dh — LSR (разряд 0 — есть байт, 5 — есть место). На плате
; ComboLite его держит ESP, в эмуляторе — эмулятор. Модем — только модем:
; AT-команды, соединение, telnet. Разбор ANSI, кодировки, экран, история
; команд и приём файлов — здесь. Окна — УС+1..УС+5 (УС+5 — меню), выход —
; УС+Q, соединение остаётся в модеме.
;
; ЭКРАН. Режим 512 точек, четыре цвета, 80 колонок по 6 точек и 25 строк по 10
; (шрифт sw/font6x10.inc, раскладка CP866). Позиция байта плоскости — две
; точки: левая из E000h (младший разряд номера цвета) и C000h, правая из A000h
; (младший) и 8000h (hdl/vid_play.v: idx4 = {8000h, A000h, C000h, E000h},
; левой половине — idx4[1:0]; так же у v06x). Колонка c начинается с позиции
; 8+3c: поле в 8 позиций слева, знак — три позиции. Строка r: верхняя строка
; памяти — SCROLL-10r, дальше вниз на единицу меньше (у «Вектора» верх экрана
; — строка прокрутки). Прокрутка всего экрана — регистром, без копирования.
;
; СВОЕЙ КОПИИ ЭКРАНА НЕТ: под неё не осталось памяти. Знаки рисуются сразу,
; цепочками одного цвета; стирание — пробелами, прокрутка области —
; копированием строк видеопамяти, вставка и удаление знаков — сдвигом точек.
; Поэтому после приёма файла экран BBS не восстанавливается. Цвета ANSI
; сводятся к четырём постоянным (TOVEC, COLS4): чёрный, тёмный бирюзовый,
; серый, белый. Разбор — как у эталона fw/vt.c, по нему стенд
; (tools/test_term.py) сверяет видеопамять точка в точку.
;
; МАШИНА — НАША. Свой обработчик кадра (RST 7), свой опрос клавиатуры,
; палитра и прокрутка. Чтобы вернуться в ОС без перезагрузки (МикроДОС T-72
; держит ядро в E000h-FFFFh, RDS — CCP в 9480h-9FFFh и резидент с FB00h),
; 9400h-9FFFh и E000h-FFFFh сохраняются у программы и возвращаются на выходе;
; 8000h-93FFh и A000h-DFFFh (консоль) на выходе очищаются. Окно квазидиска
; закрывается, а на выходе регистр 10h и палитра — как были: их значения
; даёт плата ComboLite запросом DIAG в кадрах настроек (fw/vchan.h). Без
; платы — регистр 0 и палитра консоли.
;
; ИСТОРИЯ КОМАНД. Пока модем в командах (по его ответам: OK, ERROR, NO CARRIER,
; NO ANSWER; CONNECT — соединение), стрелки вверх и вниз вспоминают прежние
; строки. История — в файле TERM.HIS: читается при входе, пишется при выходе
; (пока TERM работает, ОС затёрта экраном). Первая строка файла — было ли
; соединение (1) или нет (0).
;
; Сборка: npm run term (asm80, I8080) -> sw/TERM.COM.

BDOS    equ 5
TAIL    equ 80h
        .include vector.inc
EXITKEY equ 11h                 ; УС+Q (по месту клавиши: на РУС это Я)
XMKEY   equ 0FFh                ; приём файла и трубка — УС+3 и УС+4 (keys.inc: УС+1..5)
HUPKEY  equ 0FFh
HISTMAX equ 20                  ; строк истории команд
FIXROWS equ 1                   ; под областью прокрутки неподвижна одна строка: состояние
TOPGAP  equ 0                   ; запасные 6 строк растра — под строкой 24 (text.inc)
XBUF    equ 8000h               ; блок XMODEM: машина в это время — ОС, 8000h-93FFh ничьи
fbuf    equ XBUF                ; запись файла истории — тоже при ОС
KDHIST  equ 0                   ; истории ленты у TERM нет (kd.inc)
KDNEED  equ 43                  ; КБ квазидисков C: и D: (kd.inc): копия ОС и экран под окнами
DIRBUF  equ 8000h               ; каталог квазидиска с суммами — при ОС, 8000h-93FFh ничьи

        .org 100h

        jmp start
        ds 200h-$               ; шрифт — с начала страницы (страница на строку)
        .include font6x10.inc

start:  lxi h,0
        dad sp
        shld oldsp
        lxi sp,stack

        call charset            ; кодировка из хвоста команды -> cset
        call detect
        call diag
        lda dgon                ; модем остался на линии — трубку
        ora a
        cnz mreset
        call oscheck            ; ОС не в видеопамяти (T-34 — в ней)
        call hload              ; файлы — до kdcheck: без ответа DIAG регистр
        call kdcheck            ; квазидиска ОС неизвестен, а BDOS T-72 в нём
        call minit
        call takeover
        call vtinit
        jmp mainlp

fatal:  call puts
        lhld oldsp
        sphl
        ret

; ---------------------------------------------------------------- хвост
; Первый узнанный знак хвоста: 8 — CP866, 4 — CP437, 1 — CP1251, K — KOI8-R,
; U — UTF-8 (цифры у /1251 и /KOI8 идут после 1 и K). Номера — как в fw/vt.h.
charset:
        mvi a,3                 ; без ключа — кодировку TERM определяет сам
        sta cset
        lda TAIL
        ora a
        rz
        mov b,a
        lxi h,TAIL+1
cs1:    mov a,m
        cpi '?'                 ; TERM ? — справка и в ОС
        jz cshelp
        cpi '8'
        jz cs866
        cpi '4'
        jz cs437
        cpi '1'
        jz cs1251
        ani 0DFh                ; буквы — в заглавные
        cpi 'U'
        jz csutf
        cpi 'K'
        jz cskoi
        inx h
        dcr b
        jnz cs1
        ret
cshelp: lxi h,m_help
        jmp fatal
cs437:  xra a
        sta cset
        ret
cs866:  mvi a,1
        sta cset
        ret
csutf:  mvi a,2
        sta cset
        ret
cs1251: mvi a,4
        sta cset
        ret
cskoi:  mvi a,5
        sta cset
        ret

        .include modem.inc
        .include kd.inc
        .include kdchk.inc
        .include os.inc

; Выход (УС+Q, меню): соединение есть — сперва трубку, +++ и ATH, и секунду
; на ответ модема; потом в ОС. Соединение в модеме не остаётся: следующая
; программа (IRC.COM) говорила бы в чужое.
qstep:  lda qtry
        ora a
        jnz qs0
        lda online
        ora a
        jz leave
        mvi a,1
        sta qtry
        sta hupreq
        sta sldirty
        ret
qs0:    lda hupst               ; кладём — до ATH, хоть модем и сказал OK
        ora a                   ; уже после +++
        rnz
        lda qtry
qs1:    cpi 1                   ; ATH ушёл: секунда на OK
        jnz qs2
        inr a
        sta qtry
        lda frames
        sta qt
        ret
qs2:    lda qt
        mov b,a
        lda frames
        sub b
        cpi 50
        rc
leave:  xra a                   ; трубка положена (или модем молчит)
        sta online
        call mexit
        call giveback
        call hsave
        lxi h,m_bye
        call puts
        jmp 0                   ; тёплый старт: ОС поднимет CCP сама

        .include machine.inc

; ---------------------------------------------------------------- цикл
; Клавиши — модему; от модема — до BATCH байт в разбор, потом изменившееся
; на экран. Рисует цикл, когда байты кончились: так и строка текста ложится
; одним куском, и клавиши не ждут.
BATCH   equ 200

mainlp: call keys
        lda quit
        ora a
        cnz qstep
        lda xmreq
        ora a
        jnz xmrecv
        lda kmreq
        ora a
        jnz kmrun
        call dokeys
        call mterm              ; правая кнопка мыши — меню
        call slstep
        lda uireq               ; окна — когда очередь клавиш разобрана
        ora a
        cnz uirun
        call hupstep
        mvi a,BATCH
        sta bcnt
ml1:    in PLSR
        rrc
        jnc ml2
        in PDATA
        call vtput
        lda bcnt
        dcr a
        sta bcnt
        jnz ml1
ml2:    call flush
        jmp mainlp

; ---------------------------------------------------------------- клавиши -> модем
; Коды из очереди (keydown): ASCII как есть, F8h..FEh — стрелки, ↖, СТР, F1
; последовательностями ANSI, FFh n — F2..F5. Русские (CP866) — в кодировке
; BBS. Пока модем в командах, набор запоминается (sbuf), ВК кладёт строку в
; историю, стрелки вверх и вниз — прежние строки. Пока кладём трубку — мимо.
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
        lda hupst
        ora a
        rnz
        lda fnp
        ora a
        jz k1a
        xra a
        sta fnp
        mov a,c                 ; FFh n: F2..F5
        sui 2
        rc
        cpi 4
        rnc
        adi 7                   ; после семи F8h..FEh
        jmp kseq
k1a:    mov a,c
        cpi 0B0h                ; УС+стрелки (B0h..B3h) — не TERM
        jc k1b
        cpi 0B4h
        rc
k1b:    cpi 0FFh
        jz k1fn
        cpi 0F8h
        jnc kspec
        lda online
        ora a
        mov a,c
        jz kcmd
        cpi 80h
        jnc krus
        jmp tx
k1fn:   sta fnp
        ret

kspec:  lda online
        ora a
        jnz ks1
        mov a,c                 ; в командах: вверх и вниз — история
        cpi 0F8h
        jz hprev
        cpi 0F9h
        jz hnext
        ret                     ; прочие стрелки модем всё равно пропустит
ks1:    mov a,c
        sui 0F8h
kseq:   add a
        mov e,a
        mvi d,0
        lxi h,kseqt
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        jmp txs

kseqt:  dw s_up, s_dn, s_rt, s_lt, s_home, s_del, s_f1
        dw s_f2, s_f3, s_f4, s_f5
s_up:   db 27,"[A",0
s_dn:   db 27,"[B",0
s_rt:   db 27,"[C",0
s_lt:   db 27,"[D",0
s_home: db 27,"[H",0
s_del:  db 27,"[3~",0
s_f1:   db 27,"OP",0
s_f2:   db 27,"OQ",0
s_f3:   db 27,"OR",0
s_f4:   db 27,"OS",0
s_f5:   db 27,"[15~",0

; Модем в командах. A — код.
kcmd:   cpi 13
        jz kcr
        cpi 8
        jz kbs
        cpi 7Fh
        jz kbs
        cpi 20h
        jc tx
kchar:  mov c,a                 ; знак — в строку и модему
        lda slen
        cpi 79
        jnc kc1
        mov e,a
        mvi d,0
        lxi h,sbuf
        dad d
        mov m,c
        inr a
        sta slen
kc1:    mov a,c
        cpi 80h
        jnc krus
        jmp tx
kbs:    lda slen
        ora a
        jz kbs1
        dcr a
        sta slen
kbs1:   mvi a,8
        jmp tx
kcr:    lda slen                ; ATDT адрес — в строку состояния
        mov e,a
        mvi d,0
        lxi h,sbuf
        dad d
        mvi m,0
        lxi h,sbuf
        call slsethost
        call hadd
        xra a
        sta slen
        lda hcnt
        sta hidx
        mvi a,13
        jmp tx

; Русская буква (CP866) -> модему в кодировке BBS: какую выбрали или узнали;
; не узнали ещё — UTF-8, как у нынешних BBS.
krus:   mov c,a
        call csnow
        cpi 1
        jz krus866
        ora a
        jz krusq
        cpi 4
        jz krus8
        cpi 5
        jz krus8
        mov a,c                 ; UTF-8: А..п — 410h+, р..я — 440h+, Ё 401h, ё 451h
        cpi 0F0h
        jz kru_yo
        cpi 0F1h
        jz kru_yo2
        cpi 0E0h
        jnc kru_r
        adi 10h                 ; А..п: 0410h + (c-80h) -> D0h, 90h + (c-80h)
        mov c,a
        mvi a,0D0h
        call tx
        mov a,c
        jmp tx
kru_r:  sui 0E0h                ; р..я: 0440h + (c-E0h) -> D1h, 80h + (c-E0h)
        adi 80h
        mov c,a
        mvi a,0D1h
        call tx
        mov a,c
        jmp tx
kru_yo: mvi a,0D0h              ; Ё — D0h 81h
        call tx
        mvi a,81h
        jmp tx
kru_yo2:
        mvi a,0D1h              ; ё — D1h 91h
        call tx
        mvi a,91h
        jmp tx
krus866:
        mov a,c
        jmp tx
krusq:  mvi a,'?'
        jmp tx
krus8:  lxi h,T1251             ; 1251 или KOI8: где в таблице этот знак
        cpi 4
        jz kr8a
        lxi h,TKOI
kr8a:   mvi b,0
kr8b:   mov a,m
        cmp c
        jz kr8c
        inx h
        inr b
        mov a,b
        cpi 128
        jnz kr8b
        jmp krusq
kr8c:   mov a,b
        ori 80h
        jmp tx

; ---------------------------------------------------------------- трубка
; УС+4: секунда тишины, +++, секунда, ATH. Набор в это время — мимо.
hupstep:
        lda hupreq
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
        lda pdial               ; трубка положена — набрать, если просили
        ora a
        rz
        xra a
        sta pdial
        jmp dialnow
s_plus: db "+++",0
s_ath:  db "ATH",13,0

; ---------------------------------------------------------------- строка состояния
; При 24 строках терминала (rlast = 23) строка экрана 24 — своя: что с
; модемом, адрес, время на связи, кодировка, подсказка. BBS о 24 строках знает
; от модема (NAWS 80x24). «Вид» -> 25 строк: строки нет, терминал — весь экран
; (ANSI-арт). Рисуется только изменившийся кусок, время — раз в секунду.
SLATTR  equ 08h                 ; чёрный на сером

; Экран целиком пустой — и строку состояния заново.
tcls:   call cls
slforce:
        lxi h,slold             ; «было» — ничего общего с любым текстом
        mvi b,80
        mvi a,0FFh
        call fillb
        mvi a,1
        sta sldirty
        ret

; Из главного цикла: секунды на связи и, если что-то поменялось, — строку.
slstep: lda frames
        mov b,a
        lda slfr
        mov c,a
        mov a,b
        sub c
        cpi 50
        jc sls1
        mov a,c
        adi 50
        sta slfr
        lda online
        ora a
        jz sls1
        lhld slsec
        inx h
        shld slsec
        mvi a,1
        sta sldirty
sls1:   lda online              ; соединение появилось или ушло
        lxi h,slon
        cmp m
        jz sls2
        mov m,a
        lxi h,0
        shld slsec
        mvi a,1
        sta sldirty
sls2:   call csnow              ; кодировка решилась
        lxi h,slcs
        cmp m
        jz sls3
        mov m,a
        mvi a,1
        sta sldirty
sls3:   lda rlast
        cpi 23
        rnz
        lda sldirty
        ora a
        rz
        xra a
        sta sldirty
        call slbuild
; Нарисовать отличие slbuf от slold одним куском.
sldraw: mvi c,0                 ; первая отличная
sld1:   mov e,c
        mvi d,0
        lxi h,slbuf
        dad d
        mov a,m
        lxi h,slold
        dad d
        cmp m
        jnz sld2
        inr c
        mov a,c
        cpi 80
        jnz sld1
        ret
sld2:   mvi b,79                ; последняя отличная
sld3:   mov e,b
        mvi d,0
        lxi h,slbuf
        dad d
        mov a,m
        lxi h,slold
        dad d
        cmp m
        jnz sld4
        dcr b
        jmp sld3
sld4:   push b                  ; slold = slbuf
        lxi h,slbuf
        lxi d,slold
        mvi b,80
        call copyb
        pop b
        call rflush
        mvi a,24
        sta dr
        mov a,c
        sta dc
        mov a,b
        sub c
        inr a
        sta dn
        sta sg_n
        mvi a,SLATTR
        sta dat
        mvi b,0
        lxi h,slbuf
        dad b
        jmp seg

; slbuf: « На связи адрес (до 23)  00:12:34  Авто UTF-8  УС+1 справка УС+5 меню»
slbuild:
        lxi h,slbuf
        mvi b,80
        mvi a,' '
        call fillb
        lda online
        ora a
        lxi h,u_scmd
        jz slb1
        lxi h,u_son
        lda quit
        ora a
        jz slb1
        lxi h,u_sbye
slb1:   lxi d,slbuf+1
        call slcat
        lda online
        ora a
        jz slb2
        lda slhost
        ora a
        jz slb1t
        inx d
        lxi h,slhost
        mvi b,23
        call slcatn
slb1t:  lxi d,slbuf+35          ; время на связи
        call sltime
slb2:   lxi d,slbuf+45          ; кодировка: «Авто» и что решено
        lda cset
        cpi 3
        jnz slb3
        lxi h,u_sauto
        call slcat
        lda slcs
        cpi 3
        jz slb4
        inx d
slb3:   call slcsn
        call slcat
slb4:   lxi h,u_shint           ; подсказка — вплотную к правому краю
        mvi b,0
slb5:   mov a,m
        ora a
        jz slb6
        inx h
        inr b
        jmp slb5
slb6:   mvi a,79
        sub b
        mov e,a
        mvi d,0
        lxi h,slbuf
        dad d
        xchg
        lxi h,u_shint
        jmp slcat
; Кодировка A -> HL на её имя.
slcsn:  push d
        add a
        mov e,a
        mvi d,0
        lxi h,slcst
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        pop d
        ret
slcst:  dw sl437, sl866, slutf, slq, sl1251, slkoi
sl437:  db "CP437",0
sl866:  db "CP866",0
slutf:  db "UTF-8",0
slq:    db "?",0
sl1251: db "CP1251",0
slkoi:  db "KOI8-R",0
; HL -> DE до нуля (без него); DE — за последним.
slcat:  mvi b,80
slcatn: mov a,m
        ora a
        rz
        stax d
        inx h
        inx d
        dcr b
        jnz slcatn
        ret
; slsec -> «чч:мм:сс» с DE.
sltime: push d
        lhld slsec
        lxi d,-3600
        call sldiv
        pop d
        push h
        call sl2d
        mvi a,':'
        stax d
        inx d
        pop h
        push d
        lxi d,-60
        call sldiv
        pop d
        push h
        call sl2d
        mvi a,':'
        stax d
        inx d
        pop h
        mov a,l
; A (0..99) -> две цифры с DE.
sl2d:   mvi c,'0'-1
s2d1:   inr c
        sui 10
        jnc s2d1
        adi 10+'0'
        push psw
        mov a,c
        stax d
        inx d
        pop psw
        stax d
        inx d
        ret
; HL / -DE: A — частное (до 255), HL — остаток.
sldiv:  mvi c,0
sdv1:   push h
        dad d
        jnc sdv2                ; не вычлось — назад
        inx sp
        inx sp
        inr c
        jmp sdv1
sdv2:   pop h
        mov a,c
        ret

; Переключить 24 и 25 строк терминала (из меню «Вид»), так же, как vt_set_rows
; у эталона: к 24 — курсор на 24-й строке поднимает экран на строку.
ui_rows:
        call rflush
        call cuoff
        lda rlast
        cpi 23
        jz qur25
        lda row                 ; -> 24 строки
        cpi 24
        jnz qur1
        mvi b,0
        mvi c,24
        call sup
        mvi a,23
        sta row
qur1:    mvi a,23
        sta rlast
        lda bot
        cpi 24
        jnz qur2
        mvi a,23
        sta bot
qur2:    lda top
        mov b,a
        lda bot
        cmp b
        jz qur3
        jnc slforce
qur3:    xra a
        sta top
        jmp slforce
qur25:   mvi a,24                ; -> 25 строк: строки состояния нет
        sta rlast
        lda bot
        cpi 23
        jnz qur4
        mvi a,24
        sta bot
qur4:    mvi a,24
        jmp vzero

; Строка набора HL («ATDT адрес») — адрес для строки состояния.
slsethost:
        call isdial
        rnz
        inx h
        inx h
        inx h
        inx h
sh1:    mov a,m
        cpi ' '
        jnz sh2
        inx h
        jmp sh1
sh2:    lxi d,slhost
        mvi b,39
sh3:    mov a,m
        stax d
        ora a
        rz
        inx h
        inx d
        dcr b
        jnz sh3
        xra a
        stax d
        ret

; ---------------------------------------------------------------- окна
pchook:                         ; text.inc: знак и конец строки — TERM не копит
lfhook: ret

; Окна по заявке: 1 — справка, 2 — набрать, 3 — принять файл, 4 —
; положить трубку, 5 — меню.
uirun:  mov b,a
        xra a
        sta uireq
        mov a,b
        cpi 5
        jz ui_menu
        cpi 4
        jz ui_hup
        cpi 3
        jz ui_file
        cpi 2
        jz ui_dial
        cpi 1
        rnz
ui_keys:
        lxi h,u_tkeys
        lxi d,u_keys
ui_msg: call wmsg
        jmp uileave
ui_about:
        lxi h,u_tabout
        lxi d,u_about
        jmp ui_msg
ui_hup: mvi a,1
        sta hupreq
        ret
ui_xm:  mvi a,1
        sta xmreq
        ret
ui_kr:  mvi a,1
        sta kmreq
        ret
ui_ks:  mvi a,2
        sta kmreq
        ret
; УС+3: что с файлом — список.
ui_file:
        mvi a,3
        sta w_n
        mvi a,24
        sta w_tw
        lxi h,fitem
        shld w_item
        lxi h,u_tfile
        call wlist
        push psw
        call uileave
        pop psw
        rc
        ora a
        jz ui_xm
        dcr a
        jz ui_kr
        jmp ui_ks
fitem:  add a
        mov e,a
        mvi d,0
        lxi h,fitab
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        ret
fitab:  dw u_m21, u_m22, u_m23
ui_quit:
        mvi a,1
        sta quit
        ret

ui_menu:
        lxi h,u_m32a            ; «Вид»: в какую сторону переключать строки
        lda rlast
        cpi 23
        jz um1
        lxi h,u_m32b
um1:    shld mn3b
        lxi h,menus
        shld w_menus
        call wmenu
        rc
        cpi 00h
        jz ui_dial
        cpi 01h
        jz ui_hup
        cpi 02h
        jz ui_quit
        cpi 10h
        jz ui_xm
        cpi 11h
        jz ui_kr
        cpi 12h
        jz ui_ks
        cpi 20h
        jz ui_cs
        cpi 21h
        jz ui_rows
        cpi 30h
        jz ui_keys
        cpi 31h
        jz ui_about
        ret

menus:  dw u_bar1, mn1
        dw u_bar2, mn2
        dw u_bar3, mn3
        dw u_bar4, mn4
        dw 0, 0
mn1:    db 3
        dw u_m11, u_m12, u_m13
mn2:    db 3
        dw u_m21, u_m22, u_m23
mn3:    db 2
        dw u_m31
mn3b:   dw u_m32a
mn4:    db 2
        dw u_m41, u_m42

; Кодировка: список, выбор — в cset, узнавать заново.
ui_cs:  mvi a,6
        sta w_n
        mvi a,20
        sta w_tw
        lxi h,csitem
        shld w_item
        lxi h,u_tcs
        call wlist
        push psw
        call uileave
        pop psw
        rc
        mov e,a
        mvi d,0
        lxi h,csmap
        dad d
        mov a,m
        sta cset
        jmp aureset
csmap:  db 3, 1, 4, 5, 2, 0
csitem: add a
        mov e,a
        mvi d,0
        lxi h,cstab
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        ret
cstab:  dw u_cs3, u_cs1, u_cs4, u_cs5, u_cs2, u_cs0

; Набрать: «Новый адрес...» и прежние адреса из истории (ATDT ...), свежие —
; выше.
ui_dial:
        call dlscan
        lda dln
        inr a
        sta w_n
        mvi a,40
        sta w_tw
        lxi h,dlitem
        shld w_item
        lxi h,u_tdial
        call wlist
        jc ui_dx
        ora a
        jz ui_dnew
        dcr a                   ; прежний адрес
        add a
        mov e,a
        mvi d,0
        lxi h,dlp
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        lxi d,wbuf
        call strcp
        jmp ui_dgo
ui_dnew:
        xra a
        sta wbuf
        mvi a,50
        sta w_max
        lxi h,u_taddr
        call winput
        jc ui_dx
        lda wbuf
        ora a
        jz ui_dx
ui_dgo: call uileave
        lxi h,wbuf              ; адрес — в dialbuf
        lxi d,dialbuf
        call strcp
        lda online              ; соединение есть — сперва трубку
        ora a
        jz dialnow
        mvi a,1
        sta pdial
        sta hupreq
        ret
ui_dx:  jmp uileave

; Набрать dialbuf: ATDT адрес и ВК; в историю — тоже.
dialnow:
        lxi h,s_atdt
        call txs
        lxi h,dialbuf
        call txs
        mvi a,13
        call tx
        lxi h,s_atdt            ; строку набора — в историю команд
        lxi d,sbuf
        call strcp
        lxi h,dialbuf
        call strcp
        lxi h,sbuf
        call slsethost
        lxi h,sbuf
        mvi b,0
dn1:    mov a,m
        ora a
        jz dn2
        inx h
        inr b
        jmp dn1
dn2:    mov a,b
        sta slen
        call hadd
        xra a
        sta slen
        lda hcnt
        sta hidx
        ret
s_atdt: db "ATDT ",0

; HL -> DE до нуля (с ним); DE — на нуле.
strcp:  mov a,m
        stax d
        ora a
        rz
        inx h
        inx d
        jmp strcp

; Адреса из истории: строки «ATDT адрес» (любой регистр), свежие — первыми,
; без повторов, до 10. dlp — указатели на адрес, dln — сколько.
dlscan: xra a
        sta dln
        lda hcnt
dls1:   ora a
        rz
        dcr a
        push psw
        call hget               ; HL — строка
        call isdial
        jnz dls3
        lda dln
        cpi 10
        jnc dls4
        add a                   ; dlp[dln] = HL (+4: за «ATDT»)
        mov e,a
        mvi d,0
        push h
        lxi h,dlp
        dad d
        pop d
        inx d
        inx d
        inx d
        inx d
dls2:   ldax d                  ; пробелы после ATDT — мимо
        cpi ' '
        jnz dls2a
        inx d
        jmp dls2
dls2a:  mov m,e
        inx h
        mov m,d
        lda dln
        inr a
        sta dln
dls3:   pop psw
        jmp dls1
dls4:   pop psw
        ret
; Строка HL — «ATDT...»? Z — да.
isdial: push h
        mov a,m
        call dlup
        cpi 'A'
        jnz isd9
        inx h
        mov a,m
        call dlup
        cpi 'T'
        jnz isd9
        inx h
        mov a,m
        call dlup
        cpi 'D'
        jnz isd9
        inx h
        mov a,m
        call dlup
        cpi 'T'
isd9:   pop h
        ret
dlup:   cpi 'a'
        rc
        cpi 'z'+1
        rnc
        sui 20h
        ret
dlitem: ora a
        lxi h,u_new
        rz
        dcr a
        add a
        mov e,a
        mvi d,0
        lxi h,dlp
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        ret

; ---------------------------------------------------------------- история команд
; hbuf — строки подряд, каждая с нулём; hcnt строк, hend — конец занятого.
; hidx — какую строку вспомнили (hcnt — новую, пустую).

; Строка набора (sbuf, slen) — в историю: пустая и повтор последней — нет.
hadd:   lda slen
        ora a
        rz
        lda hcnt
        ora a
        jz ha2
        dcr a
        call hget               ; HL — последняя
        lxi d,sbuf
        lda slen
        mov b,a
ha1:    ldax d
        cmp m
        jnz ha2
        inx h
        inx d
        dcr b
        jnz ha1
        mov a,m
        ora a
        rz                      ; та же
ha2:    lda hcnt                ; места: не больше HISTMAX строк и hbuf
        cpi HISTMAX
        jnc ha3
        lhld hend
        lda slen
        mov e,a
        mvi d,0
        dad d
        inx h
        lxi d,hbuf+512
        mov a,l
        sub e
        mov a,h
        sbb d
        jc ha4                  ; влезет
ha3:    call hdrop
        jmp ha2
ha4:    lhld hend
        lxi d,sbuf
        lda slen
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

; Самую старую — прочь.
hdrop:  lxi h,hbuf
hd1:    mov a,m
        inx h
        ora a
        jnz hd1                 ; HL — за первой строкой
        xchg
        lxi h,hbuf              ; сдвиг: DE -> hbuf, до hend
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

; A — номер строки -> HL на неё.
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
; Вспомнить строку A: набранное стереть (ЗБ модему, он сотрёт и у себя на
; экране), прежнюю — набрать.
hrec:   sta hidx
        lda slen
        ora a
        jz hr2
        mov b,a
hr1:    mvi a,8
        call tx
        dcr b
        jnz hr1
hr2:    xra a
        sta slen
        lda hcnt
        mov b,a
        lda hidx
        cmp b
        rz                      ; новая — пустая
        call hget
hr3:    mov a,m
        ora a
        rz
        push h
        call kchar
        pop h
        inx h
        jmp hr3

; TERM.HIS -> история и online. Нет файла — пусто.
hload:  xra a
        sta hcnt
        sta slen
        sta hfirst
        lxi h,hbuf
        shld hend
        call hfcbi
        lxi d,hfcb
        call fopen              ; нет на текущем — на A:, если он в ходу
        inr a
        rz
        mvi a,1
        sta hfirst
hl1:    lxi d,fbuf
        mvi c,26
        call BDOS
        lxi d,hfcb
        mvi c,20
        call BDOS
        ora a
        jnz hl9
        lxi h,fbuf
        mvi b,128
hl2:    mov a,m
        cpi 1Ah
        jz hl9
        push h
        push b
        call hfeed
        pop b
        pop h
        inx h
        dcr b
        jnz hl2
        jmp hl1
hl9:    lda hcnt
        sta hidx
        xra a
        sta slen
        ret

; Байт файла истории: строки до LF, CR — мимо.
hfeed:  cpi 13
        rz
        cpi 10
        jz hf1
        mov c,a
        lda slen
        cpi 79
        rnc
        mov e,a
        mvi d,0
        lxi h,sbuf
        dad d
        mov m,c
        inr a
        sta slen
        ret
hf1:    lda hfirst
        ora a
        jz hf2
        xra a                   ; первая строка — было ли соединение
        sta hfirst
        lda sbuf
        sui '0'
        cpi 2
        jc hf1a
        xra a
hf1a:   sta online
        lda slen                ; «1 адрес» — адрес соединения
        mov e,a
        mvi d,0
        lxi h,sbuf
        dad d
        mvi m,0
        lxi h,sbuf+1
        mov a,m
        cpi ' '
        jnz hf1b
        inx h
        lxi d,slhost
        mvi b,39
        call slcatn
        xra a
        stax d
hf1b:   xra a
        sta slen
        ret
hf2:    call hadd
        xra a
        sta slen
        ret

; История и online -> TERM.HIS.
hsave:  call hfcbi
        lxi d,hfcb
        mvi c,19
        call BDOS
        lxi d,hfcb
        mvi c,22
        call BDOS
        inr a
        rz                      ; диск полон или защищён — без истории
        lxi d,fbuf
        mvi c,26
        call BDOS
        xra a
        sta fpos
        lda online
        adi '0'
        call hput
        lda online
        ora a
        jz hv0
        lda slhost
        ora a
        jz hv0
        mvi a,' '
        call hput
        lxi h,slhost
hva:    mov a,m
        ora a
        jz hv0
        push h
        call hput
        pop h
        inx h
        jmp hva
hv0:    call hputnl
        lxi h,hbuf
hv1:    xchg                    ; до hend
        lhld hend
        mov a,l
        cmp e
        jnz hv2
        mov a,h
        cmp d
        jz hv4
hv2:    xchg
        mov a,m
        inx h
        ora a
        jz hv3
        push h
        call hput
        pop h
        jmp hv1
hv3:    push h
        call hputnl
        pop h
        jmp hv1
hv4:    mvi a,1Ah               ; хвост записи — 1Ah
        call hput
        lda fpos
        ora a
        jnz hv4
        lxi d,hfcb
        mvi c,16
        jmp BDOS

hputnl: mvi a,13
        call hput
        mvi a,10
; Байт в запись fbuf; полная — на диск.
hput:   mov c,a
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
        lxi d,hfcb
        mvi c,21
        jmp BDOS

hfcbi:  lxi h,hfcb0
        lxi d,hfcb
        mvi b,36
        jmp copyb
hfcb0:  db 0,"TERM    HIS"
        db 0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0

        .include keys.inc

; ---------------------------------------------------------------- терминал
; Разбор потока — как fw/vt.c (эталон стенда): ANSI, кодировки. Знаки
; рисуются сразу: подряд идущие в строке одного цвета копятся в runbuf и уходят
; одним куском (seg), когда цепочка рвётся или байты от модема кончились.
; Своей копии экрана нет (памяти нет): стирание — пробелами, прокрутка
; области — копированием строк видеопамяти, вставка и удаление знаков —
; сдвигом точек строки.

vtinit:
; ESC c и начало: цвета, область, курсор, экран — пустой.
vreset: xra a
        sta pst
        sta u8n
        sta au_n
        sta row
        sta col
        sta wrapn
        sta srow
        sta scol
        sta bold
        sta inv
        sta bg
        sta top
        sta ilen
        mvi a,7
        sta fg
        lda rlast
        sta bot
        call mkattr
        call aureset
        jmp tcls

; Кодировку узнавать заново (новое соединение).
aureset:
        xra a
        sta au_utf
        sta au_bad
        sta au8
        sta au_n
        sta h866
        sta h1251
        sta hkoi
        sta hart
        ret

; Цвет ячейки: f = fg + 8*bold, b = bg; инверсия — наоборот. ANSI -> 0..3
; (TOVEC), в байте — {фон 3..2, буква 1..0}. Пустое — буква 7, фон bg.
mkattr: lda fg
        mov b,a
        lda bold
        ora a
        jz ma1
        mvi a,8
        ora b
        mov b,a
ma1:    lda bg                  ; B — буква, C — фон
        mov c,a
        lda inv
        ora a
        jz ma2
        mov a,b
        mov b,c
        mov c,a
ma2:    mov a,b
        call vecof
        mov b,a
        mov a,c
        call vecof
        add a
        add a
        ora b
        sta attr
        lda bg
        call vecof
        add a
        add a
        ori 2                   ; TOVEC[7] = 2
        sta battr
        ret

vecof:  push h
        mov e,a
        mvi d,0
        lxi h,TOVEC
        dad d
        mov a,m
        pop h
        ret

        .include text.inc

; ---------------------------------------------------------------- байт
vtput:  sta vb
        call track
        lda pst
        ora a
        jz vgnd
        dcr a
        jz vesc
        dcr a
        jz vcsi
        xra a                   ; один байт мимо (ESC ( и прочие)
        sta pst
        ret
vgnd:   lda vb
        cpi 20h
        jc control
        cpi 7Fh
        rz
        jmp glyph

; Слова модема: CONNECT — соединение, OK, ERROR, NO CARRIER, NO ANSWER —
; команды. Строка от модема копится до CR или LF. После NO CARRIER цвета —
; обычные, и само слово — тоже (BBS могла уйти, оставив чёрный на чёрном).
track:  lda vb
        cpi 13
        jz tr1
        cpi 10
        jz tr1
        cpi 20h
        rc
        mov c,a
        lda ilen
        cpi 12
        rnc
        mov e,a
        mvi d,0
        lxi h,iline
        dad d
        mov m,c
        inr a
        sta ilen
        ret
tr1:    lda ilen
        ora a
        rz
        lxi h,w_conn
        call wcmp
        jnc tr2                 ; CONNECT и что угодно за ним
        mvi a,1
        sta online
        jmp tr9
tr2:    lxi h,w_nocar
        call weq
        jnc tr3
        call plain
        jmp tr8
tr3:    lxi h,w_ok
        call weq
        jc tr8
        lxi h,w_err
        call weq
        jc tr8
        lxi h,w_noans
        call weq
        jnc tr9
tr8:    xra a
        sta online
        call aureset            ; следующее соединение — кодировку заново
tr9:    xra a
        sta ilen
        ret

; Начало строки (iline) — слово HL? CY — да.
wcmp:   lxi d,iline
        lda ilen
        mov b,a
wc1:    mov a,m
        ora a
        stc
        rz
        mov a,b
        ora a
        rz                      ; строка кончилась раньше слова
        ldax d
        cmp m
        stc
        cmc
        rnz
        inx h
        inx d
        dcr b
        jmp wc1
; Строка — ровно слово HL? CY — да.
weq:    push h
        mvi b,0
we1:    mov a,m                 ; длина слова
        ora a
        jz we2
        inx h
        inr b
        jmp we1
we2:    pop h
        lda ilen
        cmp b
        stc
        cmc
        rnz
        jmp wcmp

w_conn:  db "CONNECT",0
w_nocar: db "NO CARRIER",0
w_ok:    db "OK",0
w_err:   db "ERROR",0
w_noans: db "NO ANSWER",0

; Модем снова в командах после ушедшей BBS: цвета, область, разбор — с
; начала (как vt_plain), и уже написанное слово — обычным цветом.
plain:  mvi a,7
        sta fg
        xra a
        sta bg
        sta bold
        sta inv
        sta top
        sta pst
        sta u8n
        lda rlast
        sta bot
        call mkattr
        call rflush
        call cuoff
        lda row                 ; слово заново, с колонки 0
        sta dr
        xra a
        sta dc
        lda ilen
        sta dn
        sta sg_n
        lda attr
        sta dat
        lxi h,iline
        jmp seg

; ---------------------------------------------------------------- управляющие
control:
        cpi 13
        jz c_cr
        cpi 10
        jz c_lf
        cpi 11
        jz c_lf
        cpi 12
        jz c_lf
        cpi 8
        jz c_bs
        cpi 9
        jz c_tab
        cpi 27
        rnz
        mvi a,1
        sta pst
        ret
c_cr:   xra a
        sta col
        sta wrapn
        ret
c_lf:   call lf
        xra a
        sta wrapn
        ret
c_bs:   xra a
        sta wrapn
        lda col
        ora a
        rz
        dcr a
        sta col
        ret
c_tab:  xra a
        sta wrapn
        lda col
        adi 8
        ani 0F8h
        cpi 80
        jc ct1
        mvi a,79
ct1:    sta col
        ret

; ---------------------------------------------------------------- ESC
vesc:   xra a
        sta pst
        lda vb
        cpi '['
        jz ve_csi
        cpi '7'
        jz ve_sv
        cpi '8'
        jz ve_rs
        cpi 'c'
        jz vreset
        cpi 'D'
        jz lf
        cpi 'E'
        jz ve_nl
        cpi 'M'
        jz ve_ri
        cpi '('
        jz ve_sk
        cpi ')'
        jz ve_sk
        cpi '#'
        rnz
ve_sk:  mvi a,3
        sta pst
        ret
ve_csi: mvi a,2
        sta pst
        xra a
        sta np
        sta priv
        sta par
        ret
ve_sv:  lda row
        sta srow
        lda col
        sta scol
        ret
ve_rs:  lda srow
        sta row
        lda scol
        sta col
        jmp clamp
ve_nl:  xra a
        sta col
        jmp lf
ve_ri:  lda top                 ; вверх: на верхней строке области — прокрутка вниз
        mov b,a
        lda row
        cmp b
        jnz ri1
        lda bot
        mov c,a
        jmp sdn
ri1:    ora a
        rz
        dcr a
        sta row
        ret

; ---------------------------------------------------------------- CSI
vcsi:   lda vb
        cpi '0'
        jc vc1
        cpi '9'+1
        jnc vc1
        sui '0'                 ; цифра: par[np-1] = par*10 + d, до 255
        mov c,a
        lda np
        ora a
        jnz vc0
        inr a
        sta np
vc0:    dcr a
        mov e,a
        mvi d,0
        lxi h,par
        dad d
        mov a,m
        cpi 26
        jnc vcmax
        mov b,a
        add a
        add a
        add b
        add a                   ; *10
        add c
        jc vcmax
        mov m,a
        ret
vcmax:  mvi m,255
        ret
vc1:    cpi ';'
        jnz vc2
        lda np
        ora a
        jnz vc1a
        inr a
vc1a:   cpi 8
        jnc vc1b
        mov e,a
        mvi d,0
        lxi h,par
        dad d
        mvi m,0
        inr a
vc1b:   sta np
        ret
vc2:    cpi '?'
        jz vcpr
        cpi '>'
        jz vcpr
        cpi '='
        jz vcpr
        cpi 40h
        jc vc3
        cpi 7Fh
        jnc vc3
        mvi a,0                 ; конец последовательности
        sta pst
        lda priv
        ora a
        rnz                     ; ESC[?25h и прочее частное — мимо
        lda vb
        jmp csi
vc3:    cpi 20h
        rnc
        jmp control             ; управляющие внутри CSI исполняются
vcpr:   mvi a,1
        sta priv
        ret

; Параметр: A — номер, C — по умолчанию -> A. Нуль и нет — по умолчанию.
pget:   mov b,a
        lda np
        sub b
        jz pg1                  ; np <= i: нет
        jc pg1
        mov e,b
        mvi d,0
        lxi h,par
        dad d
        mov a,m
        ora a
        rnz
pg1:    mov a,c
        ret
p0d1:   xra a                   ; первый, по умолчанию 1
        mvi c,1
        jmp pget
; Первый как есть (0, если нет).
p0raw:  lda np
        ora a
        rz
        lda par
        ret

clamp:  xra a
        sta wrapn
        lda rlast
        mov b,a
        lda row
        cmp b
        jc cl_ok1
        mov a,b
        sta row
cl_ok1: lda col
        cpi 80
        rc
        mvi a,79
        sta col
        ret

csi:    cpi 'A'
        jz cs_a
        cpi 'B'
        jz cs_b
        cpi 'e'
        jz cs_b
        cpi 'C'
        jz cs_c
        cpi 'a'
        jz cs_c
        cpi 'D'
        jz cs_d
        cpi 'E'
        jz cs_e
        cpi 'F'
        jz cs_f
        cpi 'G'
        jz cs_g
        cpi '`'
        jz cs_g
        cpi 'd'
        jz cs_dd
        cpi 'H'
        jz cs_h
        cpi 'f'
        jz cs_h
        cpi 'J'
        jz cs_j
        cpi 'K'
        jz cs_k
        cpi 'L'
        jz cs_l
        cpi 'M'
        jz cs_m
        cpi 'S'
        jz cs_s
        cpi 'T'
        jz cs_t
        cpi '@'
        jz cs_ich
        cpi 'P'
        jz cs_dch
        cpi 'X'
        jz cs_ech
        cpi 'm'
        jz sgr
        cpi 'r'
        jz cs_r
        cpi 's'
        jz ve_sv
        cpi 'u'
        jz ve_rs
        cpi 'n'
        jz cs_n
        cpi 'c'
        rnz
        lxi h,s_da              ; VT100 без опций
        jmp txs

; Строка вверх на n, не выше 0.
cs_a:   call p0d1
        mov b,a
        lda row
        sub b
        jnc ca1
        xra a
ca1:    sta row
        jmp clamp
cs_b:   call p0d1
        mov b,a
        lda row
        add b
        jnc ca1
        mvi a,0FFh              ; дальше — clamp
        jmp ca1
cs_c:   call p0d1
        mov b,a
        lda col
        add b
        jc cc1
        cpi 80
        jc cc2
cc1:    mvi a,79
cc2:    sta col
        jmp clamp
cs_d:   call p0d1
        mov b,a
        lda col
        sub b
        jnc cc2
        xra a
        jmp cc2
cs_e:   xra a
        sta col
        jmp cs_b
cs_f:   xra a
        sta col
        jmp cs_a
cs_g:   call p0d1
        dcr a
        jmp cc2
cs_dd:  call p0d1
        dcr a
        jmp ca1
cs_h:   call p0d1
        dcr a
        sta row
        mvi a,1
        mvi c,1
        call pget
        dcr a
        sta col
        jmp clamp

cs_j:   call p0raw
        ora a
        jz cj0
        dcr a
        jz cj1
        jmp tcls
cj0:    lda col                 ; от курсора до конца
        mov b,a
        mvi c,79
        lda row
        call blank
        lda row
cj0a:   inr a
        mov b,a
        lda rlast
        cmp b
        mov a,b
        rc
        push psw
        call blankrow
        pop psw
        jmp cj0a
cj1:    xra a                   ; от начала до курсора
cj1a:   mov b,a
        lda row
        cmp b
        mov a,b
        jz cj1b
        push psw
        call blankrow
        pop psw
        inr a
        jmp cj1a
cj1b:   mvi b,0
        lda col
        mov c,a
        lda row
        jmp blank

cs_k:   call p0raw
        ora a
        jz ck0
        dcr a
        jz ck1
        mvi b,0
        mvi c,79
        lda row
        jmp blank
ck0:    lda col
        mov b,a
        mvi c,79
        lda row
        jmp blank
ck1:    mvi b,0
        lda col
        mov c,a
        lda row
        jmp blank

; Вставить и удалить строки: прокрутка области от курсора до низа.
cs_l:   call inreg
        rc
        call p0rep
cl_l:   lda row
        mov b,a
        lda bot
        mov c,a
        call sdn
        call repn
        jnz cl_l
        ret
cs_m:   call inreg
        rc
        call p0rep
cm_l:   lda row
        mov b,a
        lda bot
        mov c,a
        call sup
        call repn
        jnz cm_l
        ret
cs_s:   call p0rep
css_l:  lda top
        mov b,a
        lda bot
        mov c,a
        call sup
        call repn
        jnz css_l
        ret
cs_t:   call p0rep
cst_l:  lda top
        mov b,a
        lda bot
        mov c,a
        call sdn
        call repn
        jnz cst_l
        ret
; Счётчик повторов: NZ — ещё.
repn:   lda rep
        dcr a
        sta rep
        ret
; Повторов — не больше 25: дальше область всё равно пуста.
p0rep:  call p0d1
        cpi 26
        jc pr1
        mvi a,25
pr1:    sta rep
        ret
; Курсор в области? CY — нет.
inreg:  lda top
        mov b,a
        lda row
        cmp b
        rc
        mov c,a
        lda bot
        cmp c                   ; bot < row -> CY
        ret

; n знаков с курсора: вставить (@), удалить (P), стереть (X). Вставка и
; удаление — сдвиг точек строки на 3n позиций (позиции 8+3c .. 247, байты 1..30
; плоскостей), освободившееся — пробелами.
cs_ich: call nchars
        call shprep
        jz ci2                  ; до конца строки — просто стереть
        call shloop
ci2:    lda col
        mov b,a
        lda rep
        add b
        dcr a
        mov c,a
        lda row
        jmp blank
cs_dch: call nchars
        call shprep
        jz cd2
        mvi a,1
        sta sh_l
        call shloop
cd2:    lda rep
        mov b,a
        mvi a,80
        sub b
        mov b,a
        mvi c,79
        lda row
        jmp blank
cs_ech: call nchars
        lda col
        mov b,a
        lda rep
        add b
        dcr a
        mov c,a
        lda row
        jmp blank
; rep = min(n, 80 - col).
nchars: call p0d1
        mov c,a
        lda col
        mov b,a
        mvi a,80
        sub b
        cmp c
        jc nc1
        mov a,c
nc1:    sta rep
        ret

; Подготовка сдвига: Z — сдвигать нечего (n до конца строки). Иначе sh_i —
; байт начала (p0/8), sh_m — маска его разрядов до p0, sh_y — верх строки,
; направление — вправо (sh_l = 0).
shprep: call rflush
        call cuoff
        xra a
        sta sh_l
        lda col
        mov b,a
        lda rep
        add b
        cpi 80
        rz
        lda col                 ; p0 = 8 + 3c
        mov b,a
        add a
        add b
        adi 8
        mov b,a
        rrc
        rrc
        rrc
        ani 1Fh
        sta sh_i
        mov a,b
        ani 7
        mov e,a
        mvi d,0
        lxi h,KEEPM
        dad d
        mov a,m
        sta sh_m
        lda row
        call rowy
        sta sh_y
        ori 1                   ; NZ
        ret
KEEPM:  db 00h, 80h, 0C0h, 0E0h, 0F0h, 0F8h, 0FCh, 0FEh

; 3*rep раз по одной позиции, все плоскости и 10 строк растра.
shloop: lda rep
        mov b,a
        add a
        add b
        sta sh_n
sl1:    mvi h,80h               ; плоскости 80h, A0h, C0h, E0h
sl2:    lda sh_y
        mov l,a
        mvi c,10
sl3:    push h
        push b
        lda sh_l
        ora a
        jnz sl4
        call shr1
        jmp sl5
sl4:    call shl1
sl5:    pop b
        pop h
        dcr l
        dcr c
        jnz sl3
        mov a,h
        adi 20h
        mov h,a
        jnc sl2
        lda sh_n
        dcr a
        sta sh_n
        jnz sl1
        ret

; Вправо на позицию одну строку растра: H — плоскость, L — строка.
shr1:   lda sh_i
        add h
        mov h,a
        mov a,m                 ; байт начала: разряды до p0 — на месте
        mov d,a
        lda sh_m
        mov c,a
        ana d
        mov e,a
        mov a,c
        cma
        ana d
        ora a
        rar
        ora e
        mov m,a
        lda sh_i                ; дальше — до 30-го через перенос
        mov b,a
        mvi a,30
        sub b
        rz
        mov b,a
        mov a,d
        rar                     ; CY — младший разряд начала
sr1a:   inr h
        mov a,m
        rar
        mov m,a
        dcr b
        jnz sr1a
        ret

; Влево на позицию: с 30-го байта к началу, в 247-ю позицию — ноль.
shl1:   mov a,h
        adi 30
        mov h,a
        lda sh_i
        mov b,a
        mvi a,30
        sub b
        mov b,a
        ora a                   ; CY = 0
        jz sl1b
sl1a:   mov a,m
        ral
        mov m,a
        dcr h
        dcr b
        jnz sl1a
sl1b:   lda sh_m                ; байт начала
        mov c,a
        mov a,m
        ral
        mov e,a
        mov a,c
        cma
        ana e
        mov e,a
        mov a,c
        ana m
        ora e
        mov m,a
        ret

; Область прокрутки: курсор — в угол.
cs_r:   call p0d1
        dcr a
        sta top
        lda rlast
        inr a
        mov c,a
        mvi a,1
        call pget
        dcr a
        mov b,a
        lda rlast
        cmp b
        jnc cr1
        mov b,a
cr1:    mov a,b
        sta bot
        lda top
        cmp b
        jc cr2
        xra a
        sta top
        lda rlast
        sta bot
cr2:    xra a
        sta row
        sta col
        sta wrapn
        ret

; ESC[6n — где курсор, ESC[5n — всё хорошо.
cs_n:   call p0raw
        cpi 5
        jz cn5
        cpi 6
        rnz
        mvi a,27
        call tx
        mvi a,'['
        call tx
        lda row
        inr a
        call txdec
        mvi a,';'
        call tx
        lda col
        inr a
        call txdec
        mvi a,'R'
        jmp tx
cn5:    lxi h,s_ok0
        jmp txs
; A (1..99) — модему десятичным.
txdec:  mvi b,'0'-1
td1:    inr b
        sui 10
        jnc td1
        adi 10+'0'
        mov c,a
        mov a,b
        cpi '0'
        cnz tx
        mov a,c
        jmp tx
s_da:   db 27,"[?1;0c",0
s_ok0:  db 27,"[0n",0

; ---------------------------------------------------------------- цвета
sgr:    lda np
        ora a
        jnz sr0
        sta par                 ; без параметров — ESC[0m
        inr a
        sta np
sr0:    lxi h,par
        lda np
        mov b,a
srl:    mov a,m
        inx h
        push h
        push b
        call sr1
        pop b
        pop h
        jc srx                  ; 38 и 48 — дальше мимо
        dcr b
        jnz srl
srx:    jmp mkattr
sr1:    ora a
        jz sr_0
        cpi 1
        jz sr_b
        cpi 22
        jz sr_nb
        cpi 7
        jz sr_i
        cpi 27
        jz sr_ni
        cpi 39
        jz sr_df
        cpi 49
        jz sr_db
        cpi 38
        jz sr_x
        cpi 48
        jz sr_x
        cpi 30
        jc srn
        cpi 38
        jc sr_f
        cpi 40
        jc srn
        cpi 48
        jc sr_bg
        cpi 90
        jc srn
        cpi 98
        jc sr_ff
        cpi 100
        jc srn
        cpi 108
        jc sr_bb
srn:    ora a
        ret
sr_x:   stc
        ret
sr_0:   mvi a,7
        sta fg
        xra a
        sta bg
        sta bold
        sta inv
        ret
sr_b:   mvi a,1
        sta bold
        ora a
        ret
sr_nb:  xra a
        sta bold
        ret
sr_i:   mvi a,1
        sta inv
        ora a
        ret
sr_ni:  xra a
        sta inv
        ret
sr_df:  mvi a,7
        sta fg
        ora a
        ret
sr_db:  xra a
        sta bg
        ret
sr_f:   sui 30
        sta fg
        ora a
        ret
sr_bg:  sui 40
        sta bg
        ora a
        ret
sr_ff:  sui 90-8
        sta fg
        ora a
        ret
sr_bb:  sui 100-8
        sta bg
        ora a
        ret

; ---------------------------------------------------------------- знаки и кодировки
; Кодировка сейчас: у «сама» — что решено; не решено — 3.
csnow:  lda cset
        cpi 3
        rnz
        lda au_bad
        ora a
        jz cn1
        lda au8
        ora a
        rnz
        xra a                   ; 8 бит, кириллицы ещё нет — CP437
        ret
cn1:    lda au_utf
        cpi 2
        mvi a,3
        rc
        mvi a,2
        ret

glyph:  lda cset
        cpi 3
        jnz gl1
        call csnow
        cpi 2
        jnz auto
        jmp utf
gl1:    ora a
        jz g437
        dcr a
        jz g866
        dcr a
        jz utf
        lda vb                  ; 1251 и KOI8
        cpi 80h
        jc putc
        lxi h,T1251-80h
        lda cset
        cpi 4
        jz g8
        lxi h,TKOI-80h
g8:     lda vb
        mov e,a
        mvi d,0
        dad d
        mov a,m
        jmp putc
g437:   lda vb
        cpi 80h
        jc putc
        lxi h,T437-80h
        jmp g8
g866:   lda vb
        jmp putc

; 8-битный байт A в решённой (или CP437) кодировке.
dec8:   cpi 80h
        rc
        mov c,a
        lda au8
        ora a
        jz d437
        cpi 1
        mov a,c
        rz                      ; CP866 как есть
        lxi h,T1251-80h
        lda au8
        cpi 4
        jz d8
        lxi h,TKOI-80h
        jmp d8
d437:   lxi h,T437-80h
d8:     mov e,c
        mvi d,0
        dad d
        mov a,m
        ret

; UTF-8: знак — от начала до конца последовательности.
utf:    lda u8n
        ora a
        jz ut3
        lda vb
        ani 0C0h
        cpi 80h
        jnz ut2
        lda u8n                 ; продолжение
        dcr a
        sta u8n
        lda u8big
        ora a
        jnz ut1x
        lhld u8v                ; u = u*64 + (b & 3Fh)
        dad h
        dad h
        dad h
        dad h
        dad h
        dad h
        lda vb
        ani 3Fh
        ora l
        mov l,a
        shld u8v
        lda u8n
        ora a
        rnz
        jmp uniput
ut1x:   lda u8n                 ; четыре байта: решает второй
        cpi 2
        jnz ut1y
        lda vb
        ani 3Fh
        cpi 1Fh
        jc ut1y
        mvi a,2
        sta u8big
ut1y:   lda u8n
        ora a
        rnz
        lda u8big
        cpi 2
        mvi a,'*'               ; U+1F000 и выше — значки
        jz putc
        mvi a,'?'
        jmp putc
ut2:    xra a                   ; оборвалась
        sta u8n
        mvi a,'?'
        call putc
ut3:    lda vb
        cpi 80h
        jc putc
        mov c,a
        xra a
        sta u8big
        mov a,c
        ani 0E0h
        cpi 0C0h
        jnz ut4
        mov a,c
        ani 1Fh
        mvi b,1
        jmp ut6
ut4:    mov a,c
        ani 0F0h
        cpi 0E0h
        jnz ut5
        mov a,c
        ani 0Fh
        mvi b,2
        jmp ut6
ut5:    mov a,c
        ani 0F8h
        cpi 0F0h
        mvi a,'?'
        jnz putc
        mov a,c                 ; четыре байта: первый не F0h — уже выше U+40000
        ani 7
        mvi b,1
        jz ut5a
        mvi b,2
ut5a:   mov a,b
        sta u8big
        mvi b,3
        xra a
ut6:    mov l,a
        mvi h,0
        shld u8v
        mov a,b
        sta u8n
        ret

; Знак юникода u8v -> шрифт; «…» — три точки.
uniput: lhld u8v
        call fromuni
        call putc
        lhld u8v
        mov a,h
        cpi 20h
        rnz
        mov a,l
        cpi 26h
        rnz
        mvi a,'.'
        call putc
        mvi a,'.'
        jmp putc

        .include uni.inc

; Кодировка сама: UTF-8 на пробу, правдоподобная — голос за; иначе 8 бит, и
; кодировку решают частые русские буквы (count8).
auto:   lda au_bad
        ora a
        jz au1
        lda vb                  ; решено: 8 бит
        cpi 80h
        jc putc
        jmp put8
au1:    lda au_n
        ora a
        jz au5
        lda vb
        ani 0C0h
        cpi 80h
        jz au2
        call aubad              ; не продолжение
        lda vb
        cpi 80h
        jc putc
        jmp put8
au2:    lda au_n                ; в последовательность
        mov e,a
        mvi d,0
        lxi h,au_seq
        dad d
        lda vb
        mov m,a
        lda au_n
        inr a
        sta au_n
        mov b,a
        lda au_seq              ; нужно байт
        ani 0E0h
        cpi 0C0h
        mvi c,2
        jz au3
        lda au_seq
        ani 0F0h
        cpi 0E0h
        mvi c,3
        jz au3
        mvi c,4
au3:    mov a,b
        cmp c
        rc                      ; ещё не вся
        mov a,c
        cpi 4
        jz au4
        lda au_seq              ; u из 2 или 3 байт
        cpi 0E0h
        jnc au3a
        ani 1Fh
        mov h,a
        mvi l,0
        lda au_seq+1
        ani 3Fh
        jmp au3b
au3a:   ani 0Fh
        mov l,a
        mvi h,0
        dad h
        dad h
        dad h
        dad h
        dad h
        dad h
        lda au_seq+1
        ani 3Fh
        ora l
        mov l,a
        lda au_seq+2
        ani 3Fh
        jmp au3c
au3b:   mov l,a                 ; 2 байта: (b0&1F)<<6 | b1&3F
        mov a,h
        mvi h,0
        push psw
        mov a,l
        sta au_t
        pop psw
        mov l,a
        dad h
        dad h
        dad h
        dad h
        dad h
        dad h
        lda au_t
        ora l
        mov l,a
        jmp au3d
au3c:   mov b,a                 ; 3 байта: u = (HL << 6) | b2
        dad h
        dad h
        dad h
        dad h
        dad h
        dad h
        mov a,b
        ora l
        mov l,a
au3d:   shld u8v
        call plaus
        jnc au6
        lda au_utf
        inr a
        sta au_utf
        xra a
        sta au_n
        jmp uniput
au4:    lda au_seq              ; 4 байта: U+1F000..1FAFF — F0 9F 80..AB
        cpi 0F0h
        jnz au6
        lda au_seq+1
        cpi 9Fh
        jnz au6
        lda au_seq+2
        cpi 0ACh
        jnc au6
        lda au_utf
        inr a
        sta au_utf
        xra a
        sta au_n
        mvi a,'*'
        jmp putc
au6:    call aubad              ; неправдоподобная — 8 бит
        ret
au5:    lda vb
        cpi 80h
        jc putc
        cpi 0C2h
        jc au7
        cpi 0F5h
        jnc au7
        sta au_seq
        mvi a,1
        sta au_n
        ret
au7:    mvi a,1                 ; продолжение без начала: не UTF-8
        sta au_bad
        lda vb
        jmp put8

; Пробная последовательность — не UTF-8: её байты — 8-битными.
aubad:  mvi a,1
        sta au_bad
        lda au_n
        mov b,a
        xra a
        sta au_n
        lxi h,au_seq
ab1:    mov a,b
        ora a
        rz
        mov a,m
        push h
        push b
        call put8
        pop b
        pop h
        inx h
        dcr b
        jmp ab1

; Правдоподобный знак u8v: латиница с надстрочными, греческие и кириллица,
; знаки 2000h..27BFh. CY — да.
plaus:  lhld u8v
        mov a,h
        ora a
        jnz pl_1
        mov a,l
        cpi 0A0h
        cmc
        ret
pl_1:   cpi 2
        jc pl_ok                ; 0100h..01FFh
        jnz pl_2
        mov a,l                 ; 0200h..024Fh
        cpi 50h
        ret
pl_2:   cpi 3
        jnz pl_3
        mov a,l
        cpi 70h
        cmc
        ret
pl_3:   cpi 4
        jz pl_ok
        cpi 20h
        jc pl_no
        cpi 27h
        jc pl_ok
        jnz pl_no
        mov a,l
        cpi 0C0h
        ret
pl_ok:  stc
        ret
pl_no:  ora a
        ret

; 8-битный: голос в счёт и на экран.
put8:   push psw
        call count8
        pop psw
        call dec8
        jmp putc

; Частые русские буквы (оеаинтсрвл) в каждой кодировке — на своих местах,
; рамки ANSI-артов — против всех. Кто набрал 6, вдвое больше соседа и
; больше двух рамок — тот и кодировка. Счётчики — до 127.
count8: mov c,a
        lda au8
        ora a
        rnz
        mov a,c
        cpi 80h
        rc
        lxi h,ARTB
        mvi b,7
        call in8
        lxi h,hart
        cc inc127
        lxi h,F866
        mvi b,10
        call in8
        lxi h,h866
        cc inc127
        lxi h,F1251
        mvi b,10
        call in8
        lxi h,h1251
        cc inc127
        lxi h,FKOI
        mvi b,10
        call in8
        lxi h,hkoi
        cc inc127
        lda h866                ; лучший и второй
        mov b,a
        lda h1251
        mov c,a
        lda hkoi
        mov d,a
        mvi e,1                 ; 866
        mov a,c
        cmp b
        jc c8a
        jz c8a
        mvi e,4
c8a:    mov a,e
        cpi 1
        mov a,b                 ; best
        jz c8b
        mov a,c
c8b:    mov h,a                 ; H — best из 866/1251
        mov a,d
        cmp h
        jc c8c
        jz c8c
        mvi e,5
        mov h,d
c8c:    ; second = max двух других
        mov a,e
        cpi 1
        jnz c8d
        mov a,c
        cmp d
        jnc c8f
        mov a,d
        jmp c8f
c8d:    cpi 4
        jnz c8e
        mov a,b
        cmp d
        jnc c8f
        mov a,d
        jmp c8f
c8e:    mov a,b
        cmp c
        jnc c8f
        mov a,c
c8f:    mov l,a                 ; L — второй
        mov a,h
        cpi 6
        rc
        mov a,l
        add a
        mov l,a
        mov a,h
        cmp l
        rc                      ; best < 2*second
        lda hart
        add a
        mov l,a
        mov a,h
        cmp l
        rc
        rz                      ; best > 2*рамок
        mov a,e
        sta au8
        ret
inc127: mov a,m
        cpi 127
        rnc
        inr m
        ret
; Есть ли C среди B байт с HL? CY — да.
in8:    mov a,m
        cmp c
        stc
        rz
        inx h
        dcr b
        jnz in8
        ora a
        ret

ARTB:   db 0B0h, 0B1h, 0B2h, 0B3h, 0BAh, 0BBh, 0BCh
F866:   db 0A0h, 0A2h, 0A5h, 0A8h, 0ABh, 0ADh, 0AEh, 0E0h, 0E1h, 0E2h
F1251:  db 0E0h, 0E2h, 0E5h, 0E8h, 0EBh, 0EDh, 0EEh, 0F0h, 0F1h, 0F2h
FKOI:   db 0C1h, 0C5h, 0C9h, 0CCh, 0CEh, 0CFh, 0D2h, 0D3h, 0D4h, 0D7h

BBCURSOR equ 1                  ; blit.inc: курсор мыши — стрелка блиттера
BBBUF   equ 80                  ; blit.inc: байт команд до записи в кольцо
bb_buf  equ runbuf              ; цепочка знаков main-экрана (80 байт) при окнах свободна: rflush сделан до uienter
BLITWIN equ 1                   ; окна через блиттер (blit.inc), если он есть; иначе копия экрана на квазидиск
        .include win.inc
        .include blit.inc
        .include termstr.inc
        .include glyph.inc
        .include draw.inc

; ---------------------------------------------------------------- XMODEM
; Приём файла в текущем соединении. На время приёма машина — ОС (giveback):
; нужен её BDOS (у МикроДОС он в E000h, где экран терминала). Модем просит у
; telnet BINARY сам, так что байты идут как есть. Блоки по 128 (SOH) и 1024
; (STX), CRC-16 или сумма: сперва зовём 'C', после трёх без ответа — NAK.
; Блок — в XBUF (8000h-93FFh в это время ничьи), записи по 128 — в файл,
; потом ACK. Последний блок добит 1Ah, как принято в CP/M, — так файл и
; остаётся. Любая клавиша — отмена. Потом экран чистый.
xmrecv: xra a
        sta xmreq
        call giveback
        lda online
        ora a
        lxi h,m_xmline
        jz xmend0
        lxi h,m_xmname
        call puts
        lxi d,xmline            ; имя файла — строкой консоли
        mvi c,10
        call BDOS
        lxi h,m_crlf
        call puts
        lda xmline+1
        ora a
        jz xmback               ; пусто — назад без вопросов
        call mkfcb
        lxi h,m_xmbad
        jc xmend0
        lxi d,fcb               ; старый — прочь, новый — завести
        mvi c,19
        call BDOS
        lxi d,fcb
        mvi c,22
        call BDOS
        inr a
        lxi h,m_xmmake
        jz xmend0
        lxi h,m_xmgo
        call puts
        lxi h,0
        shld xmcnt
        mvi a,1
        sta xcrc
        sta xexp
        xra a
        sta xerr
        mvi a,10
        sta xtry
xs0:    lda xcrc                ; позвать отправителя
        ora a
        mvi a,'C'
        jnz xs1
        mvi a,15h
xs1:    call tx
xs_w:   mvi b,3
        call xgetw
        jc xs_to
        cpi 1                   ; начало блока или конец — пошло
        jz xhd1
        cpi 2
        jz xhd1
        cpi 4
        jz xhd1
        cpi 18h
        jz xhd1
        jmp xs_w                ; текст BBS перед передачей — мимо
xs_to:  call xkey
        jnz xmcan
        lda xtry
        dcr a
        sta xtry
        lxi h,m_xmnone
        jz xmcan
        cpi 7                   ; три раза молчит на 'C' — старый, с суммой
        jnz xs0
        xra a
        sta xcrc
        jmp xs0

xhdr:   call xkey               ; между блоками: клавиша — отмена
        jnz xmcan
        mvi b,10
        call xgetw
        jnc xhd1
        lxi h,m_xmsil           ; отправитель замолчал
        call xnak
        jc xmcan
        jmp xhdr
xhd1:   cpi 1
        jz xsoh
        cpi 2
        jz xstx
        cpi 4
        jz xeot
        cpi 18h
        jnz xhdr                ; прочее между блоками — мусор
        lxi h,m_xmscan
        jmp xmfail
xsoh:   lxi h,128
        jmp xblk
xstx:   lxi h,1024
xblk:   shld xsize
        lxi d,2+1               ; номер, его дополнение, данные, сумма
        dad d
        lda xcrc
        ora a
        jz xb0
        inx h
xb0:    xchg                    ; DE — сколько байт
        lxi h,XBUF
xb1:    mvi b,1
        call xgetw
        jc xbshort
        mov m,a
        inx h
        dcx d
        mov a,d
        ora e
        jnz xb1
        lda XBUF                ; номер и дополнение
        mov b,a
        lda XBUF+1
        xra b
        cpi 0FFh
        jnz xbbad
        call xcheck
        jnz xbbad
        lda xexp
        dcr a
        cmp b
        jz xback1               ; повтор: наш ACK пропал
        lda xexp
        cmp b
        lxi h,m_xmseq
        jnz xmcan
        lhld xsize              ; записи — в файл
        mov a,h
        add a                   ; 128 -> 1, 1024 -> 8: (size >> 7)
        mov b,a
        mov a,l
        rlc
        ani 1
        ora b
        mov b,a
        lxi h,XBUF+2
xb2:    push b
        push h
        xchg
        mvi c,26
        call BDOS
        lxi d,fcb
        mvi c,21
        call BDOS
        pop h
        pop b
        ora a
        jnz xbdisk
        lxi d,128
        dad d
        push h
        lhld xmcnt
        inx h
        shld xmcnt
        mov a,l
        ani 7
        cz xmshow
        pop h
        dcr b
        jnz xb2
        lda xexp
        inr a
        sta xexp
        xra a
        sta xerr
xback1: mvi a,06h               ; ACK
        call tx
        jmp xhdr
xbdisk: lxi h,m_xmdisk
        jmp xmcan
xbshort:                        ; блок оборвался
xbbad:  lxi h,m_xmerr
        call xnak
        jc xmcan
        jmp xhdr
xeot:   mvi a,06h
        call tx
        lxi d,fcb
        mvi c,16
        call BDOS
        call xmshow
        lxi h,m_xmok
        jmp xmend0

; Ошибка блока: тишина до конца строки байтов, потом NAK. CY — ошибок
; слишком много (HL — что сказать).
xnak:   push h
xn1:    mvi b,1
        call xgetw
        jnc xn1
        pop h
        lda xerr
        inr a
        sta xerr
        cpi 11
        cmc
        rc
        mvi a,15h
        call tx
        ora a
        ret

; Сумма блока: CRC-16 (xcrc) или простая. Z — сошлась. B — номер блока цел.
xcheck: push b
        lhld xsize
        xchg                    ; DE — длина
        lxi h,XBUF+2
        lda xcrc
        ora a
        jz xk3
        push h                  ; CRC: HL — crc, данные — со стека
        lxi h,0
        shld xc_v
        pop h
xk1:    mov a,m
        push h
        push d
        lhld xc_v
        xra h
        mov h,a
        mvi b,8
xk2:    dad h
        jnc xk2a
        mov a,h
        xri 10h
        mov h,a
        mov a,l
        xri 21h
        mov l,a
xk2a:   dcr b
        jnz xk2
        shld xc_v
        pop d
        pop h
        inx h
        dcx d
        mov a,d
        ora e
        jnz xk1
        lda xc_v+1              ; за данными — старший, младший
        cmp m
        jnz xk9
        inx h
        lda xc_v
        cmp m
        jmp xk9
xk3:    mvi b,0                 ; сумма
xk4:    mov a,m
        add b
        mov b,a
        inx h
        dcx d
        mov a,d
        ora e
        jnz xk4
        mov a,b
        cmp m
xk9:    pop b
        ret

; Байт от модема за B секунд. CY — не пришёл. DE цел.
xgetw:  push d
xg0:    lxi d,0
xg1:    in PLSR
        rrc
        jc xg2
        dcx d
        mov a,d
        ora e
        jnz xg1
        dcr b
        jnz xg0
        pop d
        stc
        ret
xg2:    in PDATA
        pop d
        ora a
        ret

; Клавиша нажата? NZ — да (и съедена).
xkey:   mvi c,11
        call BDOS
        ora a
        rz
        mvi c,1
        call BDOS
        lxi h,m_xmcan
        ori 1
        ret

; Отмена: отправителю CAN CAN CAN, файл — прочь. HL — что сказать.
xmcan:  mvi a,18h
        call tx
        call tx
        call tx
xmfail: call puts
        lxi d,fcb
        mvi c,16
        call BDOS
        lxi d,fcb
        mvi c,19
        call BDOS
        lxi h,m_crlf
xmend0: call puts
        lxi h,m_xmkey           ; прочитать итог — и назад
        call puts
        mvi c,1
        call BDOS
xmback: call takeover            ; экран чистый: своей копии нет, BBS дорисует
        call slforce
        jmp mainlp

; ---------------------------------------------------------------- Kermit
; Приём и передача файла протоколом Kermit (Frank da Cruz, «Kermit Protocol
; Manual»): короткие пакеты до 94 байт, сумма типа 1, управляющие — через
; '#', 8-битные — как есть (модем держит telnet BINARY), повторы '~' — при
; приёме, если отправитель предложит. Как и XMODEM, на время передачи машина
; — ОС (giveback), буферы — в 8000h-93FFh. Имя файла при приёме — от
; отправителя, при передаче — строкой консоли. Любая клавиша — отмена
; (пакет E). Проверка — tools/test_term.py (свой Kermit) и C-Kermit.
KPKT    equ 8000h               ; принятый пакет: LEN SEQ TYPE данные сумма
KOUT    equ 8100h               ; отправляемый: SOH LEN SEQ TYPE данные сумма EOL
KREC    equ 8200h               ; запись файла, 128

kmrun:  sta k_mdir                ; 1 — приём, 2 — передача
        xra a
        sta kmreq
        call giveback
        lda online
        ora a
        lxi h,m_xmline
        jz xmend0
        mvi a,13                ; что знаем о другой стороне до её S
        sta k_eol
        mvi a,'#'
        sta k_qctl
        mvi a,80
        sta k_maxl
        xra a
        sta k_rept
        sta k_seq
        sta k_file
        sta k_rpos
        lxi h,0
        shld xmcnt
        lda k_mdir
        cpi 2
        jz ksnd

; — приём
        lxi h,m_kmr
        call puts
        mvi a,20                ; S ждём дольше
        sta k_try
kr_lp:  call xkey
        jnz kr_can
        call krpkt
        jc kr_bad
        lda k_ps
        mov b,a
        lda k_seq
        cmp b
        jz kr_ok
        dcr a                   ; прежний пакет: наш ACK пропал — повторить
        ani 3Fh
        cmp b
        jnz kr_bad
        lda KPKT+2
        cpi 'S'
        jnz kr_dup
        call ksack
        jmp kr_lp
kr_dup: call kack
        jmp kr_lp
kr_bad: lda k_try
        dcr a
        sta k_try
        lxi h,m_xmerr
        jz kr_fail
        lda k_seq
        mov b,a
        call knak
        jmp kr_lp
kr_ok:  mvi a,10
        sta k_try
        lda KPKT+2
        cpi 'S'
        jz kr_s
        cpi 'F'
        jz kr_f
        cpi 'D'
        jz kr_d
        cpi 'Z'
        jz kr_z
        cpi 'B'
        jz kr_b
        cpi 'E'
        jz kr_e
kr_nx:  lda k_seq                ; A, X и прочее — ACK
        mov b,a
        call kack
kr_in:  lda k_seq
        inr a
        ani 3Fh
        sta k_seq
        jmp kr_lp
kr_s:   call kpar               ; её EOL, префикс, повторы
        lda k_dl
        cpi 9
        jc krs1
        lda KPKT+3+8            ; REPT: предложила — согласны тем же знаком
        cpi '!'
        jc krs1
        sta k_rept
krs1:   lda k_seq
        mov b,a
        call ksack
        jmp kr_in
kr_f:   call kfname
        lxi d,fcb               ; старый — прочь, новый — завести
        mvi c,19
        call BDOS
        lxi d,fcb
        mvi c,22
        call BDOS
        inr a
        lxi h,m_xmmake
        jz kr_fail
        lxi h,m_kmfile
        call puts
        call kpname
        lxi h,m_crlf
        call puts
        mvi a,1
        sta k_file
        xra a
        sta k_rpos
        jmp kr_nx
kr_d:   call kdecode
        lxi h,m_xmdisk
        jc kr_fail
        jmp kr_nx
kr_z:   lda k_file
        ora a
        jz kr_nx
        call kflush
        lxi h,m_xmdisk
        jc kr_fail
        xra a
        sta k_file
        lxi d,fcb
        mvi c,16
        call BDOS
        call xmshow
        jmp kr_nx
kr_b:   lda k_seq
        mov b,a
        call kack
        lxi h,m_xmok
        jmp xmend0
kr_e:   lxi h,m_kmerr           ; её E: текст — на экран
        call puts
        call kprdata
        lxi h,m_crlf
        jmp kr_fx
kr_can: lxi h,m_xmcan
kr_fail:
        push h
        call kesend
        pop h
kr_fx:  lda k_file
        ora a
        jnz xmfail              ; недописанный файл — прочь
        jmp xmend0

; — передача
ksnd:   lxi h,m_kmsname
        call puts
        lxi d,xmline
        mvi c,10
        call BDOS
        lxi h,m_crlf
        call puts
        lda xmline+1
        ora a
        jz xmback
        call mkfcb
        lxi h,m_xmbad
        jc xmend0
        lxi d,fcb
        mvi c,15
        call BDOS
        inr a
        lxi h,m_kmnof
        jz xmend0
        lxi h,m_kms
        call puts
        call kpars              ; S: наши условия
        mvi a,'S'
        call kxfer
        jc ks_fail
        call kpar               ; её ответ: длина пакета, EOL
        lda k_dl
        ora a
        jz ksn1
        lda KPKT+3
        sui 32
        cpi 10
        jc ksn1
        cpi 95
        jc ksn2
ksn1:   mvi a,80
ksn2:   sta k_maxl
        lxi h,KOUT+4            ; F: имя
        call kfnout
        mvi a,'F'
        call kxfer
        jc ks_fail
        mvi a,128               ; запись пуста — читать
        sta k_rpos
        xra a
        sta k_eof
ks_d:   call kfill              ; D — пока есть файл
        mov a,c
        ora a
        jz ks_z
        mvi a,'D'
        call kxfer
        jc ks_fail
        jmp ks_d
ks_z:   mvi c,0
        mvi a,'Z'
        call kxfer
        jc ks_fail
        mvi c,0
        mvi a,'B'
        call kxfer
        jc ks_fail
        lxi d,fcb
        mvi c,16
        call BDOS
        call xmshow
        lxi h,m_xmok
        jmp xmend0
ks_fail:
        mov a,h                 ; HL = 0 — её E уже на экране, не отвечать
        ora l
        jnz ksf1
        lxi h,m_crlf
        jmp xmend0
ksf1:   push h
        call kesend
        pop h
        jmp xmend0

; Пакет A (данные уже в KOUT+4, C — длина) — и ждать ответ: Y с нашим
; номером или N со следующим. CY — не вышло, HL — что сказать (0 — её E
; уже на экране). Номер — дальше.
kxfer:  sta k_type
        mov a,c
        sta k_clen
        mvi a,10
        sta k_try
kx1:    call xkey
        jnz kx_can
        lda k_type
        mov b,a
        lda k_clen
        mov c,a
        lda k_seq
        mov d,b
        mov b,a
        mov a,d
        call ksend
        call krpkt
        jc kx_re
        cpi 'E'
        jz kx_e
        lda k_ps
        mov b,a
        lda k_seq
        cmp b
        jnz kx_n
        lda KPKT+2
        cpi 'Y'
        jz kx_ok
        jmp kx_re
kx_n:   inr a                   ; N на следующий — значит, этот принят
        ani 3Fh
        cmp b
        jnz kx_re
        lda KPKT+2
        cpi 'N'
        jnz kx_re
kx_ok:  lda k_seq
        inr a
        ani 3Fh
        sta k_seq
        ora a                   ; CY = 0
        ret
kx_re:  lda k_try
        dcr a
        sta k_try
        jnz kx1
        lxi h,m_xmerr
        stc
        ret
kx_can: lxi h,m_xmcan
        stc
        ret
kx_e:   lxi h,m_kmerr
        call puts
        call kprdata
        lxi h,0
        stc
        ret

; Пакет от неё за 5 с. CY — нет или битый. A — тип, k_ps — номер, k_dl —
; длина данных (с KPKT+3).
krpkt:  mvi b,5
        call xgetw
        rc
        cpi 1                   ; до SOH — мимо
        jnz krpkt
kp0:    mvi b,2
        call xgetw
        rc
        cpi 1
        jz kp0
        sta KPKT
        sui 32
        cpi 3
        rc
        cpi 95
        cmc
        rc
        mov c,a                 ; столько ещё: SEQ TYPE данные сумма
        lxi h,KPKT+1
qkp1:    mvi b,2
        call xgetw
        rc
        cpi 1
        jz kp0                  ; SOH посреди — заново
        mov m,a
        inx h
        dcr c
        jnz qkp1
        lda KPKT                ; сумма: LEN .. данные
        sui 32
        mov c,a
        lxi h,KPKT
        mvi b,0
kp2:    mov a,m
        add b
        mov b,a
        inx h
        dcr c
        jnz kp2
        mov a,b
        call kchk
        cmp m
        stc
        rnz
        lda KPKT
        sui 35
        sta k_dl
        lda KPKT+1
        sui 32
        ani 3Fh
        sta k_ps
        lda KPKT+2
        ora a
        ret

; Сумма типа 1: A — сумма байтов -> знак.
kchk:   mov c,a
        rlc
        rlc
        ani 3
        add c
        ani 3Fh
        adi 32
        ret

; Пакет: A — тип, B — номер, C — длина данных (в KOUT+4).
ksend:  sta KOUT+3
        mov a,b
        adi 32
        sta KOUT+2
        mov a,c
        adi 35
        sta KOUT+1
        mvi a,1
        sta KOUT
        mov a,c
        adi 3
        mov c,a
        mov e,a                 ; E — сколько с LEN
        lxi h,KOUT+1
        mvi b,0
ksd1:   mov a,m
        add b
        mov b,a
        inx h
        dcr c
        jnz ksd1
        mov a,b
        call kchk
        mov m,a
        inx h
        lda k_eol
        mov m,a
        mov a,e
        adi 3                   ; SOH, сумма, EOL
        mov c,a
        lxi h,KOUT
ksd2:   mov a,m
        call tx
        inx h
        dcr c
        jnz ksd2
        ret
kack:   mvi c,0
        mvi a,'Y'
        jmp ksend
knak:   mvi c,0
        mvi a,'N'
        jmp ksend
; Ответ на S (B — номер): наши условия.
ksack:  push b
        call kpars
        lda k_rept
        ora a
        jz ksa1
        sta KOUT+4+8
ksa1:   pop b
        mvi c,9
        mvi a,'Y'
        jmp ksend
; Наши условия — в KOUT+4, C = 9: пакет до 94, ждём 5 с, без заполнителей,
; EOL — CR, префикс '#', 8 бит — нет, сумма 1, повторов — нет.
kpars:  lxi h,kmypar
        lxi d,KOUT+4
        mvi b,9
        call copyb
        mvi c,9
        ret
kmypar: db 126, 37, 32, 64, 45, '#', 'N', '1', ' '
; Её условия из S или ответа на него: EOL и префикс управляющих.
kpar:   lda k_dl
        cpi 5
        rc
        lda KPKT+3+4
        sui 32
        jz kpa1
        sta k_eol
kpa1:   lda k_dl
        cpi 6
        rc
        lda KPKT+3+5
        sta k_qctl
        ret
; Пакет E с текстом отмены (B — наш номер).
kesend: lxi h,m_kmcan
        lxi d,KOUT+4
        mvi c,0
kes1:   mov a,m
        ora a
        jz kes2
        stax d
        inx h
        inx d
        inr c
        jmp kes1
kes2:   lda k_seq
        mov b,a
        mvi a,'E'
        jmp ksend
; Данные пакета — на экран как есть.
kprdata:
        lda k_dl
        ora a
        rz
        mov b,a
        lxi h,KPKT+3
kpd1:   mov e,m
        push h
        push b
        mvi c,2
        call BDOS
        pop b
        pop h
        inx h
        dcr b
        jnz kpd1
        ret

; Данные D -> в файл: '#' — управляющий, повторы — если договорились.
; CY — ошибка записи.
kdecode:
        lxi h,KPKT+3
        lda k_dl
        mov c,a
qkd1:    mov a,c
        ora a
        rz
        mvi b,1
        mov e,m
        inx h
        dcr c
        lda k_rept
        ora a
        jz qkd2
        cmp e
        jnz qkd2
        mov a,m                 ; повтор: сколько, потом знак
        sui 32
        mov b,a
        inx h
        dcr c
        mov e,m
        inx h
        dcr c
qkd2:    lda k_qctl
        cmp e
        jnz qkd4
        mov e,m                 ; '#' и знак: 3Fh..5Fh — управляющий
        inx h
        dcr c
        mov a,e
        ani 7Fh
        cpi 3Fh
        jc qkd4
        cpi 60h
        jnc qkd4
        mov a,e
        xri 40h
        mov e,a
qkd4:    mov a,b
        ora a
        jz qkd1
qkd5:    mov a,e
        call qkput
        rc
        dcr b
        jnz qkd5
        jmp qkd1
; Байт A — в запись; полная — в файл. CY — ошибка. Регистры целы.
qkput:   push h
        push d
        push b
        mov c,a
        lda k_rpos
        mov e,a
        mvi d,0
        lxi h,KREC
        dad d
        mov m,c
        inr a
        sta k_rpos
        cpi 128
        jc kpu1                 ; не полная: CY — не ошибка, сбросить
        call kwrec
        jmp kpu2
kpu1:   ora a
kpu2:   pop b
        pop d
        pop h
        ret
; Запись KREC — в файл. CY — ошибка.
kwrec:  lxi d,KREC
        mvi c,26
        call BDOS
        lxi d,fcb
        mvi c,21
        call BDOS
        ora a
        stc
        rnz
        xra a
        sta k_rpos
        lhld xmcnt
        inx h
        shld xmcnt
        mov a,l
        ani 7
        cz xmshow
        ora a
        ret
; Хвост записи — 1Ah, как принято в CP/M, и в файл.
kflush: lda k_rpos
        ora a
        rz
kfl1:   mvi a,1Ah
        call qkput
        rc
        lda k_rpos
        ora a
        jnz kfl1
        ret

; Имя из F (как прислано) -> fcb: после последнего '/', '\' или ':', буквы —
; заглавные, нельзя — KERMIT.DAT.
kfname: lxi h,KPKT+3
        lda k_dl
        mov c,a
        mov d,h                 ; DE — начало имени
        mov e,l
kfn1:   mov a,c
        ora a
        jz kfn3
        mov a,m
        inx h
        dcr c
        cpi '/'
        jz kfn2
        cpi 5Ch
        jz kfn2
        cpi ':'
        jnz kfn1
kfn2:   mov d,h
        mov e,l
        jmp kfn1
kfn3:   mov a,l                 ; длина: HL - DE
        sub e
        cpi 14
        jnc kfn9
        sta xmline+1
        mov b,a
        lxi h,xmline+2
kfn4:   mov a,b
        ora a
        jz kfn5
        ldax d
        call upper
        mov m,a
        inx h
        inx d
        dcr b
        jmp kfn4
kfn5:   call mkfcb
        rnc
kfn9:   lxi h,kdefn
        lxi d,xmline+1
        mvi b,11
        call copyb
        jmp mkfcb
kdefn:  db 10, "KERMIT.DAT"
; Имя из fcb — на экран.
kpname: lxi h,KOUT+4
        call kfnout
        mov b,c
        lxi h,KOUT+4
kpn1:   mov e,m
        push h
        push b
        mvi c,2
        call BDOS
        pop b
        pop h
        inx h
        dcr b
        jnz kpn1
        ret
; Имя из fcb -> HL «ИМЯ.ТИП» без пробелов, C — длина.
kfnout: lxi d,fcb+1
        mvi b,8
        mvi c,0
kfo1:   ldax d
        inx d
        cpi ' '
        jz kfo2
        mov m,a
        inx h
        inr c
kfo2:   dcr b
        jnz kfo1
        ldax d
        cpi ' '
        rz
        mvi m,'.'
        inx h
        inr c
        mvi b,3
kfo3:   ldax d
        inx d
        cpi ' '
        jz kfo4
        mov m,a
        inx h
        inr c
kfo4:   dcr b
        jnz kfo3
        ret

; Данные D из файла -> KOUT+4, C — длина (0 — файл кончился). Управляющие —
; '#' и знак ^ 40h, сам '#' — '#''#'.
kfill:  lxi h,KOUT+4
        mvi c,0
kfl2:   lda k_maxl               ; место: данные <= k_maxl - 3, знак — до двух
        sui 5
        cmp c
        rc
        rz
        lda k_rpos
        cpi 128
        jc kfl3
        lda k_eof
        ora a
        rnz
        push h
        push b
        lxi d,KREC
        mvi c,26
        call BDOS
        lxi d,fcb
        mvi c,20
        call BDOS
        pop b
        pop h
        ora a
        jz kfl2a
        mvi a,1
        sta k_eof
        ret
kfl2a:  xra a
        sta k_rpos
        push h
        lhld xmcnt
        inx h
        shld xmcnt
        mov a,l
        ani 7
        cz xmshow
        pop h
kfl3:   lda k_rpos
        mov e,a
        inr a
        sta k_rpos
        mvi d,0
        push h
        lxi h,KREC
        dad d
        mov a,m
        pop h
        mov e,a
        ani 7Fh
        cpi 20h
        jc kfl4
        cpi 7Fh
        jz kfl4
        cpi '#'
        jnz kfl5
        mvi m,'#'
        inx h
        inr c
        jmp kfl5
kfl4:   mvi m,'#'
        inx h
        inr c
        mov a,e
        xri 40h
        mov e,a
kfl5:   mov m,e
        inx h
        inr c
        jmp kfl2

; Принято: \r и килобайты.
xmshow: push b
        push h
        lxi h,m_cr
        call puts
        lhld xmcnt
        mov a,l                 ; записи / 8, с округлением вверх
        adi 7
        mov l,a
        mvi a,0
        adc h
        mov h,a
        mvi b,3
xs2:    mov a,h
        ora a
        rar
        mov h,a
        mov a,l
        rar
        mov l,a
        dcr b
        jnz xs2
        call pdec
        lxi h,m_kb
        call puts
        pop h
        pop b
        ret

; B знаков с HL.
putn:   mov a,b
        ora a
        rz
        mov a,m
        inx h
        dcr b
        call conch
        jmp putn

; Имя из строки консоли (xmline) -> FCB: [диск:]имя[.тип], заглавными. CY —
; имя не годится.
mkfcb:  lxi h,fcb
        mvi b,36
        xra a
mf0:    mov m,a
        inx h
        dcr b
        jnz mf0
        lxi h,fcb+1
        mvi b,11
        mvi a,' '
mf1:    mov m,a
        inx h
        dcr b
        jnz mf1
        lxi h,xmline+2
        lda xmline+1
        mov c,a
        cpi 2
        jc mf2
        inx h                   ; «X:» — диск
        mov a,m
        dcx h
        cpi ':'
        jnz mf2
        mov a,m
        call upper
        sui 'A'-1
        jc mfbad
        cpi 17
        jnc mfbad
        sta fcb
        inx h
        inx h
        dcr c
        dcr c
mf2:    lxi d,fcb+1             ; имя, до 8 знаков
        mvi b,8
        call mfpart
        jc mfbad
        lda fcb+1
        cpi ' '
        jz mfbad                ; без имени
        mov a,c
        ora a
        rz                      ; без типа
        mov a,m
        cpi '.'
        jnz mfbad
        inx h
        dcr c
        lxi d,fcb+9             ; тип, до 3 знаков
        mvi b,3
        call mfpart
        rc
        mov a,c
        ora a
        rz
mfbad:  stc
        ret
; До B знаков из (HL), C осталось, в (DE); стоп на точке. CY — плохой знак
; или длиннее B.
mfpart: mov a,c
        ora a
        rz
        mov a,m
        cpi '.'
        rz
        mov a,b
        ora a
        jz mfbad
        mov a,m
        call upper
        cpi '!'
        rc                      ; пробел и управляющие
        cpi ':'
        jz mfbad
        cpi '*'
        jz mfbad
        cpi '?'
        jz mfbad
        cpi ','
        jz mfbad
        cpi ';'
        jz mfbad
        stax d
        inx d
        inx h
        dcr c
        dcr b
        jmp mfpart

upper:  cpi 'a'
        rc
        cpi 'z'+1
        rnc
        sui 20h
        ret



m_nokd:     db "No quasi-disk with a MicroDOS directory at port 10h",13,10,0
m_badso:    db "TERM needs MicroDOS T-72 or RDS: this OS lives in screen memory (C000h)",13,10,0
m_kdfree:   db "Quasi-disks: C: ",0
m_kdd:      db ", D: ",0
m_kdfr:     db " KB free",0
m_kdno:     db "no MicroDOS disk",0
m_kdneed:   db ", needed ",0
m_nobrd:    db "No modem: no UART 16550 at port 28h",13,10,0
m_noesp:    db "The modem does not answer",13,10,0
m_bye:      db 13,10,"TERM: back to the OS, the modem hung up",13,10,0
m_atcl:     db "AT*CL",13,0
m_xmname:   db 13,10,"XMODEM receive. File name (empty - back to the terminal): ",0
m_xmbad:    db "Bad file name",0
m_xmmake:   db "Cannot create the file",0
m_xmline:   db "No connection: dial the BBS first",0
m_xmgo:     db "Start sending on the BBS. Any key - cancel.",13,10,0
m_xmnone:   db 13,10,"No sender",0
m_xmsil:    db 13,10,"The sender went silent",0
m_xmerr:    db 13,10,"Too many errors",0
m_xmseq:    db 13,10,"Block out of sequence",0
m_xmscan:   db 13,10,"Cancelled by the sender",0
m_xmdisk:   db 13,10,"Disk write error, the transfer is cancelled",0
m_xmcan:    db 13,10,"Cancelled",0
m_xmok:     db 13,10,"Done",0
m_kmr:      db 13,10,"Kermit receive: start SEND on the other side. Any key - cancel.",13,10,0
m_kmsname:  db 13,10,"Kermit send. File name (empty - back to the terminal): ",0
m_kmnof:    db "No such file",0
m_kms:      db "Start RECEIVE on the other side. Any key - cancel.",13,10,0
m_kmfile:   db "Receiving ",0
m_kmerr:    db 13,10,"Error from the other side: ",0
m_kmcan:    db "Cancelled on the Vector",0
m_xmkey:    db 13,10,"Any key - back to the terminal",0
m_cr:       db 13,0
m_crlf:     db 13,10,0
m_kb:       db " KB",0
m_kdkb:     db " KB: 32 and 11, each within one 64 KB bank",13,10,0
m_help:     db "TERM - terminal for the modem at ports 28h-2Dh (16550)",13,10
            db "  TERM          the BBS charset is found by itself",13,10
            db "  TERM /866, /1251, /KOI8, /UTF, /437 (ANSI art) - a fixed charset",13,10
            db "Inside, the modem takes AT commands: ATDT host:port - dial,",13,10
            db "ATBBS word - find a BBS, ATDS n - dial it, AT? - all commands.",13,10
            db "Up/down recall commands. ",93h,91h,"+1 help, ",93h,91h,"+2 dial, ",93h,91h,"+3 files (XMODEM,",13,10
            db "Kermit), ",93h,91h,"+4 hang up, ",93h,91h,"+5 menu, ",93h,91h,"+Q hang up and back to the OS.",13,10,0

; Четыре цвета терминала (BBGGGRRR): чёрный, тёмный бирюзовый, серый, белый
; (у «Вектора» у синего нет младшего разряда, белый — F6h) и сведение к ним
; 16 цветов ANSI.
COLS4:  db 00h, 0A0h, 0ADh, 0F6h
TOVEC:  db 0, 1, 1, 1, 1, 1, 1, 2, 1, 3, 3, 3, 3, 3, 3, 3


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
kdhp:   db 0                    ; кусок истории (kd.inc) — у TERM не нужен
kdha:   dw 0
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
kbsnap: ds 9                    ; снимок защёлки для разбора (keys)
kbmod:  db 0                    ; СС/УС, пока нажатия ждут разбора
kmods:  db 0                    ; СС/УС для этого разбора
lastr:  db 0FFh
lastc:  db 0
lastt:  db 0
rus:    db 0
quit:   db 0
xmreq:  db 0
kmreq:  db 0
k_mdir:  db 0
k_eol:   db 13
k_qctl:  db '#'
k_maxl:  db 80
k_rept:  db 0
k_seq:   db 0
k_file:  db 0
k_rpos:  db 0
k_ps:    db 0
k_dl:    db 0
k_try:   db 0
k_type:  db 0
k_clen:  db 0
k_eof:   db 0
hupreq: db 0
hupst:  db 0
hupt:   db 0
fnp:    db 0
uireq:  db 0
pdial:  db 0
dln:    db 0
dlp:    ds 20
dialbuf: ds 64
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
qt:     db 0
rlast:  db 23                   ; последняя строка терминала: 23 — строка 24 под состояние
slbuf:  ds 80
slold:  ds 80
sldirty: db 1
slfr:   db 0
slsec:  dw 0
slon:   db 0FFh
slcs:   db 0FFh
slhost: ds 40
wline:  ds 81
wbuf:   ds 64
cset:   db 3
online: db 0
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
; терминал
vb:     db 0
pst:    db 0
np:     db 0
priv:   db 0
par:    ds 8
row:    db 0
col:    db 0
wrapn:  db 0
srow:   db 0
scol:   db 0
fg:     db 7
bg:     db 0
bold:   db 0
inv:    db 0
attr:   db 2
battr:  db 2
top:    db 0
bot:    db 24
rep:    db 0
sct:    db 0
scb:    db 0
bl_r:   db 0
bl_c:   db 0
bl_n:   db 0
sh_i:   db 0
sh_m:   db 0
sh_y:   db 0
sh_n:   db 0
sh_l:   db 0
run_n:  db 0
run_r:  db 0
run_c:  db 0
run_a:  db 0
runbuf: ds 80
ilen:   db 0
iline:  ds 12
u8n:    db 0
u8big:  db 0
u8v:    dw 0
au_utf: db 0
au_bad: db 0
au8:    db 0
au_n:   db 0
au_t:   db 0
au_seq: ds 4
h866:   db 0
h1251:  db 0
hkoi:   db 0
hart:   db 0
; история
slen:   db 0
hcnt:   db 0
hidx:   db 0
hfirst: db 0
hend:   dw 0
fpos:   db 0
hfcb:   ds 36
; XMODEM
xcrc:   db 0
xexp:   db 0
xerr:   db 0
xtry:   db 0
xsize:  dw 0
xc_v:   dw 0
xmcnt:  dw 0
xmline: db 14, 0
        ds 15
fcb:    ds 36
sbuf:   ds 80
        ds 192
stack:
; Без места в файле:
hbuf:   ds 512                  ; история команд
fixbuf: ds FIXROWS*1280         ; строки под областью прокрутки — картинкой (text.inc)
PEND:                           ; конец программы: ниже 8000h
