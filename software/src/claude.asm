; CLAUDE.COM — разговор с Claude (Anthropic) через Wi-Fi модем.
;
;   CLAUDE        разговор по CLAUDE.INI
;   CLAUDE ?      справка
;
; МОДЕМ — за портами 28h-2Dh (UART 16550, doc/MODEM.md), как у TERM.COM и
; IRC.COM. Модем только снимает TLS: набор хост:443 — туннель (doc/MODEM.md,
; «TLS-туннель»). HTTP, JSON, поток событий API и сам разговор — здесь. Ход
; разговора — одно соединение: ATDT хост:443, по CONNECT — запрос POST
; /v1/messages со всем разговором (API ничего не помнит), ответ — поток
; событий (stream), текст — из content_block_delta. Сервер закрывает
; соединение (Connection: close), модем говорит NO CARRIER — ход кончился.
;
; РАЗГОВОР — на квазидиске, за историей ленты (тот же кусок KDHIST): реплики
; подряд готовым JSON, каждая — {"role":...,"content":"..."} и запятая.
; Строки в нём уже экранированы так, как их ждёт API: ответ кладётся, как
; пришёл, вопрос — в UTF-8 с \" и \\. Не влезает — забываются самые старые
; пары реплик. Размышления модели выключены (thinking: disabled): иначе их
; блоки с подписями пришлось бы хранить и возвращать без изменений.
;
; ЭКРАН (режим 512, 80x25, шрифт и рисование — общие с TERM.COM):
;   строки 0..22 — лента: вопрос «> ...» серым, ответ белым, по словам;
;   строка 23    — состояние: модель и что со связью;
;   строка 24    — ввод.
;
; КЛАВИШИ: ВК — спросить; влево, вправо, ↖, ЗБ, СТР — правка; вверх и вниз
; — история ввода; АР2 — стереть строку; УС+стрелки — листать ленту; УС+L
; — новый разговор; УС+4 — прервать ответ; УС+1 — справка; УС+5 — меню;
; УС+Q — в ОС.
;
; ФАЙЛЫ на текущем диске. CLAUDE.INI — настройка, читается при входе:
;   KEY sk-ant-...             ключ API, без него не спросить
;   MODEL claude-haiku-5-5     модель (так и без строки)
;   HOST api.anthropic.com     сервер (так и без строки)
; CLAUDE.HIS — история ввода, пишется при выходе, читается при входе.
;
; Сборка: npm run claude (asm80, I8080) -> sw/CLAUDE.COM. Проверка —
; tools/test_claude.py: эмулятор 8080, модем и подставной API в одном процессе.

BDOS    equ 5
TAIL    equ 80h
        .include vector.inc

EXITKEY equ 11h                 ; УС+Q (по месту клавиши: на РУС это Я)
HUPKEY  equ 0FFh                ; УС+\ и УС+R — обычные коды
XMKEY   equ 0FFh
HISTMAX equ 16
RMAX    equ 1024                ; строка от сервера: событие потока
IMAX    equ 200                 ; строка ввода
fbuf    equ 8000h               ; запись файла — при ОС, 8000h-93FFh ничьи
lb      equ 8080h               ; строка файла — тоже при ОС
HBUFSZ  equ 384                 ; история ввода
KDHIST  equ 32                  ; КБ куска: история ленты (16000 байт) и разговор
KDNEED  equ 75                  ; КБ квазидисков C: и D: (kd.inc): копия ОС, экран под окнами, кусок
DIRBUF  equ 8000h               ; каталог квазидиска с суммами — при ОС, 8000h-93FFh ничьи
MSGBOT  equ 22                  ; низ ленты
FIXROWS equ 2                   ; под лентой — строка состояния и ввода
TOPGAP  equ 6                   ; запасные 6 строк растра — над строкой 0: две неподвижные
                                ; строки под лентой при прокрутке не дрогнут (text.inc)
A_TEXT  equ 02h                 ; серый на чёрном
A_NICK  equ 03h                 ; белый
A_INFO  equ 01h                 ; бирюзовый
A_BAR   equ 07h
CONV    equ 16000               ; разговор — в куске за историей ленты
CMAX    equ 32768-CONV-1200     ; дальше ответ не копится: запас на строку события
CROOM   equ 6000                ; столько свободно перед вопросом, иначе старое — прочь
NMSG    equ 40                  ; реплик в разговоре

        .org 100h

        jmp start
        ds 200h-$               ; шрифт — с начала страницы (страница на строку)
        .include font6x10.inc
