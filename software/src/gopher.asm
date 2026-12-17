; GOPHER.COM — Gopher-клиент «Вектора» через Wi-Fi модем (RFC 1436).
;
;   GOPHER                  домашняя страница: первая закладка GOPHER.INI
;   GOPHER адрес            хост[:порт][/тип[путь]], например
;                           GOPHER gopher.floodgap.com/1/world,
;                           или gemini://хост[/путь] — Gemini через мост
;                           модема (doc/MODEM.md)
;   GOPHER ?                справка
;
; ОС переводит хвост команды в заглавные, GOPHER берёт его строчными.
;
; МОДЕМ — за портами 28h-2Dh (UART 16550, doc/MODEM.md), как у TERM.COM и
; IRC.COM. Запрос — одно соединение: ATDT хост:порт, по CONNECT — строка
; выбора и CR LF, сервер отвечает и закрывает соединение, модем говорит
; NO CARRIER. Модем в наборе байты от машины выбрасывает, поэтому строка
; выбора уходит только после CONNECT; первый секунду сервер молчит, и модем
; считает соединение сырым TCP.
;
; ДОКУМЕНТ (меню или текст, до 32 КБ) — на квазидиске (третий кусок
; kd.inc: kdhp, kdha), строки по LF без CR, каждая с LF. В памяти — только
; начала строк экрана (ridx, по слову): в тексте длинная строка переносится
; по словам на 80 колонок, в меню строка — одна строка экрана. Разряд 15
; слова: в тексте — строка в UTF-8, в меню — пункт открывается. Строка «.»
; — конец документа, «NO CARRIER» от модема и пустая строка перед ним — не
; документ.
;
; ЭКРАН (режим 512, 80x25, шрифт и рисование — общие с IRC.COM):
;   строки 0..23 — документ; прокрутка на строку — регистром;
;   строка 24    — адрес и состояние.
;
; КЛАВИШИ: вверх, вниз — пункт меню или строка текста, влево, вправо —
; страница, ↖ и СТР — начало и конец, ВК — открыть, ЗБ — назад, АР2 —
; прервать загрузку или назад, УС+1 — справка, УС+2 — адрес, УС+3 —
; сохранить в файл, УС+4 — прервать, УС+5 — меню, УС+Q — в ОС.
;
; ФАЙЛЫ. Пункты с файлами (9, 5, s, g, I, d...) и УС+3 — запись на диск: имя
; — окном, счёт КБ — в строке состояния (fsave). Принятое копится на
; квазидиске и уходит в файл по 30 КБ: на время записи машина — ОС
; (givedark), экран тёмный. GOPHER.INI на текущем диске (нет — на A:, если ОС к нему
; уже обращалась):
;   gopher.floodgap.com Floodgap       адрес и название — закладка; первая —
;   gopher.quux.org/1/ Quux            домашняя страница
;   CHARSET KOI8                       8 бит не в UTF-8: 1251 (так и без
;                                      строки), KOI8 или 866
;
; Сборка: npm run gopher (asm80, I8080) -> sw/GOPHER.COM. Проверка —
; tools/test_gopher.py: эмулятор 8080, модем и Gopher-сервер в одном процессе.

BDOS    equ 5
TAIL    equ 80h
        .include vector.inc

EXITKEY equ 11h                 ; УС+Q (по месту клавиши: на РУС это Я)
HUPKEY  equ 0FFh                ; УС+\ и УС+R — обычные коды
XMKEY   equ 0FFh
KDHIST  equ 32                  ; КБ под документ (третий кусок kd.inc: kdhp, kdha)
KDNEED  equ 75                  ; КБ квазидисков C: и D: (kd.inc): копия ОС, экран под окнами, документ
DIRBUF  equ 8000h               ; каталог квазидиска с суммами — при ОС, 8000h-93FFh ничьи
fbuf    equ 8000h               ; записи файла — тоже при ОС
lb      equ 8080h               ; строка GOPHER.INI — при ОС
FIXROWS equ 1                   ; под документом — строка состояния
TOPGAP  equ 0                   ; запасные 6 строк растра — под строкой 24 (text.inc)
SROWS   equ 24                  ; строк документа на экране
ROWMAX  equ 700                 ; строк экрана в документе: 32 КБ кончаются раньше, кроме меню из коротких строк
HOSTMAX equ 48                  ; хост с нулём
SELMAX  equ 160                 ; строка выбора без нуля
NHIST   equ 5                   ; глубина «назад» (было 6: память под blit.inc)
NBOOK   equ 10                  ; закладок
BMSZ    equ 105                 ; закладка: адрес (до 63) с нулём, название (до 40) с нулём
BATCH   equ 200                 ; байтов модема за круг
A_TEXT  equ 02h                 ; серый на чёрном
A_LINK  equ 03h                 ; белый
A_TAG   equ 01h                 ; бирюзовый
A_SEL   equ 07h                 ; белый на бирюзовом: выбранный пункт
A_BAR   equ 07h

; Адрес (nxt, cur, записи истории): тип, порт, хост, строка выбора.
L_TYPE  equ 0
L_PORT  equ 1
L_HOST  equ 3
L_SEL   equ 3+HOSTMAX
LOCSZ   equ 3+HOSTMAX+SELMAX+1
HENT    equ LOCSZ+4             ; запись истории: адрес, vtop, sel

        .org 100h

        jmp start
        ds 200h-$               ; шрифт — с начала страницы (страница на строку)
        .include font6x10.inc

fatal:  call puts
        lhld oldsp
        sphl
        ret

        .include modem.inc
        .include kd.inc
        .include os.inc

; Выход (УС+Q, меню): соединение — сперва закрыть; в ОС — когда модем снова
; в командах.
qstep:  lda gst
        ora a
        jz leave
        cpi 1
        jnz abort
        mvi a,1                 ; набор: дождаться ответа модема
        sta gabort
        ret
leave:  call mexit
        call giveback
        lxi h,m_bye
        call puts
        jmp 0                   ; тёплый старт: ОС поднимет CCP сама

        .include machine.inc

; ---------------------------------------------------------------- цикл
mainlp: call keys
        lda quit
        ora a
        cnz qstep
        call dokeys
        call mdoc               ; мышь: указатель, щелчки, колесо
        lda uireq               ; окна — когда очередь клавиш разобрана
        ora a
        cnz uirun
        call gstep
        lda gst
        cpi 3
        cz hstep
        lda gst                 ; модем свободен, а запрос ждёт — в ход
        ora a
        jnz ml1
        lda preq
        ora a
        cnz gorun
ml1:    call render
        lda bardirty
        ora a
        cnz drawbar
        jmp mainlp

; ---------------------------------------------------------------- переходы
; Запрос адреса nxt: gonew — новый (текущий — в историю), goback — из
; истории, goload — обновить; gosave — в файл. Модем занят — сперва
; прервать, запрос ждёт в preq.
gonew:  xra a
        sta navm
        lxi h,0FFFFh
        shld rtop
        lda nxt+L_TYPE          ; поиск без запроса — сперва запрос
        cpi '7'
        jnz gofetch
        lxi h,nxt+L_SEL
gn1:    mov a,m
        ora a
        jz gn2
        cpi 9
        jz gofetch
        inx h
        jmp gn1
gn2:    lxi h,v_tsrch
        lxi d,mbuf
        call scat
        jmp askq
gofetch:
        mvi a,1
gox:    sta preq
        xra a
        sta smsg
        sta smsg+1
        mvi a,1
        sta bardirty
        lda gst
        ora a
        jnz abort
gorun:  lda preq
        mov b,a
        xra a
        sta preq
        mov a,b
        cpi 2
        jz fsave
        cpi 1
        rnz
        jmp fetch
gosave: mvi a,2
        jmp gox

ghome:  lda nbm               ; домой: первая закладка или Floodgap
        ora a
        jz gh1
        xra a
        call bmurl
        call uparse
        jnc gonew
gh1:    lxi h,s_home
        call uparse
        jmp gonew

; Назад: последний адрес истории — с его положением на экране.
goback: lda hcnt
        ora a
        jz gb9
        dcr a
        call hslot
        lxi d,nxt
        lxi b,LOCSZ
        call copyw              ; HL — за адресом: vtop, sel
        mov e,m
        inx h
        mov d,m
        inx h
        xchg
        shld rtop
        xchg
        mov e,m
        inx h
        mov d,m
        xchg
        shld rsel
        mvi a,1
        sta navm
        jmp gofetch
gb9:    lxi h,v_sstart
        jmp setmsg

; Обновить: тот же адрес, то же место.
goload: lda hascur
        ora a
        rz
        lxi h,cur
        lxi d,nxt
        lxi b,LOCSZ
        call copyw
        lhld vtop
        shld rtop
        lhld sel
        shld rsel
        mvi a,2
        sta navm
        jmp gofetch

; Запись истории A -> HL.
hslot:  lxi h,hist
        lxi d,HENT
hs1:    ora a
        rz
        dad d
        dcr a
        jmp hs1

; cur с положением — в историю; полна — старейшую прочь.
hpush:  lda hcnt
        cpi NHIST
        jc hp1
        lxi h,hist+HENT
        lxi d,hist
        lxi b,HENT*(NHIST-1)
        call copyw
        lda hcnt
        dcr a
        sta hcnt
hp1:    call hslot
        xchg
        lxi h,cur
        lxi b,LOCSZ
        call copyw
        xchg
        lda vtop
        mov m,a
        inx h
        lda vtop+1
        mov m,a
        inx h
        lda sel
        mov m,a
        inx h
        lda sel+1
        mov m,a
        lda hcnt
        inr a
        sta hcnt
        ret

; Сообщение HL — в строку состояния (до любой клавиши).
setmsg: shld smsg
        mvi a,1
        sta bardirty
        ret

; ---------------------------------------------------------------- модем
; Набор nxt.
fetch:  xra a
        sta gabort
        sta mlen
        lxi h,s_atdt
        call txs
        call txhp
        mvi a,13
        call tx
        mvi a,1
        sta gst
        sta bardirty
        ret
; Хост:порт nxt — модему.
txhp:   lxi h,nxt+L_HOST
        call txs
        mvi a,':'
        call tx
        lhld nxt+L_PORT
        lxi d,ubuf
        call udec
        xra a
        stax d
        lxi h,ubuf
        jmp txs

; Байты модема — по состоянию: 1 — ответ на набор, 2 — документ; в 0 и 3
; — прочь. Байтов нет, а документ кончился (NO CARRIER и тишина) — готово.
gstep:  mvi a,BATCH
        sta bcnt
gs1:    in PLSR
        rrc
        jnc gs9
        in PDATA
        mov c,a
        lda frames
        sta lastb
        lda gst
        cpi 1
        jnz gs2
        call mbyte
        jmp gs3
gs2:    cpi 2
        cz dbyte
gs3:    lda bcnt
        dcr a
        sta bcnt
        jnz gs1
        ret
