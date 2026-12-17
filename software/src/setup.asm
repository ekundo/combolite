; SETUP.COM — настройка платы ComboLite с самого «Вектора», как BIOS Setup в PC
; (doc/SETUP.md). Запускается без ОС: подставной загрузчик (hdl/vendor/boots3)
; кладет файл OS.COM первого квазидиска в память с 0100h, плата жмет СБР, ЦП
; скользит по нулям от 0000h до 0100h. Вход по АР2 при включении: плата
; (fw/hdd_esp.c, setup_enter) на время настройки ставит в квазидиск образ с
; этой программой (tools/mksetupimg.py).
;
; ЧТО НА ВХОДЕ. Прерывания запрещены, SP не задан, память 0000h-DFFFh нулевая
; (boots стирает ее перед загрузкой), регистр квазидиска 10h — 0, порты
; ВВ55 — как оставил boots. BDOS (CALL 5) нет, МикроДОС нет, каталог
; квазидиска не нужен: программа в ОЗУ, ниже 8000h. Свое состояние: RST 7
; (вектор 0038h) — обработчик кадра isr из frame.inc, как у MP3.COM; палитра
; и опрос клавиатуры — в нем же. АР2, с которой входили, может быть еще
; нажата: в начале ждем ее отпускания (не дольше ~3 с), иначе она сразу была
; бы отменой.
;
; КВАЗИДИСК. Подложка окон (win.inc сохраняет экран на квазидиск) здесь не
; нужна: все страницы рисуются заново из состояния, а выбор образа из списка
; — свое окно поверх экрана, после него страница перерисовывается целиком.
; Поэтому программа квазидиск не трогает. Если подложка понадобится позже, у
; программы свободны банки 0..2 квазидиска 10h с адреса 0 (образ настройки
; лежит у верха банка 3, каталог МикроДОС — E800h-EFFFh банка 3), а ESP
; потом возвращает содержимое квазидиска сама.
;
; ИНТЕРФЕЙС. Вверху заголовок, строка вкладок (страницы: Загрузка, Клавиши,
; Звук, Устройства, Дисковод, Ввод, Сеть, Выход), ниже строки текущей
; страницы, под ними строка помощи к выбранной строке и строка клавиш.
;   вверх, вниз   строка            ТАБ, СТР     следующая страница
;   влево, вправо значение          ЗБ, Home     прошлая страница
;   ВК            выбрать из списка, включить, выключить
;   F1 справка    F2 значения по умолчанию    F4 записать и выйти
;   АР2           выйти без записи (при изменениях — второе нажатие)
; Мышь не используется, F10 нет. Громкость (страница «Звук») слышна сразу:
; запись в порт 3Dh смесителя {0, источник 3 разряда, громкость 4}.
;
; КАНАЛ. Как у MP3.COM (fw/vchan.h): очистка и AT*CL — кадры.
; Читается: GET (поля 0..21), BORDER, KEYMAP, STRGET 0..3 (kd1, kd2, sys,
; vfd); список образов — FILE (kind 0 .edd, 1 .fdd). F4 шлет: SET только
; изменившихся полей (до 16 пар в кадре), BORDER, KEYMAP, STRSET, потом
; SETUPX — плата возвращает квазидиск и перезагружает машину, программа
; ждет в цикле. АР2 без записи шлет один SETUPX.
;
; ПОРЯДОК ЗАГРУЗКИ. В плате — список BD_* до 0FFh. Здесь — перестановка всех
; семи устройств perm и маска включенных benab: влево и вправо двигают
; устройство по списку, ВК включает и выключает. В BORDER уходят включенные
; по порядку.
;
; Wi-Fi (имя сети и пароль) в протоколе еще нет: на странице «Сеть» пока только
; WebDAV.
;
; Сборка: npm run setup (asm80, I8080) -> sw/SETUP.COM. Язык подписей — в
; настройках платы (поле 23, F3 переключает), обе таблицы в файле. Проверка — tools/test_setup.py: эмулятор 8080, канал — настоящий
; fw/vchan.c.

LANGF   equ 23                  ; поле протокола: язык подписей, 0 русский, 1 английский (rev5_cfg)

        .include vector.inc

EXITKEY equ 11h                 ; УС+Q: как АР2
HUPKEY  equ 0FFh
XMKEY   equ 0FFh
FIXROWS equ 1
TOPGAP  equ 0
SROWS   equ 24                  ; для text.inc: область прокрутки (здесь не прокручиваем)
PMIX    equ 3Dh                 ; смеситель: {0, источник 3, громкость 4}
A_TEXT  equ 02h                 ; светло-серый на синем
A_LINK  equ 03h                 ; белый на синем
A_TAG   equ 02h                 ; светло-серый на синем: недоступное, подсказка, линия
A_SEL   equ 07h                 ; белый на красном
A_BAR   equ 08h                 ; синий на светло-сером
A_WSEL  equ 07h                 ; белый на красном: выбранное в окне списка
A_WBODY equ 0Ch                 ; синий на белом: тело окна списка (не совпадает с красным выбором)
ROW0    equ 3                   ; первая строка страницы на экране
NVIS    equ 10                  ; строк страницы на экране (3..12)
SEP2    equ 13                  ; нижняя линия
HELPROW equ 14                  ; строка помощи и сообщений
HINTROW equ 15                  ; строка клавиш
NROWS   equ 16                  ; строк экрана (знаки 8x16, seg16.inc)
NCOLS   equ 64
LABCOL  equ 2
VALCOL  equ 36
NPAGES  equ 5
NBOOT   equ 13                 ; статических строк страницы «Загрузчик»; дальше — правила клавиш и «Добавить»
NFIELD  equ 25                  ; поля протокола 0..24 (VF_COUNT)
VF_VOL0 equ 10
NFILE   equ 254                 ; образов в списке выбора (дальше — обрезано): пункт 0 — «нет», номера в байте
NW      equ 16                  ; имен в кольце-кэше списка (степень двойки, не меньше FVIS); остальные берутся у ESP по мере показа
NFS     equ 5                   ; слотов имён файлов клавиш (fw/board.h BD_FILES)
SLOT    equ 32                  ; байт на имя: 30 знаков и ноль

; типы строк
T_ENUM  equ 0                   ; поле val[arg] — номер строки таблицы, aux значений
T_BIT   equ 1                   ; разряд aux поля arg: установлен — «вкл»
T_BITN  equ 2                   ; то же, установлен — «выкл» (dev_off)
T_NUM   equ 3                   ; младшие 4 разряда поля arg, 0..aux, полоска
T_BORD  equ 4                   ; место arg в порядке загрузки
T_KEYS  equ 5                   ; клавиши: маска arg+1, устройство в keymap[arg]
T_FILE  equ 6                   ; имя образа arg (STRGET), список kind aux
T_ACT   equ 7                   ; действие arg: 0 записать, 1 отмена, 2 умолчания
T_WPAS  equ 11                  ; Wi-Fi: пароль (поле ввода, звёздочки)
T_DUSR  equ 12                  ; WebDAV: имя (поле ввода)
T_DPAS  equ 13                  ; WebDAV: пароль (поле ввода, звёздочки)
T_HDR   equ 15                  ; заголовок группы: только подпись, выбрать нельзя
T_KEYG  equ 14                  ; ключ морды: создать новый (клавиши, показ, запись)
KGN     equ 50                  ; нажатий клавиш на ключ (чётное: градусник на 25 клеток, 2 % за нажатие)
T_CAB   equ 9                   ; шлейф НГМД: поле 6, разряд 0 — шлейф ПК
T_SWP   equ 10                  ; порядок НГМД: поле 6, разряд 1 — A: и B: переставлены
BBCURSOR equ 0                  ; blit.inc: мыши в SETUP нет
BBBUF   equ 240                 ; blit.inc: байт команд до записи в кольцо
bb_buf  equ fixbuf              ; буфер команд: строки под областью здесь не прокручиваются, fixbuf свободен
T_ADD   equ 8                   ; страница клавиш: добавить правило (окно: клавиши, потом устройство)

        .org 100h

        jmp start
        ds 200h-$               ; шрифт — с начала страницы (страница на строку)
        .include fontvga.inc

; ---------------------------------------------------------------- вход
start:  di
        lxi sp,stack
        lxi h,bss               ; переменные — в ноль
        lxi d,bssend
st0:    mvi m,0
        inx h
        mov a,h
        cmp d
        jnz st0
        mov a,l
        cmp e
        jnz st0
        xra a
        out KVAZ1               ; окна квазидисков закрыты
        out KVAZ2
        call hwinit
        call bbstart            ; блиттер: окна — слоем, обновление экрана — командами
        lda bb_on               ; слой прошлого сеанса (УС при открытой странице) - стереть до чтения платы
        ora a
        jz st1
        mvi a,0FFh
        mvi d,0
        call bbfill
st1:
        call arwait
        lxi h,m_read
        mvi a,8
        call msgrow
        call detect             ; порты 28h-2Dh: плата есть? (modem.inc)
        call clmode
        call loadall
        call pginit             ; страница 0
        call markall
mainlp: call keys
        lda quit
        ora a
        jnz kcancel
        call dokeys
        call render
        ei
mainhlt:hlt                     ; до кадра: клавиатуру опрашивает обработчик
        jmp mainlp

; Захват машины без ОС: RST 7 на свой обработчик, экран в ноль, палитра.
hwinit: di
        mvi a,88h
        out VV_CTL
        mvi a,0C3h
        sta 38h
        lxi h,isr
        shld 39h
        lxi h,0                 ; весь экран 8000h-FFFFh — в ноль
        lxi b,4000h
        call clrstk
        call s16clr
        mvi a,0FFh
        sta scroll
        xra a
        sta cvis
        lxi h,COLS4
        call mkpal
        lxi h,kbisr             ; прошлый кадр и защелка клавиш — в ноль
        mvi b,18
        xra a
hw1:    mov m,a
        inx h
        dcr b
        jnz hw1
        ei
        hlt                     ; два кадра: палитра уходит в обработчике кадра
        hlt
        hlt
        ret

; Ждать, пока АР2 (строка матрицы 1, столбец 2) отпущена: не дольше 150 кадров.
arwait: mvi b,150
aw1:    lda kbmat+1
        ani 04h
        jz aw2
        ei
        hlt
        dcr b
        jnz aw1
aw2:    xra a                   ; что набралось пока, — не нажатия
        lxi h,kblat
        mvi b,9
aw3:    mov m,a
        inx h
        dcr b
        jnz aw3
        sta keyn
        mvi a,0FFh
        sta lastr
        ret

; Сообщение HL — в строку A, колонка 2, белым; остальное пусто.
msgrow: sta drr
        push h
        call rowclr
        pop h
        lxi d,rowt+2
        call cpstr
        mvi a,A_LINK
        jmp drall

; Тестовый звук источника A (0-2 AY, 3 ВИ53, 4 динамик PC0): примерно 0,4 с; для PCM звук идет только от ESP, теста нет.
tone:   cpi 3
        jz tvi
        jc tay
        cpi 5
        jnc tpcm
        di                      ; динамик: PC0 ВВ55 щелкает вручную, 400 полупериодов
        mvi d,1
        lxi b,400
tpc1:   mov a,d
        out VV_CTL
        xri 1
        mov d,a
        mvi e,150
tpc2:   dcr e
        jnz tpc2
        dcx b
        mov a,b
        ora c
        jnz tpc1
        xra a
        out VV_CTL              ; PC0 в ноль
        ei
        ret
tpcm:   sui 5                   ; PCM: ESP играет тон в левом (0) или правом (1) канале
        sta vqd
        mvi a,17h
        mvi b,1
        jmp rq
tay:    mov c,a                 ; AY: канал C, период 00FEh, громкость 15, остальные каналы закрыты
        lxi h,aymix
        mvi b,0
        dad b
        mov d,m
        mvi a,7
        out 15h
        mov a,d
        out 14h
        mov a,c
        add a
        out 15h
        mvi a,0FEh
        out 14h
        mov a,c
        add a
        inr a
        out 15h
        xra a
        out 14h
        mov a,c
        adi 8
        out 15h
        mvi a,0Fh
        out 14h
        call twait
        mov a,c
        adi 8
        out 15h
        xra a
        out 14h
        mvi a,7
        out 15h
        mvi a,3Fh
        out 14h
        ret
tvi:    mvi a,36h               ; ВИ53: канал 0, режим 3, счет 0BB8h (500 Гц); потом режим 1 - выход в единице, тишина
        out 0Bh
        mvi a,0B8h
        out 08h
        mvi a,0Bh
        out 08h
        call twait
        mvi a,32h
        out 0Bh
        ret