start:  lxi h,0
        dad sp
        shld oldsp
        lxi sp,stack
        lda TAIL                ; CLAUDE ? — справка и в ОС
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
        lda apikey
        ora a
        lxi h,v_nokey
        jz st2
        lxi h,v_hello
st2:    call info
        jmp mainlp

fatal:  call puts
        lhld oldsp
        sphl
        ret

        .include modem.inc
        .include kd.inc
        .include kdchk.inc
        .include os.inc
; Выход (УС+Q, меню): идёт ход — сперва прервать; в ОС — когда трубка
; положена.
qstep:  lda cstate
        ora a
        jnz tcancel
        lda hupst
        ora a
        rnz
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
; Сообщение HL и пробел: дальше — подробности.
infosp: call info
        mvi a,' '
; Знак A, регистры целы.
pch:    push h
        push d
        push b
        call putc
        pop b
        pop d
        pop h
        ret

; Ответ — по словам: знак шрифта A (10 — новая строка) копится в слове,
; слово встаёт целиком, если влезает в строку, иначе — с новой. Слово
; длиной в строку — как есть.
wout:   cpi 10
        jz wo_nl
        cpi ' '
        jz wo_sp
        mov c,a
        lda wwn
        mov e,a
        mvi d,0
        lxi h,wword
        dad d
        mov m,c
        inr a
        sta wwn
        cpi 79
        rc
        jmp wflush
wo_sp:  call wflush
        lda wrapn
        ora a
        rnz                     ; строка полна: пробел ушел бы в начало следующей
        lda col
        ora a
        rz                      ; строку с пробела не начинать
        mvi a,' '
        jmp pch
wo_nl:  call wflush
        xra a
        sta col
        sta wrapn
        jmp lf
; Слово — на экран: не влезает в строку — с новой.
wflush: lda wwn
        ora a
        rz
        mov b,a
        lda col
        add b
        cpi 81
        cnc mline
        lxi h,wword
        lda wwn
        mov b,a
wf1:    mov a,m
        call pch
        inx h
        dcr b
        jnz wf1
        xra a
        sta wwn
        ret

; Строка JSON с HL (за открывающей кавычкой) — на экран по словам, до
; закрывающей кавычки или нуля. \n — новая строка, \uXXXX и UTF-8 — через
; fromuni, значки (вне BMP) — «*».
jshow:  mov a,m
        ora a
        rz
        inx h
        cpi 22h                 ; "
        rz
        cpi 5Ch                 ; \
        jz js_esc
        cpi 80h
        cnc u8dec
js_ch:  push h
        call wout
        pop h
        jmp jshow
js_esc: mov a,m
        ora a
        rz
        inx h
        cpi 'n'
        mvi c,10
        jz js_c
        cpi 't'
        mvi c,' '
        jz js_c
        cpi 'u'
        jz js_u
        cpi 'r'
        jz jshow
        cpi 'b'
        jz jshow
        cpi 'f'
        jz jshow
        mov c,a                 ; \" \\ \/ — сам знак
js_c:   mov a,c
        jmp js_ch
js_u:   call hex4               ; DE — знак, HL — за цифрами
        mov a,d
        ani 0FCh
        cpi 0DCh
        jz jshow                ; вторая половина суррогатной пары — уже «*»
        cpi 0D8h
        mvi a,'*'
        jz js_ch
        push h
        xchg
        call fromuni
        pop h
        jmp js_ch

; 4 шестнадцатеричные с HL -> DE, HL — за ними (не цифра — там и стоп).
hex4:   lxi d,0
        mvi b,4
hx1:    mov a,m
        call hexd
        rc
        inx h
        push h
        xchg
        dad h
        dad h
        dad h
        dad h
        ora l
        mov l,a
        xchg
        pop h
        dcr b
        jnz hx1
        ret
; Шестнадцатеричная A -> 0..15; CY — не она.
hexd:   cpi '0'
        rc
        cpi '9'+1
        jnc hd_a
        sui '0'
        ret
hd_a:   ori 20h                 ; строчные
        cpi 'a'
        rc
        cpi 'f'+1
        cmc
        rc
        sui 'a'-10
        ret

; UTF-8: ведущий A, продолжения — с HL -> знак шрифта A, HL — за ними.
; Оборвалась — «?», и этот байт — заново.
u8dec:  mov b,a
        cpi 0C0h
        jc ud_q
        mvi c,1
        mvi d,1Fh
        cpi 0E0h
        jc ud1
        mvi c,2
        mvi d,0Fh
        cpi 0F0h
        jc ud1
        mvi c,3
        mvi d,07h
