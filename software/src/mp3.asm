; MP3.COM — проигрыватель платы ComboLite с «Вектора»: список дорожек папки
; music на SD-карте платы и её подпапок, курсор, играть, стоп, режим,
; громкость.
;
;   MP3                     список и проигрыватель
;   MP3 ?                   справка
;
; ПРОИГРЫВАТЕЛЬ — порт 3Ch (fw/pcm_play.h): запись — почта ESP (01h..7Fh —
; дорожка N один раз, 81h..FEh — по кругу, 00h — стоп, 80h и адрес блока —
; длинная команда, здесь только 04h, громкость), чтение — состояние: разряд 0
; — почта не забрана, 1 — играет, 2 — ошибка, 3 — проигрыватель есть,
; 4 — длинная команда исполнена (переключается), 7..6 — нули. Паузы у
; проигрывателя нет: пробел — стоп.
;
; ИМЕНА ДОРОЖЕК — через канал платы (порты 28h-2Dh, fw/vchan.h), как у
; SETUP.COM: очистка и AT*CL — канал в кадры, запросы TRACKS (сколько, что
; играет, громкость) и TNAME (имя N в CP866 кусками по 30 байт). Порядок —
; тот же, что у почты: N-й по алфавиту файл папки. Список читается при входе
; и из меню; на выходе очистка возвращает модем. Соединение модема (TERM.COM
; вышел, не положив трубку) на это время ждёт в ESP — MP3 его не трогает.
;
; ПАПКИ (18.11.2026, запросы DIR, ENAME, PLAY, MODE, NOW — fw/vchan.h): у
; платы своя текущая папка проигрывателя, номера дорожек 1..127 — в ней.
; Список: сверху «..» (кроме самой music), подпапки, ниже дорожки. ВК на
; папке — войти, на «..» или ЗБ — наверх, курсор встаёт на папку, из
; которой вышли. Дорожку пускает запрос PLAY с режимом, и «подряд» ведёт
; плата сама: папку с подпапками вглубь. Что играет, MP3 спрашивает раз в
; полсекунды (NOW): играющая может быть и в другой папке — тогда в строке
; состояния её путь. Прошивка без папок отвечает на DIR «нет такого
; запроса» — тогда плоский список TRACKS, и очередь, как прежде, ведёт MP3.
;
; РЕЖИМЫ (ТАБ): одна — дорожка один раз; одна по кругу — почта 80h + N;
; подряд — кончилась — следующая, после последней стоп; все по кругу —
; после последней первая. С папками «подряд» и «все по кругу» играют папку
; с подпапками; режим уходит плате и при смене (MODE). Без папок: режим
; «одна по кругу» уходит в почту при запуске дорожки, остальные действуют,
; когда дорожка кончится (разряд 1 погас).
;
; ВЫХОД (АР2, УС+Q) — музыка играет дальше: ESP играет сама.
;
; ЭКРАН (режим 512, 80x25, шрифт, рисование и окна — общие с GOPHER.COM):
;   строки 0..23 — «..» с путём папки, подпапки (имя и «/»), дорожки:
;                   номер, «>» у играющей, имя;
;   строка 24    — что играет и сколько, режим, громкость.
;
; Сборка: npm run mp3 (asm80, I8080) -> sw/MP3.COM. Проверка —
; tools/test_mp3.py: эмулятор 8080, канал — настоящий fw/vchan.c, порт 3Ch —
; модель проигрывателя.

BDOS    equ 5
TAIL    equ 80h
        .include vector.inc

EXITKEY equ 11h                 ; УС+Q
HUPKEY  equ 0FFh
XMKEY   equ 0FFh
KDHIST  equ 0                   ; третьего куска квазидиска не нужно (kd.inc)
KDNEED  equ 43                  ; КБ квазидисков C: и D: (kd.inc): копия ОС и экран под окнами
DIRBUF  equ 8000h               ; каталог квазидиска с суммами — при ОС, 8000h-93FFh ничьи
FIXROWS equ 1                   ; под списком — строка состояния
TOPGAP  equ 0                   ; запасные 6 строк растра — под строкой 24 (text.inc)
SROWS   equ 24                  ; строк списка на экране
NAMEW   equ 72                  ; знаков имени (VCHAN_TNAME в fw/vchan.h)
TRKMAX  equ 127                 ; дорожек: почта 01h..7Fh
ENTMAX  equ 191                 ; записей папки: 64 подпапки и 127 дорожек
PATHW   equ 96                  ; знаков пути (VCHAN_PATH)
NRES    equ 8                   ; байт на имя, что держатся для оставшихся записей
PPCM    equ 3Ch
ST_MAIL equ 1
ST_PLAY equ 2
ST_ERR  equ 4
ST_RDY  equ 8
ST_SEQ  equ 10h
OP_TRACKS equ 5
OP_TNAME  equ 6
OP_DIR    equ 7
OP_ENAME  equ 8
OP_PLAY   equ 9
OP_MODE   equ 0Ah
OP_NOW    equ 0Bh
VS_OP     equ 1
VS_DEEP   equ 6
NOWGAP    equ 25                ; кадров между запросами NOW: полсекунды
A_TEXT  equ 02h                 ; серый на чёрном
A_LINK  equ 03h                 ; белый: играющая
A_TAG   equ 01h                 ; бирюзовый: номер, папки
A_SEL   equ 07h                 ; белый на бирюзовом: выбранная
A_BAR   equ 07h

        .org 100h

        jmp start
        ds 200h-$               ; шрифт — с начала страницы (страница на строку)
        .include font6x10.inc

start:  lxi h,0
        dad sp
        shld oldsp
        lxi sp,stack
        lda TAIL                ; «?» в хвосте — справка
        mov b,a
        lxi h,TAIL+1
st0:    mov a,b
        ora a
        jz st1
        mov a,m
        inx h
        dcr b
        cpi ' '
        jz st0
        cpi '?'
        lxi h,m_help
        jz fatal