twait:  ei
        mvi b,20
tw1:    hlt
        dcr b
        jnz tw1
        ret
aymix:  db 3Eh, 3Dh, 3Bh

; Нет связи: сообщение HL и ожидание сброса (fatal нужен modem.inc).
fatal:  mvi a,8
        call msgrow
fat1:   call bbpend
        ei
        hlt
        jmp fat1

        .include modem.inc

; ---------------------------------------------------------------- канал
; Канал — в кадры: очистка и AT*CL (fw/vchan.h).
clmode: mvi a,6
        out PFCR
        lxi h,m_atcl
        jmp txs

; Запрос A с B байтами данных из vqd. Ответ: rsplen, rspdat (modem.inc,
; request). Ответа ждать до ~8 с. CY — нет.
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

; Запрос с проверкой: CY — плата не ответила или статус не VS_OK.
rq:     call vreq
        rc
        lda rspdat
        ora a
        rz
        stc
        ret

; ---------------------------------------------------------------- чтение
; Все настройки платы: поля, порядок загрузки, клавиши, имена образов.
loadall:
        mvi a,2                 ; GET: статус и поля 0..21
        mvi b,0
        call rq
        jc lderr
        lda rsplen
        cpi NFIELD+1
        jc lderr
        lxi h,rspdat+1
        lxi d,val
        mvi b,NFIELD
        call copyb
        lxi h,val
        lxi d,oval
        mvi b,NFIELD
        call copyb
        mvi a,0Dh               ; BORDER
        mvi b,0
        call rq
        jc lderr
        lda rsplen
        cpi 8
        jc lderr
        lxi h,rspdat+1
        lxi d,obord
        mvi b,7
        call copyb
        call mkperm
        mvi a,0Eh               ; KEYMAP
        mvi b,0
        call rq
        jc lderr
        lda rsplen
        cpi 32
        jc lderr
        lxi h,rspdat+1
        lxi d,keymap
        mvi b,31
        call copyb
        lxi h,rspdat+1
        lxi d,okeymap
        mvi b,31
        call copyb
        mvi c,0                 ; имена: STRGET 0..4 (4 — сеть Wi-Fi)
ld1:    push b
        mov a,c
        sta vqd
        mvi a,0Fh
        mvi b,1
        call rq
        pop b
        jc lderr
        mov a,c                 ; слот c: strs + 32 c
        call slotp              ; HL
        push h
        lda rsplen
        dcr a
        mov b,a
        lxi d,rspdat+1
        call copyname
        pop h
        lxi d,ostr-strs
        dad d
        lda rsplen
        dcr a
        mov b,a
        lxi d,rspdat+1
        call copyname
        inr c
        mov a,c
        cpi 5
        jnz ld1
        mvi c,0                 ; имена файлов клавиш: STRGET 13..20 в слоты за сетью
ld2:    push b
        mov a,c
        adi 13
        sta vqd
        mvi a,0Fh
        mvi b,1
        call rq
        pop b
        jc lderr
        mov a,c
        adi 5
        call slotp
        lda rsplen
        dcr a
        mov b,a
        lxi d,rspdat+1
        call copyname
        inr c
        mov a,c
        cpi NFS
        jnz ld2
        xra a
        sta kfd
        mvi a,7                 ; имя WebDAV
        sta vqd
        mvi a,0Fh
        mvi b,1
        call rq
        jc lderr
        lxi h,duser
        lda rsplen
        dcr a
        mov b,a
        lxi d,rspdat+1
        call copyname
        mvi a,5                 ; пароль Wi-Fi: плата отвечает знаком «*», если он сохранён
        call pwknown
        sta wpset
        mvi a,8                 ; пароль WebDAV, так же
        call pwknown
        sta dpset
        ret
; STRGET A (5 или 8) -> A: 2 — пароль на плате есть, 0 — нет. Бит 1 флага wpset/dpset: «есть на плате»
; (рисуется звёздочками, как введённый), бит 0 — «введён здесь» (только он шлётся плате).
pwknown:sta vqd
        mvi a,0Fh
        mvi b,1
        call rq
        jc lderr
        lda rsplen
        dcr a
        rz
        mvi a,2
        ret
lderr:  lxi h,m_noans
        jmp fatal

; Имя: HL — слот (32 байта), DE — откуда, B — знаков (не больше 31); с нулем.
copyname:
        mov a,b
        cpi SLOT-1
        jc cn1
        mvi b,SLOT-1
cn1:    xchg                    ; HL — откуда, DE — куда
        mov a,b
        ora a
        jz cn3
cn2:    mov a,m
        stax d
        inx h
        inx d
        dcr b
        jnz cn2
cn3:    xra a
        stax d
        ret

; HL — слот имени A (strs + 32 A).
slotp:  mov l,a
        mvi h,0
        dad h
        dad h
        dad h
        dad h
        dad h
        lxi d,strs
        dad d
        ret

; Порядок загрузки: obord (BD_* и 0FFh) -> perm (все шесть) и benab (включены).
mkperm: xra a
        sta benab
        sta pn
        lxi h,obord
        mvi c,7
pm1:    mov a,m
        inx h
        cpi 7
        jnc pm2                 ; конец списка (0FFh)
        push h
        mov b,a
        call bitmask            ; A - 1 << B
        lxi h,benab
        ora m
        mov m,a
        mov a,b
        call permadd
        pop h
        dcr c
        jnz pm1
pm2:    mvi b,0                 ; остальные — выключенные, по номеру
pm3:    mov a,b
        call bitmask
        mov c,a
        lda benab
        ana c
        jnz pm4
        mov a,b
        call permadd
pm4:    inr b
        mov a,b
        cpi 7
        jnz pm3
        lda benab               ; магнитофон — резерв загрузчика: всегда включен
        ori 20h
        sta benab
        ret
; A — в конец perm.
permadd:
        push psw
        lda pn
        mov e,a
        mvi d,0
        lxi h,perm
        dad d
        pop psw
        mov m,a
        lda pn
        inr a
        sta pn
        ret
; A = 1 << B (B от 0 до 7). Портит E, D, HL.
bitmask:
        push b
        mov e,b
        mvi d,0
        lxi h,bitm
        dad d
        mov a,m
        pop b
        ret
bitm:   db 1, 2, 4, 8, 10h, 20h, 40h, 80h

; perm и benab -> bord (6 байт BORDER).
mkbord: lxi h,bord
        mvi b,7
        mvi a,0FFh
        call fillb
        lxi h,bord
        shld bp
        mvi c,0
mb1:    mov a,c
        mov e,a
        mvi d,0
        lxi h,perm
        dad d
        mov b,m
        call bitmask
        mov d,a
        lda benab
        ana d
        jz mb2
        lhld bp
        mov m,b
        inx h
        shld bp
mb2:    inr c
        mov a,c
        cpi 7
        jnz mb1
        ret

; ---------------------------------------------------------------- клавиши
; По одной: клавиша может открыть окно, а то оставляет в очереди остальное.
dokeys: lda keyn
        ora a
        rz
        call popq
        call key1
        jmp dokeys

; Первый код очереди — в A.
popq:   lda keyq
        push psw
        lxi h,keyq+1
        lxi d,keyq
        mvi b,15
        call copyb
        lda keyn
        dcr a
        sta keyn
        pop psw
        ret

; Ждать клавишу, код — в A.
getkey: call bbpend
        ei
        hlt
        call keys
        lda keyn
        ora a
        jz getkey
        jmp popq

key1:   mov c,a
        lda fnp                 ; после FFh — номер F2..F5
        ora a
        jz k1a
        xra a
        sta fnp
        mov a,c
        cpi 2
        jz kdefs
        cpi 3
        jz klang
        cpi 4
        jz ksave
        ret
k1a:    mov a,c                 ; АР2 — отмена: ей предупреждение нужно целым
        cpi 1Bh
        jz kcancel2
        xra a                   ; любая другая клавиша гасит и сообщение, и предупреждение
        sta cwarn
        lhld smsg
        mov a,h
        ora l
        jz k1b
        lxi h,0
        shld smsg
        mvi a,HELPROW
        call mrowscr
k1b:    mov a,c
        cpi 0FFh
        jz k_fn
        cpi 0F9h
        jz k_dn
        cpi 0F8h
        jz k_up
        cpi 0FAh
        jz k_rt
        cpi 0FBh
        jz k_lf
        cpi 0Dh
        jz k_vk
        cpi ' '
        jz k_vk
        cpi 9
        jz k_nextp
        cpi 0FDh
        jz k_nextp
        cpi 8
        jz k_prevp
        cpi 0FCh
        jz k_prevp
        cpi 0FEh
        jz showhelp
        ret
k_fn:   mvi a,1
        sta fnp
        ret
k_vk:   xra a
        jmp chgrow
k_rt:   mvi a,1
        jmp chgrow
k_lf:   mvi a,0FFh
        jmp chgrow

k_dn:   lda sel
        inr a
        mov b,a
        lda pcnt
        cmp b
        rz
        mov a,b
        call skdn
        mov b,a                 ; страница кончается заголовками: за последним действием не уходить
        lda pcnt
        cmp b
        rz
        rc
        mov a,b
        jmp setsel
k_up:   lda sel
        ora a
        rz
        dcr a
        call skup
        cpi 0FFh                ; выше только заголовки: остаться
        rz
        jmp setsel
; Заголовок группы не выбирается: перешагнуть.
skdn:   push psw
        call lrow
        lda etype
        cpi T_HDR
        jz skd1
        pop psw
        ret
skd1:   pop psw
        inr a
        jmp skdn
skup:   push psw
        call lrow
        lda etype
        cpi T_HDR
        jz sku1
        pop psw
        ret
sku1:   pop psw
        ora a
        jz sku2
        dcr a
        jmp skup
sku2:   mvi a,0FFh
        ret
; A — новая выбранная строка.
setsel: push psw
        lda sel
        call mrow
        pop psw
        sta sel
        call fixtop
        lda sel
        call mrow
        mvi a,HELPROW
        jmp mrowscr
; Выбранная строка видна? Нет — сдвинуть окно и пометить страницу.
fixtop: lda ptop
        mov b,a
        lda sel
        cmp b
        jc ft1                  ; выше окна
        sub b
        cpi NVIS
        rc
        lda sel                 ; ниже окна: она — нижняя
        sui NVIS-1
ft1:    sta ftn                 ; новый ptop; B — прежний
        sub b
        mov c,a
        lda bb_on
        ora a
        jz ftmark
        mov a,c
        cpi 1                   ; сдвиг на пункт вниз (1) или вверх (FFh): блиттер копирует строки
        jz scrp
        cpi 0FFh
        jz scrp
ftmark: lda ftn
        sta ptop
        jmp markpage
; A — сдвиг ptop (1: страница уходит вверх, FFh: вниз): копируются NVIS-1 строк, рисуется одна краевая.
scrp:   push psw
        call render             ; что ждало — с прежним ptop, до сдвига
        lda ftn
        sta ptop
        mvi l,0
        mvi b,32
        mvi e,(NVIS-1)*16
        mvi c,255-16*(ROW0+1)
        mvi d,255-16*ROW0
        pop psw
        dcr a
        mvi a,ROW0+NVIS-1
        jz scx
        mvi c,255-16*ROW0
        mvi d,255-16*(ROW0+1)
        mvi a,ROW0
scx:    push psw
        call bbcopy
        pop psw
        call mrowscr
        mvi a,HELPROW
        jmp mrowscr
; Блиттер COPY по вертикали: L — x в парах, B — ширина в колонках, C — откуда (верхняя строка растра),
; D — куда, E — высота в строках.
bbcopy: mvi a,03h
        call bbp
        mov a,l
        call bbp
        mov a,c
        call bbp
        mov a,b
        call bbp
        mov a,e
        call bbp
        mov a,l
        call bbp
        mov a,d
        call bbp
        mvi a,1
        sta bb_dirty
        ret

k_nextp:
        lda pg
        inr a
        cpi NPAGES
        jc setpg
        xra a
        jmp setpg
k_prevp:
        lda pg
        ora a
        jnz kpv1
        mvi a,NPAGES
kpv1:   dcr a
; A — страница.
setpg:  sta pg
        call pginit
        xra a
        sta ptop
        call skdn               ; страница может начинаться с заголовка (Wi-Fi)
        sta sel
        jmp markall

; Страница pg: строки и их число.
pginit: lda pg
        call pgent
        inx h
        inx h                   ; мимо имени
        mov e,m
        inx h
        mov d,m
        inx h
        mov a,m
        sta pcnt
        xchg
        shld prow
        lda pg
        ora a
        cz kreb                 ; страница «Загрузчик»: правила клавиш — хвостом
        ret