ud1:    mov a,d
        sta u8m
        ana b
        push h
        mov l,a
        mvi h,0
        shld u8v
        pop h
ud2:    mov a,m
        mov b,a
        ani 0C0h
        cpi 80h
        jnz ud_q
        inx h
        mov a,b
        ani 3Fh
        push h
        lhld u8v
        dad h
        dad h
        dad h
        dad h
        dad h
        dad h
        ora l
        mov l,a
        shld u8v
        pop h
        dcr c
        jnz ud2
        lda u8m
        cpi 07h
        mvi a,'*'
        rz                      ; четыре байта — значки
        push h
        lhld u8v
        call fromuni
        pop h
        ret
ud_q:   mvi a,'?'
        ret

; ---------------------------------------------------------------- разговор
; Реплики на квазидиске (kdhp, kdha + CONV), clen байт; moff — где
; начинается каждая. Пишется через abuf: kdput пишет словами, так что кусок
; добивается до чётного, а лишний байт перепишет следующий.

; Байт A — в разговор; дальше CMAX — мимо (cfull).
cput:   mov c,a
        lhld clen
        lxi d,-CMAX
        dad d
        jc cp_full
        mov a,c
; Байт A — без проверки места: хвост реплики.
cputf:  mov c,a
        lda abn
        mov e,a
        mvi d,0
        lxi h,abuf
        dad d
        mov m,c
        inr a
        sta abn
        lhld clen
        inx h
        shld clen
        cpi 128
        rc
        jmp cflush
cp_full: mvi a,1
        sta cfull
        ret

; abuf — на квазидиск.
cflush: lda abn
        ora a
        rz
        inr a                   ; чётное
        ani 0FEh
        mov c,a
        mvi b,0
        lhld cwr
        call cdst
        lxi h,abuf
        di
        call kdput
        ei
        lda abn
        mov e,a
        mvi d,0
        lhld cwr
        dad d
        shld cwr
        xra a
        sta abn
        ret
; Место HL в разговоре -> DE на квазидиске, банк — в kdbank.
cdst:   lxi d,CONV
        dad d
        xchg
        lhld kdha
        dad d
        xchg
        lda kdhp
        sta kdbank
        ret

; Строка HL (до нуля) — в разговор; cputsf — без проверки места.
cputs:  mov a,m
        ora a
        rz
        push h
        call cput
        pop h
        inx h
        jmp cputs
cputsf: mov a,m
        ora a
        rz
        push h
        call cputf
        pop h
        inx h
        jmp cputsf

; Новая реплика: moff[mcnt] = clen.
cmsg:   lda mcnt
        add a
        mov e,a
        mvi d,0
        lxi h,moff
        dad d
        xchg
        lhld clen
        xchg
        mov m,e
        inx h
        mov m,d
        lda mcnt
        inr a
        sta mcnt
        ret

; Знак шрифта A — в разговор строкой JSON: кириллица — UTF-8, " и \ —
; через \, псевдографика — «?».
cenc:   cpi 22h
        jz ce_esc
        cpi 5Ch
        jz ce_esc
        cpi 80h
        jc cput
        cpi 0F0h                ; Ё
        jz ce_yo
        cpi 0F1h                ; ё
        jz ce_yo2
        cpi 0B0h
        jc ce_a
        cpi 0E0h
        jc ce_q
        cpi 0F0h
        jnc ce_q
        sui 60h                 ; р..я — D1h, 80h+
        mvi b,0D1h
        jmp ce2
ce_a:   adi 10h                 ; А..п — D0h, 90h+
        mvi b,0D0h
ce2:    push psw
        mov a,b
        call cput
        pop psw
        jmp cput
ce_yo:  mvi a,81h
        mvi b,0D0h
        jmp ce2
ce_yo2: mvi a,91h
        mvi b,0D1h
        jmp ce2
ce_q:   mvi a,'?'
        jmp cput
ce_esc: push psw
        mvi a,5Ch
        call cput
        pop psw
        jmp cput

; Разговор, без последней запятой, — модему, кусками через rline.
csend:  lhld clen
        dcx h
        shld cs_n
        lxi h,0
        shld cs_i
cs1:    lhld cs_n
        xchg
        lhld cs_i
        mov a,e                 ; BC — сколько осталось, не больше 128
        sub l
        mov c,a
        mov a,d
        sbb h
        mov b,a
        ora c
        rz
        call c128
        push b
        lhld cs_i
        call cdst
        lxi h,rline
        di
        call kdget
        ei
        pop b
        push b
        lxi h,rline