gs9:    lda gst
        cpi 2
        rnz
        call ctage
        lda nocar
        ora a
        rz
        lda lastb
        mov b,a
        lda frames
        sub b
        cpi 40
        rc
        xra a
        sta gst
        jmp dfinish

; Ответ модема на набор: слова между CR LF (эхо команды — тоже слово).
mbyte:  mov a,c
        cpi 13
        jz mb1
        cpi 10
        jz mb1
        cpi 20h
        rc
        lda mlen
        cpi 31
        rnc
        mov e,a
        mvi d,0
        lxi h,mline
        dad d
        mov m,c
        inr a
        sta mlen
        ret
mb1:    call mword
        ora a
        rz
        dcr a
        jz mbconn
        xra a                   ; не соединились
        sta gst
        sta gabort
        lxi h,v_sfail
        lxi d,smbuf
        call scat
        mvi a,' '
        stax d
        inx d
        lxi h,mline
        call scat
        lxi h,smbuf
        jmp setmsg
mbconn: lda frames
        sta ct
        lda gabort
        ora a
        jz mbc0
        xra a                   ; прервали, пока набирали: трубку
        sta gabort
        mvi a,2
        sta gst
        jmp abort
mbc0:   lxi h,nxt+L_SEL         ; строка выбора
        call txs
        mvi a,13
        call tx
        mvi a,10
        call tx
        lda hascur              ; история: новый — прежний в неё, назад — из неё
        ora a
        jz mbc2
        lda navm
        ora a
        jnz mbc1
        call hpush
        jmp mbc2
mbc1:   cpi 1
        jnz mbc2
        lda hcnt
        dcr a
        sta hcnt
mbc2:   lxi h,nxt
        lxi d,cur
        lxi b,LOCSZ
        call copyw
        mvi a,1
        sta hascur
        lhld rtop
        shld ptop
        lhld rsel
        shld psel
        lxi h,0FFFFh
        shld rtop
        call dinit
        mvi a,2
        sta gst
        sta bardirty
        ret

; Слово mline (mlen знаков) -> A: 0 — не ответ, 1 — CONNECT, 2 — отказ
; (NO ..., ERROR, BUSY). mlen — в ноль.
mword:  lda mlen
        ora a
        rz
        mov e,a
        mvi d,0
        lxi h,mline
        dad d
        mvi m,0
        xra a
        sta mlen
        lxi h,mline
        lxi d,s_conn
        call prefi
        mvi a,1
        rz
        lxi h,mline
        lxi d,s_no
        call prefi
        mvi a,2
        rz
        lxi h,mline
        lxi d,s_err
        call prefi
        mvi a,2
        rz
        lxi h,mline
        lxi d,s_busy
        call prefi
        mvi a,2
        rz
        xra a
        ret

; Прервать: в наборе — дождаться ответа (gabort), в соединении — трубка.
abort:  lda gst
        cpi 1
        jz ab1
        cpi 2
        rnz
        mvi a,3
        sta gst
        sta bardirty
        xra a
        sta hst
        ret
ab1:    mvi a,1
        sta gabort
        ret
; Трубка по шагам: +++ — через 2,2 секунды после строки выбора (модем
; отдаёт её серверу через секунду после CONNECT, и с этого мига ждёт
; секунду тишины), секунда, ATH, ещё полсекунды на ответы (они — прочь).
hstep:  call ctage
        cpi 110
        rc
        lda hst
        ora a
        jz hs_p
        dcr a
        jz hs_h
        xra a
        sta gst
        sta hst
        jmp dfinish
hs_p:   lxi h,s_plus
        call txs
        mvi a,1
        sta hst
        lda frames              ; ATH — через секунду (110 - 55 кадров)
        sui 55
        sta ct
        ret
hs_h:   lxi h,s_ath
        call txs
        mvi a,2
        sta hst
        lda frames              ; ответы — полсекунды
        sui 110-30
        sta ct
        ret
; Кадров с ct (не больше 200: так счётчик кадров не обернётся) -> A.
ctage:  lda ct
        mov b,a
        lda frames
        sub b
        cpi 200
        rc
        lda frames
        sui 200
        sta ct
        mvi a,200
        ret

; ---------------------------------------------------------------- документ
; Новый документ: пусто, меню — по типу.
dinit:  lxi h,0
        shld lc_i
        shld lc_n
        shld numacc
        shld nrows
        shld dlen
        shld sblk
        shld vtop
        xra a
        sta sdirty
        sta llen
        sta lskip
        sta nocar
        sta gotdot
        sta trunc
        sta pempty
        inr a                   ; LF после CONNECT — ещё ответ модема
        sta skiplf
        lda cur+L_TYPE
        cpi '1'
        jz di1
        cpi '7'
        jz di1
        xra a
        jmp di2
di1:    mvi a,1
di2:    sta dmode
        lxi h,0FFFFh
        shld sel
        mvi a,1
        sta pgdirty
        ret

; Байт документа C: строки по LF, CR — мимо. Строка длиннее 255: в меню
; хвост — прочь (пункт так и останется), в тексте — кусками.
dbyte:  lda skiplf
        ora a
        jz db0
        xra a
        sta skiplf
        mov a,c
        cpi 10
        rz
db0:    mov a,c
        cpi 10
        jz dline
        cpi 13
        rz
        lda lskip
        ora a
        rnz
        lda llen
        cpi 255
        jc db2
        lda dmode
        ora a
        jz db1
        mvi a,1
        sta lskip
        ret
db1:    push b
        call dline
        pop b
        lda llen
db2:    mov e,a
        mvi d,0
        lxi h,lbuf
        dad d
        mov m,c
        inr a
        sta llen
        ret

; Строка lbuf (llen) кончилась. «NO CARRIER» — модем: ждать тишины; «.» —
; конец документа; пустые — копятся и ложатся перед следующей непустой (в
; конце — прочь: там и пустая строка модема).
dline:  xra a
        sta lskip
        sta nocar
        lda llen
        mov c,a
        xra a
        sta llen
        mov a,c
        cpi 10
        jnz dl1
        push b
        lxi h,lbuf
        lxi d,s_nocar
        mvi b,10
        call memeq
        pop b
        jnz dl1
        mvi a,1
        sta nocar
        ret
dl1:    lda gotdot
        ora a
        rnz
        lda trunc
        ora a
        rnz
        mov a,c
        ora a
        jz dlempty
        cpi 1
        jnz dl2
        lda lbuf
        cpi '.'
        jnz dl2
        mvi a,1
        sta gotdot
        ret
dlempty:
        lda pempty
        inr a
        rz
        sta pempty
        ret
dl2:    push b
dl3:    lda pempty
        ora a
        jz dl4
        dcr a
        sta pempty
        mvi c,0
        call commit
        lda trunc
        ora a
        jz dl3
dl4:    pop b
        lda trunc
        ora a
        rnz
; Строку lbuf, C байт, — в документ: строки экрана (ridx), байты с LF.
commit: mov a,c
        sta clen
        lhld dlen               ; место: dlen + C + 1 <= 32 КБ
        shld lstart
        mov e,c
        mvi d,0
        dad d
        inx h
        mov a,h
        cpi 80h
        jc cmt1
        jnz cmfull
        mov a,l
        ora a
        jnz cmfull
cmt1:    lda dmode
        ora a
        jz cm_text
        call islink             ; меню: одна строка, разряд 15 — пункт
        lhld lstart
        ora h
        mov h,a
        call addrow
        jc cmfull
        jmp cm_bytes
cm_text:
        lxi h,lbuf
        lda clen
        mov c,a
        call rscan
        call wrap
        jc cmfull
cm_bytes:
        lxi h,lbuf
        lda clen
        mov c,a
cmt2:    mov a,c
        ora a
        jz cm3
        mov a,m
        push h
        push b
        call dput
        pop b
        pop h
        inx h
        dcr c
        jmp cmt2
cm3:    mvi a,10
        jmp dput
cmfull: mvi a,1                 ; места нет: что есть — оставить, соединение — прочь
        sta trunc
        jmp abort

; Строка lbuf (clen) меню открывается? A — 80h да, 0 нет: не «i» и не «3»,
; и есть ТАБ.
islink: lda clen
        ora a
        rz
        mov c,a
        lda lbuf
        cpi 'i'
        jz il0
        cpi '3'
        jz il0
        lxi h,lbuf
il1:    mov a,m
        cpi 9
        mvi a,80h
        rz
        inx h
        dcr c
        jnz il1
il0:    xra a
        ret

; Перенос строки текста lbuf (clen, rutf) на 80 колонок, по пробелу, если он
; есть в строке экрана. Ширина знака — как у rdec. CY — строк больше нет места.
wrap:   xra a
        sta wp
        sta wcol
        sta wlsp
        sta wrs
        call wemit
        rc
wrp1:    lda clen
        mov b,a
        lda wp
        cmp b
        rnc                     ; CY = 0
        call cwid               ; B — байт, C — колонок, D — пробел
        lda wcol
        add c
        cpi 81
        jnc wrp3
        sta wcol
        lda wp
        add b
        sta wp
        mov a,d
        ora a
        jz wrp1
        lda wp
        sta wlsp
        jmp wrp1
wrp3:    lda wlsp                ; не влезло: по пробелу, если он в этой строке
        mov b,a
        lda wrs
        cmp b
        jnc wrp4
        mov a,b
        jmp wrp5
wrp4:    lda wp
wrp5:    sta wrs
        sta wp
        xra a
        sta wcol
        sta wlsp
        call wemit
        rc
        jmp wrp1
; Строка экрана с wrs: lstart + wrs, разряд 15 — UTF-8.
wemit:  lda wrs
        mov e,a
        mvi d,0
        lhld lstart
        dad d
        lda rutf
        ora a
        jz we1
        mvi a,80h
we1:    ora h
        mov h,a
        jmp addrow

; Знак lbuf[wp]: B — байт в нём, C — колонок, D — 1, если пробел.
cwid:   lda wp
        mov e,a
        mvi d,0
        lxi h,lbuf
        dad d
        mvi b,1
        mvi d,0
        mov a,m
        cpi 9
        jz cw_tab
        cpi ' '
        jz cw_sp
        jc cw_0
        cpi 80h
        jc cw_1
        lda rutf
        ora a
        jz cw_1
        mov a,m
        cpi 0C0h
        jc cw_1
        mvi b,2
        cpi 0E0h
        jc cw_n
        mvi b,3
        cpi 0F0h
        jc cw_n
        mvi b,4
cw_n:   lda clen                ; не дальше конца строки
        sub e
        cmp b
        jnc cw_1
        mov b,a
cw_1:   mvi c,1
        ret
cw_0:   mvi c,0
        ret
cw_sp:  mvi d,1                 ; пробел за 80-й колонкой — без места
        lda wcol
        cpi 80
        mvi c,1
        rc
        mvi c,0
        ret
cw_tab: lda wcol
        ani 7
        mov c,a
        mvi a,8
        sub c
        mov c,a
        ret