; HL — запись страницы A (6 байт: dw имя, dw строки, db число, 0).
pgent:  mov l,a
        mvi h,0
        mov e,l
        mov d,h
        dad h
        dad h
        dad d                   ; * 5
        dad d                   ; * 6
        lxi d,pages
        dad d
        ret

; ---------------------------------------------------------------- строки
; Запись строки A текущей страницы -> etype..ehlp (9 байт).
; Страница «Загрузчик» (pg = 0): строки 0..NBOOT-1 — таблица, дальше правила клавиш: строки
; NBOOT..NBOOT+kn-1 (маски из kidx, шаблон — строка 0 rows_keys) и «Добавить правило»
; (строка 1 rows_keys).
lrow:   mov c,a
        lda pg
        ora a
        mov a,c
        jnz lrow0
        cpi NBOOT
        jc lrow0
        sui NBOOT
        mov c,a
        lhld prow
        push h
        lxi h,rows_keys
        shld prow
        lda kn
        cmp c
        jz lr_add
        jc lr_add
        xra a
        call lrow0
        mov e,c
        mvi d,0
        lxi h,kidx
        dad d
        mov a,m
        sta earg
        jmp lr_end
lr_add: mvi a,1
        call lrow0
lr_end: pop h
        shld prow
        ret
lrow0:  mov e,a
        mvi d,0
        mov l,a
        mvi h,0
        dad h
        dad h
        dad h
        dad d                   ; * 9
        xchg
        lhld prow
        dad d
        lxi d,etype
        mvi b,9
        jmp copyb

; HL = &val[earg].
valp:   lda earg
        mov e,a
        mvi d,0
        lxi h,val
        dad d
        ret

; Изменить выбранную строку: A = 1 вправо, 0FFh влево, 0 — ВК.
chgrow: sta edir
        lda sel
        call lrow
        call isdis
        jz cg_ok
        cpi 1
        lxi h,m_dis
        jz cg_m
        lxi h,m_disdev
cg_m:   shld smsg
        mvi a,HELPROW
        jmp mrowscr
cg_ok:
        lda etype
        cpi T_ENUM
        jz cenum
        cpi T_BIT
        jz cbit
        cpi T_BITN
        jz cbit
        cpi T_NUM
        jz cnum
        cpi T_BORD
        jz cbord
        cpi T_KEYS
        jz ckeys
        cpi T_ADD
        jz kadd
        cpi T_CAB
        jz ccab
        cpi T_SWP
        jz cswp
        lda edir
        ora a
        rnz                     ; файл и действие — только ВК
        lda etype
        cpi T_FILE
        jz filepick
        cpi T_WPAS
        jz wpassin
        cpi T_DUSR
        jz duserin
        cpi T_DPAS
        jz dpassin
        cpi T_KEYG
        jz keygen
        lda earg
        ora a
        jz ksave
        cpi 1
        jz kcancel2
        jmp kdefs

; Строка etype недоступна? NZ — да: порядок загрузки и клавиши при загрузчике машины — ПЗУ
; (поле 5 = 0): ПЗУ грузит по-своему, плата туда не вмешивается.
isdis:  lda val+5
        ora a
        jnz id_dev
        lda etype
        cpi T_BORD
        jz id_yes
        cpi T_KEYS
        jz id_yes
        cpi T_ADD
        jz id_yes
        cpi T_HDR               ; «При удержании» — вместе с правилами
        jz id_yes
; Строки устройства, которое выключено выключателем (val[0] = dev_off): образы квазидисков, их
; сброс и сохранение, система НЖМД, виртуальный НГМД — A = 2.
id_dev: lda etype
        cpi T_DUSR              ; имя и пароль WebDAV - под его выключателем (поле 21)
        jz id_dv
        cpi T_DPAS
        jz id_dv
        cpi T_CAB               ; шлейф, порядок, готовность, предкомпенсация — под выключателем НГМД
        jz id_fd
        cpi T_SWP
        jz id_fd
        cpi T_NUM
        jnz id_d1
        lda earg                ; громкости: AY (10-12) под AY, таймер (13) под таймером, PCM (15, 16) под PCM
        cpi 2
        jz id_fd
        cpi 10
        jc id_no
        cpi 13
        jc id_ay
        jz id_tm
        cpi 15
        jc id_no
        lda val+24
        jmp id_ofm
id_ay:  mvi b,10h
        jmp id_m
id_tm:  lda val+4
id_ofm: ora a
        jz id_no
        mvi a,2
        ora a
        ret
id_dv:  lda val+21
        ora a
        jnz id_no
        mvi a,2
        ora a
        ret
id_fd:  mvi b,01h
        jmp id_m
id_d1:  cpi T_FILE
        jz id_f
        cpi T_BIT
        jz id_b
        cpi T_ENUM
        jnz id_bn
        lda earg                ; режим VGA (поле 3) - под выключателем VGA; готовность НГМД (поле 1), виртуальный НГМД (поле 20) — под выключателем НГМД, мышь для левши (поле 9) — под мышью
        cpi 9
        jz id_ms
        cpi 3
        jz id_vg
        cpi 1
        jz id_fd
        cpi 20
        jnz id_no
        mvi b,01h
        jmp id_m
id_vg:  mvi b,20h               ; dev_off разряд 5: выход VGA выключен
        jmp id_m
id_bn:  cpi T_BITN              ; блиттер (разряд 6) работает только через VGA - под её выключателем
        jnz id_no
        lda eaux
        cpi 40h
        jnz id_no
        jmp id_vg
id_ms:  lda val+22              ; mouse_off
        ora a
        jz id_no
        mvi a,2
        ora a
        ret
id_f:   lda earg                ; образ 10h — 02h, 11h — 04h, система — 08h, образ виртуального НГМД — 01h
        mvi b,02h
        ora a
        jz id_m
        mvi b,04h
        cpi 1
        jz id_m
        mvi b,08h
        cpi 2
        jz id_m
        mvi b,01h
        jmp id_m
id_b:   lda earg                ; предкомпенсация с 44-й дорожки (поле 2) — под НГМД; сброс и сохранение: поля 18 и 19, разряд aux — номер диска
        cpi 2
        jz id_fd
        cpi 18
        jc id_no
        lda eaux
        mvi b,02h
        cpi 01h
        jz id_m
        mvi b,04h
id_m:   lda val
        ana b
        jz id_no
        mvi a,2
        ora a
        ret
id_no:  xra a
        ret
id_yes: mvi a,1
        ora a
        ret

; Строка выбранная изменилась.
mrsel:  lda sel
        jmp mrow

cenum:  lda earg
        cpi 5
        jnz cenum1
        call valp               ; загрузчик машины: ПЗУ <-> подставной (0 <-> 2); 1 — прежнее «только при включении»
        mov a,m
        ora a
        mvi a,2
        jz cbt1
        xra a
cbt1:   mov m,a
        jmp markall
cenum1: call valp
        lda edir
        ora a
        jnz ce1
        mvi a,1
ce1:    add m
        cpi 0FFh
        jnz ce2
        lda eaux
        dcr a
        jmp ce3
ce2:    mov b,a
        lda eaux
        cmp b
        mov a,b
        jnz ce3
        xra a
ce3:    mov m,a
        lda earg
        cpi 5                   ; загрузчик машины: порядок и клавиши то включаются, то нет
        jz markall
        cpi 4                   ; таймер: его громкость гаснет сразу
        jz markall
        cpi 21                  ; WebDAV: имя и пароль гаснут вместе с ним
        jz markall
        jmp mrsel

cbit:   call valp
        mov b,m
        lda eaux
        xra b
        mov m,a
        lda etype
        cpi T_BITN
        jz markall              ; выключатель устройства: вложенные строки меняют цвет сразу
        jmp mrsel

cnum:   lda edir
        ora a
        jnz cn0
        lda earg                ; ВК на громкости - тестовый звук источника
        sui VF_VOL0
        jmp tone
cn0:
        call valp
        mov a,m
        ani 0Fh
        mov b,a
        lda edir
        add b
        cpi 0FFh
        rz
        mov b,a
        lda eaux
        cmp b
        rc
        mov a,m
        ani 0F0h
        ora b
        mov m,a
        lda earg                ; источник смесителя: слышно сразу
        sui VF_VOL0
        jc mrsel
        cpi 8
        jnc mrsel
        add a
        add a
        add a
        add a
        ora b
        out PMIX
        call mrsel              ; число на экране - до звука
        call render
        lda earg                ; и тестовый звук этого источника
        sui VF_VOL0
        jmp tone

; Порядок загрузки: влево, вправо — устройство на место выше, ниже; ВК — вкл/выкл.
cbord:  lda earg
        mov e,a
        mvi d,0
        lxi h,perm
        dad d                   ; HL — &perm[слот]
        lda edir
        ora a
        jz cb_tg
        cpi 1
        jz cb_dn
        lda earg                ; вверх
        ora a
        rz
        mov b,m
        dcx h
        mov a,m
        mov m,b
        inx h
        mov m,a
        lda sel
        call mrow               ; прежняя
        lda sel
        dcr a
        jmp cb_mv
cb_dn:  lda earg
        cpi 6
        rz
        mov b,m
        inx h
        mov a,m
        mov m,b
        dcx h
        mov m,a
        lda sel
        call mrow
        lda sel
        inr a
cb_mv:  sta sel
        jmp mrsel
cb_tg:  mov b,m
        mov a,b
        cpi 5
        jnz cb_t1
        lxi h,m_tape            ; магнитофон не выключить: загрузчик уходит на него, когда список кончился
        shld smsg
        mvi a,HELPROW
        jmp mrowscr
cb_t1:  call bitmask
        mov b,a
        lda benab
        xra b
        sta benab
        jmp mrsel

; Шлейф: Шугарт <-> ПК с перекруткой (разряд 0 поля 6).
ccab:   call valp
        mov a,m
        xri 1
        mov m,a
        jmp mrsel
; Порядок: прямой <-> A: и B: переставлены (разряд 1 поля 6); с любым шлейфом.
cswp:   call valp
        mov a,m
        xri 2
        mov m,a
        jmp mrsel
; Правило клавиш: влево, вправо — устройство 0..5 по кругу, ВК — удалить правило.
ckeys:  lda earg
        mov e,a
        mvi d,0
        lxi h,keymap
        dad d
        lda edir
        ora a
        jz kdel
        cpi 1
        mov a,m
        jz ck_r
        ora a                   ; влево: 0 -> 6, файл (80h+) -> 6
        jz ck_l0
        cpi 7
        jc ck_l1
ck_l0:  mvi a,7
ck_l1:  dcr a
        jmp ck_s
ck_r:   cpi 6                   ; вправо: 6 и файл -> 0
        jc ck_r1
        mvi a,0FFh
ck_r1:  inr a
ck_s:   mov m,a
        jmp mrsel
kdel:   mvi m,0FFh
        jmp markall             ; markall пересобирает список правил

; Список правил: kidx — номера ячеек keymap, где устройство задано; kn — их число.
krebuild:
        lxi h,keymap
        lxi d,kidx
        mvi b,0
        mvi c,0
kr1:    mov a,m
        cpi 0FFh
        jz kr2
        mov a,b
        stax d
        inx d
        inr c
kr2:    inx h
        inr b
        mov a,b
        cpi 31
        jnz kr1
        mov a,c
        sta kn
        ret
; Страница клавиш: пересобрать список, число строк = правила + «Добавить», выбор в пределах.
kreb:   call krebuild
        lda kn
        adi NBOOT+1
        sta pcnt
        mov b,a
        lda sel
        cmp b
        rc
        mov a,b
        dcr a
        sta sel
        jmp fixtop

; ВК на «Добавить правило»: окно 1 — клавиши (ВК переключает, верхний пункт — дальше),
; окно 2 — устройство (верхний пункт — назад). АР2 — отмена.
kadd:   lda edir
        ora a
        rnz
        xra a
        sta kmask
ka0:    lxi h,l_add
        shld elab
        mvi a,1
        sta fmode
        mvi a,5
        sta fcnt
        xra a
        sta fsel
        sta ftop
ka1:    call kfill
ka2:    call klist
        jc ka_end
        cpi 5                   ; «Далее» - последний пункт (после F1..F5)
        jz ka_dev
        mov b,a
        call bitmask
        mov b,a
        lda kmask
        xra b
        sta kmask
        jmp ka1