st1:    in PPCM                 ; проигрыватель: 7..6 — нули, разряд 3 — есть
        mov b,a
        ani 0C0h
        lxi h,m_nopcm
        jnz fatal
        mov a,b
        ani ST_RDY
        lxi h,m_pcmoff
        jz fatal
        lxi h,m_read
        call puts
        call detect
        call diag
        call clmode             ; сразу за DIAG: между очистками модем успел бы
        xra a                   ; положить в очередь ПЛИС байты соединения TERM
        mvi b,1                 ; папки: DIR 0 — текущая папка платы
        call dload
        jnc st1d
        lxi h,m_noansw
        cpi VS_OP               ; прошивка без папок — плоский список
        jnz fatal
        call tload
        jnc st2
        lxi h,m_noansw
        ora a
        jz fatal
        lxi h,m_oldfw
        jmp fatal
st1d:   mvi a,1
        sta dirs
st2:    call oscheck            ; ОС не в видеопамяти (T-34 — в ней)
        call kdcheck            ; без ответа DIAG регистр квазидиска ОС неизвестен
        call minit
        call mpoll
        lda m_r
        sta m_lr
        lda m_c
        sta m_lc
        call takeover
        call uiinit
        lda dirs                ; папки: что играет — спросить
        ora a
        jz st3
        mvi a,1
        sta nfirst
        call nowupd
        jmp mainlp
st3:    lda nowtrk              ; играет — следить, когда кончится
        ora a
        jz mainlp
        mvi a,2
        sta ps
        jmp mainlp

; Сообщение HL на консоль и в ОС. Канал — снова модем (после AT*CL).
fatal:  push h
        mvi a,6
        out PFCR
        pop h
        call puts
        lhld oldsp
        sphl
        ret

        .include modem.inc
        .include kd.inc
        .include os.inc

leave:  mvi a,6                 ; очистка — канал снова модем
        out PFCR
        call mexit
        call giveback
        lxi h,m_bye
        call puts
        jmp 0                   ; тёплый старт: ОС поднимет CCP сама

        .include machine.inc

; ---------------------------------------------------------------- цикл
mainlp: call keys
        lda quit
        ora a
        jnz leave
        call dokeys
        call mdoc               ; мышь: указатель, щелчки, колесо
        lda uireq               ; окна — когда очередь клавиш разобрана
        ora a
        cnz uirun
        call pstep
        call render
        lda bardirty
        ora a
        cnz drawbar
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
        lda frames
        sta lastf
        ret

; ---------------------------------------------------------------- канал
; Канал — в кадры: очистка и AT*CL (fw/vchan.h).
clmode: mvi a,6
        out PFCR
        lxi h,m_atcl
        jmp txs

; Запрос A с B байтами данных из vqd. Ответ: rsplen, rspdat (modem.inc,
; request). Ответа ждать до ~8 с: TRACKS читает папку с карты. CY — нет.
vreq:   sta reqop
        mov a,b
        sta vqlen
        lda seq
        inr a
        sta seq
        mvi a,SYNC
        call tx
        lda seq
        mov c,a
        call tx
        lda reqop
        call txsum
        lda vqlen
        call txsum
        lxi h,vqd
        lda vqlen
        mov b,a
vq1:    mov a,b
        ora a
        jz vq2
        mov a,m
        call txsum
        inx h
        dcr b
        jmp vq1
vq2:    mov a,c
        call tx
        mvi c,8
vq3:    lxi d,0
vq4:    in PLSR
        rrc
        jc rx0                  ; первый байт есть — дальше как request
        dcx d
        mov a,d
        ora e
        jnz vq4
        dcr c
        jnz vq3
        stc
        ret

; Список дорожек без папок (старая прошивка): TRACKS, потом имена TNAME.
; CY — не вышло: A = 0 — плата не ответила, иначе — прошивка не знает
; запроса (старая или без проигрывателя).
tload:  mvi a,OP_TRACKS
        mvi b,0
        call vreq
        mvi a,0
        rc
        lda rspdat
        ora a
        jnz tl9
        lda rsplen
        cpi 4
        jc tl9
        lda rspdat+1
        cpi TRKMAX+1
        jc tl0
        mvi a,TRKMAX
tl0:    sta ntrk
        sta nent
        sta nrow
        xra a
        sta nfold
        sta updir
        sta depth
        lda rspdat+2
        sta nowtrk
        sta nowany
        mvi a,1
        sta here
        lda rspdat+3
        cpi 17
        jc tl0a
        mvi a,16
tl0a:   sta vol
        mvi a,OP_TNAME
        call nload              ; CY — A от nload
        rc
        ora a                   ; CY = 0
        ret
tl9:    mvi a,1
        stc
        ret

; Имена записей 1..nent запросами A (TNAME или ENAME: номер, смещение) —
; в кучу имён подряд, адреса — в noff. Имя длиннее, чем осталось места, —
; обрезается: каждой следующей записи держится NRES байт. CY — плата
; замолчала (A = 0) или отказала (A = 1); nent — сколько записей успели.
nload:  sta nop_
        lxi h,names
        shld npool
        xra a
        sta tk
nl1:    lda nent                ; запись tk+1
        mov b,a
        lda tk
        cmp b
        rnc                     ; все (CY = 0)
        mov l,a
        mvi h,0
        dad h
        lxi d,noff
        dad d
        xchg
        lhld npool
        shld tp
        xchg
        mov m,e
        inx h
        mov m,d
        ; предел имени: место до конца кучи без NRES на каждую следующую
        lda nent
        mov b,a
        lda tk
        cma
        add b                   ; nent - tk - 1
        mov l,a
        mvi h,0
        dad h
        dad h
        dad h                   ; * NRES
        inx h                   ; и ноль этой
        xchg
        lhld npool
        dad d                   ; npool + запас
        xchg
        lxi h,NAMEND
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a                 ; HL = место под имя
        jnc nl1a
        lxi h,0