; Строку экрана HL (начало | разряд 15) — в ridx. Видна — дорисовать; в
; меню первый пункт на экране — выбрать. CY — места нет.
addrow: xchg
        lhld nrows
        push d
        lxi d,ROWMAX
        call cmphd              ; nrows < ROWMAX — место есть
        pop d
        cmc
        rc
        push h
        dad h
        lxi b,ridx
        dad b
        mov m,e
        inx h
        mov m,d
        pop h
        push h
        inx h
        shld nrows
        pop h
        push d
        push h
        call mark
        pop h
        pop d
        lda dmode
        ora a
        rz
        mov a,d
        ani 80h
        rz
        lda sel+1
        inr a
        rnz                     ; уже выбран
        push h
        call vis
        pop h
        jnc ar9                 ; не на экране
        shld sel
ar9:    ora a                   ; CY = 0
        ret

; Байт A — в конец документа (sbuf — блок sblk, 512 байт; полон — на
; квазидиск).
dput:   mov c,a
        lhld dlen
        mov a,h
        ani 1
        mov d,a
        mov e,l
        lxi h,sbuf
        dad d
        mov m,c
        lhld dlen
        inx h
        shld dlen
        mvi a,1
        sta sdirty
        mov a,l
        ora a
        rnz
        mov a,h
        ani 1
        rnz
        call sflush
        lhld sblk
        lxi d,200h
        dad d
        shld sblk
        mvi a,1                 ; ещё полкило — в строку состояния
        sta bardirty
        ret
; sbuf -> квазидиск, если менялся.
sflush: lda sdirty
        ora a
        rz
        xra a
        sta sdirty
        lda kdhp
        sta kdbank
        lhld kdha
        xchg
        lhld sblk
        dad d
        xchg
        lxi h,sbuf
        di
        call kdp5
        ei
        ret

; Конец документа (NO CARRIER или трубка): положение из истории, отметка
; «обрезано».
dfinish:
        call sflush
        mvi a,1
        sta bardirty
        lda trunc
        ora a
        jz df1
        lxi h,v_strunc
        call setmsg
df1:    lhld ptop
        mov a,h
        ana l
        inr a
        rz
        push h
        lxi h,0FFFFh
        shld ptop
        lhld psel               ; пункт — если он ещё есть
        xchg
        lhld nrows
        call cmphd
        jc df2
        jz df2
        xchg
        shld sel
df2:    pop h
        jmp vset

; ---------------------------------------------------------------- строки экрана
; Строка документа HL -> rb (rbn байт, не больше 256), rflag — разряд 15.
rget:   shld rgi
        call sflush
        lhld rgi
        dad h
        lxi d,ridx
        dad d
        mov e,m
        inx h
        mov d,m
        inx h
        mov a,d
        ani 80h
        sta rflag
        mov a,d
        ani 7Fh
        mov d,a
        push d                  ; начало
        push h
        lhld rgi
        inx h
        xchg
        lhld nrows
        call cmphd              ; i+1 < nrows — конец: начало следующей
        pop h
        jz rg1
        jc rg1
        mov a,m
        inx h
        mov h,m
        mov l,a
        mov a,h
        ani 7Fh
        mov h,a
        jmp rg2
rg1:    lhld dlen
rg2:    pop d
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a
        mov a,h
        ora a
        jz rg3
        lxi h,256
rg3:    shld rbn
        mov b,h
        mov c,l
        lhld kdha
        dad d
        xchg
        lda kdhp
        sta kdbank
        lxi h,rb
        mov a,b
        ora c
        rz
        di
        call kdget
        ei
        ret

; Строка экрана A (0..23) — нарисовать.
drow:   sta drr
        mov e,a
        mvi d,0
        lhld vtop
        dad d
        shld dri
        xchg
        lhld nrows
        call cmphd              ; nrows <= i — пусто
        jz dr0
        jc dr0
        lhld dri
        call rget
        lxi h,rowt
        mvi b,80
        mvi a,' '
        call fillb
        lda dmode
        ora a
        jnz drmenu
        lda rflag               ; текст
        sta rutf
        xra a
        sta dtab
        call rbcnt
        lxi h,rb
        lxi d,rowt
        mvi b,80
        call rdec
        mvi a,A_TEXT
        mvi b,0
        mvi c,80
        jmp sgo
dr0:    lda drr
        jmp vzero

drmenu: call rbcnt              ; кодировка — по самой строке
        lxi h,rb
        call rscan
        lhld rbn                ; пусто — как «i»
        mov a,h
        ora l
        mvi a,'i'
        jz drm1
        lda rb
drm1:   call tagof              ; HL — метка в 3 знака
        lxi d,rowt+4
        mvi b,3
        call copyb
        lda rflag               ; пункт — его номер, справа в колонках 0..2
        ora a
        jz drm1b
        lhld dri
        call lnum
        lxi d,ubuf
        call udec
        lxi h,ubuf              ; цифр: E - младший ubuf
        mov a,e
        sub l
        mov c,a
        mvi a,3
        sub c
        mov e,a
        mvi d,0
        lxi h,rowt
        dad d
        xchg
        lxi h,ubuf
        mov b,c
        call copyb
drm1b:  call rbcnt
        mov a,c
        ora a
        jz drm2
        dcr c
        lxi h,rb+1
        lxi d,rowt+8
        mvi b,72
        mvi a,1
        sta dtab
        call rdec
drm2:   lhld dri                ; выбран — целиком подсветкой
        xchg
        lhld sel
        call cmphd
        jnz drm3
        mvi a,A_SEL
        mvi b,0
        mvi c,80
        jmp sgo
drm3:   mvi a,A_TAG
        mvi b,0
        mvi c,8
        call sgo
        lda rflag
        ora a
        mvi a,A_TEXT
        jz drm4
        mvi a,A_LINK
drm4:   mvi b,8
        mvi c,72
; rowt с колонки B, C знаков, цвет A — в строку drr.
sgo:    sta dat
        mov a,b
        sta dc
        mov e,b
        mvi d,0
        lxi h,rowt
        dad d
        mov a,c
        sta dn
        sta sg_n
        lda drr
        sta dr
        jmp seg

; C — rbn, не больше 255.
rbcnt:  lda rbn+1
        ora a
        lda rbn
        mov c,a
        rz
        mvi c,255
        ret

; Метка пункта по типу A -> HL (3 знака).
tagof:  lxi h,tags
tg1:    mov b,a
        mov a,m
        ora a
        jz tg2
        cmp b
        inx h
        rz
        inx h
        inx h
        inx h
        mov a,b
        jmp tg1
tg2:    mov a,b                 ; незнакомый: сам тип
        sta tagx
        lxi h,tagx
        ret
tags:   db "0TXT","1DIR","7ASK","hWWW","8TEL","TTEL","9BIN","5BIN","sSND"
        db "gIMG","IIMG","pIMG",":IMG","dDOC","PDOC",";MOV","<SND","3ERR"
        db "i   ","+   ",0

; Все строки, что помечены, — нарисовать; пришла клавиша — сначала она.
render: lda pgdirty
        ora a
        jz rn0
        xra a
        sta pgdirty
        lxi h,rdirty
        mvi b,SROWS
        mvi a,1
        call fillb
        mvi a,1
        sta bardirty
rn0:    mvi c,0
rn1:    mov a,c
        cpi SROWS
        rnc
        mov e,a
        mvi d,0
        lxi h,rdirty
        dad d
        mov a,m
        ora a
        jz rn2
        mvi m,0
        push b
        call mhide              ; указатель — обращение: рисовать поверх нельзя
        pop b
        push b
        mov a,c
        call drow
        call keys
        call mnew
        pop b
        rnz                     ; нажали кнопку мыши — сначала она
        lda keyn
        ora a
        rnz
        lda uireq
        ora a
        rnz
        lda quit
        ora a
        rnz
rn2:    inr c
        jmp rn1

; Строка документа HL на экране? CY — да, A — строка экрана.
vis:    xchg
        lhld vtop
        mov a,e
        sub l
        mov l,a
        mov a,d
        sbb h
        mov h,a
        jc vis9
        ora a
        jnz vis9
        mov a,l
        cpi SROWS
        ret
vis9:   ora a                   ; CY = 0
        ret
; Строку документа HL — дорисовать, если видна.
mark:   mov a,h
        ana l
        inr a
        rz                      ; FFFFh — нет строки
        call vis
        rnc
        mov e,a
        mvi d,0
        lxi h,rdirty
        dad d
        mvi m,1
        ret

; ---------------------------------------------------------------- листание
; На строку вниз (вид — к концу). CY — некуда.
vdown:  lhld vtop
        lxi d,SROWS
        dad d
        xchg
        lhld nrows
        call cmphd              ; nrows <= vtop + 24 — некуда
        jz vd9
        jc vd9
        call mhide
        lhld vtop
        inx h
        shld vtop
        mvi b,0
        mvi c,SROWS-1
        call sup
        lxi h,rdirty+1
        lxi d,rdirty
        mvi b,SROWS-1
        call copyb
        mvi a,1
        sta rdirty+SROWS-1
        sta bardirty
        ora a
        ret
vd9:    stc
        ret
; На строку вверх. CY — некуда.
vup:    lhld vtop
        mov a,h
        ora l
        stc
        rz
        dcx h
        shld vtop
        call mhide
        mvi b,0
        mvi c,SROWS-1
        call sdn
        lxi h,rdirty+SROWS-2
        lxi d,rdirty+SROWS-1
        mvi b,SROWS-1
vu1:    mov a,m
        stax d
        dcx h
        dcx d
        dcr b
        jnz vu1
        mvi a,1
        sta rdirty
        sta bardirty
        ora a
        ret

; Наибольший vtop: nrows - 24, не меньше 0.
vmax:   lhld nrows
        lxi d,-SROWS
        dad d
        rc
        lxi h,0
        ret
; vtop = HL, не дальше vmax; выбор — на экран.
vset:   push h
        call vmax
        pop d
        call cmphd              ; vmax < HL - vmax
        jc vst1
        xchg
vst1:    shld vtop
        mvi a,1
        sta pgdirty
; Выбранный пункт не на экране — первый пункт экрана (или никакого).
selfix: lda dmode
        ora a
        rz
        lhld sel
        call vis
        rc
        lxi h,0FFFFh
        shld sel
        lhld vtop
        call nextl
        rc
        push h
        call vis
        pop h
        rnc
        shld sel
        ret

; Пункт меню с HL и дальше -> HL. CY — нет.
nextl:  xchg
        lhld nrows
        call cmphd
        xchg
        jz nl9
        jc nl9
        push h
        call islnk
        pop h
        rnz
        inx h
        jmp nextl
nl9:    stc
        ret
; Пункт с HL и раньше -> HL. CY — нет.
prevl:  mov a,h
        ana l
        inr a
        stc
        rz
        push h                  ; за концом — мимо
        xchg
        lhld nrows
        call cmphd
        pop h
        jz pl2
        jc pl2
        push h
        call islnk
        pop h
        rnz