cs4:    mov a,m
        call tx
        inx h
        dcx b
        mov a,b
        ora c
        jnz cs4
        pop b
        lhld cs_i
        dad b
        shld cs_i
        jmp cs1
; BC — не больше 128.
c128:   mov a,b
        ora a
        jnz c128a
        mov a,c
        cpi 128
        rc
c128a:  lxi b,128
        ret

; Две самые старые реплики (вопрос и ответ) — прочь: остальное — к
; началу; реплик меньше трёх — весь разговор.
cdrop:  lda mcnt
        cpi 3
        jc cclear
        lhld moff+4
        shld cd_d
        lxi h,0
        shld cs_i               ; куда
cd1:    lhld cd_d               ; откуда: cs_i + cd_d
        xchg
        lhld cs_i
        dad d
        xchg
        lhld clen
        mov a,l
        sub e
        mov c,a
        mov a,h
        sbb d
        mov b,a
        ora c
        jz cd5
        call c128
        push b
        xchg
        call cdst
        lxi h,rline
        di
        call kdget
        ei
        pop b
        push b
        inx b                   ; kdput — словами
        mov a,c
        ani 0FEh
        mov c,a
        lhld cs_i
        call cdst
        lxi h,rline
        di
        call kdput
        ei
        pop b
        lhld cs_i
        dad b
        shld cs_i
        jmp cd1
cd5:    lhld cd_d               ; clen -= d
        xchg
        lhld clen
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a
        shld clen
        shld cwr
        lda mcnt                ; moff[i] = moff[i+2] - d
        sui 2
        sta mcnt
        mov b,a
        lxi h,moff
cd6:    mov a,b
        ora a
        rz
        push b
        push h
        lxi d,4
        dad d
        mov e,m
        inx h
        mov d,m
        lhld cd_d
        mov a,e
        sub l
        mov e,a
        mov a,d
        sbb h
        mov d,a
        pop h
        mov m,e
        inx h
        mov m,d
        inx h
        pop b
        dcr b
        jmp cd6

cclear: lxi h,0
        shld clen
        shld cwr
        xra a
        sta mcnt
        sta abn
        ret

; Перед вопросом: свободно не меньше CROOM и реплик не больше NMSG-2.
cspace: lda mcnt
        cpi NMSG-2
        jnc cr1
        lhld clen
        lxi d,CROOM-CMAX
        dad d
        rnc
cr1:    lda mcnt
        ora a
        rz
        call cdrop
        lda cdropn
        ora a
        jnz cspace
        inr a
        sta cdropn
        lxi h,v_drop
        call info
        jmp cspace

; ---------------------------------------------------------------- от модема
; Байт от модема: тело кусками (chunked) — сперва через dechunk.
rxbyte: mov c,a
        lda chunked
        ora a
        mov a,c
        jz linebyte
; Кусочная передача: размер в шестнадцатеричном (и «;...»), CR LF, байты,
; CR LF; размер 0 — кусков больше нет, дальше — как есть.
        lda chs
        cpi 1
        jz dch_d
        cpi 3
        mov a,c
        jz linebyte
        lda chs
        cpi 2
        jz dch_e
        mov a,c                 ; строка размера
        cpi 10
        jz dch_lf
        cpi 13
        rz
        cpi ';'
        jz dch_x
        lda chx
        ora a
        rnz
        mov a,c
        call hexd
        rc
        lhld chn
        dad h
        dad h
        dad h
        dad h
        ora l
        mov l,a
        shld chn
        ret
dch_x:  mvi a,1
        sta chx
        ret
dch_lf: xra a
        sta chx
        lhld chn
        mov a,h
        ora l
        mvi a,3
        jz dch_s
        mvi a,1
dch_s:  sta chs
        ret
dch_d:  mov a,c
        call linebyte
        lhld chn
        dcx h
        shld chn
        mov a,h
        ora l
        rnz
        mvi a,2
        sta chs
        ret
dch_e:  mov a,c                 ; CR LF за куском
        cpi 10
        rnz
        xra a
        sta chs
        lxi h,0
        shld chn
        ret

; Байт строки: до LF, CR — мимо; длиннее RMAX — обрезана (rover).
linebyte:
        cpi 13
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
        jnc lb_full
        mov m,c
        inx h
        shld rpos
        ret
lb_full: mvi a,1
        sta rover
        ret