nl1a:   mov a,h
        ora a
        jnz nl1b
        mov a,l
        cpi NAMEW+1
        jc nl1c
nl1b:   mvi a,NAMEW
nl1c:   sta nmax
        xra a
        sta toff
nl2:    lda nmax                ; уже сколько можно — дальше не спрашивать
        mov b,a
        lda toff
        cmp b
        jnc nl3
        lda tk
        inr a
        sta vqd
        lda toff
        sta vqd+1
        lda nop_
        mvi b,2
        call vreq
        mvi a,0
        jc nl9
        lda rspdat
        ora a
        mvi a,1
        jnz nl9
        lda rsplen              ; байт имени в ответе: rsplen - 2
        sui 2
        mvi a,1
        jc nl9
        lda rsplen
        sui 2
        jz nl3
        mov b,a
        lda nmax                ; не дальше nmax
        mov c,a
        lda toff
        add b
        cmp c
        jc nl2a
        jz nl2a
        lda toff                ; кусок обрезать: b = nmax - toff
        mov b,a
        mov a,c
        sub b
        mov b,a
        mov a,c
nl2a:   sta toff
        lhld tp
        xchg
        lxi h,rspdat+2
        call copyb
        xchg
        shld tp
        lda rspdat+1            ; ещё куски?
        mov b,a
        lda toff
        cmp b
        jc nl2
nl3:    lhld tp
        mvi m,0
        inx h
        shld npool
        lda tk
        inr a
        sta tk
        jmp nl1
nl9:    push psw                ; оборвалось: в списке — что успели
        lda tk
        sta nent
        pop psw
        stc
        ret

; Запись HL (с 0) -> имя в HL. Портит DE.
naddr:  dad h
        lxi d,noff
        dad d
        mov e,m
        inx h
        mov d,m
        xchg
        mov a,h
        ora l
        rnz
        lxi h,nulstr
        ret

; Папка проигрывателя: DIR с действием A (0 — прочесть, 1 — войти в
; подпапку C, 2 — наверх, 3 — в music), B — байт данных (1 или 2).
; Список, путь папки — в память, все строки — перерисовать. CY — не
; вышло, список прежний: A = 0 — плата не ответила, иначе статус (VS_OP —
; прошивка без папок, VS_DEEP — глубже нельзя).
dload:  sta vqd
        mov a,c
        sta vqd+1
        mvi a,OP_DIR
        call vreq
        mvi a,0
        rc
        lda rspdat
        ora a
        stc
        rnz
        lda rsplen
        cpi 8
        mvi a,1
        rc
        lda rspdat+1
        sta depth
        ora a
        jz dl0
        mvi a,1
dl0:    sta updir
        lda rspdat+2
        cpi 65
        jc dl1
        mvi a,64
dl1:    sta nfold
        mov b,a
        lda rspdat+3
        cpi TRKMAX+1
        jc dl2
        mvi a,TRKMAX
dl2:    sta ntrk
        add b
        sta nent
        lda rspdat+5
        cpi 17
        jc dl3
        mvi a,16
dl3:    sta vol
        lda rspdat+6
        sta dback
        lda rspdat+7
        sta plen
        mvi a,OP_ENAME
        call nload              ; оборвалось — что успели
        call dpath
        lda nent
        mov b,a
        lda updir
        add b
        sta nrow
        mvi a,1
        sta pgdirty
        sta npneed
        ora a                   ; CY = 0
        ret

; Путь текущей папки (ENAME 0) -> cwdname, не длиннее PATHW.
dpath:  xra a
        sta cwdname
        sta vqd
        sta vqd+1
        lxi h,cwdname
        jmp pathq

; Путь играющей (ENAME FFh) -> nowpath.
npath:  xra a
        sta nowpath
        sta vqd+1
        mvi a,0FFh
        sta vqd
        lxi h,nowpath
; Путь по ENAME vqd кусками с vqd+1 -> HL (буфер PATHW + 1), с нулём.
pathq:  shld tp
pq1:    mvi a,OP_ENAME
        mvi b,2
        call vreq
        rc
        lda rspdat
        ora a
        rnz
        lda rsplen
        sui 2
        rc
        jz pq2
        mov b,a
        lda vqd+1
        add b
        cpi PATHW+1
        jnc pq2
        sta vqd+1
        lhld tp
        xchg
        lxi h,rspdat+2
        call copyb
        xchg
        shld tp
        mvi m,0
        lda rspdat+1
        mov b,a
        lda vqd+1
        cmp b
        jc pq1
pq2:    ret

; Что играет (NOW): метки, строка состояния, время. Раз в NOWGAP кадров и
; когда состояние порта 3Ch сменилось.
nowupd: lda frames
        sta lastnow
        mvi a,OP_NOW
        mvi b,0
        call vreq
        rc
        lda rspdat
        ora a
        rnz
        lda rsplen
        cpi 8
        rc
        lda nfirst              ; первый взгляд: когда она началась, неизвестно
        ora a
        jz nu0
        xra a
        sta nfirst
        sta tknown
        lda rspdat+3
        sta nchg
        mvi a,1
        sta npneed
        jmp nu2
nu0:    lda rspdat+3            ; номер смены дорожки
        lxi h,nchg
        cmp m
        jz nu2
        mov m,a
        mvi a,1
        sta npneed
        xra a
        sta secs
        sta secs+1
        sta sub50
        lda rspdat+1
        ora a
        jz nu1a
        mvi a,1
nu1a:   sta tknown
nu2:    lda rspdat+2
        lxi h,here
        cmp m
        jz nu3
        mov m,a
        mvi a,1
        sta bardirty
        sta npneed
nu3:    lda rspdat+1
        lxi h,nowany
        cmp m
        jz nu4
        mov m,a
        mvi a,1
        sta bardirty
nu4:    lda rspdat+6
        cpi 17
        jnc nu5
        lxi h,vol
        cmp m
        jz nu5
        mov m,a
        mvi a,1
        sta bardirty