ka_dev: lda kmask
        ora a
        jz ka2                  ; ни одной клавиши: дальше нельзя
        lxi h,l_adddev
        shld elab
        mvi a,2
        sta fmode
        mvi a,8
        sta fcnt
        call kdevfill
        xra a
        sta fsel
        sta ftop
        call klist
        jc ka_end
        ora a
        jz ka0                  ; «назад»
        dcr a
        mov b,a                 ; устройство
        cpi 7
        jnz ka_set
        call kfpick             ; «Файл с карты»: выбрать имя из /sd/rom; CY - отмена
        jc ka_end
        mov b,a
ka_set: lda kmask
        dcr a
        mov e,a
        mvi d,0
        lxi h,keymap
        dad d
        mov m,b
        push d
        call krebuild
        pop d                   ; E — ячейка: выбрать новое правило
        lxi h,kidx
        mvi c,0
ka3:    mov a,m
        cmp e
        jz ka4
        inx h
        inr c
        jmp ka3
ka4:    mov a,c
        adi NBOOT
        sta sel
        call fixtop
ka_end: xra a
        sta fmode
        lxi h,l_addr            ; подпись строки - как была
        shld elab
        jmp markall

; Список в окне (fdraw): ВК — A = пункт (Z, если верхний), АР2 — перенос C (флаг C).
klist:  xra a               ; окно только открыто: рисуем целиком
        sta fdv
klist1: call ffix
        call fdraw
        call getkey
        cpi 0FFh
        jnz kl1
        call getkey             ; F2..F5 — мимо
        jmp klist1
kl1:    cpi 1Bh
        jz kl_c
        cpi 0Dh
        jz kl_ok
        cpi ' '
        jz kl_ok
        cpi 0F9h
        jz kl_dn
        cpi 0F8h
        jz kl_up
        jmp klist1
kl_ok:  lda fsel
        ora a
        ret
kl_c:   stc
        ret
kl_dn:  lda fsel
        mov b,a
        lda fcnt
        cmp b
        jz klist1
        mov a,b
        inr a
        sta fsel
        jmp klist1
kl_up:  lda fsel
        ora a
        jz klist1
        dcr a
        sta fsel
        jmp klist1
; Пункты окна клавиш: «F1: вкл» — слоты fpool 0..4 по kmask.
kfill:  mvi c,0
kf1:    mov a,c
        call fslot
        xchg
        mvi a,'F'
        stax d
        inx d
        mov a,c
        adi '1'
        stax d
        inx d
        mvi a,':'
        stax d
        inx d
        mvi a,' '
        stax d
        inx d
        push d                  ; bitmask портит DE
        mov b,c
        call bitmask
        pop d
        mov b,a
        lda kmask
        ana b
        lxi h,v_off
        jz kf2
        lxi h,v_on
kf2:    call cpstr
        xra a
        stax d
        inr c
        mov a,c
        cpi 5
        jnz kf1
        ret
; Слот kfs (0..7) занят правилом? Z — да. C — слот. Портит A, B, D, HL.
kfused: mov a,c
        ori 80h
        mov d,a
        lxi h,keymap
        mvi b,31
kfu1:   mov a,m
        cmp d
        rz
        inx h
        dcr b
        jnz kfu1
        inr b                   ; NZ
        ret

; «Файл с карты» для правила клавиш kmask: слот правила (если там уже файл) или первый, на который никто не ссылается;
; имя выбирается из списка /sd/rom (FILE 3). A - 80h + слот; CY - отмена (имя прежнее).
kfpick: lda kmask
        dcr a
        mov e,a
        mvi d,0
        lxi h,keymap
        dad d
        mov a,m
        cpi 80h
        jc kfp1
        cpi 80h+NFS
        jnc kfp1                ; 0FFh - ячейка пуста
        ani 7                   ; в ячейке уже файл: тот же слот
        mov c,a
        jmp kfp3
kfp1:   mvi c,0
kfp2:   call kfused
        jnz kfp3
        inr c
        mov a,c
        cpi NFS
        jnz kfp2
        stc                     ; слотов нет
        ret
kfp3:   mov a,c
        sta kfs
        adi 5
        sta earg
        call slotp
        lda kmask               ; своя ячейка уже с файлом: имя не стираем, иначе - слот свободен, имя старое
        dcr a
        mov e,a
        mvi d,0
        lxi h,keymap
        dad d
        mov a,m
        cpi 80h
        jc kfp6
        cpi 80h+NFS
        jc kfp5                 ; файл
kfp6:   lda earg
        call slotp
        mvi m,0
kfp5:        mvi a,3
        sta eaux
        call filepick
        lda fpa                 ; earg окно списка уже затёрло: слот - из копии filepick
        call slotp
        mov a,m
        ora a
        jnz kfp4
        stc                     ; отмена или «нет»
        ret
kfp4:   mvi a,1
        sta kfd
        lda kfs
        ori 80h
        ret

; Пункты окна устройств: имена BD_* 0..5 — слоты 0..5.
kdevfill:
        mvi c,0
kdf1:   mov a,c
        call fslot
        push h
        mov a,c
        call devstr
        pop d
        call cpstr
        xra a
        stax d
        inr c
        mov a,c
        cpi 8
        jnz kdf1
        ret

; ---------------------------------------------------------------- пометки
; Экранная строка A — перерисовать.
mrowscr:
        mov e,a
        mvi d,0
        lxi h,rdirty
        dad d
        mvi m,1
        ret
; Строка страницы A — перерисовать, если видна.
mrow:   mov b,a
        lda ptop
        mov c,a
        mov a,b
        sub c
        rc
        cpi NVIS
        rnc
        adi ROW0
        jmp mrowscr
markpage:
        mvi a,ROW0
mpg1:   push psw
        call mrowscr
        pop psw
        inr a
        cpi ROW0+NVIS
        jnz mpg1
        mvi a,HELPROW
        jmp mrowscr
markall:
        lda pg
        ora a
        cz kreb
        lxi h,rdirty
        mvi b,NROWS
        mvi a,1
        jmp fillb

; Все помеченные строки — нарисовать; блиттер: команды ушли в буфер, один SHOW и в кольцо.
render: call render0
; Блиттер: накопленные команды — на экран (SHOW и кольцо); окна рисуют сами и зовут это перед ожиданием клавиши.
bbpend: lda bb_dirty
        ora a
        rz
        xra a
        sta bb_dirty
        jmp bbsend
render0:mvi c,0
rn1:    mov a,c
        cpi NROWS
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
        mov a,c
        call drow
        pop b
rn2:    inr c
        jmp rn1

; ---------------------------------------------------------------- рисование
; Строка rowt — пробелами.
rowclr: lxi h,rowt
        mvi b,NCOLS
        mvi a,' '
        jmp fillb

; Строку HL (с нулем) — в DE, без нуля; DE — за последним знаком.
cpstr:  call tr
cps1:   mov a,m
        ora a
        rz
        stax d
        inx h
        inx d
        jmp cps1

; Язык подписей: HL, указывающий в таблицу tabru, при английском языке (val[LANGF]) переводится в taben
; (раскладки одинаковы, поправка taben - tabru). Прочие адреса (имена образов, пароль, rowt) не трогаются,
; уже переведённый указатель тоже (он за концом tabru).
tr:     lda val+LANGF
        ora a
        rz
        push d
        push h
        lxi d,0-tabru
        dad d                   ; HL = HL - tabru; нет переноса -- ниже таблицы
        jnc tr9
        lxi d,taben-tabru
        mov a,l
        sub e
        mov a,h
        sbb d
        jnc tr9                 ; не меньше размера таблицы
        pop h
        dad d
        pop d
        ret
tr9:    pop h
        pop d
        ret

; Длина строки HL -> B. HL портится.
slen:   mvi b,0
sl1:    mov a,m
        ora a
        rz
        inx h
        inr b
        jmp sl1

; rowt с колонки B, C знаков, цвет A — в строку drr. Названия клавиш в тексте стоят между знаками 01h: знак - пробел
; с краю плашки, участок между знаками рисуется выворотом (буква и фон меняются местами).
sgo:    sta sgm_a
        xra a
        sta sgm_s
        mov a,b
        sta sgm_r
        lxi h,rowt
        mov e,b
        mvi d,0
        dad d
sgm_l:  mov a,c
        ora a
        jz sgm_f
        mov a,m
        cpi 1
        jnz sgm_x
        mvi m,' '
        lda sgm_s
        ora a
        jnz sgm_c
        call sgm_run            ; открытие: участок до знака - обычным цветом
        mvi a,1
        sta sgm_s
        mov a,b
        sta sgm_r
        jmp sgm_x
sgm_c:  inr b                   ; закрытие: знак входит в плашку
        call sgm_run
        mov a,b
        sta sgm_r
        dcr b
        xra a
        sta sgm_s
sgm_x:  inx h
        inr b
        dcr c
        jmp sgm_l
sgm_f:  call sgm_run
        ret
sgm_run: lda sgm_r
        mov e,a
        mov a,b
        sub e
        rz
        push h
        push b
        mov c,a
        mov b,e
        lda sgm_s
        ora a
        lda sgm_a
        cnz sgm_inv
        call sgo1
        pop b
        pop h
        ret
sgm_inv: mov d,a
        rlc
        rlc
        ani 0Ch
        mov e,a
        mov a,d
        rrc
        rrc
        ani 03h
        ora e
        ret
sgo1:   sta dat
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
        jmp segx
; Вся строка цветом A.
drall:  mvi b,0
        mvi c,NCOLS
        jmp sgo

; Экранная строка A (0..24).
drow:   sta drr
        call rowclr
        lda drr
        ora a
        jz dr_ttl
        cpi 1
        jz dr_tab
        cpi 2
        jz dr_sep
        cpi SEP2
        jz dr_sep
        cpi HELPROW
        jz dr_hlp
        cpi HINTROW
        jz dr_hnt
        jmp drpr

dr_ttl: lxi h,s_title
        lxi d,rowt+1
        call cpstr
        mvi a,A_BAR
        jmp drall
dr_hnt: lxi h,s_hint
        lxi d,rowt+1
        call cpstr
        mvi a,A_BAR
        jmp drall
dr_sep: lxi h,rowt
        mvi b,NCOLS
        mvi a,0C4h
        call fillb
        mvi a,A_TAG
        jmp drall
; Строка помощи или сообщение.
dr_hlp: lhld smsg
        mov a,h
        ora l
        jz dh1
        lxi d,rowt+1
        call cpstr
        mvi a,A_LINK
        jmp drall
dh1:    lda sel
        call lrow
        lhld ehlp
        mov a,h
        ora l
        jz dh2
        lxi d,rowt+1
        call cpstr
dh2:    mvi a,A_TAG
        jmp drall
; Вкладки.
dr_tab: mvi a,1
        sta tcol
        xra a
        sta tp_
tb1:    lda tp_
        call pgent
        mov e,m
        inx h
        mov d,m
        xchg                    ; HL — имя страницы
        call tr
        push h
        call slen
        mov a,b
        sta tlen
        lda tcol
        mov e,a
        mvi d,0
        lxi h,rowt
        dad d
        mvi m,' '
        inx h
        xchg                    ; DE — место имени
        pop h
        call cpstr
        mvi a,' '
        stax d
        lda tp_                 ; выбранная: колонка и длина для подсветки
        mov b,a
        lda pg
        cmp b
        jnz tb2
        lda tcol
        sta tbs
        lda tlen
        adi 2
        sta tbl
tb2:    lda tlen
        adi 2
        mov b,a
        lda tcol
        add b
        sta tcol
        lda tp_
        inr a
        sta tp_
        cpi NPAGES
        jnz tb1
        mvi a,A_TEXT
        call drall
        lda tbs
        mov b,a
        lda tbl
        mov c,a
        mvi a,A_SEL
        jmp sgo

; Строка страницы под экранной строкой drr.
drpr:   lda drr
        sui ROW0
        mov b,a
        lda ptop
        add b
        sta dri
        mov b,a
        lda pcnt
        cmp b
        jc drblank
        jz drblank
        mov a,b
        call lrow
        lxi d,rowt+LABCOL
        lda etype
        cpi T_KEYS
        jz dp_key
        cpi T_BORD
        jz dp_ord
        lhld elab
        call cpstr
        jmp dp_val
dp_key: mvi a,' '               ; правило - подпункт группы «При удержании»: отступ и название клавиши
        stax d
        inx d
        stax d
        inx d
        lda earg
        inr a
        call keyname
        jmp dp_val
dp_ord: lda earg                ; список порядка — как один пункт: подпись только у первой строки
        ora a
        jnz dp_val
        lhld elab
        call cpstr