pl2:    dcx h
        jmp prevl
; Строка HL — пункт? NZ — да.
islnk:  dad h
        lxi d,ridx+1
        dad d
        mov a,m
        ani 80h
        ret

; Номер пункта в строке HL: пунктов до неё + 1. Начала строк только
; прибавляются, так что счёт с прошлого раза (lc_i, lc_n) годен, пока
; спрашивают дальше.
lnum:   shld ln_t
        xchg
        lhld lc_i
        call cmphd
        jc ln0
        jz ln0
        lxi h,0
        shld lc_i
        shld lc_n
ln0:    lhld lc_i
        xchg
        lhld ln_t
        mov a,l
        sub e
        mov c,a
        mov a,h
        sbb d
        mov b,a                 ; BC — сколько строк досчитать
        xchg
        dad h
        lxi d,ridx+1
        dad d
        xchg
        lhld lc_n
        xchg
ln1:    mov a,b
        ora c
        jz ln2
        mov a,m
        ani 80h
        jz ln1a
        inx d
ln1a:   inx h
        inx h
        dcx b
        jmp ln1
ln2:    xchg
        shld lc_n
        lhld ln_t
        shld lc_i
        lhld lc_n
        inx h
        ret
; Пункт номер HL (с 1) -> HL — его строка. CY — нет такого.
nthl:   xchg
        lxi h,0
nt1:    push d
        call nextl
        pop d
        rc
        dcx d
        mov a,d
        ora e
        rz
        inx h
        jmp nt1

; Выбрать пункт HL: прежний и новый — дорисовать.
setsel: push h
        lhld sel
        call mark
        pop h
        shld sel
        jmp mark

; ---------------------------------------------------------------- мышь
; Мышь поверх документа: сдвинули — указатель (обращённая ячейка, как в
; окнах); левая — открыть пункт под указателем, «<» в строке состояния —
; назад; средняя — назад; правая — меню; колесо — листать по 3 строки.
mdoc:   lda w_mouse
        ora a
        rz
        call mpoll
        lxi h,m_lr
        lda m_r
        cmp m
        jnz mdc1
        inx h
        lda m_c
        cmp m
        jz mdc2
mdc1:   lda m_r
        sta m_lr
        lda m_c
        sta m_lc
        call mhide
        mvi a,1
        sta m_on
mdc2:   lda m_on                ; показать, если стёрт (рисовали поверх)
        ora a
        jz mdc3
        lda m_vis
        ora a
        jnz mdc3
        lda m_r
        sta m_pr
        lda m_c
        sta m_pc
        call mxor
        mvi a,1
        sta m_vis
mdc3:   mvi a,3                 ; колесо: от себя — вверх
        out MPORT
        in MPORT
        ora a
        cnz mwheel
        mvi a,8                 ; новые нажатия: 0 левая, 1 правая, 2 средняя
        out MPORT
        in MPORT
        ani 7
        mov b,a
        lda m_bold
        cma
        ana b
        mov c,a
        mov a,b
        sta m_bold
        mov a,c
        rrc
        jc mleft
        rrc
        jc mdc4
        rrc
        rnc
        jmp goback
mdc4:   mvi a,5
        sta uireq
        ret
; Новое нажатие кнопки мыши? NZ — да (не съедено: его возьмёт mdoc).
mnew:   lda w_mouse
        ora a
        rz
        mvi a,8
        out MPORT
        in MPORT
        ani 7
        mov b,a
        lda m_bold
        cma
        ana b
        ret
; Левая: строка состояния, колонки 0-1 — назад; пункт меню — открыть.
mleft:  lda m_r
        cpi SROWS
        jc ml2
        lda m_c
        cpi 2
        rnc
        jmp goback
ml2:    lda dmode
        ora a
        rz
        lda m_r                 ; строка документа: vtop + m_r
        mov e,a
        mvi d,0
        lhld vtop
        dad d
        push h
        xchg
        lhld nrows
        call cmphd
        pop h
        rc
        rz
        push h
        call islnk
        pop h
        rz
        call setsel
        jmp k_open
; Колесо: A — щелчков (со знаком), по 3 строки, не больше 9 за раз.
mwheel: mov b,a
        ora a
        mvi c,0                 ; C = 0 — вверх
        jp mw1
        cma
        inr a
        mov b,a
        mvi c,1
mw1:    mov a,b
        cpi 4
        jc mw2
        mvi b,3
mw2:    mov a,b                 ; строк: 3 на щелчок
        add a
        add b
        mov b,a
mw3:    push b
        mov a,c
        ora a
        jz mw4
        call vdown
        jmp mw5
mw4:    call vup
mw5:    pop b
        dcr b
        jnz mw3
        lhld sel                ; выбранный ушёл с экрана — нет выбора
        call vis
        rc
        lxi h,0FFFFh
        shld sel
        ret

; ---------------------------------------------------------------- клавиши
; По одной: клавиша может открыть окно, а окно оставляет в очереди то, что
; нажали после него.
dokeys: lda keyn
        ora a
        rz
        lda keyq
        push psw
        lxi h,keyq+1
        lxi d,keyq
        mvi b,15
        call copyb
        lda keyn
        dcr a
        sta keyn
        pop psw
        call key1
        jmp dokeys

key1:   mov c,a
        lda fnp                 ; FFh n — F2..F5: мимо
        ora a
        jz k1a
        xra a
        sta fnp
        ret
k1a:    lhld smsg               ; сообщение — до клавиши
        mov a,h
        ora l
        jz k1b
        lxi h,0
        shld smsg
        mvi a,1
        sta bardirty
k1b:    mov a,c                 ; цифры — пункт по номеру
        cpi '0'
        jc k1c
        cpi '9'+1
        jc k_dig
k1c:    lhld numacc             ; прочее — номер забыть
        mov a,h
        ora l
        jz k1d
        lxi h,0
        shld numacc
        mvi a,1
        sta bardirty
k1d:    mov a,c
        cpi 0FFh
        jz k_fn
        cpi 0F9h
        jz k_dn
        cpi 0F8h
        jz k_up
        cpi 0FAh
        jz k_pgdn
        cpi 0FBh
        jz k_pgup
        cpi 0FCh
        jz k_home
        cpi 0FDh
        jz k_end
        cpi 13
        jz k_open
        cpi 8
        jz goback
        cpi 7Fh
        jz goback
        cpi 1Bh
        jz k_esc
        ret
k_fn:   mvi a,1
        sta fnp
        ret
; Цифра C: номер = номер * 10 + цифра, такого пункта нет — сама цифра.
k_dig:  lda dmode
        ora a
        rz
        mov a,c
        sui '0'
        mov c,a
        lhld numacc
        mov d,h
        mov e,l
        dad h
        dad h
        dad d
        dad h
        mov e,c
        mvi d,0
        dad d
        push b
        call kdtry
        pop b
        rnc
        mov l,c
        mvi h,0
        call kdtry
        rnc
        lxi h,0
        shld numacc
        ret
; Пункт номер HL — выбрать и показать. CY — нет такого.
kdtry:  mov a,h
        ora l
        stc
        rz
        push h
        call nthl
        pop d
        rc
        xchg
        shld numacc
        xchg
        push h
        call vis
        pop h
        jnc kt1
        call setsel
        jmp kt2
kt1:    shld sel                ; не на экране — экран с него
        call vset
kt2:    mvi a,1
        sta bardirty
        ora a
        ret
; АР2: грузится — прервать, иначе — назад.
k_esc:  lda gst
        ora a
        jz goback
k_stop: xra a
        sta preq
        jmp abort

k_dn:   lda dmode
        ora a
        jz vdown
        lhld sel                ; от выбранного, если он на экране, иначе — от верха
        call vis
        jc kd_1
        lhld vtop
        jmp kd_2
kd_1:   lhld sel
        inx h
kd_2:   call nextl
        mvi a,0
        jc kd_3
        shld mtmp
        call vis
        jnc kd_3a
        lhld mtmp
        jmp setsel
kd_3a:  mvi a,1
kd_3:   sta mfound              ; пункт ниже экрана (или нет) — строку вниз
        call vdown
        rc
        lda mfound
        ora a
        jz kd_4
        lhld mtmp
        call vis
        jnc kd_4
        lhld mtmp
        jmp setsel
kd_4:   lhld sel                ; выбранный ушёл с экрана — нет выбора
        call vis
        rc
        lxi h,0FFFFh
        shld sel
        ret

k_up:   lda dmode
        ora a
        jz vup
        lhld sel
        call vis
        jc ku_1
        lhld vtop               ; от низа экрана
        lxi d,SROWS-1
        dad d
        jmp ku_2
ku_1:   lhld sel
        dcx h
ku_2:   call prevl
        mvi a,0
        jc ku_3
        shld mtmp
        call vis
        jnc ku_3a
        lhld mtmp
        jmp setsel
ku_3a:  mvi a,1
ku_3:   sta mfound
        call vup
        rc
        lda mfound
        ora a
        jz kd_4
        lhld mtmp
        call vis
        jnc kd_4
        lhld mtmp
        jmp setsel

k_pgdn: lhld vtop
        lxi d,SROWS-1
        dad d
        jmp vset
k_pgup: lhld vtop
        lxi d,-(SROWS-1)
        dad d
        jc vset
        lxi h,0
        jmp vset
k_home: lxi h,0
        jmp vset
k_end:  lxi h,0FFFFh
        jmp vset

; ВК: открыть выбранный пункт.
k_open: lda dmode
        ora a
        rz
        lhld sel
        mov a,h
        ana l
        inr a
        rz
        lhld sel
        call rget
        call split
        lda rb
        cpi 'i'
        rz
        cpi '3'
        rz
        call itnxt              ; адрес пункта — в nxt
        jc ko_bad
        lda rb
        cpi 'h'
        jz ko_h
        cpi '8'
        jz ko_tel
        cpi 'T'
        jz ko_tel
        cpi '7'
        jz ko_ask
        cpi '1'
        jz gonew
        cpi '0'
        jz gonew
        call isfile
        jz gosave
        jmp gonew               ; незнакомое — как текст
ko_bad: lxi h,v_badurl
        jmp setmsg
ko_h:   lxi h,nxt+L_SEL         ; «URL:...» — показать адрес
        lxi d,s_url
        call prefi
        jnz gonew               ; иначе — HTML как текст
        lxi d,mbuf
        call chop
        lxi h,v_turl
        lxi d,mbuf
        jmp ui_msg
ko_tel: lxi h,v_tel
        lxi d,mbuf
        call scat
        mvi a,' '
        stax d
        inx d
        lxi h,nxt+L_HOST
        call scat
        mvi a,':'
        stax d
        inx d
        lhld nxt+L_PORT
        call udec
        xra a
        stax d
        lxi h,v_ttel
        lxi d,mbuf
        jmp ui_msg