nu5:    lda here                ; играющая не здесь — её путь
        ora a
        jnz nu6
        lda nowany
        ora a
        jz nu6
        lda npneed
        ora a
        jz nu6
        xra a
        sta npneed
        call npath
        mvi a,1
        sta bardirty
nu6:    lda here                ; метки: играющая этой папки
        ora a
        lda nowany
        jnz nu7
        xra a
nu7:    lxi h,nowtrk
        cmp m
        cnz setnow
        lda nowany              ; время идёт, пока играет
        ora a
        jz nu8
        mvi a,2
nu8:    sta ps
        ret

; Перечитать папку (меню). Играющая — как скажет плата.
reload: lxi h,v_sread
        call setmsg
        call drawbar
        lda dirs
        ora a
        jz rlo
        xra a                   ; папки: та же папка заново, выбор — где был
        mvi b,1
        call dload
        jc rlf
        lxi h,0
        shld smsg
        call nowupd
        lhld sel
        jmp selnew
rlo:    lda nowtrk
        call rowof
        xra a
        sta ntrk
        sta nent
        sta nrow
        call tload
        jnc rl0
        lda nent                ; не вышло: в списке — что успели
        sta ntrk
        sta nrow
rlf:    mvi a,1
        sta pgdirty
        lxi h,v_sfail
        jmp setmsg
rl0:    lxi h,0
        shld smsg
        lda nowtrk              ; играет — следить, когда кончится
        ora a
        mvi a,0
        jz rl1
        mvi a,2
rl1:    sta ps
        xra a
        sta tknown
        lxi h,0
        shld sel
        jmp vset

; ---------------------------------------------------------------- папки
; Войти в подпапку A (1..nfold).
k_enter:
        mov c,a
        mvi a,1
        mvi b,2
        call dload
        jc dfail
        call nowupd
        lda updir               ; выбор — первая запись после «..»
        mov l,a
        mvi h,0
        jmp selnew
; Наверх (ЗБ, «..»): выбор — на папке, из которой вышли.
k_back: lda depth
        ora a
        rz
        mvi a,2
        mvi b,1
        call dload
        jc dfail
        call nowupd
        lda dback
        ora a
        jz ku1
        mov b,a
        lda updir
        add b
        dcr a
ku1:    mov l,a
        mvi h,0
        jmp selnew
; DIR не удался: A — статус (0 — плата не ответила).
dfail:  lxi h,v_sdeep
        cpi VS_DEEP
        jz setmsg
        lxi h,v_snodir
        ora a
        jnz setmsg
        lxi h,v_snoesp
        jmp setmsg

; Новый список: выбрать строку HL и показать её, всё — заново.
selnew: call selfix
        lhld sel
        lxi d,-SROWS
        dad d
        lxi h,0
        jnc sn1                 ; выбор на первом экране
        lhld sel
        lxi d,-(SROWS/2)
        dad d
sn1:    jmp vset

; ---------------------------------------------------------------- почта
; Байт A в почту: ждать, пока ESP заберёт прежний и этот. CY — не забрала.
mail:   push psw
        call mwait
        pop b
        rc
        mov a,b
        out PPCM
; Ждать, пока разряд 0 погаснет (~1 с). CY — не погас.
mwait:  lxi b,0
mw0:    in PPCM
        rrc
        rnc
        dcx b
        mov a,b
        ora c
        jnz mw0
        stc
        ret

; Длинная команда по блоку pblk (fw/pcm_play.h): 80h и адрес блока в почту,
; потом ждать, пока переключится разряд 4. CY — не исполнена.
ext:    in PPCM
        ani ST_SEQ
        sta seq0
        mvi a,80h
        call mail
        rc
        lxi h,pblk
        mov a,l
        call mail
        rc
        mov a,h
        call mail
        rc
        lxi b,0
ex1:    in PPCM
        ani ST_SEQ
        mov e,a
        lda seq0
        cmp e
        jnz ex2
        dcx b
        mov a,b
        ora c
        jnz ex1
        stc
        ret
ex2:    in PPCM
        ani ST_ERR
        rz
        stc
        ret

; ---------------------------------------------------------------- проигрыватель
; Играть дорожку A (1..ntrk): по кругу — в режиме 1. С папками — запросом
; PLAY с режимом: дальше очередь ведёт плата.
play:   sta curtrk
        mov b,a
        lda dirs
        ora a
        jnz pld
        lda mode
        cpi 1
        mov a,b
        jnz pl1
        ori 80h
pl1:    push psw
        call mail
        pop b
        jc noesp
        mov a,b
        call setnow
        mvi a,1
        sta ps
        lda frames
        sta pt0
        xra a
        sta tknown
        sta secs
        sta secs+1
        lxi h,0
        shld smsg
        mvi a,1
        sta bardirty
        ret
noesp:  lxi h,v_snoesp
        jmp setmsg
pld:    call mwait              ; прежняя почта не забрана — ESP не слушает
        jc noesp
        lda curtrk
        sta vqd
        lda mode
        sta vqd+1
        mvi a,OP_PLAY
        mvi b,2
        call vreq
        jc noesp
        lda rspdat
        ora a
        lxi h,v_serr
        jnz setmsg
        lda mode                ; метка сразу, остальное скажет NOW
        cpi 1
        lda curtrk
        jnz pld1
        ori 80h
pld1:   call setnow
        mvi a,1
        sta here
        lda nowtrk
        sta nowany
        mvi a,2
        sta ps
        sta tknown
        xra a
        sta secs
        sta secs+1
        sta sub50
        lxi h,0
        shld smsg
        lda frames              ; NOW — через пару кадров
        sui NOWGAP-3
        sta lastnow
        mvi a,1
        sta bardirty
        ret

; Стоп (пробел).
stop:   xra a
        sta ps
        call mail
        jc noesp
        xra a
        jmp setnow