rxl:    call rxline
        lxi h,rline
        shld rpos
        xra a
        sta rover
        ret

; Строка целиком — по тому, где сейчас ход: 1 — набор, 2 — заголовки
; ответа, 3 — поток событий, 4 — тело ошибки.
rxline: lhld rpos
        mvi m,0                 ; нуль за строкой — для сравнений
        lda cstate
        ora a
        jnz rxc
        lxi h,w_conn            ; ход прерван, а набор состоялся — трубку
        call lpref
        rnz
        mvi a,1
        sta hupreq
        ret
rxc:    lxi h,w_nocar
        call lpref
        jz tend
        lda cstate
        cpi 1
        jz rx_dial
        cpi 2
        jz rx_head
        lda rover
        ora a
        rnz                     ; обрезанная — не разбирать
        lda cstate
        cpi 3
        jz rx_sse
        lxi h,rline             ; 4: тело ошибки
        jmp jerr
rx_dial:
        lxi h,w_conn
        call lpref
        jz sendreq
        lxi h,w_noans
        call lpref
        jz rx_fail
        lxi h,w_err
        call lpref
        rnz
rx_fail:
        lxi h,v_fail
        call infosp
        lxi h,rline
        call pstr
        mvi a,1
        sta errshown
        jmp tend

; Заголовки ответа: код, кусочная передача; пустая строка — тело.
rx_head:
        lda rline
        ora a
        jz rh_end
        lxi h,w_http
        call lpref
        jz rh_stat
        lxi h,rline
        lxi d,w_chunk
        call sfind
        rc
        mvi a,1
        sta hchunk
        ret
rh_stat:
        lxi h,rline+9           ; «HTTP/1.1 200 OK»
        lxi d,hcode
        mvi b,3
rhs1:   mov a,m
        stax d
        inx h
        inx d
        dcr b
        jnz rhs1
        xra a
        stax d
        ret
rh_end: lda hchunk
        sta chunked
        xra a
        sta chs
        sta chx
        lxi h,0
        shld chn
        lxi h,hcode             ; 200 — поток событий, иначе — ошибка
        lxi d,w_200
        call sfind
        mvi a,3
        jnc rhe1
        mvi a,4
rhe1:   sta cstate
        ret

; Событие потока: «data: {...}».
rx_sse: lxi h,w_data
        call lpref
        rnz
        lxi h,rline
        lxi d,w_delta
        call sfind
        jnc sse_t
        lxi h,rline
        lxi d,w_mdelta
        call sfind
        jnc sse_s
        lxi h,rline
        lxi d,w_errev
        call sfind
        rc
        lxi h,rline
        jmp jerr
sse_t:  lxi d,w_text            ; HL — за типом события
        call sfind
        rc
        push h
        call cstore
        pop h
        mvi a,A_NICK
        sta attr
        jmp jshow
sse_s:  lxi h,rline             ; конец ответа: почему
        lxi d,w_maxt
        call sfind
        lxi h,v_maxtok
        jnc sse_i
        lxi h,rline
        lxi d,w_refu
        call sfind
        rc
        lxi h,v_refuse
sse_i:  push h
        call wflush
        pop h
        jmp info

; Ошибка от API: текст из «"message":"...» — в ленту.
jerr:   lxi d,w_msg
        call sfind
        rc
        push h
        call wflush
        lxi h,v_apierr
        call infosp
        mvi a,1
        sta errshown
        pop h
        jmp jshow

; Строка JSON с HL (за кавычкой) — в разговор как есть, до закрывающей
; кавычки; первая в ходе — сперва открывает реплику ответа. Места нет —
; кусок мимо целиком: полкуска могли бы разорвать «\».
cstore: lda astart
        ora a
        jnz cst0
        push h
        call cmsg
        lxi h,j_ass
        call cputs
        pop h
        mvi a,1
        sta astart
cst0:   push h
        lhld clen
        lxi d,-CMAX
        dad d
        pop h
        jnc cst1
        mvi a,1
        sta cfull
        ret
cst1:   mov a,m
        ora a
        rz
        cpi 22h
        rz
        inx h
        push h
        push psw
        call cputf
        pop psw
        pop h
        cpi 5Ch
        jnz cst1
        mov a,m                 ; знак за «\» — тоже, какой бы ни был
        ora a
        rz
        inx h
        push h
        call cputf
        pop h
        jmp cst1

; Строка с HL ищется в строке DE... наоборот: в HL (до нуля) — строка DE.
; Нашлась — CY = 0, HL — за ней; нет — CY.
sfind:  push h
        push d