dp_val: lda etype
        cpi T_ENUM
        jz dv_enum
        cpi T_BIT
        jz dv_bit
        cpi T_BITN
        jz dv_bitn
        cpi T_NUM
        jz dv_num
        cpi T_BORD
        jz dv_ord
        cpi T_KEYS
        jz dv_key
        cpi T_WPAS
        jz dv_pass
        cpi T_DUSR
        jz dv_duser
        cpi T_DPAS
        jz dv_dpas
        cpi T_KEYG
        jz dv_keyg
        cpi T_CAB
        jz dv_cab
        cpi T_SWP
        jz dv_swp
        cpi T_FILE
        jz dv_file
; Цвета: метка и значение; выбранная строка — целиком подсветкой.
dv_done:lda sel
        mov b,a
        lda dri
        cmp b
        mvi b,A_LINK
        mvi c,A_LINK
        jnz dd1
        mvi b,A_SEL
        mvi c,A_SEL
dd1:    mov a,b
        sta at1
        mov a,c
        sta at2
        call isdis
        jz dd2
        lda sel                 ; недоступная строка — серым, выбранная — как всегда
        mov b,a
        lda dri
        cmp b
        jz dd2
        mvi a,A_TAG
        sta at1
        sta at2
dd2:    lda at1
        mvi b,0
        mvi c,VALCOL
        call sgo
        lda at2
        mvi b,VALCOL
        mvi c,NCOLS-VALCOL
        jmp sgo
drblank:mvi a,A_TEXT
        jmp drall

dv_enum:call valp
        mov a,m
        mov b,a
        lda eaux
        cmp b
        jc dve1                 ; значение вне таблицы — первая строка
        jz dve1
        mov a,b
        jmp dve2
dve1:   xra a
dve2:   add a
        mov c,a
        mvi b,0
        lhld etab
        dad b
        mov a,m
        inx h
        mov h,m
        mov l,a
dv_str: lxi d,rowt+VALCOL
        call cpstr
        jmp dv_done
dv_bit: call valp
        lda eaux
        ana m
        lxi h,v_off
        jz dv_str
        lxi h,v_on
        jmp dv_str
dv_bitn:call valp
        lda eaux
        ana m
        lxi h,v_on
        jz dv_str
        lxi h,v_off
        jmp dv_str
; Число и полоска: 15 ячеек, закрашено v.
dv_num: call valp
        mov a,m
        ani 0Fh
        mov c,a
        lxi d,rowt+VALCOL
        call put2
        mvi a,' '
        stax d
        inx d
        mov a,c
        ora a
        jz dn2
        mov b,c
dn1:    mvi a,0DBh
        stax d
        inx d
        dcr b
        jnz dn1
dn2:    mvi a,15
        sub c
        jz dv_done
        mov b,a
dn3:    mvi a,0B0h
        stax d
        inx d
        dcr b
        jnz dn3
        jmp dv_done
; Двузначное число A (до 19), справа по два знака в DE.
put2:   cpi 10
        jc p21
        sui 10
        mov b,a
        mvi a,'1'
        jmp p22
p21:    mov b,a
        mvi a,' '
p22:    stax d
        inx d
        mov a,b
        adi '0'
        stax d
        inx d
        ret
dv_ord: lda earg
        mov e,a
        mvi d,0
        lxi h,perm
        dad d
        mov b,m
        mov a,b
        call devstr
        lxi d,rowt+VALCOL
        call cpstr
        call bitmask            ; A - 1 << B
        mov c,a
        lda benab
        ana c
        lxi h,v_off
        jz dvo1
        lxi h,v_on
dvo1:   lxi d,rowt+VALCOL+22
        call cpstr
        jmp dv_done
dv_duser:lda duser
        lxi h,v_none
        ora a
        jz dv_str
        lxi h,duser
        jmp dv_str
dv_dpas:lda dpset
        jmp dv_pw
dv_keyg:lda kdone
        lxi h,v_knew
        ora a
        jz dv_str
        lxi h,v_kdone
        jmp dv_str
dv_pass:lda wpset
dv_pw:  lxi h,v_wno             ; введён или есть на плате (флаг не нуль) — звёздочки
        ora a
        jz dv_str
        lxi h,v_wyes
        jmp dv_str
dv_cab: call valp
        mov a,m
        lxi h,c_0
        ani 1
        jz dv_str
        lxi h,c_1
        jmp dv_str
dv_swp: call valp
        mov a,m
        lxi h,o_0
        ani 2
        jz dv_str
        lxi h,o_1
        jmp dv_str
dv_key: lda earg
        mov e,a
        mvi d,0
        lxi h,keymap
        dad d
        mov a,m
        cpi 80h
        jc dk1
        cpi 80h+NFS
        jnc dk1
        ani 7                   ; файл: имя слота
        adi 5
        call slotp
        mov a,m
        ora a
        jnz dv_str
        lxi h,v_none
        jmp dv_str
dk1:    call devstr
        jmp dv_str
dv_file:lda earg
        call slotp
        mov a,m
        ora a
        jnz dv_str
        lxi h,v_none
        jmp dv_str

; HL — имя устройства A (BD_*), любое другое — «ничего».
devstr: cpi 8
        jc ds1
        mvi a,8
ds1:    add a
        mov e,a
        mvi d,0
        lxi h,dev_t
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        ret

; Название клавиш по маске A (1..31): F1, F1+F3 — в DE, DE — за ним.
keyname:mov b,a
        xra a
        sta knf
        mvi c,0
kn1:    mov a,b
        ora a
        rar
        mov b,a
        jnc kn3
        lda knf
        ora a
        jz kn2
        mvi a,'+'
        stax d
        inx d
kn2:    mvi a,'F'
        stax d
        inx d
        mov a,c
        adi '1'
        stax d
        inx d
        mvi a,1
        sta knf
kn3:    inr c
        mov a,c
        cpi 5
        jnz kn1
        ret

; ---------------------------------------------------------------- справка
; Полный экран текста s_help: строки до 0Ah, ниже конца текста — пусто.
showhelp:
        lxi h,s_help
        call tr
        shld hptr
        mvi a,1                 ; справка - на все строки между заголовком и строкой клавиш
hl1:    sta drr
        call rowclr
        lhld hptr
        mov a,m
        ora a
        jz hl4
        lxi d,rowt+2
hl2:    mov a,m
        ora a
        jz hl3
        inx h
        cpi 0Ah
        jz hl3
        stax d
        inx d
        jmp hl2
hl3:    shld hptr
hl4:    mvi a,A_TEXT
        call drall
        lda drr
        inr a
        cpi HINTROW
        jnz hl1
        call getkey
        xra a
        sta keyn
        sta fnp
        jmp markall

; ---------------------------------------------------------------- список образов
; ВК на строке T_FILE: окно со списком образов карты (FILE kind, i), выбор
; пишет имя в strs[arg]; потом страница перерисовывается целиком.
filepick:
        lda earg                ; render ниже перечитывает строку страницы и затирает earg, eaux: копии
        sta fpa
        lda eaux
        sta fpk
        lda fpk                ; сети (kind 2): верхний пункт — «другая сеть»
        cpi 2
        mvi a,0
        jnz fpm0
        mvi a,3
fpm0:   sta fmode
        lxi h,m_list
        shld smsg
        mvi a,HELPROW
        call mrowscr
        call render
        lda fpk
        sta vqd
        xra a
        sta vqd+1
        mvi a,11h               ; FILE kind, 0: число образов (и при VS_VALUE)
        mvi b,2
        call vreq
        jc fp_err
        lda rsplen
        cpi 2
        jc fp_err
        lda rspdat+1
        cpi NFILE+1
        jc fp1
        mvi a,NFILE
fp1:    sta fcnt
        ora a
        jz fp_zero
        lxi h,ftag              ; кольцо пусто: имена берутся при показе
        mvi b,NW
        mvi a,0FFh
fp2:    mov m,a
        inx h
        dcr b
        jnz fp2
        lxi h,0                 ; сообщение снято, строка помощи — на место
        shld smsg
        mvi a,HELPROW
        call mrowscr
        call render
        xra a
        sta fsel
        sta ftop
        sta fk
fp5:    lda fk                  ; выбран тот, что сейчас в строке
        call fname
        xchg
        lda fpa
        call slotp
        call strcmp
        jnz fp6
        lda fk
        inr a
        sta fsel
        jmp fp7
fp6:    lda fk
        inr a
        sta fk
        mov b,a
        lda fcnt
        cmp b
        jnz fp5
fp7:    xra a                   ; окно только открыто: рисуем целиком
        sta fdv
        call ffix
fp8:    call fdraw
        call getkey
        cpi 0FFh
        jnz fp9
        call getkey             ; F2..F5 — мимо
        jmp fp8
fp9:    cpi 1Bh
        jz fp_end
        cpi 0Dh
        jz fp_ok
        cpi 0F9h
        jz fp_dn
        cpi 0F8h
        jz fp_up
        cpi 0FAh
        jz fp_pd
        cpi 0FBh
        jz fp_pu
        jmp fp8
fp_dn:  lda fsel
        mov b,a
        lda fcnt
        cmp b
        jz fp8                  ; пунктов fcnt+1: последний — fcnt
        mov a,b
        inr a
        sta fsel
        jmp fp_m
fp_up:  lda fsel
        ora a
        jz fp8
        dcr a
        sta fsel
        jmp fp_m
fp_pd:  lda fsel
        adi FVIS
        jc fpd2
        mov b,a
        lda fcnt
        cmp b
        jnc fpd1
fpd2:   lda fcnt                ; дальше конца — на последний
        mov b,a
fpd1:   mov a,b
        sta fsel
        jmp fp_m
fp_pu:  lda fsel
        sui FVIS
        jnc fpu1
        xra a
fpu1:   sta fsel
fp_m:   call ffix
        jmp fp8
fp_ok:  lda fsel
        ora a
        jnz fp_o1
        lda fpk
        cpi 2
        jz wssidin              ; сети: «другая» — ввести имя
        lda fpa                ; «нет»: имя пустое
        call slotp
        mvi m,0
        jmp fp_end
fp_o1:  dcr a
        call fname
        push h
        lda fpa
        call slotp
        xchg
        pop h
        mvi b,SLOT
        call copyb
fp_end: jmp markall
fp_zero:lda fpk
        cpi 2
        jnz fp_none             ; образов нет — сообщение; сетей нет — можно ввести свою
        lxi h,0
        shld smsg
        mvi a,HELPROW
        call mrowscr
        call render
        xra a
        sta fsel
        sta ftop
        jmp fp7
fp_none:lxi h,m_nofile
        jmp fp_msg
fp_err: lxi h,m_err
fp_msg: shld smsg
        mvi a,HELPROW
        jmp mrowscr

; ---------------------------------------------------------------- Wi-Fi: ввод строки
; Сеть «другая»: имя набирается руками в слот 4 (strs), до 31 знака.
wssidin:call markall              ; окно списка закрыть: страница на месте, потом окно ввода
        call render
        mvi a,4
        call slotp
        shld tbuf
        mvi a,SLOT-1
        sta tmax
        xra a
        sta tmask
        lxi h,t_ssid
        shld ttl
        call tinput
        jmp markall             ; АР2 — как было (слот не тронут), иначе новое имя
; Пароль: до 63 знаков, на экране звёздочки; пустой — сеть без пароля.
wpassin:lxi h,wpass
        shld tbuf
        mvi a,63
        sta tmax
        mvi a,1
        sta tmask
        lxi h,t_pass
        shld ttl
        call tinput
        jc wp1                  ; АР2 — пароль как был
        mvi a,1
        sta wpset               ; введён (в том числе пустой: «без пароля»)
wp1:    jmp markall

; Ввод строки: tbuf — буфер, tmax — предел, tmask — звёздочки, ttl — подпись. CY — АР2.
; Буфер при входе пуст; при АР2 содержимое не нужно, поэтому прежнее сохраняется копией.
tinput: lxi h,p_in
        shld thp
        xra a
        sta tnc
        lhld tbuf
        lxi d,tsave
        mvi b,64
        call copyb              ; прежнее — для АР2
        lhld tbuf
        mvi m,0
        xra a
        sta tilen
ti0:    call tidraw
        call getkey
        cpi 0FFh
        jnz ti1
        call getkey             ; F2..F5 — мимо
        jmp ti0
ti1:    cpi 1Bh
        jz ti_c
        cpi 0Dh
        jz ti_ok
        cpi 8
        jz ti_bs
        cpi 7Fh
        jz ti_bs
        cpi ' '
        jc ti0
        cpi 7Fh
        jnc ti0
        mov c,a                 ; знак: в конец, если есть место
        lda tilen
        mov b,a
        lda tmax
        cmp b
        jz ti0
        mov e,b
        mvi d,0
        lhld tbuf
        dad d
        mov m,c
        inx h
        mvi m,0
        mov a,b
        inr a
        sta tilen
        jmp ti0