; ВК на выбранной: дорожка — играть, папка — войти, «..» — наверх.
k_play: lhld sel
        call rkind              ; A — вид, E — запись, D — номер дорожки
        ora a
        jz k_back
        cpi 1
        jnz kpl1
        mov a,e
        inr a
        jmp k_enter
kpl1:   cpi 2
        rnz
        xra a
        sta errn
        mov a,d
        jmp play

; Дорожка кончилась (или не пошла) — в режимах 2 и 3 следующая.
pnext:  lda mode
        cpi 2
        jc pn9
        lda errn                ; все подряд не играют — хватит
        mov b,a
        lda ntrk
        cmp b
        jz pn9
        jc pn9
        lda curtrk
        inr a
        mov b,a
        lda ntrk
        cmp b
        jnc pn1                 ; ntrk >= следующей
        lda mode
        cpi 3
        jnz pn9
        mvi b,1
pn1:    mov a,b
        jmp play
pn9:    xra a
        sta ps
        jmp setnow

; Играющая дорожка (почта: N или 80h + N, 0 — нет): строки — дорисовать.
setnow: push psw
        lda nowtrk
        call rowof
        pop psw
        sta nowtrk
        call rowof
        mvi a,1
        sta bardirty
        ret
; Строку дорожки A (почта, 0 — нет) — дорисовать: строка — за «..» и
; подпапками.
rowof:  ani 7Fh
        rz
        dcr a
        mov b,a
        lda nfold
        add b
        mov b,a
        lda updir
        add b
        mov l,a
        mvi h,0
        jmp mark

; Строка списка HL: A — вид (0 «..», 1 подпапка, 2 дорожка, 3 — за концом),
; E — запись (подпапка или дорожка, с 0), D — номер дорожки (1..).
rkind:  mov a,h
        ora a
        jnz rkn
        lda nrow
        mov b,a
        mov a,l
        cmp b
        jnc rkn
        lda updir
        mov b,a
        mov a,l
        sub b
        jc rkup
        mov e,a
        lda nfold
        mov b,a
        mov a,e
        sub b
        jc rkf
        inr a
        mov d,a
        mvi a,2
        ret
rkf:    mvi a,1
        ret
rkup:   xra a
        ret
rkn:    mvi a,3
        ret

; Шаг: состояние порта 3Ch, конец дорожки, время.
pstep:  lda frames              ; кадров с прошлого шага — время и ожидание
        mov b,a
        lda lastf
        mov c,a
        mov a,b
        sta lastf
        sub c
        mov c,a
        lda ps
        cpi 2
        jnz ps0
        lda sub50
        add c
        sta sub50
        cpi 50
        jc ps0
        sui 50
        sta sub50
        lhld secs
        inx h
        shld secs
        mvi a,1
        sta bardirty
ps0:    in PPCM
        mov b,a
        lda pst
        cmp b
        jz ps1
        mov a,b
        sta pst
        mvi a,1
        sta bardirty
        lda dirs                ; папки: состояние сменилось — NOW сразу
        ora a
        jnz nowupd
ps1:    lda dirs                ; папки: очередь ведёт плата, MP3 только смотрит
        ora a
        jz ps1o
        lda lastnow
        mov c,a
        lda frames
        sub c
        cpi NOWGAP
        rc
        jmp nowupd
ps1o:   mov a,b
        ani 0C0h                ; проигрывателя нет — только строка состояния
        rnz
        mov a,b
        ani ST_RDY
        rz
        mov a,b
        rrc
        rc                      ; почта не забрана: состояние ещё старое
        lda ps
        cpi 1
        jz ps_wait
        cpi 2
        jz ps_run
        lda nowtrk              ; не следим, а разряд 1 погас — метку прочь
        ora a
        rz
        mov a,b
        ani ST_PLAY
        rnz
        jmp setnow
ps_run: mov a,b                 ; играет: погас разряд 1 — кончилась
        ani ST_PLAY
        rnz
        xra a
        sta errn
        jmp pnext
ps_wait:                        ; запущена: ждать разряд 1 или 2
        lda pt0
        mov c,a
        lda frames
        sub c
        cpi 5                   ; первые 100 мс — состояние прежней команды
        rc
        cpi 150                 ; 3 с ничего — считать, что кончилась
        jnc ps_end
        mov a,b
        ani ST_ERR
        jnz ps_bad
        mov a,b
        ani ST_PLAY
        rz
        mvi a,2
        sta ps
        sta tknown
        xra a
        sta sub50
        ret
ps_bad: lda errn
        inr a
        sta errn
ps_end: jmp pnext

; Громкость: +1 или -1 (A), 0..16, длинная команда 04h.
volch:  mov b,a
        lda vol
        add b
        rm
        cpi 17
        rnc
        sta vol
        sta pblk+1
        mvi a,4
        sta pblk
        mvi a,1
        sta bardirty
        call ext
        rnc
        lxi h,v_snoesp
        jmp setmsg

; Режим: следующий по кругу (ТАБ) или A (меню).
mnext:  lda mode
        inr a
        ani 3
setmode:
        ani 3
        sta mode
        mvi a,1
        sta bardirty
        lda dirs                ; папки: режим — и плате, для играющей очереди
        ora a
        rz
        lda mode
        sta vqd
        mvi a,OP_MODE
        mvi b,1
        jmp vreq

setmsg: shld smsg
        mvi a,1
        sta bardirty
        ret

; ---------------------------------------------------------------- строки экрана
; Строка экрана A (0..23) — нарисовать.
drow:   sta drr
        mov e,a
        mvi d,0
        lhld vtop
        dad d
        shld dri
        lxi h,rowt
        mvi b,80
        mvi a,' '
        call fillb
        lhld dri
        call rkind
        cpi 2
        jz dr1
        cpi 1
        jz drf
        ora a
        jz dru
        lda nent                ; пустая папка: пояснение в первой строке после «..»
        ora a
        jnz dr0
        lhld dri
        mov a,h
        ora a
        jnz dr0
        lda updir
        cmp l
        jnz dr0
        lxi h,v_empty
        lda depth
        ora a
        jz dre0
        lxi h,v_empty2