sf1:    ldax d
        ora a
        jz sf_ok
        cmp m
        jnz sf_no
        inx h
        inx d
        jmp sf1
sf_ok:  pop d
        pop psw                 ; начало — прочь
        ora a
        ret
sf_no:  pop d
        pop h
        mov a,m
        ora a
        stc
        rz
        inx h
        jmp sfind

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
w_http:  db "HTTP/",0
w_chunk: db "chunked",0
w_200:   db "200",0
w_data:  db "data: ",0

; ---------------------------------------------------------------- строки внизу
; Строка состояния: модель слева, связь справа.
drawbar:
        xra a
        sta bardirty
        call rflush
        call cuoff
        call lbclr
        lxi h,lbuf+1
        lxi d,s_claude
        call lbcat
        mvi m,' '
        inx h
        lxi d,model
        call lbcat
        lda sboff               ; листаем — «назад N»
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
        lxi h,v_sidle
        ora a
        jz db10
        lxi h,v_sdial
        dcr a
        jz db10
        lxi h,v_swait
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
s_claude: db "Claude",0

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

; Строка ввода: «> » белым, текст — серым, видна часть с курсором.
drawin: xra a
        sta indirty
        call rflush
        call cuoff
        call lbclr
        mvi a,'>'
        sta lbuf
        mvi a,2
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
; Окна по заявке: 1 — справка, 4 — прервать ответ, 5 — меню.
uirun:  mov b,a
        xra a
        sta uireq
        mov a,b
        cpi 5
        jz ui_menu
        cpi 4
        jz tcancel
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
        jz k_new
        cpi 01h
        jz tcancel
        cpi 02h
        jz ui_quit
        cpi 10h
        jz ui_keys
        cpi 11h
        jz ui_about
        ret

menus:  dw v_bar1, mn1
        dw v_bar2, mn2
        dw 0, 0
mn1:    db 3
        dw v_m11, v_m12, v_m13
mn2:    db 2
        dw v_m21, v_m22

; ---------------------------------------------------------------- история ленты
; Строки ленты — на квазидиске (третий кусок, KDHIST КБ), кольцом по HLEN:
; знак и цвет на колонку, 160 байт. Строку копит pchook (rowbuf), кончилась
; (lf) — lfhook кладёт её в кольцо. УС+стрелки листают: ↑ ↓ — по строке,
; ← → — по странице; пока листаем, модем не читается (строки ждут в нём),
; любая другая клавиша — назад к живой ленте.
HLEN    equ 100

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
        mov a,c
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
        cpi 13
        jz k_enter
        cpi 8
        jz k_bs
        cpi 7Fh
        jz k_bs
        cpi 1Bh
        jz k_clr
        cpi 0Ch                 ; УС+L — новый разговор
        jz k_new
        cpi 05h                 ; УС+E — в конец
        jz k_end
        cpi 20h
        rc                      ; F1..F5 (FEh, FFh n) и прочие — мимо
        cpi 0FEh
        rnc
        jmp insch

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

; УС+L: разговор — заново, лента — чистая.
k_new:  lda cstate
        ora a
        lxi h,v_busy
        jnz info
        call cclear
        call k_cls
        lxi h,v_new
        jmp info

; ВК: вопрос — в историю ввода, в разговор и в ленту, потом набор.
k_enter:
        lda ilen
        ora a
        rz
        lda cstate
        ora a
        lxi h,v_busy
        jnz info
        lda apikey
        ora a
        lxi h,v_nokey
        jz info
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
        sta cdropn
        lda hcnt
        sta hidx
        call cspace
        lhld clen
        shld cmark
        lda mcnt
        sta nmark
        call cmsg
        lxi h,j_user
        call cputs
        lxi h,ibuf
kq1:    mov a,m
        ora a
        jz kq2
        push h
        call cenc
        pop h
        inx h
        jmp kq1
kq2:    lxi h,j_end
        call cputsf
        call cflush
        call wflush
        call mline
        mvi a,A_NICK
        sta attr
        lxi h,s_gt
        call pstr
        mvi a,A_TEXT
        sta attr
        lxi h,ibuf              ; вопрос — по словам, как ответ
kq3:    mov a,m
        ora a
        jz kq4
        inx h
        push h
        call wout
        pop h
        jmp kq3
kq4:    call wflush
        call mline
        xra a
        sta astart
        sta cfull
        sta errshown
        jmp dial