; Поиск: запрос — в поле ввода, к строке выбора — ТАБ и он (в UTF-8).
ko_ask: lxi h,rb+1              ; заголовок окна — название пункта (поле до нуля)
        mvi c,0
ka0:    mov a,m
        ora a
        jz ka0a
        inx h
        inr c
        jmp ka0
ka0a:   mov a,c
        sta clen
        lxi h,rb+1
        call rscan
        lda clen
        mov c,a
        lxi h,rb+1
        lxi d,mbuf
        mvi b,40
        mvi a,1
        sta dtab
        call rdec
        xra a
        stax d
; Запрос поиска: поле ввода с заголовком mbuf, к строке выбора nxt — ТАБ и
; запрос (в UTF-8), и туда.
askq:   xra a
        sta wbuf
        mvi a,50
        sta w_max
        lxi h,mbuf
        call winput
        push psw
        call uileave
        pop psw
        rc
        lda wbuf
        ora a
        rz
        lxi h,nxt+L_SEL         ; конец строки выбора
        mvi b,SELMAX
ka1:    mov a,m
        ora a
        jz ka2
        inx h
        dcr b
        jnz ka1
        ret                     ; места нет
ka2:    xchg
        mvi a,9
        call uput
        lxi h,wbuf
ka3:    mov a,m
        ora a
        jz ka4
        push h
        call u8enc
        pop h
        inx h
        jmp ka3
ka4:    xra a
        stax d
        jmp gonew

; Тип A — файл (на диск)? Z — да.
isfile: lxi h,ftypes
if1:    mov b,a
        mov a,m
        ora a
        jz if9
        cmp b
        rz
        inx h
        mov a,b
        jmp if1
if9:    ori 1
        ret
ftypes: db "95sgIdP;<p:",0

; rb (rbn) -> поля через ТАБ: ТАБ, CR, LF — в нули, за концом — ноль.
split:  lhld rbn
        mov b,h
        mov c,l
        lxi h,rb
sp_1:   mov a,b
        ora c
        jz sp_3
        mov a,m
        cpi 9
        jz sp_2
        cpi 10
        jz sp_2
        cpi 13
        jnz sp_2a
sp_2:   mvi m,0
sp_2a:  inx h
        dcx b
        jmp sp_1
sp_3:   mvi m,0
        shld rbend
        ret
; Поле за полем HL -> HL (за концом — на конце).
fnext:  xchg
        lhld rbend
        xchg
        call cmphd
        rnc                     ; HL >= конца
        mov a,m
        inx h
        ora a
        jnz fnext
        ret

; Пункт rb (после split) -> nxt: тип, путь, хост, порт. CY — нет хоста.
itnxt:  lxi h,nxt
        mvi b,LOCSZ
        xra a
        call fillb
        lda rb
        sta nxt+L_TYPE
        lxi h,rb
        call fnext              ; путь
        lxi d,nxt+L_SEL
        mvi b,SELMAX
        call cpyn
        call fnext              ; хост
        lxi d,nxt+L_HOST
        mvi b,HOSTMAX-1
        call cpyn
        call fnext              ; порт
        call atoi
        mov a,d
        ora e
        jnz it1
        lxi d,70
it1:    xchg
        shld nxt+L_PORT
        lda nxt+L_HOST
        ora a
        rnz
        stc
        ret
; Строку HL (до нуля) — в DE, не больше B знаков, с нулём. HL — на её нуле.
cpyn:   mov a,m
        ora a
        jz cpn9
        inx h
        mov c,a
        mov a,b
        ora a
        jz cpyn
        mov a,c
        stax d
        inx d
        dcr b
        jmp cpyn
cpn9:   stax d
        ret

; ---------------------------------------------------------------- строка состояния
; Адрес слева, состояние справа.
drawbar:
        call mhide
        xra a
        sta bardirty
        lxi h,sline
        mvi b,80
        mvi a,' '
        call fillb
        lda hcnt                ; есть куда назад — «<» (щелчок — назад)
        ora a
        jz dbr0
        mvi a,'<'
        sta sline
dbr0:
        lda gst
        cpi 1
        lxi h,nxt
        jz dbr1
        lxi h,cur
        lda hascur
        ora a
        jz dbr1a
dbr1:   lxi d,sline+1
        mvi b,52
        call ufmt
        mvi a,' '
        stax d
dbr1a:  call sttext             ; HL — состояние
        mvi b,0
        push h
dbr2:   mov a,m
        ora a
        jz dbr3
        inx h
        inr b
        mov a,b
        cpi 25
        jc dbr2
dbr3:   pop h
        mvi a,79
        sub b
        mov e,a
        mvi d,0
        push h
        lxi h,sline
        dad d
        xchg
        pop h
dbr4:   mov a,b
        ora a
        jz dbr5
        mov a,m
        stax d
        inx h
        inx d
        dcr b
        jmp dbr4
dbr5:   mvi a,24
        sta dr
        xra a
        sta dc
        mvi a,80
        sta dn
        sta sg_n
        mvi a,A_BAR
        sta dat
        lxi h,sline
        jmp seg

; Состояние -> HL: набор, загрузка N КБ, трубка, сообщение, «a-b/n».
sttext: lda gst
        cpi 1
        lxi h,v_sdial
        rz
        cpi 3
        lxi h,v_shup
        rz
        cpi 2
        jz stt2
        lhld numacc             ; набирают номер пункта
        mov a,h
        ora l
        jz stt0
        push h
        lxi h,v_snum
        lxi d,stxt
        call scat
        mvi a,' '
        stax d
        inx d
        pop h
        call udec
        xra a
        stax d
        lxi h,stxt
        ret
stt0:   lhld smsg
        mov a,h
        ora l
        rnz
        lda hascur
        ora a
        lxi h,ubuf
        mvi m,0
        rz
        lhld nrows
        mov a,h
        ora l
        lxi h,v_sempty
        rz
        lxi d,stxt              ; верх+1 - низ / всего
        lhld vtop
        inx h
        call udec
        mvi a,'-'
        stax d
        inx d
        push d
        lhld vtop
        lxi d,SROWS
        dad d
        xchg
        lhld nrows
        call cmphd
        jc stt1
        xchg
stt1:   pop d
        call udec
        mvi a,'/'
        stax d
        inx d
        lhld nrows
        call udec
        xra a
        stax d
        lxi h,stxt
        ret
stt2:   lxi h,v_sload
        lxi d,stxt
        call scat
        mvi a,' '
        stax d
        inx d
        lhld dlen               ; КБ: dlen / 1024
        mov a,h
        rrc
        rrc
        ani 3Fh
        mov l,a
        mvi h,0
        call udec
        mvi a,' '
        stax d
        inx d
        lxi h,v_kb
        call scat
        lxi h,stxt
        ret

; ---------------------------------------------------------------- окна
; Окна по заявке: 1 — справка, 2 — адрес, 3 — в файл, 4 — прервать,
; 5 — меню.
uirun:  push psw                ; окна копируют экран: указатель — прочь
        call mhide
        pop psw
        mov b,a
        xra a
        sta uireq
        mov a,b
        cpi 5
        jz ui_menu
        cpi 4
        jz k_stop
        cpi 3
        jz ui_save
        cpi 2
        jz ui_addr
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

ui_menu:
        lxi h,menus
        shld w_menus
        call wmenu
        rc
        cpi 00h
        jz ui_addr
        cpi 01h
        jz ui_bm
        cpi 02h
        jz ghome
        cpi 03h
        jz goback
        cpi 04h
        jz goload
        cpi 05h
        jz ui_save
        cpi 06h
        jz k_stop
        cpi 07h
        jz ui_quit
        cpi 10h
        jz ui_cs
        cpi 20h
        jz ui_keys
        cpi 21h
        jz ui_about
        ret

menus:  dw v_bar1, mn1
        dw v_bar2, mn2
        dw v_bar3, mn3
        dw 0, 0
mn1:    db 8
        dw v_m11, v_m12, v_m13, v_m14, v_m15, v_m16, v_m17, v_m18
mn2:    db 1
        dw v_m21
mn3:    db 2
        dw v_m31, v_m32

; Адрес: поле с текущим, ВК — туда.
ui_addr:
        xra a
        sta wbuf
        lda hascur
        ora a
        jz ua1
        lxi h,cur
        lxi d,wbuf
        mvi b,63
        call ufmt
ua1:    mvi a,63
        sta w_max
        lxi h,v_taddr
        call winput
        push psw
        call uileave
        pop psw
        rc
        lxi h,wbuf
        call uparse
        jnc gonew
        lxi h,v_badurl
        jmp setmsg

; В файл: выбранный пункт меню, иначе — сам документ.
ui_save:
        lda hascur
        ora a
        rz
        lda dmode
        ora a
        jz us1
        lhld sel
        mov a,h
        ana l
        inr a
        jz us1
        lhld sel
        call rget
        call split
        call itnxt
        jc ko_bad
        lda rb
        cpi '1'                 ; меню и поиск — не файл: тогда сам документ
        jz us1
        cpi '7'
        jz us1
        cpi 'i'
        jz us1
        cpi '8'
        jz us1
        cpi 'T'
        jz us1
        jmp gosave
us1:    lxi h,cur
        lxi d,nxt
        lxi b,LOCSZ
        call copyw
        jmp gosave

; Закладки: список, выбор — туда.
ui_bm:  lda nbm
        ora a
        jnz ub1
        lxi h,v_tbm
        lxi d,v_nobm
        jmp ui_msg
ub1:    sta w_n
        mvi a,40
        sta w_tw
        lxi h,bmitem
        shld w_item
        lxi h,v_tbm
        call wlist
        push psw
        call uileave
        pop psw
        rc
        call bmurl
        call uparse
        jnc gonew
        lxi h,v_badurl
        jmp setmsg
; Закладка A: адрес -> HL; bmitem — название (нет — адрес).
bmurl:  lxi h,bmbuf
        lxi d,BMSZ
bu1:    ora a
        rz
        dad d
        dcr a
        jmp bu1
bmitem: call bmurl
        push h
bi1:    mov a,m
        inx h
        ora a
        jnz bi1
        mov a,m
        ora a
        pop d
        rnz
        xchg
        ret

; Кодировка 8 бит: список, номер — в cs8 (1 — 1251, 2 — KOI8, 3 — 866).
ui_cs:  mvi a,3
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
        inr a
        sta cs8
        mvi a,1
        sta pgdirty
        ret
csitem: lxi h,cstab
        add a
        mov e,a
        mvi d,0
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        ret
cstab:  dw v_cs1, v_cs2, v_cs3

; Строку HL — в DE кусками по 70 знаков через 0Ah (окно уже экрана).
chop:   mvi b,70
ch1:    mov a,m
        stax d
        ora a
        rz
        inx h
        inx d
        dcr b
        jnz ch1
        mvi a,10
        stax d
        inx d
        jmp chop