dre0:   lxi d,rowt+1
        call scat
        mvi a,' '
        stax d
        mvi a,A_TEXT
        mvi b,0
        mvi c,80
        jmp sgo
dr0:    lda drr
        jmp vzero
; Подпапка E: имя и «/», бирюзовым.
drf:    mov l,e
        mvi h,0
        call naddr
        lxi d,rowt+6
        mvi b,NAMEW
drf1:   mov a,m
        ora a
        jz drf2
        stax d
        inx h
        inx d
        dcr b
        jnz drf1
drf2:   mvi a,'/'
        stax d
        mvi a,A_TAG
        jmp drsel
; «..» и путь папки (хвост — не длиннее 60).
dru:    lxi h,v_upr
        lxi d,rowt+6
        call scat
        lxi h,cwdname
        mvi b,0
du1:    mov a,m
        ora a
        jz du2
        inx h
        inr b
        jmp du1
du2:    mov a,b
        sui 60
        lxi h,cwdname
        jc du3
        mov c,a
        mvi b,0
        dad b
du3:    call scat
        mvi a,' '
        stax d
        mvi a,A_TAG
; Строку целиком цветом A, выбранную — подсветкой.
drsel:  sta drat
        lhld dri
        xchg
        lhld sel
        call cmphd
        mvi a,A_SEL
        jz drs1
        lda drat
drs1:   mvi b,0
        mvi c,80
        jmp sgo
; Дорожка D (запись E).
dr1:    mov a,d
        sta drtn
        mov a,e
        sta dren
        lda drtn                ; номер — справа в колонках 0..2
        mov l,a
        mvi h,0
        lxi d,ubuf
        call udec
        lxi h,ubuf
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
        call isnow              ; играющая — «>»
        jnz dr2
        mvi a,'>'
        sta rowt+4
dr2:    lda dren
        mov l,a
        mvi h,0
        call naddr
        lxi d,rowt+6
        mvi b,NAMEW
dr3:    mov a,m
        ora a
        jz dr4
        stax d
        inx h
        inx d
        dcr b
        jnz dr3
dr4:    lhld dri                ; выбрана — целиком подсветкой
        xchg
        lhld sel
        call cmphd
        jnz dr5
        mvi a,A_SEL
        mvi b,0
        mvi c,80
        jmp sgo
dr5:    mvi a,A_TAG
        mvi b,0
        mvi c,6
        call sgo
        call isnow
        mvi a,A_TEXT
        jnz dr6
        mvi a,A_LINK
dr6:    mvi b,6
        mvi c,74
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
; Дорожка drtn играет? Z — да.
isnow:  lda nowtrk
        ani 7Fh
        jz isn9
        mov b,a
        lda drtn
        cmp b
        ret
isn9:   ori 1
        ret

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

; Строка списка HL на экране? CY — да, A — строка экрана.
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
; Строку списка HL — дорисовать, если видна.
mark:   call vis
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

; Наибольший vtop: ntrk - 24, не меньше 0.
vmax:   lhld nrows
        lxi d,-SROWS
        dad d
        rc
        lxi h,0
        ret
; vtop = HL, не дальше vmax; всё — на экран.
vset:   push h
        call vmax
        pop d
        call cmphd              ; vmax < HL - vmax
        jc vst1
        xchg
vst1:   shld vtop
        mvi a,1
        sta pgdirty
        ret

; Выбор HL — в пределы списка (HL — со знаком: выше нуля — 0).
selfix: mov a,h
        ora a
        jp sf1
        lxi h,0
sf1:    lda nrow
        mov e,a
        mvi d,0
        mov a,e
        sta nrows
        xra a
        sta nrows+1
        call cmphd              ; HL < ntrk — годен
        jc sf2
        xchg
        dcx h                   ; последняя; пустой список — 0
        mov a,h
        ora a
        jp sf2
        lxi h,0
sf2:    shld sel
        ret

; Выбрать дорожку HL (со знаком, в пределы) и показать её.
selto:  push h
        lhld sel
        call mark
        pop h
        call selfix
        lhld sel
        call mark
        lhld sel
        call vis
        rc                      ; на экране
        lhld sel                ; выше экрана: на строку — регистром
        xchg
        lhld vtop
        call cmphd              ; vtop < sel — ниже
        jc st_lo
        dcx h
        call cmphd
        jz vup
        lhld sel
        jmp vset
st_lo:  lxi d,SROWS             ; ниже: sel = vtop + 24 — на строку
        dad d
        xchg
        lhld sel
        call cmphd
        jz vdown
        lxi d,-(SROWS-1)
        dad d
        jmp vset

k_dn:   lhld sel
        inx h
        jmp selto
k_up:   lhld sel
        dcx h
        jmp selto
k_pgdn: lhld sel
        lxi d,SROWS-1
        dad d
        jmp selto
k_pgup: lhld sel
        lxi d,-(SROWS-1)
        dad d
        jmp selto
k_home: lxi h,0
        jmp selto
k_end:  lxi h,255
        jmp selto

; ---------------------------------------------------------------- мышь
; Мышь поверх списка: сдвинули — указатель (обращённая ячейка, как в окнах);
; левая — играть дорожку под указателем; средняя — стоп; правая — меню;
; колесо — листать по 3 строки.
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
        jmp stop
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
; Левая: строка под указателем — выбрать и как ВК: играть, войти, наверх.
mleft:  lda m_r
        cpi SROWS
        rnc
        mov e,a
        mvi d,0
        lhld vtop
        dad d
        push h
        lda nrow
        mov e,a
        mvi d,0
        call cmphd
        pop h
        rnc                     ; ниже списка
        call selto
        jmp k_play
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
k1b:    mov a,c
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
        cpi 0FEh                ; F1 — справка
        jz k_help
        cpi 13
        jz k_play
        cpi 8                   ; ЗБ — наверх
        jz k_back
        cpi ' '
        jz stop
        cpi 9
        jz mnext
        cpi '+'
        jz k_louder
        cpi ';'                 ; та же клавиша без СС
        jz k_louder
        cpi '='
        jz k_louder
        cpi '-'
        jz k_softer
        cpi 1Bh
        jz ui_quit
        ret