s_gt:   db "> ",0

; ---------------------------------------------------------------- соединение
dial:   lxi h,s_atdt
        call txs
        lxi h,host
        call txs
        lxi h,s_443
        call txs
        mvi a,1
        sta cstate
        sta bardirty
        ret
s_atdt: db "ATDT ",0
s_443:  db ":443",13,0

; CONNECT: запрос. Тело — j_b1 модель j_b2 j_sys j_b3 разговор j_b4, длина
; — заранее (Content-Length).
sendreq:
        mvi a,2
        sta cstate
        sta bardirty
        xra a
        sta hchunk
        sta chunked
        mvi a,'?'
        sta hcode
        lxi h,0
        shld blen
        lxi h,j_b1
        call bladd
        lxi h,model
        call bladd
        lxi h,j_b2
        call bladd
        lxi h,j_sys
        call bladd
        lxi h,j_b3
        call bladd
        lxi h,j_b4
        call bladd
        lhld clen               ; разговор без последней запятой
        dcx h
        xchg
        lhld blen
        dad d
        shld blen
        lxi h,s_h1
        call txs
        lxi h,host
        call txs
        lxi h,s_h2
        call txs
        lxi h,apikey
        call txs
        lxi h,s_h3
        call txs
        lhld blen
        call txdec
        lxi h,s_h4
        call txs
        lxi h,j_b1
        call txs
        lxi h,model
        call txs
        lxi h,j_b2
        call txs
        lxi h,j_sys
        call txs
        lxi h,j_b3
        call txs
        call csend
        lxi h,j_b4
        jmp txs
bladd:  call strlen
        lhld blen
        dad d
        shld blen
        ret
s_h1:   db "POST /v1/messages HTTP/1.1",13,10,"Host: ",0
s_h2:   db 13,10,"x-api-key: ",0
s_h3:   db 13,10,"anthropic-version: 2023-06-01",13,10
        db "content-type: application/json",13,10
        db "Connection: close",13,10
        db "Content-Length: ",0
s_h4:   db 13,10,13,10,0

; HL — модему десятичным, без нулей впереди.
txdec:  mvi b,0
        lxi d,-10000
        call txd1
        lxi d,-1000
        call txd1
        lxi d,-100
        call txd1
        lxi d,-10
        call txd1
        mov a,l
        adi '0'
        jmp tx
txd1:   mvi c,'0'
txd2:   push h
        dad d
        jnc txd3                ; ниже нуля — цифра готова
        inx sp
        inx sp
        inr c
        jmp txd2
txd3:   pop h
        mov a,c
        cpi '0'
        jnz txd4
        mov a,b
        ora a
        rz
        mvi a,'0'
txd4:   mvi b,1
        jmp tx

; Ход кончился (NO CARRIER, отказ, отмена): ответ есть — закрыть реплику в
; разговоре; нет — вопрос из разговора прочь (в истории ввода он остался).
tend:   lda cstate
        ora a
        rz
        call wflush
        lda astart
        ora a
        jz te_n
        lxi h,j_end
        call cputsf
        call cflush
        jmp te9
te_n:   lhld cmark
        shld clen
        shld cwr
        lda nmark
        sta mcnt
        xra a
        sta abn
        lda errshown
        ora a
        jnz te8
        lda cstate
        cpi 4
        jnz te7
        lxi h,v_http
        call infosp
        lxi h,hcode
        call pstr
        jmp te8
te7:    lxi h,v_noans
        call info
te8:    lxi h,v_again
        call info
te9:    call mline
        xra a
        sta cstate
        sta chunked
        sta astart
        sta errshown
        mvi a,A_TEXT
        sta attr
        mvi a,1
        sta bardirty
        ret

; УС+4: ход — прервать, трубку.
tcancel:
        lda cstate
        ora a
        rz
        mvi a,1
        sta hupreq
        call wflush
        lxi h,v_cut
        call info
        mvi a,1
        sta errshown
        jmp tend

; Трубку — секунда тишины, +++, секунда, ATH.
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
        ret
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

; Строка CLAUDE.INI: KEY, MODEL, HOST.
iniline:
        mov a,m
        ora a
        rz
        cpi ';'
        rz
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
        lxi h,k_key
        lxi d,cword
        call streqi
        pop h
        lxi d,apikey
        mvi b,127
        jz scp1
        push h
        lxi h,k_model
        lxi d,cword
        call streqi
        pop h
        lxi d,model
        mvi b,47
        jz scp1
        push h
        lxi h,k_host
        lxi d,cword
        call streqi
        pop h
        lxi d,host
        mvi b,63
        jz scp1
        ret