ti_bs:  lda tilen
        ora a
        jz ti0
        dcr a
        sta tilen
        mov e,a
        mvi d,0
        lhld tbuf
        dad d
        mvi m,0
        jmp ti0
ti_ok:  xra a                   ; NC
        ret
ti_c:   lxi h,tsave             ; прежнее — на место
        xchg
        lda tmax
        inr a
        mov b,a
        lhld tbuf
        xchg
        call copyb
        stc
        ret
; Окно ввода: подпись, поле со знаками и курсором, подсказка.
tidraw: mvi a,FROW0
        sta drr
        call rowclr
        lhld ttl
        lxi d,rowt+FCOL+1
        call cpstr
        mvi a,A_BAR
        mvi b,FCOL
        mvi c,FW
        call sgo
        mvi a,FROW0+1
        sta drr
        call rowclr
        lxi d,rowt+FCOL+1
        lhld tbuf
td1:    mov a,m
        ora a
        jz td3
        mov b,a
        lda tmask
        ora a
        mov a,b
        jz td2
        mvi a,'*'
td2:    stax d
        inx d
        inx h
        jmp td1
td3:    lda tnc
        ora a
        jnz td4
        mvi a,'_'
        stax d
td4:    mvi a,A_WSEL
        mvi b,FCOL
        mvi c,FW
        call sgo
        mvi a,FROW0+2
        sta drr
        call rowclr
        lhld thp
        lxi d,rowt+FCOL+1
        call cpstr
        mvi a,A_BAR
        mvi b,FCOL
        mvi c,FW
        jmp sgo
; ---------------------------------------------------------------- WebDAV и ключ морды
; Имя и пароль WebDAV: поля ввода; плате уходят после F4 парой (STRSET 7, 8, 9, потом DAV).
duserin:lxi h,duser
        shld tbuf
        mvi a,31
        sta tmax
        xra a
        sta tmask
        lxi h,t_duser
        shld ttl
        call tinput
        jc dui1                 ; АР2 — как было
        mvi a,1
        sta duset
dui1:   jmp markall
dpassin:lxi h,dpass
        shld tbuf
        mvi a,63
        sta tmax
        mvi a,1
        sta tmask
        lxi h,t_dpass
        shld ttl
        call tinput
        jc dpi1
        mvi a,1
        sta dpset
dpi1:   jmp markall
; После F4: CY — не вышло (имя без пароля или пароль без имени; сообщение уже задано).
davsave:lda duset
        mov b,a
        lda dpset
        ani 1                   ; бит 0 — введён здесь (бит 1 — есть на плате)
        ora b
        rz                      ; ничего не вводили
        lda dpset
        ani 1
        jz dsv_bad
        lda duser
        ora a
        jz dsv_bad
        lxi h,duser
        mvi a,7
        call wsend
        lxi h,dpass
        mvi a,8
        call wsend
        lda dpass+31
        ora a
        jz dsv1
        lxi h,dpass+31
        mvi a,9
        call wsend
dsv1:   mvi a,15h               ; DAV
        mvi b,0
        call rq
        jc dsv_bad
        xra a
        sta duset
        sta dpset
        sta dpass
        ret                     ; NC
dsv_bad:lxi h,m_davp
        shld smsg
        stc
        ret
; Подмешать A в состояние kst: kst[i] = rol3(kst[i] + A) ^ kst[i+5], i = kix++ по кругу из 16.
kmix:   push h
        push b
        mov c,a
        lda kix
        mov e,a
        mvi d,0
        lxi h,kst
        dad d
        mov a,m
        add c
        rlc
        rlc
        rlc
        mov b,a
        mov a,e
        adi 5
        ani 15
        mov e,a
        lxi h,kst
        dad d
        mov a,m
        xra b
        mov b,a
        lda kix
        mov e,a
        lxi h,kst
        dad d
        mov m,b
        lda kix
        inr a
        ani 15
        sta kix
        pop b
        pop h
        ret
; Ждать клавишу, считая кадры в kfr (двадцатые доли секунды между нажатиями — случайность).
kget:   call bbpend
        ei
        hlt
        lhld kfr
        inx h
        shld kfr
        call keys
        lda keyn
        ora a
        jz kget
        jmp popq
; A — младшая тетрада как знак 0..9, a..f.
khex:   ani 0Fh
        adi '0'
        cpi '9'+1
        rc
        adi 39
        ret
; Новый ключ морды (128 бит): соль платы + клавиши + время между нажатиями. Показывается
; один раз и пишется на плату; обратно плата его не отдает (STRSET 10, 11, потом KEY).
keygen: mvi a,12                ; соль (не секрет) — в состояние
        sta vqd
        mvi a,0Fh
        mvi b,1
        call rq
        jc sverr
        lxi h,kst
        mvi b,16
        xra a
kg0:    mov m,a
        inx h
        dcr b
        jnz kg0
        sta kix
        sta kcnt
        lda rsplen
        dcr a
        mov b,a
        lxi h,rspdat+1
kg1:    mov a,b
        ora a
        jz kg2
        mov a,m
        push h
        push b
        call kmix
        pop b
        pop h
        inx h
        dcr b
        jmp kg1
kg2:    lxi h,p_keyc            ; здесь любая клавиша - случайный знак, кроме АР2
        shld thp
        lxi h,kdisp
        shld tbuf
        mvi m,0
        xra a
        sta tmask
        lxi h,t_key
        shld ttl
        mvi a,1
        sta tnc                 ; без курсора: ввода нет
        call kbar
kg3:    call tidraw
        lxi h,0
        shld kfr
        call kget
        cpi 1Bh
        jz markall              ; АР2 — отмена
        call kmix
        lda kfr
        call kmix
        lda kfr+1
        call kmix
        lda kcnt
        inr a
        sta kcnt
        call kbar
        lda kcnt
        cpi KGN
        jnz kg3
        mvi b,64                ; перемешать круг: каждый байт зависит от соседей
kg4:    xra a
        call kmix
        dcr b
        jnz kg4
        lxi h,kst               ; 16 байт -> 32 знака: два полуключа по 16
        lxi d,kkey
        mvi b,16
kg5:    mov a,m
        rrc
        rrc
        rrc
        rrc
        call khex
        stax d
        inx d
        mov a,m
        call khex
        stax d
        inx d
        inx h
        dcr b
        jnz kg5
        lxi h,kkey              ; показ: группы по 4 знака через дефис
        lxi d,kdisp
        mvi b,32
        mvi c,0
kg7:    mov a,m
        stax d
        inx h
        inx d
        inr c
        dcr b
        jz kg8
        mov a,c
        ani 3
        jnz kg7
        mvi a,'-'
        stax d
        inx d
        jmp kg7
kg8:    xra a
        stax d
        lxi h,kkey+31           ; второй полуключ сдвинуть на место: 16 знаков, ноль, 16 знаков, ноль
        lxi d,kkey+32
        mvi b,16
kg6:    mov a,m
        stax d
        dcx h
        dcx d
        dcr b
        jnz kg6
        xra a
        sta kkey+16
        sta kkey+33
        lxi h,kdisp
        shld tbuf
        lxi h,t_keyshow
        shld ttl
        lxi h,p_keyo
        shld thp
kg9:    call tidraw
        call getkey
        cpi 0FFh
        jnz kga
        call getkey
        jmp kg9
kga:    cpi 1Bh
        jz kgc                  ; АР2 — не писать
        cpi 0Dh
        jnz kg9
        lxi h,kkey
        mvi a,10                ; STRSET 10: первые 16 знаков
        call kgsend
        jc sverr
        lxi h,kkey+17
        mvi a,11                ; STRSET 11: остальные
        call kgsend
        jc sverr
        mvi a,16h               ; KEY
        mvi b,0
        call rq
        jc sverr
        mvi a,1
        sta kdone
kgc:    lxi h,kkey              ; не оставлять ключ в памяти
        mvi b,34
        xra a
kgd:    mov m,a
        inx h
        dcr b
        jnz kgd
        lxi h,kdisp
        mvi b,KGN+2
kge:    mov m,a
        inx h
        dcr b
        jnz kge
        jmp markall
; Градусник в kdisp: [клетки] и проценты; нажатий kcnt из KGN (2 % и полклетки из 25 на нажатие).
kbar:   lxi d,kdisp
        mvi a,'['
        stax d
        inx d
        lda kcnt
        ora a
        rar
        mov c,a                 ; закрашенных клеток
        mvi b,25
kb1:    mov a,c
        ora a
        jz kb2
        dcr c
        mvi a,0DBh              ; полный блок
        jmp kb3
kb2:    mvi a,0B0h              ; светлая штриховка
kb3:    stax d
        inx d
        dcr b
        jnz kb1
        mvi a,']'
        stax d
        inx d
        mvi a,' '
        stax d
        inx d
        lda kcnt
        add a                   ; проценты
        cpi 100
        jc kb4
        mvi a,'1'
        stax d
        inx d
        mvi a,'0'
        stax d
        inx d
        stax d
        inx d
        jmp kb8
kb4:    mvi b,'0'
kb5:    cpi 10
        jc kb6
        sui 10
        inr b
        jmp kb5
kb6:    mov c,a
        mov a,b
        cpi '0'
        jnz kb7
        mvi a,' '               ; десятков нет: пробел
kb7:    stax d
        inx d
        mov a,c
        adi '0'
        stax d
        inx d
kb8:    mvi a,'%'
        stax d
        inx d
        xra a
        stax d
        ret

; STRSET A (10 — первые 16 знаков ключа, 11 — остальные), HL — 16 знаков.
kgsend: sta vqd
        lxi d,vqd+1
        mvi b,16
kgs1:   mov a,m
        stax d
        inx h
        inx d
        dcr b
        jnz kgs1
        mvi a,17
        sta vqn
        mov b,a
        mvi a,10h
        call rq
        rc
        ret
; После F4: имя сети и пароль — плате (STRSET 4, 5, 6) и применить (WIFI). Ничего не менялось —
; ничего не шлем. Имя шлем всегда, если применяем: плата с новым именем сбрасывает пароль.
wifisave:
        lda wpset
        ani 1
        jnz ws1
        mvi a,4                 ; пароль не вводили: только если сменилась сеть
        call slotp
        push h
        lxi d,ostr-strs
        dad d
        xchg
        pop h
        call strcmp
        rz
ws1:    mvi a,4
        call slotp
        mov a,m
        ora a
        rz                      ; имени нет — применять нечего
        push h
        call slen               ; B — длина
        pop h
        mvi a,4
        sta vqd
        mov a,b
        inr a
        sta vqn
        lxi d,vqd+1
        call cpstr
        lda vqn
        mov b,a
        mvi a,10h
        call rq
        jc sverr
        lda wpset
        ani 1
        jz ws3
        lxi h,wpass             ; первые 31 знак — STRSET 5
        mvi a,5
        call wsend
        lda wpass+31            ; дальше (до 32 знаков) — STRSET 6, добавить
        ora a
        jz ws3
        lxi h,wpass+31
        mvi a,6
        call wsend
ws3:    mvi a,14h               ; WIFI
        mvi b,0
        call rq
        jc sverr
        ret
; STRSET A: HL — строка пароля, не больше 31 знака (до нуля).
wsend:  sta vqd
        lxi d,vqd+1
        mvi b,0
ws5:    mov a,m
        ora a
        jz ws6
        stax d
        inx h
        inx d
        inr b
        mov a,b
        cpi 31
        jnz ws5
ws6:    mov a,b
        inr a
        sta vqn
        mov b,a
        mvi a,10h
        call rq
        jc sverr
        ret

; HL — слот имени A (номер в списке); в окне списка образов — через кольцо, нет в нем: нет в кольце — берется у ESP (FILE eaux, A).
fname:  mov b,a
        lda fmode               ; окна клавиш (1) и устройства (2) — слоты заполнены заранее
        dcr a
        cpi 2
        mov a,b
        jc fslot
        sta fni
        ani NW-1
        call fslot
        push h
        lda fni
        ani NW-1
        mov e,a
        mvi d,0
        lxi h,ftag
        dad d
        lda fni
        cmp m
        jz fnhit
        mov m,a
        sta vqd+1
        lda fpk
        sta vqd
        mvi a,11h
        mvi b,2
        call vreq
        pop h
        push h
        jc fnemp
        lda rspdat
        ora a
        jnz fnemp
        lda rsplen
        sui 2
        jc fnemp
        mov b,a
        lxi d,rspdat+2
        call copyname
        jmp fnhit
fnemp:  mvi m,0
fnhit:  pop h
        ret
; HL — слот A в fpool.
fslot:  mov l,a
        mvi h,0
        dad h
        dad h
        dad h
        dad h
        dad h
        lxi d,fpool
        dad d
        ret