k_fn:   mvi a,1
        sta fnp
        ret
k_help: mvi a,1                 ; окно — из цикла, когда очередь разобрана
        sta uireq
        ret
k_louder:
        mvi a,1
        jmp volch
k_softer:
        mvi a,0FFh
        jmp volch

; ---------------------------------------------------------------- строка состояния
; Слева — что играет (или сообщение), справа — режим и громкость.
drawbar:
        call mhide
        xra a
        sta bardirty
        lxi h,sline
        mvi b,80
        mvi a,' '
        call fillb
        call stleft             ; HL — строка слева
        lxi d,sline+1
        mvi b,50
dbr0:   mov a,m
        ora a
        jz dbr1
        stax d
        inx h
        inx d
        dcr b
        jnz dbr0
dbr1:   lxi h,v_md0             ; справа: режим, громкость
        lda mode
        call nthstr
        lxi d,stxt
        call scat
        mvi a,' '
        stax d
        inx d
        stax d
        inx d
        lxi h,v_vol
        call scat
        mvi a,' '
        stax d
        inx d
        lda vol
        mov l,a
        mvi h,0
        call udec
        xra a
        stax d
        lxi h,stxt              ; длина — до нуля
        mvi b,0
dbr2:   mov a,m
        ora a
        jz dbr3
        inx h
        inr b
        jmp dbr2
dbr3:   mvi a,79
        sub b
        mov e,a
        mvi d,0
        lxi h,sline
        dad d
        xchg
        lxi h,stxt
        call scat
        mvi a,' '               ; ноль scat — пробелом
        stax d
        mvi a,24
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

; Левая часть строки состояния -> HL.
stleft: lhld smsg
        mov a,h
        ora l
        rnz
        lda pst
        mov b,a
        ani 0C0h
        lxi h,v_snoply
        rnz
        mov a,b
        ani ST_RDY
        rz
        lda dirs                ; играет: «играет N: имя  м:сс»
        ora a
        lda nowany
        jnz stla
        lda nowtrk
stla:   ani 7Fh
        jz stl2
        sta stn
        lxi h,v_splay
        lxi d,ltxt
        call scat
        mvi a,' '
        stax d
        inx d
        lda dirs                ; играющая в другой папке: путь, хвостом
        ora a
        jz stlh
        lda here
        ora a
        jnz stlh
        lxi h,nowpath
        mvi b,0
stp1:   mov a,m
        ora a
        jz stp2
        inx h
        inr b
        jmp stp1
stp2:   mov a,b
        sui 36
        lxi h,nowpath
        jc stp3
        mov c,a
        mvi b,0
        dad b
stp3:   mvi b,36
        jmp stl1
stlh:   lda stn
        mov l,a
        mvi h,0
        call udec
        mvi a,':'
        stax d
        inx d
        mvi a,' '
        stax d
        inx d
        push d
        lda stn
        dcr a
        mov l,a
        mvi h,0
        lda ntrk                ; имя — если дорожка есть в списке
        mov b,a
        mov a,l
        cmp b
        jc stl0
        lxi h,nulstr
        jmp stl0a
stl0:   lda nfold
        add l
        mov l,a
        call naddr
stl0a:  pop d
        mvi b,30
stl1:   mov a,m
        ora a
        jz stl1a
        stax d
        inx h
        inx d
        dcr b
        jnz stl1
stl1a:  lda tknown
        ora a
        jz stl1b
        mvi a,' '
        stax d
        inx d
        stax d
        inx d
        call mmss
stl1b:  xra a
        stax d
        lxi h,ltxt
        ret
stl2:   lda pst
        ani ST_ERR
        lxi h,v_serr
        rnz
        lxi h,v_sstop
        ret

; secs -> «м:сс» в DE.
mmss:   lhld secs
        mvi b,0                 ; минут: вычитать по 60
mm1:    mov a,l
        sui 60
        mov c,a
        mov a,h
        sbi 0
        jc mm2
        mov h,a
        mov l,c
        inr b
        jmp mm1
mm2:    push h
        mov l,b
        mvi h,0
        call udec
        mvi a,':'
        stax d
        inx d
        pop h
        mov a,l
        mvi b,'0'-1
mm3:    inr b
        sui 10
        jnc mm3
        adi 10+'0'
        mov c,a
        mov a,b
        stax d
        inx d
        mov a,c
        stax d
        inx d
        ret

; A-я строка подряд с HL (строки с нулём) -> HL.
nthstr: ora a
        rz
        mov b,a
ns1:    mov a,m
        inx h
        ora a
        jnz ns1
        dcr b
        jnz ns1
        ret

; ---------------------------------------------------------------- окна
; Окна по заявке: 1 — справка, 5 — меню.
uirun:  push psw                ; окна копируют экран: указатель — прочь
        call mhide
        pop psw
        mov b,a
        xra a
        sta uireq
        mov a,b
        cpi 5
        jz ui_menu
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
        call wmenu              ; окна закрывает сам
        rc
        cpi 00h
        jz k_play
        cpi 01h
        jz stop
        cpi 02h
        jz reload
        cpi 03h
        jz k_back
        cpi 04h
        jz ui_quit
        cpi 14h
        jc setmode              ; 10h..13h — режим 0..3 (setmode берёт разряды 1..0)
        cpi 20h
        jz k_louder
        cpi 21h
        jz k_softer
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
mn1:    db 5
        dw v_m11, v_m12, v_m13, v_m15, v_m14
mn2:    db 4
        dw v_m21, v_m22, v_m23, v_m24
mn3:    db 2
        dw v_m31, v_m32