; ---------------------------------------------------------------- адреса
; Строку HL -> nxt: [gopher://]хост[:порт][/тип[путь]]. Тип по умолчанию —
; меню, порт — 70. CY — нет хоста.
uparse: shld up_s
        lxi h,nxt
        mvi b,LOCSZ
        xra a
        call fillb
        mvi a,'1'
        sta nxt+L_TYPE
        lxi h,70
        shld nxt+L_PORT
        lhld up_s
upa0:   mov a,m
        cpi ' '
        jnz upa1
        inx h
        jmp upa0
upa1:   lxi d,s_proto
        call prefi
        xra a
        sta up_g
        shld up_u               ; адрес целиком: Gemini с портом не 1965
        lxi d,s_gem             ; gemini:// — порт 1965, путь — строка выбора
        call prefi
        jnz upa1a
        mvi a,1
        sta up_g
        lxi d,1965
        xchg
        shld nxt+L_PORT
        xchg
upa1a:  lxi d,nxt+L_HOST
        mvi b,HOSTMAX-1
upa2:   mov a,m
        ora a
        jz upa9
        cpi ' '
        jz upa9
        cpi ':'
        jz upa3
        cpi '/'
        jz upa4
        inx h
        mov c,a
        mov a,b
        ora a
        jz upa2
        mov a,c
        stax d
        inx d
        dcr b
        jmp upa2
upa3:   inx h
        call atoi
        mov a,d
        ora e
        jz upa3a
        xchg
        shld nxt+L_PORT
        xchg
upa3a:  mov a,m
        cpi '/'
        jnz upa9
upa4:   lda up_g
        ora a
        jnz upa4g
        inx h
        mov a,m
        ora a
        jz upa9
        cpi ' '
        jz upa9
        sta nxt+L_TYPE
        inx h
        lxi d,nxt+L_SEL
        mvi b,SELMAX
        call cpyn
        jmp upa9
upa4g:  lxi d,nxt+L_SEL         ; Gemini: путь с «/» — строка выбора
        mvi b,SELMAX
        call cpyn
upa9:   lda up_g
        ora a
        jz upa9b
        lhld nxt+L_PORT         ; порт не 1965: строка выбора — адрес целиком,
        lxi d,-1965             ; а набираем 1965 — там мост (doc/MODEM.md)
        dad d
        mov a,h
        ora l
        jz upa9b
        lhld up_u
        lxi d,nxt+L_SEL
        mvi b,SELMAX
        call cpyn
        lxi h,1965
        shld nxt+L_PORT
upa9b:  lda nxt+L_HOST
        ora a
        rnz
        stc
        ret

; Адрес HL -> DE, не больше B знаков, с нулём (DE — на нуле): хост, «:порт»
; не 70, «/тип путь» (меню с пустым путём — без него). ТАБ пути — «?».
ufmt:   shld uf_l
        mov a,b
        sta uf_n
        call ufgem
        jz uf9
        lhld uf_l
        lxi b,L_HOST
        dad b
        call ufcat
        lhld uf_l
        inx h
        mov a,m
        inx h
        mov h,m
        mov l,a
        mov a,h
        ora a
        jnz uf1
        mov a,l
        cpi 70
        jz uf2
uf1:    mvi a,':'
        call ufch
        push d
        lxi d,ubuf
        call udec
        xra a
        stax d
        pop d
        lxi h,ubuf
        call ufcat
uf2:    lhld uf_l
        mov a,m
        ora a
        jz uf9
        lxi b,L_SEL
        dad b
        mov a,m
        ora a
        jnz uf3
        lhld uf_l
        mov a,m
        cpi '1'
        jz uf9
uf3:    mvi a,'/'
        call ufch
        lhld uf_l
        mov a,m
        call ufch
        lxi b,L_SEL
        dad b
        call ufcat
uf9:    xra a
        stax d
        ret
; Адрес uf_l — Gemini (порт 1965)? Тогда он — в DE как gemini://хост/путь, Z.
ufgem:  lhld uf_l
        inx h
        mov a,m
        cpi 0ADh                ; 1965 = 07ADh
        rnz
        inx h
        mov a,m
        cpi 07h
        rnz
        lhld uf_l
        lxi b,L_SEL
        dad b
ufg1:   mov a,m                 ; «!» и «+» впереди — мосту, не человеку
        cpi '!'
        jz ufg2
        cpi '+'
        jnz ufg3
ufg2:   inx h
        jmp ufg1
ufg3:   push h
        push d
        lxi d,s_gem
        call prefi              ; путь — уже адрес целиком?
        pop d
        pop h
        jz ufg4
        push h
        lxi h,s_gem
        call ufcat
        lhld uf_l
        lxi b,L_HOST
        dad b
        call ufcat
        pop h
ufg4:   call ufcat
        xra a
        ret
ufcat:  mov a,m
        ora a
        rz
        cpi 9
        jnz ufc1
        mvi a,'?'
ufc1:   call ufch
        inx h
        jmp ufcat
ufch:   push psw
        lda uf_n
        ora a
        jz ufc9
        dcr a
        sta uf_n
        pop psw
        stax d
        inx d
        ret
ufc9:   pop psw
        ret

; ---------------------------------------------------------------- знаки
; Байты HL, C штук -> знаки шрифта в DE, не больше B колонок. dtab: 0 —
; ТАБ до кратной 8 колонки, 1 — ТАБ — конец. 8 бит — UTF-8 (rutf) или
; кодировка cs8. Управляющие — мимо. B — сколько колонок осталось, DE —
; за последним знаком.
rdec:   xra a
        sta dcol
rdc1:   mov a,c
        ora a
        rz
        mov a,b
        ora a
        rz
        mov a,m
        inx h
        dcr c
        cpi 9
        jz rdtab
        cpi 20h
        jc rdc1
        cpi 80h
        jc rdput
        push psw
        lda rutf
        ora a
        jnz rdu
        pop psw
        call dec8
rdput:  stax d
        inx d
        dcr b
        lda dcol
        inr a
        sta dcol
        jmp rdc1
rdtab:  lda dtab
        ora a
        jz rdt1
        mvi c,0
        ret
rdt1:   mvi a,' '
        stax d
        inx d
        dcr b
        lda dcol
        inr a
        sta dcol
        ani 7
        jz rdc1
        mov a,b
        ora a
        rz
        jmp rdt1
rdu:    pop psw                 ; UTF-8: ведущий -> продолжений и маска
        push d
        push b
        mov d,a
        mvi b,1
        mvi e,1Fh
        cpi 0E0h
        jc ru1
        mvi b,2
        mvi e,0Fh
        cpi 0F0h
        jc ru1
        mvi b,3
        mvi e,07h
ru1:    mov a,e
        sta u8m
        ana d
        sta u8v
        xra a
        sta u8v+1
ru2:    mov a,c
        ora a
        jz ru9                  ; оборвалась на конце
        mov a,m
        ani 0C0h
        cpi 80h
        jnz ru9
        mov a,m
        inx h
        dcr c
        ani 3Fh
        mov e,a
        push h                  ; u = u*64 + (b & 3Fh)
        lhld u8v
        dad h
        dad h
        dad h
        dad h
        dad h
        dad h
        mov a,l
        ora e
        mov l,a
        shld u8v
        pop h
        dcr b
        jnz ru2
        mov a,c
        pop b
        mov c,a
        pop d
        lda u8m                 ; четыре байта — значки и картинки
        cpi 07h
        mvi a,'*'
        jz rdput
        push h
        push b
        push d
        lhld u8v
        call fromuni
        pop d
        pop b
        pop h
        jmp rdput
ru9:    mov a,c
        pop b
        mov c,a
        pop d
        mvi a,'?'
        jmp rdput

; 8-битный байт A -> знак шрифта в кодировке cs8 (1 — 1251, 2 — KOI8,
; 3 - 866).
dec8:   push b                  ; C — счётчик rdec: сберечь
        mov c,a
        lda cs8
        cpi 3
        mov a,c
        jz d8b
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
d8b:    pop b
        ret

; Байты HL, C штук — правильный UTF-8 с хоть одним 8-битным? -> rutf.
; Оборвавшийся на конце знак — не помеха (строка экрана бывает обрезана).
rscan:  xra a
        sta rutf
        mvi b,0
rs1:    mov a,c
        ora a
        jz rs9
        mov a,m
        inx h
        dcr c
        cpi 80h
        jc rs1
        mvi b,1
        cpi 0C2h
        rc
        cpi 0F5h
        rnc
        mvi d,1
        cpi 0E0h
        jc rs3
        mvi d,2
        cpi 0F0h
        jc rs3
        mvi d,3
rs3:    mov a,c
        ora a
        jz rs9
        mov a,m
        ani 0C0h
        cpi 80h
        rnz
        inx h
        dcr c
        dcr d
        jnz rs3
        jmp rs1
rs9:    mov a,b
        sta rutf
        ret

; Знак CP866 A -> UTF-8 в DE, место — B (кириллица — два байта).
u8enc:  cpi 80h
        jc uput
        cpi 0B0h
        jc ue_a
        cpi 0E0h
        jc ue_q
        cpi 0F0h
        jc ue_r
        jz ue_yo
        cpi 0F1h
        jz ue_y2
ue_q:   mvi a,'?'
        jmp uput
ue_a:   adi 10h                 ; А..п: D0 90..BF
        mov c,a
        mvi a,0D0h
        jmp ue_2
ue_r:   sui 60h                 ; р..я: D1 80..8F
        mov c,a
        mvi a,0D1h
        jmp ue_2
ue_yo:  mvi c,81h               ; Ё
        mvi a,0D0h
        jmp ue_2
ue_y2:  mvi c,91h               ; ё
        mvi a,0D1h
ue_2:   push psw
        mov a,b
        cpi 2
        jc ue_n
        pop psw
        call uput
        mov a,c
        jmp uput
ue_n:   pop psw
        ret
; Байт A -> DE, если B > 0.
uput:   push psw
        mov a,b
        ora a
        jz uput9
        dcr b
        pop psw
        stax d
        inx d
        ret
uput9:  pop psw
        ret

; ---------------------------------------------------------------- строки
; HL — строка, DE — образец строчными: начинается с него (без учёта
; регистра)? Z — да, HL — за ним; иначе HL цел.
prefi:  push h
pf1:    ldax d
        ora a
        jz pf_ok
        mov c,a
        mov a,m
        call lower
        cmp c
        jnz pf_no
        inx h
        inx d
        jmp pf1
pf_ok:  pop d
        xra a
        ret
pf_no:  pop h
        ori 1
        ret

; B байт HL и DE равны? Z — да.
memeq:  ldax d
        cmp m
        rnz
        inx h
        inx d
        dcr b
        jnz memeq
        ret

; HL < DE — CY, равны — Z (без знака).
cmphd:  mov a,h
        cmp d
        rnz
        mov a,l
        cmp e
        ret

lower:  cpi 'A'
        rc
        cpi 'Z'+1
        rnc
        adi 20h
        ret
upper:  cpi 'a'
        rc
        cpi 'z'+1
        rnc
        sui 20h
        ret

; Строку HL (с нулём) — в DE; DE — на нуле.
scat:   mov a,m
        stax d
        ora a
        rz
        inx h
        inx d
        jmp scat

; HL — десятичными в DE (без ведущих нулей), DE — за последней цифрой.
udec:   xchg
        shld ud_d
        xchg
        xra a
        sta ud_f
        lxi d,10000
        call ud1
        lxi d,1000
        call ud1
        lxi d,100
        call ud1
        lxi d,10
        call ud1
        mov a,l
        adi '0'
        call ud4
        lhld ud_d
        xchg
        ret
ud1:    mvi c,'0'-1
ud2:    inr c
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a
        jnc ud2
        dad d
        mov a,c
        cpi '0'
        jnz ud3
        lda ud_f
        ora a
        rz
ud3:    mvi a,1
        sta ud_f
        mov a,c
ud4:    push h
        lhld ud_d
        mov m,a
        inx h
        shld ud_d
        pop h
        ret

; Число с HL (цифры) -> DE, HL — за цифрами.
atoi:   lxi d,0
at1:    mov a,m
        sui '0'
        rc
        cpi 10
        rnc
        push h
        mov h,d
        mov l,e
        dad h
        dad h
        dad d
        dad h
        mov e,a
        mvi d,0
        dad d
        xchg
        pop h
        inx h
        jmp at1

; ---------------------------------------------------------------- в файл
; Адрес nxt — в файл, не уходя с экрана: имя — окном, счёт КБ — в строке
; состояния. Принятое копится на квазидиске, в куске под экраном окон (kdscp,
; окна в это время закрыты), и по FSBATCH записей уходит в файл: BDOS нужна
; ОС, так что машина на это время — её (givedark), экран тёмный, потом
; страница рисуется заново. Байты идут с отставанием на 14 (lbuf): так NO
; CARRIER модема в конце в файл не попадёт. Последняя запись добита 1Ah, как
; принято в CP/M. Любая клавиша — отмена.
FSBATCH equ 240                 ; записей за раз: 30 КБ из 32 куска kdscp
fsave:  call fsdef              ; имя по умолчанию — из пути: «Базис» кладёт ROM как X.COM
        mvi a,14
        sta w_max
        lxi h,v_tfile
        call winput
        push psw
        call uileave
        pop psw
        rc
        lda wbuf                ; пусто — назад
        ora a
        rz
        call mkfcb
        lxi h,v_fbad
        jc setmsg
        xra a
        sta fsmade
        sta fsk
        sta fsn
        sta fsq
        sta mlen
        lxi h,0
        shld fsrec
        call fsprog
        lxi h,s_atdt
        call txs
        call txhp
        mvi a,13
        call tx
        call fsdial
        jc fsfail
        call rxb                ; LF за CONNECT — ещё ответ модема
        lxi h,nxt+L_SEL
        call txs
        mvi a,13
        call tx
        mvi a,10
        call tx
fsl:    call rxb
        jc fsl1
        call fsput
        jc fsfail
        xra a
        sta fsq
        jmp fsl
fsl1:   call fskey              ; тишина: клавиша — отмена, NO CARRIER — конец
        jnz fscan
        call fstail
        jz fsdone
        lda fsq
        inr a
        sta fsq
        cpi 30
        jc fsl
        lxi h,v_ftime
        jmp fscan2
fscan:  lxi h,v_fcan
fscan2: push h
        call mreset
        pop h
; Не вышло (HL — что сказать): начатый файл — прочь.
fsfail: push h
        lda fsmade
        ora a
        jz fsf1
        call givedark
        lxi d,fcb
        mvi c,16
        call BDOS
        lxi d,fcb
        mvi c,19
        call BDOS
        call fsback
fsf1:   pop h
        jmp setmsg
fsdone: lda fsn                 ; хвост NO CARRIER — не в файл
        sui 14
        sta fsn
        cpi 129                 ; больше записи — сперва она
        jc fsd1
        call fsrecw
        jc fsfail
        lxi h,lbuf+128
        lxi d,lbuf
        mvi b,14
        call copyb
        lda fsn
        sui 128
        sta fsn
fsd1:   lda fsn
        ora a
        jz fsd3
        mov e,a                 ; добить 1Ah
        mvi d,0
        lxi h,lbuf
        dad d
fsd2:   mov a,e
        cpi 128
        jnc fsd2a
        mvi m,1Ah
        inx h
        inr e
        jmp fsd2
fsd2a:  call fsrecw
        jc fsfail
fsd3:   mvi a,1                 ; остаток — в файл, файл закрыть
        call fsflush
        jc fsfail
        lxi h,v_fok             ; «имя N КБ записан»
        jmp fsprg2

; Строка состояния: «имя N КБ» и хвост HL (0 — без него).
fsprog: lxi h,0
fsprg2: push h
        lxi h,wbuf
        lxi d,stxt
        call scat
        mvi a,' '
        stax d
        inx d
        lhld fsrec              ; записи / 8, с округлением вверх
        push d
        lxi d,7
        dad d
        pop d
        mvi b,3
fpr1:   mov a,h
        ora a
        rar
        mov h,a
        mov a,l
        rar
        mov l,a
        dcr b
        jnz fpr1
        call udec
        mvi a,' '
        stax d
        inx d
        lxi h,v_kb
        call scat
        pop h
        mov a,h
        ora l
        jz fpr2
        mvi a,' '
        stax d
        inx d
        call scat
fpr2:   xra a
        stax d
        lxi h,stxt
        call setmsg
        jmp drawbar

; Накопленные fsk записей — в файл (A = 1 — последний раз: и закрыть).
; Первый раз файл заводится. Машина на это время — ОС, экран тёмный. CY —
; не вышло, HL — что сказать.
fsflush:
        sta fslast
        call givedark
        lda fsmade
        ora a
        jnz ff1
        lxi d,fcb               ; старый — прочь, новый — завести
        mvi c,19
        call BDOS
        lxi d,fcb
        mvi c,22
        call BDOS
        inr a
        lxi h,v_fmake
        jz fffail
        sta fsmade
ff1:    lxi d,fbuf
        mvi c,26
        call BDOS
        lhld kdsca
        shld fsptr
ff2:    lda fsk
        ora a
        jz ff3
        di                      ; запись с квазидиска — в fbuf (при ОС ничей)
        lda kdscp
        sta kdbank
        lhld fsptr
        xchg
        lxi h,fbuf
        lxi b,128
        call kdget
        lda oldkvaz             ; окно — ОС: у T-72 и RDS там BDOS
        out KVAZ1
        ei
        lhld fsptr
        lxi d,128
        dad d
        shld fsptr
        lxi d,fcb
        mvi c,21
        call BDOS
        ora a
        lxi h,v_fdisk
        jnz fffail
        lxi h,fsk
        dcr m
        jmp ff2
ff3:    lda fslast
        ora a
        jz fsback
        lxi d,fcb
        mvi c,16
        call BDOS
; Машина — снова наша, страница — заново.
fsback: call takeover
        mvi a,1
        sta pgdirty
        sta bardirty
        call render
        ora a
        ret
fffail: push h
        call fsback
        pop h
        stc
        ret

; ОС — как giveback, но экран тёмный: запись посреди работы программы.
givedark:
        call mhide
        lxi h,pal16
        mvi b,16
        xra a
        call fillb
        jmp gbpal

; Последнее звено пути nxt -> wbuf (до 14 знаков, иначе пусто).
fsdef:  lxi h,nxt+L_SEL
        mov d,h
        mov e,l
fsd5:   mov a,m
        ora a
        jz fsd6
        inx h
        cpi '/'
        jnz fsd5
        mov d,h
        mov e,l
        jmp fsd5
fsd6:   lxi h,wbuf
        mvi b,15
fsd7:   ldax d
        mov m,a
        ora a
        rz
        inx h
        inx d
        dcr b
        jnz fsd7
        xra a
        sta wbuf
        ret

; Байт A — в lbuf; набралось 128 + 14 — запись на квазидиск. CY — ошибка
; диска (HL — что сказать).
fsput:  mov c,a
        lda fsn
        mov e,a
        mvi d,0
        lxi h,lbuf
        dad d
        mov m,c
        inr a
        sta fsn
        cpi 128+14
        jnz fsp9
        call fsrecw
        rc
        lxi h,lbuf+128
        lxi d,lbuf
        mvi b,14
        call copyb
        mvi a,14
        sta fsn
fsp9:   ora a
        ret
; Запись lbuf — на квазидиск; каждые 8 — «N КБ», набралось FSBATCH — в
; файл. CY — ошибка.
fsrecw: di
        lda kdscp
        sta kdbank
        lda fsk                 ; куда: kdsca + 128 * fsk
        mov h,a
        mvi l,0
        ora a
        mov a,h
        rar
        mov h,a
        mov a,l
        rar
        mov l,a
        xchg
        lhld kdsca
        dad d
        xchg
        lxi h,lbuf
        lxi b,128
        call kdput
        ei
        lxi h,fsk
        inr m
        lhld fsrec
        inx h
        shld fsrec
        mov a,l
        ani 7
        cz fsprog
        lda fsk
        cpi FSBATCH
        cmc
        rnc                     ; меньше — CY = 0
        xra a
        call fsflush
        rc
        call fsprog
        ora a
        ret
; Хвост lbuf — «CR LF NO CARRIER CR LF»? Z — да.
fstail: lda fsn
        cpi 14
        jc fst9
        sui 14
        mov e,a
        mvi d,0
        lxi h,lbuf
        dad d
        lxi d,s_nocart
        mvi b,14
        jmp memeq
fst9:   ori 1
        ret
; Клавиша нажата? NZ — да (и съедена).
fskey:  call keys
        lda keyn
        ora a
        rz
        xra a
        sta keyn
        ori 1
        ret
; Ответ на набор: CONNECT — CY = 0; отказ, клавиша, 40 секунд тишины — CY,
; HL — что сказать.
fsdial: mvi a,40
        sta fsq
fd1:    call rxb
        jc fd5
        cpi 13
        jz fd3
        cpi 10
        jz fd3
        cpi 20h
        jc fd1
        mov c,a
        lda mlen
        cpi 31
        jnc fd1
        mov e,a
        mvi d,0
        lxi h,mline
        dad d
        mov m,c
        inr a
        sta mlen
        jmp fd1
fd3:    call mword
        ora a
        jz fd1
        dcr a
        rz                      ; CONNECT, CY = 0
        lxi h,v_sfail           ; «нет связи: NO ANSWER»
        lxi d,stxt
        call scat
        mvi a,' '
        stax d
        inx d
        lxi h,mline
        call scat
        xra a
        stax d
        lxi h,stxt
        stc
        ret
fd5:    call fskey
        jnz fd6
        lda fsq
        dcr a
        sta fsq
        jnz fd1
        lxi h,v_ftime
        stc
        ret
fd6:    call mreset             ; набор мог и состояться — трубку
        lxi h,v_fcan
        stc
        ret

; Имя из окна (wbuf) -> FCB: [диск:]имя[.тип], заглавными. CY —
; плохое.
mkfcb:  lxi h,fcb
        mvi b,36
        xra a
        call fillb
        lxi h,fcb+1
        mvi b,11
        mvi a,' '
        call fillb
        lxi h,wbuf              ; длина — в C
        mvi c,0
mf0:    mov a,m
        ora a
        jz mf1
        inx h
        inr c
        jmp mf0
mf1:    lxi h,wbuf
        mov a,c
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

; ---------------------------------------------------------------- GOPHER.INI
iniload:
        lxi h,n_ini
        lxi d,iniline
        jmp fload
n_ini:  db "GOPHER  INI"

; Строка GOPHER.INI: CHARSET — кодировка 8 бит, иначе — закладка «адрес
; название».
iniline:
        mov a,m
        ora a
        rz
        cpi ';'
        rz
        cpi ' '
        rz
        push h
        lxi d,s_chset
        call prefi
        jnz il_bm
        pop d
        mvi b,1
        mov a,m
        call upper
        cpi '1'
        jz il_cs
        inr b
        cpi 'K'
        jz il_cs
        inr b
        cpi '8'
        rnz
il_cs:  mov a,b
        sta cs8
        ret
il_bm:  pop h
        lda nbm
        cpi NBOOK
        rnc
        push h
        call bmurl
        xchg                    ; DE — место закладки
        pop h
        mvi b,63                ; адрес — до пробела
ib1:    mov a,m
        ora a
        jz ib2
        cpi ' '
        jz ib2
        inx h
        mov c,a
        mov a,b
        ora a
        jz ib1
        mov a,c
        stax d
        inx d
        dcr b
        jmp ib1
ib2:    xra a
        stax d
        inx d
ib3:    mov a,m                 ; название — знаками шрифта
        cpi ' '
        jnz ib4
        inx h
        jmp ib3
ib4:    push d
        push h
        mvi c,0                 ; длина
ib5:    mov a,m
        ora a
        jz ib6
        inx h
        inr c
        jmp ib5
ib6:    mov a,c
        sta clen
        pop h
        push h
        call rscan
        pop h
        pop d
        lda clen
        mov c,a
        mvi b,40
        mvi a,1
        sta dtab
        push d
        call rdec
        xra a
        stax d
        pop d
        lda nbm
        inr a
        sta nbm
        ret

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
fld1:   lxi d,fbuf
        mvi c,26
        call BDOS
        lxi d,fcb
        mvi c,20
        call BDOS
        ora a
        jnz fld9
        lxi h,fbuf
        mvi b,128
fld2:   mov a,m
        cpi 1Ah
        jz fld9
        push h
        push b
        call flb
        pop b
        pop h
        inx h
        dcr b
        jnz fld2
        jmp fld1
fld9:   lda lbn                 ; последняя без LF
        ora a
        rz
        mvi a,10
; Байт файла: строки до LF, CR — мимо.
flb:    cpi 13
        rz
        cpi 10
        jz flb1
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
flb1:   lda lbn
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

; Нужно text.inc: знак встал, строка кончилась — GOPHER их не ловит.
pchook:
lfhook: ret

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
        .include gopstr.inc

m_bye:    db 13,10,"GOPHER: back to the OS",13,10,0
m_atcl:   db "AT*CL",13,0
s_home:   db "gopher.floodgap.com",0
s_proto:  db "gopher://",0
s_gem:  db "gemini://",0
s_atdt:   db "ATDT ",0
s_plus:   db "+++",0
s_ath:    db 13,"ATH",13,0
s_conn:   db "connect",0
s_no:     db "no ",0
s_err:    db "error",0
s_busy:   db "busy",0
s_nocar:  db "NO CARRIER"
s_nocart: db 13,10,"NO CARRIER",13,10
s_url:    db "url:",0
s_chset:  db "charset ",0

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
kdhp:   db 10h                  ; документ: порт и адрес куска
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
fnp:    db 0
uireq:  db 0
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
bot:    db SROWS-1
rlast:  db SROWS-1
sct:    db 0
scb:    db 0
bl_r:   db 0
bl_c:   db 0
bl_n:   db 0
run_n:  db 0
run_r:  db 0
run_c:  db 0
run_a:  db 0
; GOPHER
gst:    db 0                    ; 0 — модем в командах, 1 — набор, 2 — документ, 3 — трубка
gabort: db 0                    ; прервать, когда набор ответит
preq:   db 0                    ; запрос ждёт модем: 1 — показать, 2 — в файл
navm:   db 0                    ; как пришли: 0 — новый, 1 — назад, 2 — обновить
hst:    db 0
ct:     db 0                    ; кадр последнего байта к модему (трубка — через секунду)
lastb:  db 0                    ; кадр последнего байта от модема
mlen:   db 0
mline:  ds 32
hascur: db 0
hcnt:   db 0
rtop:   dw 0FFFFh               ; положение для запроса (назад, обновить)
rsel:   dw 0FFFFh
ptop:   dw 0FFFFh               ; оно же для документа, что грузится
psel:   dw 0FFFFh
smsg:   dw 0                    ; сообщение в строке состояния
bardirty: db 1
pgdirty: db 1
rdirty: ds SROWS
dmode:  db 0                    ; 0 — текст, 1 — меню
nrows:  dw 0
dlen:   dw 0
sblk:   dw 0
sdirty: db 0
llen:   db 0
lskip:  db 0
lc_i:   dw 0                    ; lnum: до какой строки досчитано
lc_n:   dw 0                    ; и сколько там пунктов
ln_t:   dw 0
numacc: dw 0                    ; набранный номер пункта
m_lr:   db 0FFh                 ; где мышь была (указатель — когда сдвинули)
m_lc:   db 0FFh
m_on:   db 0
clen:   db 0
lstart: dw 0
nocar:  db 0
gotdot: db 0
trunc:  db 0
pempty: db 0
skiplf: db 0
vtop:   dw 0
sel:    dw 0FFFFh
mtmp:   dw 0
mfound: db 0
rgi:    dw 0
rbn:    dw 0
rbend:  dw 0
rflag:  db 0
drr:    db 0
dri:    dw 0
tagx:   db "?  "
wp:     db 0
wcol:   db 0
wlsp:   db 0
wrs:    db 0
rutf:   db 0
dtab:   db 0
dcol:   db 0
u8m:    db 0
u8v:    dw 0
cs8:    db 1
uf_l:   dw 0
uf_n:   db 0
up_s:   dw 0
up_u:   dw 0
up_g:   db 0
ud_d:   dw 0
ud_f:   db 0
ubuf:   ds 8
stxt:   ds 32
smbuf:  ds 48
nbm:  db 0
fl_h:   dw 0
lbn:    db 0
fsrec:  dw 0
fsptr:  dw 0
fsk:    db 0
fsmade: db 0
fslast: db 0
fsn:    db 0
fsq:    db 0
fcb:    ds 36
turl:   ds 64
        ds 192
stack:
; Без места в файле:
cur:    ds LOCSZ
nxt:    ds LOCSZ
; История «назад» до захвата не нужна (hcnt = 0, пишет её только hpush):
; в её начале — поиск места на квазидисках (kdchk.inc). Он работает раз, до
; takeover, и памяти программы не занимает — её у GOPHER впритык.
hist:
        .include kdchk.inc
KDCHKN  equ $-hist
        ds NHIST*HENT-KDCHKN
bmbuf:  ds NBOOK*BMSZ
lbuf:   ds 256
rb:     ds 257
rowt:   ds 80
sline:  ds 80
mbuf:   ds 160
sbuf:   ds 512
runbuf: ds 80
ridx:   ds ROWMAX*2
fixbuf:                         ; строки под областью прокрутки — картинкой (text.inc); до захвата машины не нужен:
m_nokd:     db "No quasi-disk with a MicroDOS directory at port 10h",13,10,0
m_badso:    db "GOPHER: this OS lives in screen memory, use T-72 or RDS",13,10,0
m_kdfree:   db "Quasi-disks: C: ",0
m_kdd:      db ", D: ",0
m_kdfr:     db " KB free",0
m_kdno:     db "no MicroDOS disk",0
m_kdneed:   db ", needed ",0
m_kdkb:     db " KB (32, 32, 11, each in one bank)",13,10,0
; Код запуска — раз, до захвата машины (в начале fixbuf, памяти программы не занимает):
start:  lxi h,0
        dad sp
        shld oldsp
        lxi sp,stack
        lda TAIL                ; хвост: «?» — справка, иначе адрес строчными
        mov b,a
        lxi h,TAIL+1
        lxi d,turl
st0:    mov a,b                 ; пробелы до адреса — мимо
        ora a
        jz st2
        mov a,m
        cpi ' '
        jnz st1
        inx h
        dcr b
        jmp st0
st1:    cpi '?'
        jz sthelp
        mvi c,63
st1a:   mov a,b
        ora a
        jz st2
        mov a,c
        ora a
        jz st2
        mov a,m
        inx h
        dcr b
        call lower
        stax d
        inx d
        dcr c
        jmp st1a
st2:    xra a
        stax d
        jmp st3
sthelp: lxi h,m_help
        jmp fatal
st3:    call detect
        call diag
        lda dgon                ; модем остался на линии — трубку
        ora a
        cnz mreset
        call oscheck            ; ОС не в видеопамяти (T-34 — в ней)
        call iniload            ; файлы — до kdcheck: без ответа DIAG регистр
        call kdcheck            ; квазидиска ОС неизвестен, а BDOS T-72 в нём
        call minit
        call mpoll              ; где мышь сейчас: указатель — когда сдвинут
        lda m_r
        sta m_lr
        lda m_c
        sta m_lc
        call takeover
        call uiinit
        lxi h,turl              ; куда сначала: адрес из команды, домой
        mov a,m
        ora a
        jz st4
        call uparse
        jnc st5
st4:    call ghome
        jmp mainlp
st5:    call gonew
        jmp mainlp

uiinit: xra a
        sta row
        sta col
        sta wrapn
        sta top
        mvi a,SROWS-1
        sta bot
        mvi a,A_TEXT
        sta attr
        sta battr
        mvi a,1
        sta bardirty
        sta pgdirty
        ret

m_help:   db "GOPHER [host[:port][/type selector]] - Gopher client, modem at 28h",13,10
          db "No address - the first line of GOPHER.INI. ",93h,91h,"+1 keys, ",93h,91h,"+Q exit",13,10,0

m_nobrd:  db "No modem: no UART 16550 at port 28h",13,10,0
m_noesp:  db "The modem does not answer",13,10,0
FIXINIT equ $-fixbuf
        ds FIXROWS*1280-FIXINIT
fixend:
;         ; строки под областью прокрутки — картинкой (text.inc)
PEND:                           ; конец программы: ниже 8000h