; Строки HL и DE (с нулем) равны? Z — да.
strcmp: ldax d
        cmp m
        rnz
        ora a
        rz
        inx h
        inx d
        jmp strcmp
; HL и DE, B байт: равны? Z — да.
dm:     ldax d
        cmp m
        rnz
        inx h
        inx d
        dcr b
        jnz dm
        ret
; Выбранный пункт виден: окно ftop..ftop+FVIS-1.
ffix:   lda ftop
        mov b,a
        lda fsel
        cmp b
        jnc ff1
        sta ftop
        ret
ff1:    sub b
        cpi FVIS
        rc
        lda fsel
        sui FVIS-1
        sta ftop
        ret
; Окно: заголовок (подпись строки), FVIS пунктов, подсказка.
fdfull: mvi a,FROW0-1
        sta drr
        call rowclr
        lhld elab
        lxi d,rowt+FCOL+1
        call cpstr
        mvi a,A_BAR
        mvi b,FCOL
        mvi c,FW
        call sgo
        xra a
fd1:    call fdrow
        lda fr
        inr a
        cpi FVIS
        jnz fd1
        mvi a,FROW0+FVIS
        sta drr
        call rowclr
        lxi h,p_hint
        lxi d,rowt+FCOL+1
        call cpstr
        mvi a,A_BAR
        mvi b,FCOL
        mvi c,FW
        call sgo
        ret
fdrow:  sta fr
        mov b,a
        lda ftop
        add b
        sta fi                  ; пункт
        lda fr
        adi FROW0
        sta drr
        call rowclr
        lda fi
        mov b,a
        lda fcnt
        cmp b
        jc fd4                  ; ниже конца: пусто
        lda fmode
        cpi 1
        jnz fdn
        lda fcnt                ; окно клавиш: «Далее» - последним пунктом, перед ним F1..F5
        cmp b
        lxi h,m_next
        jz fd3
        mov a,b
        call fname
        jmp fd3
fdn:    mov a,b
        ora a
        jnz fd2
        lda fmode
        lxi h,v_none
        ora a
        jz fd3
        lxi h,m_next
        cpi 1
        jz fd3
        lxi h,m_other
        cpi 3
        jz fd3
        lxi h,m_back
        jmp fd3
fd2:    dcr a
        call fname
fd3:    lxi d,rowt+FCOL+1
        call cpstr
fd4:    lda fi
        mov b,a
        lda fsel
        cmp b
        mvi a,A_WBODY
        jnz fd5
        mvi a,A_WSEL
fd5:    mvi b,FCOL
        mvi c,FW
        call sgo
        ret

; Окно списка, обновление: блиттер — только изменившиеся строки (выбор сместился: две, список сдвинулся на пункт:
; COPY пунктов и ещё краевая строка); первый раз, без блиттера и при другом сдвиге — целиком.
fdraw:  lda bb_on
        ora a
        jz fdfull
        lda fdv
        ora a
        jz fdf1
        lda ftop
        mov b,a
        lda fotop
        cmp b
        jz fsame
        inr a                   ; ftop = fotop + 1: пункты уходят вверх
        cmp b
        jz fsup
        lda fotop
        dcr a
        cmp b
        jz fsdn
fdf1:   mvi a,1
        sta fdv
        call fdfull
fsave:  lda ftop
        sta fotop
        lda fsel
        sta fosel
        ret
fsame:  lda fosel
        call fdrowi
        lda fsel
        call fdrowi
        jmp fsave
fsup:   mvi c,255-16*(FROW0+1)
        mvi d,255-16*FROW0
        call fscp
        mvi a,FVIS-1
        call fdrow
        jmp fsame
fsdn:   mvi c,255-16*FROW0
        mvi d,255-16*(FROW0+1)
        call fscp
        xra a
        call fdrow
        jmp fsame
; Пункты окна (FVIS-1 строк) — на строку вверх или вниз: C — откуда, D — куда (верхняя строка растра).
fscp:   mvi l,4*FCOL            ; x в парах точек, колонок по 16 точек
        mvi b,FW/2
        mvi e,(FVIS-1)*16
        jmp bbcopy
; Пункт A — строка окна, если виден.
fdrowi: mov b,a
        lda ftop
        mov c,a
        mov a,b
        sub c
        rc
        cpi FVIS
        rnc
        jmp fdrow

; ---------------------------------------------------------------- запись
; F4: изменившееся — плате, потом выход.
ksave:  lxi h,m_saving
        shld smsg
        mvi a,HELPROW
        call mrowscr
        call render
        lxi h,vqd               ; SET: пары (поле, значение) только изменившихся
        shld vqp
        xra a
        sta vqn
        mvi c,0
sv1:    mov a,c                 ; поле 4 (VI53_OFF) не шлем: ВИ53 всегда эмулирует плата
        cpi 4
        jz sv2
        mov e,c
        mvi d,0
        lxi h,val
        dad d
        mov b,m
        lxi h,oval
        dad d
        mov a,m
        cmp b
        jz sv2
        lhld vqp
        mov m,c
        inx h
        mov m,b
        inx h
        shld vqp
        lda vqn
        adi 2
        sta vqn
        cpi 32
        jc sv2
        push b
        call svflush
        pop b
        jc sverr
sv2:    inr c
        mov a,c
        cpi NFIELD
        jnz sv1
        call svflush
        jc sverr
        call mkbord             ; порядок загрузки
        lxi h,bord
        lxi d,obord
        mvi b,7
        call dm
        jz sv3
        lxi h,bord
        lxi d,vqd
        mvi b,7
        call copyb
        mvi a,0Dh
        mvi b,7
        call rq
        jc sverr
sv3:    lxi h,keymap            ; клавиши разовой замены
        lxi d,okeymap
        mvi b,31
        call dm
        jz sv4
        lxi h,keymap
        lxi d,vqd
        mvi b,31
        call copyb
        mvi a,0Eh
        mvi b,31
        call rq
        jc sverr
sv4:    mvi c,0                 ; имена образов
sv5:    mov a,c
        call slotp
        push h
        lxi d,ostr-strs
        dad d
        xchg
        pop h
        call strcmp
        jz sv6
        mov a,c
        sta vqd
        call slotp
        push h
        call slen
        pop h
        push b
        mov a,b
        inr a
        sta vqn
        lxi d,vqd+1
        call cpstr
        lda vqn
        mov b,a
        mvi a,10h
        call rq
        pop b
        jc sverr
sv6:    inr c
        mov a,c
        cpi 5
        jnz sv5
        mvi c,0                 ; файлы клавиш: имена слотов, на которые ссылаются правила
svf1:   call kfused
        jnz svf3
        mov a,c
        adi 5
        call slotp
        mov a,m
        ora a
        jz svf3
        mov a,c
        adi 13
        sta vqd
        push h
        call slen
        pop h
        push b
        mov a,b
        inr a
        sta vqn
        lxi d,vqd+1
        call cpstr
        lda vqn
        mov b,a
        mvi a,10h
        call rq
        pop b
        jc sverr
svf3:   inr c
        mov a,c
        cpi NFS
        jnz svf1
        call wifisave
        call davsave
        jc dvbad
        jmp leave
dvbad:  mvi a,HELPROW
        jmp mrowscr
sverr:  lxi h,m_err
        shld smsg
        mvi a,HELPROW
        jmp mrowscr
; Накопленные пары — запросом SET. CY — не вышло. Без пар — ничего.
svflush:lda vqn
        ora a
        rz
        mov b,a
        mvi a,3
        call rq
        lxi h,vqd               ; не трогают CY
        shld vqp
        mvi a,0
        sta vqn
        ret

; ---------------------------------------------------------------- значения по умолчанию, выход
; F2: как BOARD_SETTINGS_DEFAULT (fw/board.h) и rev5_cfg; запись — F4.
; F3: язык подписей (русский <-> английский), страница перерисовывается целиком.
klang:  lda val+LANGF
        xri 1
        sta val+LANGF
        jmp markall
kdefs:  lda val+LANGF           ; язык не сбрасывается заводскими значениями
        push psw
        lxi h,deftab
        lxi d,val
        mvi b,NFIELD
        call copyb
        pop psw
        sta val+LANGF
        lda oval+4              ; VI53_OFF не настраивается: как было
        sta val+4
        lxi h,dperm
        lxi d,perm
        mvi b,7
        call copyb
        mvi a,7Fh               ; все семь включены
        sta benab
        lxi h,dkeys
        lxi d,keymap
        mvi b,31
        call copyb
        lxi h,dtest             ; заводское правило F5 ссылается на слот 0: имя TEST.COM
        lxi d,kfn
        mvi b,9
        call copyb
        mvi a,1
        sta kfd
        mvi c,0                 ; громкость — сразу
dv1:    mov a,c
        add a
        add a
        add a
        add a
        ori 0Fh
        out PMIX
        inr c
        mov a,c
        cpi 8
        jnz dv1
        lxi h,m_defs
        shld smsg
        jmp markall

; Изменено ли что-нибудь? Z — нет.
anychg: lda kfd
        ora a
        rnz
        lxi h,val
        lxi d,oval
        mvi b,NFIELD
        call dm
        rnz
        lxi h,keymap
        lxi d,okeymap
        mvi b,31
        call dm
        rnz
        call mkbord
        lxi h,bord
        lxi d,obord
        mvi b,7
        call dm
        rnz
        mvi c,0
ac1:    mov a,c
        call slotp
        push h
        lxi d,ostr-strs
        dad d
        xchg
        pop h
        call strcmp
        rnz
        inr c
        mov a,c
        cpi 5
        jnz ac1
        lda wpset               ; пароль введён — тоже изменение
        ani 1
        rnz
        lda duset
        ora a
        rnz
        lda dpset
        ani 1
        ret

; УС+Q.
kcancel:xra a
        sta quit
; АР2 и «Выйти без сохранения»: с изменениями — второе нажатие.
kcancel2:
        call anychg
        jz leave
        lda cwarn
        ora a
        jnz leave
        mvi a,1
        sta cwarn
        lxi h,m_chg
        shld smsg
        mvi a,HELPROW
        jmp mrowscr

; Выход: SETUPX — плата возвращает квазидиск и перезагружает машину; ждем. Слой блиттера стирается ДО сброса: bbstop
; оставлял на нём последний экран, и ESP на ~0,2 с показывала его поверх следующего запуска.
leave:  lxi h,m_bye
        shld smsg
        mvi a,HELPROW
        call mrowscr
        call render
        lda bb_on               ; слой блиттера не должен пережить сброс машины
        ora a
        cnz bbleave             ; стереть слой и выключить: старый холст не доживает до следующего запуска (17.12.2026)
        mvi a,13h
        mvi b,0
        call rq
        jnc lv1
        call bbstart            ; не вышло: слой снова и страница заново
        call markall
        lxi h,m_noexit
        shld smsg
        mvi a,HELPROW
        call mrowscr
        call render
lv1:    ei
        hlt
        jmp lv1

; ---------------------------------------------------------------- таблицы
ROW:    .macro ZTY,ZAR,ZAX,ZLB,ZTB,ZHP
        db ZTY, ZAR, ZAX
        dw ZLB, ZTB, ZHP
        .endm

pages:  dw t_0, rows_boot
        db NBOOT, 0
        dw t_4, rows_dev
        db 30, 0
        dw t_7, rows_net
        db 9, 0
        dw t_3, rows_snd
        db 13, 0
        dw t_8, rows_exit
        db 7, 0

rows_boot:
        ROW T_ENUM,5,3,l_boot,tb_boot,h_boot
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_ENUM,7,2,l_auto,tb_onoff,h_auto
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_BORD,0,0,l_ord,0,h_ord
        ROW T_BORD,1,0,l_ord,0,h_ord
        ROW T_BORD,2,0,l_ord,0,h_ord
        ROW T_BORD,3,0,l_ord,0,h_ord
        ROW T_BORD,4,0,l_ord,0,h_ord
        ROW T_BORD,5,0,l_ord,0,h_ord
        ROW T_BORD,6,0,l_ord,0,h_ord
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_HDR,0,0,l_key,0,h_key
rows_keys:
        ROW T_KEYS,0,0,l_key,0,h_key
        ROW T_ADD,0,0,l_addr,0,h_add
rows_snd:
        ROW T_BITN,0,10h,l_day,0,h_dev
        ROW T_NUM,10,15,l_v0,0,h_vol
        ROW T_NUM,11,15,l_v1,0,h_vol
        ROW T_NUM,12,15,l_v2,0,h_vol
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_ENUM,4,2,l_vi53,tb_offon,h_vi53
        ROW T_NUM,13,15,l_v3,0,h_vol
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_NUM,14,15,l_v4,0,h_vol
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_BITN,24,01h,l_dpcm,0,h_dpcm
        ROW T_NUM,15,15,l_v5,0,h_vol
        ROW T_NUM,16,15,l_v6,0,h_vol