mn4:    db 2
        dw v_m41, v_m42

; ---------------------------------------------------------------- строки
; HL < DE — CY, равны — Z (без знака).
cmphd:  mov a,h
        cmp d
        rnz
        mov a,l
        cmp e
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
        .include mp3str.inc

m_nobrd:  db "No ComboLite: no UART 16550 at port 28h",13,10,0
m_noesp:  db "The board's ESP does not answer at port 28h",13,10,0
m_nopcm:  db "No PCM player at port 3Ch: ComboLite rev4 or rev5 with the player is needed",13,10,0
m_pcmoff: db "The PCM player is off: the board ESP has not started it",13,10,0   ; rev5: выключателя PCM нет
m_noansw: db "The board does not answer the track list request",13,10,0
m_oldfw:  db "The board's ESP firmware has no track list: update it",13,10,0
m_read:   db "MP3: reading the music folder...",13,10,0
m_bye:    db 13,10,"MP3: back to the OS, the music goes on",13,10,0
m_atcl:   db "AT*CL",13,0
m_help:   db "MP3 - the ComboLite player: tracks of the music folder on the SD card",13,10
          db "and its subfolders. ",82h,8Ah," play or open a folder, ",87h,81h," up, Space stop,",13,10
          db 92h,80h,81h," mode, + - volume, ",80h,90h,"2 exit, ",93h,91h,"+1 keys",13,10,0

nulstr: db 0
v_upr:  db "..    music/",0

; Четыре цвета (BBGGGRRR): чёрный, тёмный бирюзовый, серый, белый.
COLS4:  db 00h, 0A0h, 0ADh, 0F6h

; Блок длинной команды (fw/pcm_play.h): операция, параметр. В ОЗУ, не в
; окне квазидиска: ESP читает его из зеркала.
pblk:   db 4, 16, 0, 0, 0, 0, 0, 0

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
kdhp:   db 10h                  ; третьего куска нет (KDHIST = 0)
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
; MP3
vqlen:  db 0
vqd:    ds 2                    ; данные запроса: дорожка, смещение в имени
dirs:   db 0                    ; 1 — прошивка с папками (DIR)
depth:  db 0                    ; глубина папки: 0 — music
updir:  db 0                    ; 1 — первая строка «..»
nfold:  db 0                    ; подпапок в списке
nent:   db 0                    ; записей с именами: подпапки и дорожки
nrow:   db 0                    ; строк списка: «..» и записи
dback:  db 0                    ; DIR наверх: из какой папки вышли (1..)
plen:   db 0
here:   db 1                    ; играющая — в этой папке
nowany: db 0                    ; что играет (N или 80h + N в своей папке)
nchg:   db 0                    ; номер смены дорожки из NOW
nfirst: db 0
npneed: db 0                    ; путь играющей — спросить
lastnow: db 0                   ; кадр прошлого NOW
nop_:   db 0                    ; nload: запрос имён
nmax:   db 0                    ; nload: предел имени
npool:  dw 0                    ; nload: куча имён, свободно с
stn:    db 0
drtn:   db 0
dren:   db 0
drat:   db 0
cwdname: ds PATHW+1             ; путь папки от music (CP866)
nowpath: ds PATHW+1             ; путь играющей
ntrk:   db 0                    ; дорожек в списке
nrows:  dw 0                    ; оно же словом (листание)
tk:     db 0                    ; tload: дорожка
toff:   db 0                    ; tload: байт имени
tp:     dw 0                    ; tload: куда
nowtrk: db 0                    ; играет: почта (N или 80h + N), 0 — нет
curtrk: db 0                    ; запущенная последней, 1..ntrk
mode:   db 2                    ; 0 одна, 1 одна по кругу, 2 подряд, 3 все по кругу
vol:    db 16
ps:     db 0                    ; 0 — не следим, 1 — запущена, ждём разряд 1, 2 — играет
pt0:    db 0                    ; кадр запуска
pst:    db 0                    ; последнее состояние порта 3Ch
errn:   db 0                    ; не пошли подряд
seq0:   db 0
lastf:  db 0                    ; кадр прошлого шага
sub50:  db 0                    ; кадры до секунды
secs:   dw 0                    ; секунд с начала дорожки
tknown: db 0                    ; время известно (дорожку запустили мы)
smsg:   dw 0                    ; сообщение в строке состояния
bardirty: db 1
pgdirty: db 1
rdirty: ds SROWS
m_lr:   db 0FFh                 ; где мышь была (указатель — когда сдвинули)
m_lc:   db 0FFh
m_on:   db 0
vtop:   dw 0
sel:    dw 0
drr:    db 0
dri:    dw 0
ud_d:   dw 0
ud_f:   db 0
ubuf:   ds 8
stxt:   ds 40
ltxt:   ds 64
        ds 192
stack:
; Без места в файле:
rowt:   ds 80
sline:  ds 80
runbuf: ds 80
fixbuf:                         ; строки под областью прокрутки — картинкой (text.inc); до захвата машины не нужен:
m_nokd:     db "No quasi-disk with a MicroDOS directory at port 10h",13,10,0
m_badso:    db "MP3: this OS lives in screen memory, use T-72 or RDS",13,10,0
m_kdfree:   db "Quasi-disks: C: ",0
m_kdd:      db ", D: ",0
m_kdfr:     db " KB free",0
m_kdno:     db "no MicroDOS disk",0
m_kdneed:   db ", needed ",0
m_kdkb:     db " KB: 32 and 11, each within one 64 KB bank",13,10,0
        .include kdchk.inc      ; в его начале — поиск места на квазидисках (kdcheck работает раз, памяти не занимает)
KDCHKN  equ $-fixbuf
        ds FIXROWS*1280-KDCHKN
noff:   ds ENTMAX*2             ; адреса имён записей
names:  ds 8000h-$              ; имена в CP866 подряд, с нулём (nload)
NAMEND:
PEND:                           ; конец программы: не выше 8000h