k_key:   db "KEY",0
k_model: db "MODEL",0
k_host:  db "HOST",0

; HL -> DE, не больше B знаков, с нулём.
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

upc:    cpi 'a'
        rc
        cpi 'z'+1
        rnc
        sui 20h
        ret

; Длина строки HL -> DE, HL цел.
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

iniload:
        lxi h,n_ini
        lxi d,iniline
        jmp fload
n_ini:  db "CLAUDE  INI"
n_his:  db "CLAUDE  HIS"

; Строка CLAUDE.HIS: H — строка истории ввода.
hisline:
        mov a,m
        inx h
        cpi 'H'
        rnz
        xchg                    ; в ibuf — и в историю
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

; История ввода -> CLAUDE.HIS.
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
        lxi h,hbuf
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
BBCURSOR equ 1                  ; blit.inc: курсор мыши — стрелка блиттера
BBBUF   equ 80                  ; blit.inc: байт команд до записи в кольцо
bb_buf  equ runbuf              ; цепочка знаков main-экрана (80 байт) при окнах свободна: rflush сделан до uienter
BLITWIN equ 1                   ; окна через блиттер (blit.inc), если он есть; иначе копия экрана на квазидиск
        .include win.inc
        .include blit.inc
        .include clastr.inc

m_nokd:     db "No quasi-disk with a MicroDOS directory at port 10h",13,10,0
m_badso:    db "CLAUDE needs MicroDOS T-72 or RDS: this OS lives in screen memory (C000h)",13,10,0
m_kdfree:   db "Quasi-disks: C: ",0
m_kdd:      db ", D: ",0
m_kdfr:     db " KB free",0
m_kdno:     db "no MicroDOS disk",0
m_kdneed:   db ", needed ",0
m_kb:       db " KB",0
m_kdkb:     db " KB: 32, 32 and 11, each within one 64 KB bank",13,10,0
m_nobrd:  db "No modem: no UART 16550 at port 28h",13,10,0
m_noesp:  db "The modem does not answer",13,10,0
m_bye:    db 13,10,"CLAUDE: back to the OS",13,10,0
m_atcl:   db "AT*CL",13,0
m_help:   db "CLAUDE - chat with Claude (Anthropic) over the modem at ports 28h-2Dh (16550)",13,10
          db "CLAUDE.INI: KEY sk-ant-...  MODEL claude-haiku-5-5  HOST api.anthropic.com",13,10
          db 82h,8Ah," - ask, up/down - input history, ",80h,90h,"2 - clear the line,",13,10
          db 93h,91h,"+up/down, ",93h,91h,"+left/right - scroll the feed, ",93h,91h,"+L - new chat,",13,10
          db 93h,91h,"+4 - stop the answer, ",93h,91h,"+1 help, ",93h,91h,"+5 menu, ",93h,91h,"+Q exit",13,10,0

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
; разговор
cstate: db 0                    ; 0 — модем в командах, 1 — набор, 2 — заголовки, 3 — поток, 4 — ошибка
u8m:    db 0
u8v:    dw 0
bardirty: db 1
bstate: db 0FFh
indirty:  db 1
apikey: ds 128
model:  db "claude-haiku-5-5",0
        ds 48-17
host:   db "api.anthropic.com",0
        ds 64-18
cword:  ds 11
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
wwn:    db 0
clen:   dw 0
cwr:    dw 0
abn:    db 0
mcnt:   db 0
cmark:  dw 0
nmark:  db 0
astart: db 0
cfull:  db 0
cdropn: db 0
cd_d:   dw 0
cs_i:   dw 0
cs_n:   dw 0
blen:   dw 0
hchunk: db 0
chunked: db 0
chs:    db 0
chx:    db 0
chn:    dw 0
hcode:  ds 4
errshown: db 0
rover:  db 0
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
fcb:    ds 36
lbuf:   ds 81
        ds 192
stack:
; Без места в файле:
rline:  ds RMAX
ibuf:   ds IMAX+1
hbuf:   ds HBUFSZ
abuf:   ds 130
moff:   ds NMSG*2
wword:  ds 80
rowbuf: ds 160                  ; строка ленты, что пишется: знаки, цвета
rowv:   ds 160                  ; строка истории для экрана
fixbuf: ds FIXROWS*1280         ; строки под областью прокрутки — картинкой (text.inc)
PEND:                           ; конец программы: ниже 8000h