rows_dev:
        ROW T_BITN,0,01h,l_dfdc,0,h_dev
        ROW T_CAB,6,0,l_cable,0,h_cable
        ROW T_SWP,6,0,l_swap,0,h_swap
        ROW T_ENUM,1,3,l_rdy,tb_rdy,h_rdy
        ROW T_NUM,2,15,l_pc,0,h_pc
        ROW T_BIT,2,10h,l_pc44,0,h_pc44
        ROW T_ENUM,20,3,l_vfdl,tb_vfd,h_vfdl
        ROW T_FILE,3,1,l_vfdf,0,h_vfdf
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_BITN,0,02h,l_dk1,0,h_dev
        ROW T_FILE,0,0,l_kd1,0,h_kd1
        ROW T_BIT,18,01h,l_kdv1,0,h_kdv
        ROW T_BIT,19,01h,l_kds1,0,h_kds
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_BITN,0,04h,l_dk2,0,h_dev
        ROW T_FILE,1,0,l_kd1,0,h_kd2
        ROW T_BIT,18,02h,l_kdv1,0,h_kdv
        ROW T_BIT,19,02h,l_kds1,0,h_kds
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_BITN,0,08h,l_dide,0,h_dev
        ROW T_FILE,2,1,l_sys,0,h_sys
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_BITN,0,20h,l_dmir,0,h_dev
        ROW T_ENUM,3,3,l_vga,tb_vga,h_vga
        ROW T_BITN,0,40h,l_dblt,0,h_dev
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_ENUM,8,2,l_cpy,tb_offon,h_cpy
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_BITN,22,01h,l_dmouse,0,h_dmouse
        ROW T_ENUM,9,2,l_mouse,tb_onoff,h_mouse
rows_net:
        ROW T_HDR,0,0,l_wifi,0,0
        ROW T_FILE,4,2,l_ssid,0,h_wifi
        ROW T_WPAS,0,0,l_wpass,0,h_wpass
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_ENUM,21,2,l_dav,tb_onoff,h_dav
        ROW T_DUSR,0,0,l_duser,0,h_duser
        ROW T_DPAS,0,0,l_dpass,0,h_dpass
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_KEYG,0,0,l_wkey,0,h_wkey
rows_exit:
        ROW T_ACT,0,0,l_asave,0,h_asave
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_ACT,1,0,l_acanc,0,h_acanc
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_ACT,2,0,l_adef,0,h_adef
        ROW T_HDR,0,0,l_sp,0,0
        ROW T_HDR,0,0,l_auth,0,0

tb_onoff: dw v_off, v_on
tb_offon: dw v_on, v_off
tb_boot:  dw b_0, b_1, b_2
tb_vga:   dw g_0, g_1, g_2
tb_rdy:   dw r_0, r_1, r_2
tb_vfd:   dw f_0, f_1, f_2
dev_t:    dw d_0, d_1, d_2, d_3, d_4, d_5, d_6, d_7, v_dnon

; Умолчания (fw/board.h BOARD_SETTINGS_DEFAULT, rev5_cfg): поля 0..21.
deftab: db 0, 1, 0, 2, 0, 2, 0, 1       ; dev_off, fdc_rdy, fdc_pc, vga60, vi53_off, boot, fdd_cable, autostart
        db 0, 0                         ; cpy_off, mouse_left
        db 15, 15, 15, 15, 15, 15, 15, 15
        db 0, 0, 0, 0, 0, 0, 0          ; kd_vvod, kd_save (маски: разряд 0 — 10h, 1 — 11h), vfd_letter, dav_on, mouse_off, lang, pcm_off
dperm:  db 0, 6, 1, 2, 3, 4, 5            ; КД 10h, КД 11h, винт, дисковод, сеть, ППЗУ, магнитофон (как у BOOT26; сеть перед ППЗУ, как у boots)
; BOARD_KEYMAP_DEFAULT (fw/board.h): F1 магнитофон, F2 винт, F3 дисковод, F5 файл слота 0 (TEST.COM)
dkeys:  db 5, 1, 0FFh, 2, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 80h
        db 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh, 0FFh

dtest:  db "TEST.COM",0
FVIS    equ 9                   ; пунктов в окне списка (окно устройств правила: «назад» и 8 устройств целиком)
FROW0   equ 4                   ; первая строка пунктов (выше — заголовок)
FCOL    equ 14
FW      equ 40

m_atcl: db "AT*CL",13,0

pchook:                         ; text.inc: знак встал, строка кончилась (здесь не нужны)
lfhook: ret

        .include keys.inc
        .include seg16.inc
        .include setstr.inc     ; tabru (метки) и taben: та же раскладка по-английски (tools/mkstr.py)
        .include frame.inc
        .include kdio.inc
        .include blit.inc

; Блиттер для SETUP (blit.inc): кольцо — в начале квазидиска 10h (банки 0..2 у программы свободны, ESP потом
; возвращает квазидиск сама). Нет блиттера — рисуем, как раньше, знаками в видеопамять.
bbstart:
        mvi a,10h
        sta kdbank
        sta kdscp
        call bbinit
        rc                      ; блиттера нет: знаки рисует seg16.inc прямо в видеопамять
        lxi h,bb_have           ; атлас знаков 8x16 (ресурс 0): 32 колонки x 128 строк, знаки заливаются при первом показе
        mvi b,32
        xra a
        call fillb
        mvi a,10h               ; RES 0, 32, 128
        call bbp
        xra a
        call bbp
        mvi a,32
        call bbp
        mvi a,128
        call bbp
        xra a
        ret

; sgo: цепочка dn знаков с HL (dr, dc, dat) — блиттеру, иначе seg.
segx:   lda bb_on
        ora a
        jz seg
        lda dat
        mov d,a
        lda dn
        mov b,a
        lda dc
        mov c,a
        lda dr
        jmp bb16put

COLS4:  db 80h, 05h, 0A4h, 0F6h         ; как в Award BIOS: синий фон, красный (выбор), светло-серый, белый

        ds 128
stack:
; ---------------------------------------------------------------- переменные
; Без места в файле: программа обнуляет их при входе (boots стирает ОЗУ, но не
; при УС).
bss:
cs_sp:  ds 2
cs_top: ds 2
sg_src: ds 2
sg_tln: ds 4
sg_tlm: ds 4
sg_trn: ds 4
sg_trm: ds 4
sg_xl:  ds 2
sg_xr:  ds 2
mp_src: ds 2
oldpal: ds 16
pal16:  ds 16
paldirty: ds 1
scroll: ds 1
frames: ds 1
kbmat:  ds 9
kbisr:  ds 9                    ; сразу за kbmat: обработчик кадра ходит по ним с шагом 9
kblat:  ds 9
kbsnap: ds 9
kbmod:  ds 1
kmods:  ds 1
lastr:  ds 1
lastc:  ds 1
lastt:  ds 1
rus:    ds 1
quit:   ds 1
xmreq:  ds 1
hupreq: ds 1
fnp:    ds 1
uireq:  ds 1
keyq:   ds 16
keyn:   ds 1
bcnt:   ds 1
cur_r:  ds 1
cur_c:  ds 1
cvis:   ds 1
dr:     ds 1
dc:     ds 1
dn:     ds 1
dat:    ds 1
sgm_a:  ds 1
sgm_s:  ds 1
sgm_r:  ds 1
cross:  ds 1
cm1:    ds 1
cm2:    ds 1
sg_n:   ds 1
sg_y:   ds 1
sg_j:   ds 1
sg_c:   ds 1
sg_e:   ds 1
sg_bl:  ds 1
sg_k:   ds 3
sg_bx:  ds 1
seq:    ds 1
reqop:  ds 1
rsplen: ds 1
rspdat: ds 33
dgok:   ds 1
dgon:   ds 1
oldkvaz: ds 1
row:    ds 1
col:    ds 1
wrapn:  ds 1
attr:   ds 1
battr:  ds 1
top:    ds 1
bot:    ds 1
rlast:  ds 1
sct:    ds 1
scb:    ds 1
bl_r:   ds 1
bl_c:   ds 1
bl_n:   ds 1
run_n:  ds 1
run_r:  ds 1
run_c:  ds 1
run_a:  ds 1
; SETUP
vqlen:  ds 1
vqd:    ds 32                   ; данные запроса
vqp:    ds 2
vqn:    ds 1
etype:  ds 1                    ; строка таблицы: тип, поле, добавка, подпись, таблица, помощь
earg:   ds 1
eaux:   ds 1
elab:   ds 2
etab:   ds 2
ehlp:   ds 2
edir:   ds 1
pg:     ds 1
sel:    ds 1
ptop:   ds 1
prow:   ds 2
pcnt:   ds 1
smsg:   ds 2                    ; сообщение вместо строки помощи
cwarn:  ds 1                    ; АР2 уже нажата при изменениях
drr:    ds 1
dri:    ds 1
at1:    ds 1
at2:    ds 1
tcol:   ds 1
tp_:    ds 1
tilen:  ds 1
tsave:  ds 64
tbs:    ds 1
tbl:    ds 1
knf:    ds 1
hptr:   ds 2
pn:     ds 1
bp:     ds 2
benab:  ds 1
fcnt:   ds 1
fk:     ds 1
fsel:   ds 1
ftop:   ds 1
fr:     ds 1
fi:     ds 1
rdirty: ds 25
val:    ds NFIELD
oval:   ds NFIELD
obord:  ds 7
bord:   ds 7
perm:   ds 7
keymap: ds 31
okeymap: ds 31
kidx:   ds 31
kn:     ds 1
kmask:  ds 1
fmode:  ds 1
strs:   ds 5*SLOT
kfn:    ds NFS*SLOT               ; имена файлов клавиш (слоты 5..12 для slotp), плата хранит их как STRGET 13..20
ostr:   ds 5*SLOT
duser:  ds 32                   ; WebDAV: имя (плата отдаёт его, пароль не отдаёт)
duset:  ds 1
dpass:  ds 64
dpset:  ds 1
kdone:  ds 1                    ; ключ морды создан и записан
kst:    ds 16                   ; состояние смешивания
kix:    ds 1
kcnt:   ds 1
kfr:    ds 2                    ; кадров с прошлого нажатия
kkey:   ds 34                   ; два полуключа по 16 знаков, каждый с нулём
tnc:    ds 1                    ; 1 - окно без курсора (градусник, ключ)
kdisp:  ds KGN+2                   ; показ: ключ группами по 4 знака или полоска нажатий
wpass:  ds 64                   ; пароль Wi-Fi: вводится здесь, плата его не отдаёт
fpa:    ds 1                    ; filepick: слот имени (копия earg)
fpk:    ds 1                    ; filepick: вид списка (копия eaux)
kfd:    ds 1                    ; файл клавиши выбран: сохранять
kfs:    ds 1
wpset:  ds 1                    ; пароль введён
tbuf:   ds 2
tmax:   ds 1
tmask:  ds 1
ttl:    ds 2
thp:    ds 2                    ; подсказка окна ввода (tidraw)
tlen:   ds 1
rowt:   ds 80
runbuf: ds 80
ftn:    ds 1
fdv:    ds 1                    ; окно списка уже нарисовано
fotop:  ds 1                    ; ftop и fsel при прошлой отрисовке
fosel:  ds 1
kd_v1:  ds 1
kd_v2:  ds 1
kd_sp:  ds 2
kd_t:   ds 2
kd_d:   ds 2
kdbank: ds 1
kdscp:  ds 1
kdsca:  ds 2
fixbuf: ds 256                  ; text.inc: строки под областью здесь не копируются, нужен только адрес; под буфер команд blit.inc
fpool:  ds NW*SLOT
ftag:   ds NW                   ; номер имени в слоте кольца (0FFh — пусто)
fni:    ds 1
s16v:
bb_have: ds 32                  ; знаки 8x16, уже залитые в атлас блиттера (по биту на код)
bb16_s: ds 2
bb16_k: ds 1
bb16_c: ds 1
bb16_a: ds 1
bb16_r: ds 1
sg_cnt: ds 1
sg_col: ds 1
sg_idx: ds 2
sg_p:   ds 1
sg_pe:  ds 1
dp_y:   ds 1
sh_c:   ds 1024                 ; теневой экран: код знака клетки
sh_a:   ds 1024                 ; и цвет
pd:     ds 32                   ; пары строки с изменениями
PEND:                           ; конец: не выше 8000h
bssend:
