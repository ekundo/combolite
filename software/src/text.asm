; TEXT.COM — консоль МикроДОС в текстовом режиме 80x25 платы ComboLite rev5
; (doc/TEXT.md). Резидентный драйвер вывода, главное в нём — скорость.
;
;   TEXT        загрузить драйвер; если уже загружен — где он и как выгрузить
;   TEXT OFF    выгрузить: прежний вывод на телевизор, режим выключен
;
; ОС. Только МикроДОС T-72 (github.com/ImproverX/MDOS_T-72): сборки f, h, hx,
; k всех выпусков (2022-2026) и исходная 1995 года. Код консоли BDOS
; (C000h-DFFFh, в квазидиске) у них один байт в байт, ячейки BDOS по одним
; адресам; код клавиатуры БСВВ один с точностью до адресов (F803h, F812h,
; F81Bh ведут в FE1Ch, FE49h, FE25h у ImproverX и в FE2Ah, FE57h, FE33h у
; 1995 года); у сборок расходится только E200h-часть (вход E20Ch ведёт в
; L_E248 по своему адресу), её драйвер проходит по переходам. Поэтому драйвер
; один, без таблицы по сборкам. При загрузке он сверяет код: суммы кода консоли
; BDOS, образцы F812h, F81Bh, F803h и цепочки E20Ch -> F809h, E206h -> F812h.
; Не совпало — не загружается.
;
; ПЕРЕХВАТ ВЫВОДА. Весь вывод на экран у T-72 сходится в переходе F809h
; таблицы БСВВ F800h: BDOS -> E20Ch -> L_E248 -> F809h, CONOUT BIOS ([0001h] +
; 9 = C00Ch) -> L_DD85 -> E20Ch, и программы для «Вектора», что зовут F809h
; сами. Подменяется адрес в JMP по F809h (и F815h — байт в шестнадцатеричном
; виде, F818h — строка до нуля: у БСВВ они выводят мимо F809h). Регистры
; F809h сохраняет все, как БСВВ.
;
; BDOS 2, 6, 9, 11 — МИМО BDOS. Вход BDOS для программ (слово в 0006h) ведёт
; в резидент (rbase). Функции 2 (знак), 9 (строка), 6 (прямой обмен) и 11
; (статус) драйвер делает сам, по коду BDOS T-72 (_BE00h.asm): L_C69C, L_C701,
; P_C6C9, P_C889. Как у BDOS:
;   - колонка — в ячейке BDOS L_DE37 (её видят функция 10 и ПКК): печатный
;     знак +1, 7Fh — ничего, 08h — -1, 0Ah — 0, прочие управляющие —
;     ничего (L_C856); табуляция — пробелами до колонки, кратной 8 (L_C6A2);
;     BDOS 6 колонку не ведёт;
;   - перед каждым знаком 2 и 9 — опрос клавиатуры ради ^S (L_C937), если
;     BDOS не держит уже прочитанную клавишу (kbchar, L_DF0B). Есть клавиша —
;     этот знак драйвер отдаёт прежнему BDOS функцией 2: тот сам её прочтёт,
;     сделает паузу по ^S (^Q, ^P, ^F, ^C в паузе), положит прочую в kbchar
;     и выведет знак. Остаток строки BDOS 9 — снова мимо;
;   - что вернуть: A = 0, B = 0, HL = 0 (у BDOS 11 — 1 и 0001h, если есть
;     клавиша в kbchar).
; Мимо BDOS — только когда BDOS вывел бы знак сам и только в F809h: ^P
; (L_DE54) выключен, журнала ^F (M_E10E = FFh) нет, перекодировки КОИ-7 нет
; (L_DE80 = FFh), консоль ввода — клавиатура (L_DE3E, разряд 15), F809h и
; F812h — драйвера. Иначе — прежний BDOS целиком. Проверка — не на каждом
; вызове: после неё переход в rbase ведёт прямо в разбор функций (bdfast), а
; обратно на проверку (bdchk) его ставят всё, после чего эти ячейки могли
; поменяться: любой вызов прежнего BDOS, управляющий знак и ESC-
; последовательность на выводе (ПКК меняет режимы своими командами, а между
; командой и следующей программой всегда печатает CR LF), ожидание клавиши
; F803h. Программа, что сама пишет в эти ячейки BDOS, увидит действие со
; следующего управляющего знака.
;
; ПЕРЕХВАТ КЛАВИАТУРЫ. Статус МикроДОС (F812h) при поднятом FFC6h (прерывание
; ставит его раз в 8 кадров) перерисовывает графический курсор на телевизоре.
; Под TEXT это лишняя работа, поэтому F812h (статус), F81Bh (клавиша без
; ожидания) и F803h (с ожиданием) тоже наши: то же, что у МикроДОС, только без
; курсора на телевизоре. Матрицу клавиш опрашивает прерывание МикроДОС, оно же
; кладёт коды в очередь FFB7h-FFBEh (FFB4h — сколько, FFB6h — откуда читать)
; и ведёт РУС/ЛАТ; наши входы только читают очередь. Признак курсора FFC8h
; драйвер не трогает: после TEXT OFF МикроДОС снимет или нарисует свой курсор
; так же, как без нас.
;
; ПОРТЫ — НЕ НА ВЫВОДЕ. Вывод знака пишет только экран в ОЗУ. Курсор в
; регистры 4, 5 и проверку «режим не выключен» (IN 3Dh, иначе все регистры
; заново) драйвер делает при сверке (sync), когда курсор сдвинулся с прошлой
; сверки и программа ждёт клавишу:
;   - F803h, BDOS 1 и 10 (они ждут через F803h);
;   - второй опрос подряд без вывода между ними: F812h, F81Bh, BDOS 6 FFh и
;     FEh, BDOS 11 (первый опрос после вывода — часто проверка ^C или ^S
;     между знаками, а не ожидание);
;   - кончилась строка F818h или байт F815h;
;   - вернулся вызов прежнего BDOS (любая функция, кроме 2, 6, 9, 11 мимо
;     BDOS). Программа, что включает режим сама (TXTDEMO), зовёт перед этим,
;     например, BDOS 12: драйвер сверит курсор сейчас, а не поверх её.
; «Курсор сдвинулся» — адрес знакоместа курсора (r_ptr) не тот, что при
; прошлой сверке (r_sptr) или прошлом опросе (r_pptr): отдельной отметки о
; выводе нет, вывод знака её не ставит.
;
; ПАЛИТРА ТЕЛЕВИЗОРА. Запись палитры «Вектора» (порты 0Ch-0Fh) выключает
; текстовый режим платы: так игра, запущенная из текстового режима, видна
; графикой, а драйвер включит режим снова при сверке, когда ОС будет ждать
; клавишу. Но и сама T-72 после каждого горячего старта (L_F822) ставит на
; 0039h загрузку палитры L_F600, и прерывание пишет 0Ch. Поэтому на время
; работы драйвер ставит в начало L_F600 переход на L_F630 — обычное
; прерывание без палитры: телевизор при текстовом режиме не нужен. L_F600
; драйвер находит по 0039h (там L_F630 или сама L_F600, она на 30h раньше) и
; сверяет по образцу; не совпало — не трогает, и режим будет гаснуть после
; каждой программы до ожидания клавиши. TEXT OFF возвращает три байта и ставит
; на 0039h L_F600: МикроДОС заново загрузит свою палитру.
;
; ГДЕ РЕЗИДЕНТ. Как у резидентов CP/M — под BDOS, со сдвигом слова в 0006h, но
; не вплотную к C000h: у T-72 A000h-DFFFh — окно квазидиска (порт 10h = 23h),
; там её ПКК и BDOS, а с BC00h — её буфер дисковода; экран там не виден плате
; (записи в квазидиск в зеркало не попадают). Основное ОЗУ, свободное от ОС, —
; до 9FFFh. Драйвер берёт RBASE-9FFFh: код, данные и стек — с RBASE, экран
; 4000 байт — SCREEN = 9060h-9FFFh. При МикроДОС точки 8000h-9FFFh на
; телевизоре не видны (палитра ОС смотрит только на плоскости A000h-DFFFh),
; гасить телевизор не нужно. Слово в 0006h указывает на JMP в начале
; резидента (rbase), программам остаётся 0100h-86FFh.
;
; Горячий старт МикроДОС (JMP 0) снова пишет в 0006h свой C000h. Драйвер
; смотрит старший байт слова в 0006h на каждом управляющем знаке: выше RBASE
; — запоминает его как прежний вход BDOS и ставит RBASE обратно. После
; горячего старта ПКК всегда печатает CR LF (L_CB41) до приглашения.
;
; Режим выключен, а драйвер загружен (перезалили ПЛИС, или программа вроде
; TXTDEMO выключила его на выходе) — при сверке драйвер ставит все регистры
; заново.
;
; Не уживается с программами, которые забирают «Вектор» целиком и затирают
; 8000h-DFFFh: TERM, IRC, GOPHER, CLAUDE. Перед ними — TEXT OFF.
;
; САМОИЗМЕНЯЕМЫЙ КОД. Чтобы обычный знак шёл без лишних проверок, драйвер
; держит состояние в самих командах: адрес знакоместа курсора — в LXI H
; (co_p), цвет — в MVI M (co_a, b2a, b9a), «следующему знаку нужен разбор» —
; в переходе по управляющему знаку (co_j: JC co_c или JMP co_sl; b2c: JC или
; JMP), опрос клавиатуры при kbchar — NOP вместо EI и пустая ячейка вместо
; FFB4h (b2e, b2p, b9e, b9p, b9q), проверка режимов BDOS — в переходе rbase.
;
; ЧТО УМЕЕТ ВЫВОД. Знаки CP866 20h-FFh — в позицию курсора текущим
; цветом, перенос строки отложенный (как у VT100: знак в 80-й колонке, перенос
; — со следующим знаком). Прокрутка — регистром верхней строки (3) и очисткой
; одной строки. Управляющие (как у МикроДОС, где совпадает — как у ASCII):
;   07h  звонок — прежним выводом БСВВ (там звук), на экране ничего
;   08h  влево     09h  к следующей колонке, кратной 8     0Ah  вниз, прокрутка
;   0Bh  в начало экрана      0Ch, 1Fh  очистить экран     0Dh  в начало строки
;   18h  вправо    19h  вверх    1Ah  вниз (без прокрутки)  1Bh  ESC
;   00h, 0Eh, 0Fh, 16h — пропустить; прочие 01h-1Fh — знаками шрифта; 7Fh
;   — знаком шрифта, как у МикроДОС на телевизоре (колонку BDOS он не двигает)
; VT52 и МикроДОС: ESC A B C D — курсор, ESC H — домой, ESC J — стереть до
; конца экрана, ESC K — до конца строки, ESC E — очистить экран, ESC I и
; ESC M — вверх с прокруткой вниз, ESC Y стр кол (и ESC T, как у МикроДОС) —
; позиция (+20h), ESC 6 b p — негатив, ESC 7 a q — позитив, ESC c — сброс,
; ESC P x y (цвета МикроДОС) и ESC ( x, ESC ) x — пропустить с аргументами,
; прочие ESC x (ESC Z, ESC \ — наборы знаков МикроДОС) — пропустить.
; ANSI: ESC [ n A B C D, ESC [ стр;кол H (и f), ESC [ n d (строка), ESC [ n G
; (колонка), ESC [ 0 1 2 J и K, ESC [ ... m (0 1 5 7 22 25 27, 30-37, 39, 40-47,
; 49), ESC [ s / u (запомнить и вернуть курсор), ESC [ ? 25 h / l (курсор).
; ESC [ у МикроДОС — набор КОИ-8; здесь это начало ANSI. Знаки идут в шрифт
; как есть, то есть в CP866 (у T-72 он и так основной), КОИ-8 не перекодируется.
;
; Сборка: npm run text (asm80, процессор I8080) -> sw/TEXT.COM.

BDOS    equ 5
TAIL    equ 80h
TXS     equ 3Dh                 ; номер регистра / состояние
TXD     equ 3Eh                 ; значение регистра
RBASE   equ 8700h               ; резидент; слово в 0006h — сюда
SCREEN  equ 9060h               ; экран 4000 байт, до 9FFFh
RTOP    equ 0A000h              ; RBASE-9FFFh — ниже входа BDOS
MODE    equ 7                   ; регистр 0: текст, курсор, мигание (разряд 7 цвета)
VOUT    equ 0F80Ah              ; адрес в JMP по F809h — вывод знака
VIN     equ 0F804h              ; F803h — клавиша с ожиданием
VST     equ 0F813h              ; F812h — статус клавиатуры
VHEX    equ 0F816h              ; F815h — байт в шестнадцатеричном виде
VMSG    equ 0F819h              ; F818h — строка до нуля
VGET    equ 0F81Ch              ; F81Bh — клавиша без ожидания
KCNT    equ 0FFB4h              ; МикроДОС: клавиш в очереди
KRD     equ 0FFB6h              ; номер клавиши, что читать следующей (0..7)
KBUF    equ 0FFB7h              ; очередь на 8 кодов, её пишет прерывание
; Ячейки BDOS T-72 (_BE00h.asm), у всех сборок одни.
B_COL   equ 0DE37h              ; L_DE37: колонка вывода
B_IN    equ 0DE3Fh              ; старший байт L_DE3E: разряд 7 — ввод с клавиатуры
B_TERM  equ 0DE53h              ; L_DE53: конец строки BDOS 9 ('$')
B_PRN   equ 0DE54h              ; L_DE54: ^P, эхо на принтер
B_KOI   equ 0DE80h              ; L_DE80: FFh — без перекодировки КОИ-7
B_KBC   equ 0DF0Bh              ; L_DF0B: kbchar, прочитанная при опросе ^S клавиша
B_LOG   equ 0E10Eh              ; M_E10E: FFh — вывод пишется ещё и в файл (^F)

        .org 100h

start:  in TXS
        ani 0FEh
        cpi 0A0h
        lxi h,m_nomod
        jnz puts
        lxi h,TAIL              ; хвост командной строки — строка с нулём
        mov e,m
        mvi d,0
        inx h
        push h
        dad d
        mvi m,0
        pop h
sk:     mov a,m
        inx h
        cpi ' '
        jz sk
        ora a
        jz noarg
        ani 0DFh
        cpi 'O'
        jnz usage
        mov a,m
        ani 0DFh
        cpi 'F'
        jnz usage
        inx h
        mov a,m
        ani 0DFh
        cpi 'F'
        jnz usage
        inx h
        mov a,m
        ora a
        jz off
        cpi ' '
        jz off
usage:  lxi h,m_usage
        jmp puts

noarg:  call isins
        jnz install
status: lxi h,m_st1
        call puts
        lxi h,RBASE
        call phw
        lxi h,m_st2
        call puts
        lxi h,SCREEN
        call phw
        lxi h,m_st3
        jmp puts

; ------------------------------------------------------- загрузка
install:
        lda 0F809h
        cpi 0C3h
        lxi h,m_nobio
        jnz puts
        call osok
        lxi h,m_noos
        jnz puts
        lda 7                   ; вход BDOS не ниже RTOP: RBASE-9FFFh — ничьи
        cpi RTOP / 256
        lxi h,m_nomem
        jc puts
        lxi h,m_tv              ; на телевизор, пока вывод ещё его
        call puts
        lxi h,image
        lxi d,RBASE
        lxi b,rend-RBASE
in0:    mov a,m
        stax d
        inx h
        inx d
        dcx b
        mov a,b
        ora c
        jnz in0
        lhld 6
        shld r_bdos
        call hook
        call palfix
        call cls                ; экран заполнен целиком — потом режим
        call post
        call sync               ; режим выключен — все регистры
        lxi h,rbase
        shld 6
        jmp status

; Перехваты: адрес в JMP таблицы F800h, слот для прежнего адреса, наш вход.
hooks:  dw VOUT, r_out, conout
        dw VHEX, r_hex, hexout
        dw VMSG, r_msg, msgout
        dw VIN, r_kin, kinw
        dw VST, r_kst, kstat
        dw VGET, r_kgt, kinn
        dw 0

hook:   lxi h,hooks
hk1:    call ldde               ; DE — адрес в JMP
        mov a,d
        ora e
        rz
        push h
        xchg
        mov c,m
        inx h
        mov b,m                 ; BC — прежний адрес
        dcx h
        xchg
        push d
        call ldde               ; DE — слот
        xchg
        mov m,c
        inx h
        mov m,b
        xchg
        call ldde               ; DE — наш вход
        pop h
        mov m,e
        inx h
        mov m,d
        pop h
        inx h
        inx h
        inx h
        inx h
        jmp hk1

ldde:   mov e,m
        inx h
        mov d,m
        inx h
        ret

; Опознать ОС (МикроДОС T-72), Z — она: F812h, F81Bh, F803h ведут в код
; L_FE57, L_FE33, L_FE2A (образцы ниже, адреса внутри не сверяются); E20Ch и
; E206h — в L_E2A8 с F809h и F812h нулевыми в таблице; суммы кода консоли
; BDOS (bsum) те же.
osok:   lhld VST
        lxi d,p_st
        call match
        rnz
        lhld VGET
        lxi d,p_get
        call match
        rnz
        lhld VIN
        lxi d,p_in
        call match
        rnz
        lxi h,0E20Ch
        lxi d,0F809h
        call chain
        rnz
        lxi h,0E206h
        lxi d,0F812h
        call chain
        rnz
        lxi h,bsum
os1:    call ldde               ; DE — начало куска
        mov a,d
        ora e
        rz
        mov c,m
        inx h
        mov b,m                 ; BC — длина
        inx h
        push h
        xchg
        lxi d,0                 ; E — сумма байтов, D — сумма сумм
os2:    mov a,e
        add m
        mov e,a
        add d
        mov d,a
        inx h
        dcx b
        mov a,b
        ora c
        jnz os2
        pop h
        mov a,e
        cmp m
        rnz
        inx h
        mov a,d
        cmp m
        rnz
        inx h
        jmp os1

; HL — вход E20xh: JMP X; X: CALL L_E2A8 (POP H, MOV A,D, CPI 3); DW DE. Z —
; так и есть.
chain:  mov a,m
        cpi 0C3h
        rnz
        inx h
        mov a,m
        inx h
        mov h,m
        mov l,a                 ; HL - X
        mov a,m
        cpi 0CDh
        rnz
        push h
        inx h
        mov a,m
        inx h
        mov h,m
        mov l,a                 ; HL - L_E2A8
        mov a,m
        cpi 0E1h
        jnz ch9
        inx h
        mov a,m
        cpi 7Ah
        jnz ch9
        inx h
        mov a,m
        cpi 0FEh
        jnz ch9
        inx h
        mov a,m
        cpi 3
ch9:    pop h
        rnz
        inx h
        inx h
        inx h
        mov a,m
        cmp e
        rnz
        inx h
        mov a,m
        cmp d
        ret

; Куски кода BDOS T-72, на которых стоит обход: начало, длина, сумма байтов
; и сумма сумм (по модулю 256). Таблица функций 0-11 (L_C4DE), функции 2, 6,
; 9, 11 с выводом, колонкой и ^S (L_C69C-L_C98D), опрос и ввод по L_DE3E и
; принтер (L_DC72-L_DCBD), КОИ-7 и вывод в E20Ch (L_DD72-L_DDB4).
bsum:   dw 0C4DEh, 24
        db 95h, 0DAh
        dw 0C69Ch, 754
        db 40h, 55h
        dw 0DC72h, 76
        db 0E8h, 0Fh
        dw 0DD72h, 67
        db 5Bh, 20h
        dw 0

; HL — код, DE — образец: куски «n, n байт, сколько байт пропустить»,
; n = 0 — конец. Z — совпало.
match:  ldax d
        ora a
        rz
        mov b,a
        inx d
mt1:    ldax d
        cmp m
        rnz
        inx d
        inx h
        dcr b
        jnz mt1
        ldax d
        inx d
        add l
        mov l,a
        jnc match
        inr h
        jmp match

p_st:   db 6, 0FBh,3Ah,0C6h,0FFh,0A7h,0C4h, 2   ; EI, LDA FFC6h, ANA A, CNZ курсор
        db 8, 3Ah,0B4h,0FFh,0A7h,0C8h,3Eh,0FFh,0C9h, 0  ; LDA FFB4h, ANA A, RZ, MVI A,FFh, RET
        db 0
p_get:  db 3, 0C5h,0E5h,0CDh, 2                 ; PUSH B, PUSH H, CALL статус
        db 4, 21h,0B4h,0FFh,0C2h, 2             ; LXI H,FFB4h, JNZ
        db 25, 3Dh,0E1h,0C1h,0C9h,35h,21h,0B7h,0FFh,3Ah,0B6h,0FFh,4Fh,06h,00h
        db 09h,3Ch,0E6h,07h,32h,0B6h,0FFh,7Eh,0E1h,0C1h,0C9h, 0
        db 0
p_in:   db 1, 0CDh, 2                           ; CALL без ожидания
        db 3, 0FEh,0FFh,0CAh, 2                 ; CPI FFh, JZ
        db 1, 0C9h, 0
        db 0

; ------------------------------------------------------- выгрузка
off:    call issig
        lxi h,m_notld
        jnz puts
        call unchk              ; все наши переходы на месте? иначе после нас
        jnz busy                ; вход перехватил кто-то ещё (или ОС
        call unhook             ; перезагрузилась и таблицы F800h — её)
        call unpal
        xra a
        out TXS
        out TXD                 ; регистр 0 = 0: картинка «Вектора»
        sta sig                 ; подписи нет — не загружен
        lhld r_bdos             ; вход через RBASE (кто-то загрузился ниже) —
        shld rbase+1            ; прямо в прежний BDOS, плату не трогает
        xchg
        lhld 6                  ; 0006h наше — вернуть; ниже нас кто-то ещё —
        lxi b,rbase             ; оставить: JMP в RBASE так и ведёт в BDOS
        mov a,h
        cmp b
        jnz of5
        mov a,l
        cmp c
        jnz of5
        xchg
        shld 6
of5:    mvi e,1Fh               ; очистить экран телевизора
        mvi c,2
        call BDOS
        lxi h,m_back
        jmp puts
busy:   lxi h,m_busy
        jmp puts

; Загрузку палитры в прерывании МикроДОС — в обход (шапка, «Палитра
; телевизора»): в начало L_F600 — JMP L_F630, прежние три байта — в r_palb.
palfix: lhld 39h
        call ispal
        jz pf1
        lxi d,-30h
        dad d
        call ispal
        rnz                     ; не T-72 — не трогаем
pf1:    shld r_pal
        lxi d,30h
        xchg
        dad d
        xchg                    ; HL - L_F600, DE - L_F630
        di
        mov a,m
        sta r_palb
        mvi m,0C3h
        inx h
        mov a,m
        sta r_palb+1
        mov m,e
        inx h
        mov a,m
        sta r_palb+2
        mov m,d
        ei
        ret

; Вернуть L_F600 и загрузить палитру МикроДОС заново.
unpal:  lhld r_pal
        mov a,h
        ora l
        rz
        mov a,m
        cpi 0C3h                ; там не наш переход — ОС перезагрузилась
        rnz
        di
        lda r_palb
        mov m,a
        inx h
        lda r_palb+1
        mov m,a
        inx h
        lda r_palb+2
        mov m,a
        lhld r_pal
        shld 39h
        ei
        ret

; Z — с HL начинается L_F600, и через 30h от неё — L_F630. HL не меняет.
ispal:  push h
        lxi d,p_pal
        mvi b,12
        call ip1
        jnz ip2
        lxi b,30h-12
        dad b
        mvi b,4                 ; DE — уже на p_pal30
        call ip1
ip2:    pop h
        ret
ip1:    ldax d
        cmp m
        rnz
        inx h
        inx d
        dcr b
        jnz ip1
        ret
; L_F600: PUSH PSW, PUSH D, PUSH H, LHLD FFBFh, LXI D,100Fh, MOV A,E, OUT 02h
p_pal:  db 0F5h,0D5h,0E5h,2Ah,0BFh,0FFh,11h,0Fh,10h,7Bh,0D3h,02h
; L_F630: PUSH PSW, LDA FFC7h
p_pal30: db 0F5h,3Ah,0C7h,0FFh

; Z — каждый перехваченный вход (слот не 0) ведёт в наш.
unchk:  lxi h,hooks
uc1:    call ldde
        mov a,d
        ora e
        rz
        push d
        call ldde               ; DE — слот
        push h
        xchg
        mov a,m
        inx h
        ora m
        pop h
        call ldde               ; DE — наш вход
        xthl                    ; HL — адрес в JMP
        jz uc2
        mov a,m
        cmp e
        jnz uc3
        inx h
        mov a,m
        cmp d
        jnz uc3
uc2:    pop h
        jmp uc1
uc3:    pop h
        ret

; Прежние адреса — в таблицу F800h.
unhook: lxi h,hooks
uh1:    call ldde
        mov a,d
        ora e
        rz
        push d
        call ldde               ; DE — слот
        inx h
        inx h
        xthl                    ; HL — адрес в JMP
        xchg
        mov c,m
        inx h
        mov b,m
        mov a,b
        ora c
        jz uh2
        xchg
        mov m,c
        inx h
        mov m,b
uh2:    pop h
        jmp uh1

; ZF — драйвер загружен: подпись на месте (issig) и F809h ведёт в него.
isins:  call issig
        rnz
        lhld VOUT
        lxi d,conout
        jmp cmphd
issig:  lxi h,sig
        lxi d,s_sig
        mvi b,6
is1:    ldax d
        cmp m
        rnz
        inx h
        inx d
        dcr b
        jnz is1
        ret

; Строка с HL до нуля — через BDOS 2.
puts:   mov a,m
        inx h
        ora a
        rz
        push h
        mov e,a
        mvi c,2
        call BDOS
        pop h
        jmp puts

; HL — четыре шестнадцатеричные цифры.
phw:    mov a,h
        call phb
        mov a,l
phb:    push psw
        rrc
        rrc
        rrc
        rrc
        call phn
        pop psw
phn:    ani 0Fh
        cpi 10
        jc phn1
        adi 7
phn1:   adi '0'
        push h
        mov e,a
        mvi c,2
        call BDOS
        pop h
        ret

s_sig:  db "TEXT80"
m_nomod: db "TEXT: no 80x25 text mode here (port 3Dh): ComboLite rev5 is needed",13,10,0
m_nobio: db "TEXT: unknown BIOS, no JMP at F809h",13,10,0
m_noos:  db "TEXT: unknown OS, MicroDOS T-72 is needed (builds f, h, hx, k)",13,10,0
m_nomem: db "TEXT: not enough memory, the BDOS entry is below A000h",13,10,0
m_tv:    db "Console moved to the VGA monitor (80x25). TEXT OFF brings it back.",13,10,0
m_st1:   db "TEXT: 80x25 console driver at ",0
m_st2:   db "h, screen at ",0
m_st3:   db "h. TEXT OFF unloads it.",13,10,0
m_notld: db "TEXT: the driver is not loaded",13,10,0
m_busy:  db "TEXT: the console no longer leads to TEXT (another driver hooked it,",13,10
         db "or the OS was reloaded), not unloaded",13,10,0
m_back:  db "Console is back on the TV.",13,10,0
m_usage: db "TEXT      load the 80x25 console driver or show where it is",13,10
         db "TEXT OFF  unload it",13,10,0

; ======================================================= резидент
; Копируется в RBASE. Стек разбора — свой, за образом (rstack), до SCREEN;
; обычный знак и функции BDOS мимо BDOS идут на стеке вызывающего (до четырёх
; слов, у BDOS МикроДОС — одно, у прерывания МикроДОС — шесть).

image:
        .phase RBASE

rbase:  jmp bdchk               ; вход BDOS для программ (0006h — сюда):
sig:    db "TEXT80"             ; bdchk — проверить режимы BDOS, bdfast — уже

; ------------------------------------------------------- BDOS
; Проверка: можно ли мимо BDOS (условия — в шапке файла). C и DE не трогает.
; Можно — переход в rbase ведёт прямо в bdfast, а опрос клавиатуры в функциях
; 2 и 9 — по kbchar: держит BDOS клавишу — опроса нет вовсе (NOP вместо EI,
; пустая ячейка вместо FFB4h), как у L_C937.
bdchk:  lhld VOUT
        mov a,l
        cpi conout & 0FFh
        jnz bdslow
        mov a,h
        cpi conout / 256
        jnz bdslow
        lhld VST
        mov a,l
        cpi kstat & 0FFh
        jnz bdslow
        mov a,h
        cpi kstat / 256
        jnz bdslow
        lda B_PRN
        ora a
        jnz bdslow
        lda B_KOI
        inr a
        jnz bdslow
        lda B_LOG
        inr a
        jz bdslow
        lda B_IN
        ora a
        jp bdslow
        lxi h,KCNT
        mvi b,0FBh              ; EI
        lda B_KBC
        ora a
        jz bc1
        lxi h,r_zero
        mvi b,0                 ; NOP
bc1:    shld b2p+1
        shld b9p+1
        shld b9q+1
        mov a,b
        sta b2e
        sta b9e
        lxi h,bdfast
        shld rbase+1
bdfast: mov a,c
        cpi 2
        jz bd2
        cpi 9
        jz bd9
        cpi 6
        jz bd6
        cpi 11
        jz bd11
; Прочие — прежним BDOS, после него — снова проверка и сверка с платой.
bdinv:  lxi h,bdchk
        shld rbase+1
bdslow: call 0                  ; адрес — старое 0006h
        push psw
        call syncd
        pop psw
        ret
r_bdos  equ bdslow+1

; BDOS 2: знак E. Обычный знак в обычном состоянии — сразу в экран, как
; F809h, и колонка +1.
bd2:
b2e:    ei                      ; опрос ^S (L_C937): есть клавиша —
b2p:    lda KCNT                ; знак отдать BDOS
        ora a
        jnz bdinv
        mov a,e
        cpi 20h
b2c:    jc b2g                  ; JMP — следующему знаку нужен разбор
        cpi 7Fh
        jz b2g
        lhld co_p+1
        mov m,e
        inx h
b2a:    mvi m,7
        inx h
        shld co_p+1
        lxi h,r_left
        dcr m
        cz wrap80
        lxi h,B_COL
        inr m
b2z:    lxi h,0
        xra a
        mov b,a
        ret
b2g:    call bgen
        jmp b2z

; Знак A по правилам BDOS (L_C69C), без опроса: табуляция — пробелами,
; колонка, вывод через conout. DE не трогает.
bgen:   cpi 9
        jz bgtab
        lxi h,B_COL
        cpi 7Fh
        jz bgo
        cpi 20h
        jnc bginc
        mov b,a                 ; управляющий (L_C856): колонка 0 — как
        mov a,m                 ; была, 08h — -1, 0Ah — 0
        ora a
        mov a,b
        jz bgo
        cpi 8
        jnz bg1
        dcr m
        jmp bgo
bg1:    cpi 0Ah
        jnz bgo
        mvi m,0
        jmp bgo
bginc:  inr m
bgo:    mov c,a
        jmp conout
bgtab:  mvi c,' '
bgt1:   call conout
        lxi h,B_COL
        inr m
        mov a,m
        ani 7
        jnz bgt1
        ret

; BDOS 9: строка с DE до знака из L_DE53. Обычные знаки — пачкой: адрес
; знакоместа в HL, сколько колонок до края — в B, колонка BDOS — в C;
; перед каждым знаком — опрос ^S. Прочие знаки — по одному через bgen.
bd9:    lda B_TERM
        sta b9t+1
b9e:    ei
b9go:
b9q:    lda KCNT                ; опрос перед знаком [DE]
        ora a
        jnz b9k
        lda r_slow
        ora a
        jnz b9s
        lhld co_p+1
        lda r_left
        mov b,a
        lda B_COL
        mov c,a
b9lp:   ldax d
b9t:    cpi '$'
        jz b9end
        cpi 20h
        jc b9x
        cpi 7Fh
        jz b9x
        mov m,a
        inx h
b9a:    mvi m,7
        inx h
        inr c
        inx d
        dcr b
        jz b9wr
b9p:    lda KCNT
        ora a
        jz b9lp
        call b9wb
; Клавиша перед знаком [DE]: конец строки — просто конец (BDOS опрашивает
; только перед знаком); иначе знак — прежнему BDOS функцией 2, остаток —
; снова через rbase (после BDOS режимы проверяются заново).
b9k:    ldax d
        lxi h,b9t+1
        cmp m
        jz b9fin
        push d
        mov e,a
        mvi c,2
        call bdinv
        pop d
        inx d
        mvi c,9
        jmp rbase
b9wr:   call b9wb               ; знак в 80-й колонке: перенос отложен
        call wrap80
        jmp b9go
b9x:    call b9wb               ; управляющий или 7Fh, опрос уже был
b9s:    ldax d
        lxi h,b9t+1
        cmp m
        jz b9fin
        call bgen
        inx d
        jmp b9go
b9end:  call b9wb
b9fin:  lxi h,0
        xra a
        mov b,a
        ret
b9wb:   shld co_p+1
        mov a,b
        sta r_left
        mov a,c
        sta B_COL
        ret

; BDOS 6: E < FDh — вывод как есть (L_DD85: без колонки и опроса);
; FFh, FEh — клавиши нет — 0, есть (или в kbchar) — BDOS; FDh — BDOS.
bd6:    mov a,e
        cpi 0FDh
        jc b6o
        jz bdinv
        lda B_KBC
        ora a
        jnz bdinv
        ei
        lda KCNT
        ora a
        jnz bdinv
b6n:    call poll
        xra a
        mov b,a
        mov h,a
        mov l,a
        ret
b6o:    mov c,e
        xra a
        mov b,a
        mov h,a
        mov l,a
        jmp conout

; BDOS 11 (P_C889): kbchar — 1; клавиши нет — 0; есть — BDOS (^S).
bd11:   lda B_KBC
        ora a
        jnz b11k
        ei
        lda KCNT
        ora a
        jnz bdinv
        jmp b6n
b11k:   lxi h,1
        mov a,l
        mvi b,0
        ret

; ------------------------------------------------------- F809h
; Обычный знак в обычном состоянии (не посреди ESC, перенос не отложен) —
; сразу в экран по адресу из co_p, на стеке вызывающего; остальное — разбором
; на своём стеке. Регистры вызывающего сохраняются все.
conout: push psw
        mov a,c
        cpi 20h
co_j:   jc co_c                 ; JMP co_sl — следующему нужен разбор
        push h
co_p:   lxi h,SCREEN            ; адрес знакоместа курсора
        mov m,c
        inx h
co_a:   mvi m,7                 ; цвет
        inx h
        shld co_p+1
        lxi h,r_left
        dcr m
        cz wrap80
        pop h
        pop psw
        ret

; Управляющий в обычном состоянии: CR и LF — сразу (их в выводе больше всех
; прочих), остальные — разбором.
co_c:   cpi 0Dh
        jz co_cr
        cpi 0Ah
        jnz co_sl
        push h                  ; LF: знакоместо — на строку буфера ниже
        push d
        lhld co_p+1
        lxi d,160
        dad d
        mov a,l
        sui (SCREEN + 4000) & 0FFh
        mov a,h
        sbi (SCREEN + 4000) / 256
        jc cl1f
        lxi d,-4000
        dad d
cl1f:   shld co_p+1
        lda r_row
        cpi 24
        jnc cl2f
        inr a
        sta r_row
lf9:    pop d
        pop h
        pop psw
        ret
cl2f:   push b                  ; с нижней строки — прокрутка регистром 3,
        lda r_top               ; новая нижняя строка — пробелами
        inr a
        cpi 25
        jc cl3f
        xra a
cl3f:   sta r_top
        mov b,a
        mvi a,3
        out TXS
        mov a,b
        out TXD
        lda r_left              ; конец строки — курсор + 2 x до края
        add a
        mov e,a
        mvi d,0
        dad d
        call clrend
        pop b
        jmp lf9

; CR: знакоместо — в начало строки. Он же — горячий старт вернул в 0006h
; вход ОС и ПКК могла поменять режимы BDOS (после каждой команды она
; печатает CR LF), как в разборе.
co_cr:  push h
        push d
        lda 7
        cpi RBASE / 256 + 1
        cnc wbfix
        lxi h,bdchk
        shld rbase+1
        lda r_left
        cma
        adi 81                  ; столбец
        add a
        mov e,a
        lhld co_p+1
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbi 0
        mov h,a
        shld co_p+1
        mvi a,80
        sta r_left
        jmp lf9

co_sl:  push h
        lxi h,0
        dad sp
        shld r_csp
        lxi sp,rstack
        push b
        push d
        call slow
        pop d
        pop b
        lhld r_csp
        sphl
        pop h
        pop psw
        ret

; Знак в 80-й колонке: курсор на ней, перенос — со следующим знаком.
; Портит A и HL.
wrap80: mvi a,1
        sta r_left
        sta r_wrap
slowon: sta r_slow
        mvi a,0C3h              ; JMP co_sl, JMP b2g
        lxi h,co_sl
        jmp ps1

slow:   lda 7                   ; горячий старт вернул в 0006h вход ОС
        cpi RBASE / 256 + 1
        cnc wbfix
        lxi h,bdchk             ; ПКК могла поменять режимы BDOS
        shld rbase+1
        call fixcol
        call putc
; После разбора: адрес знакоместа курсора, колонок до края, нужен ли разбор
; следующему знаку (r_slow: состояние не обычное или перенос отложен).
post:   call cell
        shld co_p+1
        lda r_col
        cma
        adi 81                  ; 80 - столбец
        sta r_left
        lhld r_st
        mvi a,st_norm & 0FFh
        xra l
        mov l,a
        mvi a,st_norm / 256
        xra h
        ora l
        lxi h,r_wrap
        ora m
        jnz slowon
        sta r_slow
        mvi a,0DAh              ; JC co_c, JC b2g
        lxi h,co_c
ps1:    sta co_j
        shld co_j+1
        sta b2c
        ret

; Столбец курсора — из r_left (обычный знак ведёт только его).
fixcol: lda r_left
        cma
        adi 81
        sta r_col
        ret

; Горячий старт вернул в 0006h вход ОС (он выше нас) — снова под себя.
; Ниже RBASE — после нас загрузился кто-то ещё, не трогать.
wbfix:  lhld 6
        shld r_bdos
        lxi h,rbase
        shld 6
        ret

; F815h: байт A — двумя шестнадцатеричными цифрами.
hexout: push psw
        push b
        mov b,a
        rrc
        rrc
        rrc
        rrc
        call hexd
        mov a,b
        call hexd
        pop b
        jmp msend
hexd:   ani 0Fh
        cpi 10
        jc hexd1
        adi 7
hexd1:  adi '0'
        mov c,a
        jmp conout

; F818h: строка с HL до нуля; HL на выходе — на нуле, как у БСВВ.
msgout: push psw
        push b
ms1:    mov a,m
        ora a
        jz ms2
        mov c,a
        call conout
        inx h
        jmp ms1
ms2:    pop b
msend:  call syncd
        pop psw
        ret

; ------------------------------------------------------- клавиатура
; F812h: статус, A = FFh — есть клавиша, 0 — нет (L_FE57).
kstat:  call poll
        ei
        lda KCNT
        ana a
        rz
        mvi a,0FFh
        ret

; F81Bh: клавиша из очереди, нет — FFh (L_FE33).
kinn:   call poll
kget:   push b
        push h
        ei
        lxi h,KCNT
        mov a,m
        ana a
        jnz kg1
        dcr a
        pop h
        pop b
        ret
kg1:    dcr m
        lxi h,KBUF
        lda KRD
        mov c,a
        mvi b,0
        dad b
        inr a
        ani 7
        sta KRD
        mov a,m
        pop h
        pop b
        ret

; F803h: клавиша с ожиданием (L_FE2A). Ждёт и ПКК (команда может поменять
; режимы BDOS) — переход в rbase снова на проверку.
kinw:   call syncd
        push h
        lxi h,bdchk
        shld rbase+1
        pop h
kw1:    call kget
        cpi 0FFh
        jz kw1
        ret

; Опрос клавиатуры: первый после вывода (курсор сдвинулся с прошлого опроса)
; — только отметка, второй подряд — программа ждёт клавишу: сверка.
poll:   push h
        push d
        lhld co_p+1
        xchg
        lhld r_pptr
        call cmphd
        jz pl1
        xchg
        shld r_pptr
        pop d
        pop h
        ret
pl1:    pop d
        pop h
; Сверка, если курсор сдвинулся с прошлой сверки.
syncd:  push h
        push d
        lhld co_p+1
        xchg
        lhld r_sptr
        call cmphd
        pop d
        pop h
        rz
; Сверка с платой: курсор — в регистры 4, 5; режим выключен (перезалили
; ПЛИС, программа выключила его на выходе) — все регистры заново. Портит
; только A и флаги.
sync:   push h
        lhld co_p+1
        shld r_sptr
        call fixcol
        in TXS
        cpi 0A0h
        jnz sy1
        push b
        call hwinit
        pop b
sy1:    pop h
setcur: mvi a,4
        out TXS
        lda r_col
        out TXD
        mvi a,5
        out TXS
        lda r_row
        out TXD
        ret

cmphd:  mov a,h
        cmp d
        rnz
        mov a,l
        cmp e
        ret

; Все регистры платы.
hwinit: lxi h,SCREEN
        mvi b,1
        mov a,l
        call wreg
        inr b
        mov a,h
        call wreg
        call settop
        mvi b,6                 ; рамка чёрная
        xra a
        call wreg
wmode:  lda r_mode
        mvi b,0
        jmp wreg
settop: lda r_top
        mvi b,3
; Регистр B <- A.
wreg:   push psw
        mov a,b
        out TXS
        pop psw
        out TXD
        ret

; ------------------------------------------------------- разбор
; Знак в C. Состояние разбора — адрес обработчика следующего знака (r_st).
putc:   mov a,c
        lhld r_st
        pchl

st_norm:
        cpi 20h
        jc ctrl
outch:  mov b,a
        lda r_wrap
        ora a
        cnz wrapnl
        call cell
        mov m,b
        inx h
        lda r_attr
        mov m,a
        lxi h,r_col
        mov a,m
        cpi 79
        jnc oc1
        inr m
        ret
oc1:    mvi a,1                 ; 80-я колонка: перенос — со следующим знаком
        sta r_wrap
        ret
wrapnl: push b
        call cr
        call lf
        pop b
        ret

ctrl:   lxi h,ctab
; Переход по таблице: A — знак, HL — пары «код, адрес», в конце — 0FFh и
; адрес для всех прочих. Обработчику — A = знак.
disp:   mov b,a
dp1:    mov a,m
        inx h
        cmp b
        jz dp2
        inr a
        jz dp2
        inx h
        inx h
        jmp dp1
dp2:    mov e,m
        inx h
        mov d,m
        xchg
        mov a,b
        pchl

esc:    lxi h,st_esc
setst:  shld r_st
nop0:   ret
norm:   lxi h,st_norm           ; A и флаги не трогает
        shld r_st
        ret

; Управляющий знак посреди последовательности — она обрывается, знак
; исполняется.
abort:  call norm
        jmp ctrl

st_esc: call norm
        cpi 20h
        jc ctrl
        lxi h,etab
        jmp disp

esc_y:  lxi h,st_y1
        jmp setst
st_y1:  cpi 20h
        jc abort
        sui 20h
        call setrow
        lxi h,st_y2
        jmp setst
st_y2:  cpi 20h
        jc abort
        call norm
        sui 20h
        jmp setcol

esc_p:  mvi a,2                 ; ESC P фон знак — цвета МикроДОС
        jmp skipn
esc_cs: mvi a,1                 ; ESC ( x, ESC ) x — набор знаков VT100
skipn:  sta r_skip
        lxi h,st_skip
        jmp setst
st_skip:
        lxi h,r_skip
        dcr m
        rnz
        jmp norm

; ESC [ — параметры: до 8 чисел через ';', '?' и прочие 3Ch-3Fh — признак.
csi:    lxi h,r_pn
        mvi b,10
        xra a
cs0:    mov m,a
        inx h
        dcr b
        jnz cs0
        lxi h,st_csi
        jmp setst
st_csi: cpi 20h
        jc abort
        cpi 30h
        rc                      ; промежуточные 20h-2Fh — пропустить
        cpi 3Ah
        jc cs_dig
        cpi 3Bh
        jz cs_sep
        cpi 40h
        jc cs_prv
        call norm
        lxi h,ctab2
        jmp disp
cs_prv: sta r_q
        ret
cs_sep: lxi h,r_pn
        mov a,m
        cpi 7
        rnc
        inr m
        ret
cs_dig: sui '0'
        mov b,a
        lda r_pn
        mov e,a
        mvi d,0
        lxi h,r_pb
        dad d
        mov a,m                 ; x 10 + цифра, не больше 255
        cpi 26
        jnc cd9
        add a
        mov c,a
        add a
        add a
        add c
        add b
        jnc cd1
cd9:    mvi a,255
cd1:    mov m,a
        ret

; Первый параметр, 0 — как 1.
p1:     lda r_pb
        ora a
        rnz
        inr a
        ret
dec1:   ora a
        rz
        dcr a
        ret

c_up:   call p1
        jmp up
c_down: call p1
        jmp down
c_rt:   call p1
        jmp right
c_lt:   call p1
        jmp left
c_pos:  lda r_pb+1
        call dec1
        call setcol
c_row:  lda r_pb
        call dec1
        jmp setrow
c_col:  lda r_pb
        call dec1
        jmp setcol
c_ed:   lda r_pb
        ora a
        jz eos
        dcr a
        jz bos
        jmp cls                 ; 2J — и курсор домой, как ANSI.SYS
c_el:   lda r_pb
        ora a
        jz eol
        dcr a
        jz bol
        jmp erow
c_save: lhld r_col
        shld r_sav
        ret
c_rest: lhld r_sav
        shld r_col
        jmp nowrap
c_hl:   mov c,a                 ; ESC [ ? 25 h / l — курсор
        lda r_q
        cpi '?'
        rnz
        lda r_pb
        cpi 25
        rnz
        lxi h,r_mode
        mov a,m
        ori 2
        mov m,a
        mov a,c
        cpi 'h'
        jz wmode
        mov a,m
        ani 0FDh
        mov m,a
        jmp wmode

c_sgr:  lxi h,r_pb
        lda r_pn
        inr a
        mov c,a
sg1:    mov a,m
        push h
        push b
        lxi h,stab
        call disp
        pop b
        pop h
        inx h
        dcr c
        jnz sg1
; Цвет знакоместа из r_fg, r_bg (0..7, порядок EGA) и r_fl: разряд 0 —
; негатив, 3 — яркий знак, 7 — мигание. Он же — в MVI M быстрых путей.
mkattr: lda r_fl
        mov c,a
        lda r_fg
        mov b,a
        lda r_bg
        mov d,a
        mov a,c
        rrc
        jnc ma1
        mov a,b
        mov b,d
        mov d,a
ma1:    mov a,d
        rlc
        rlc
        rlc
        rlc
        ora b
        mov b,a
        mov a,c
        ani 88h
        ora b
        sta r_attr
        sta co_a+1
        sta b2a+1
        sta b9a+1
        ret

sgr0:   xra a
        sta r_fl
        sta r_bg
        mvi a,7
        sta r_fg
        ret
sgbold: mvi a,8
        jmp flset
sgblnk: mvi a,80h
        jmp flset
sgrev:  mvi a,1
        jmp flset
sgnob:  mvi a,0F7h
        jmp flclr
sgnobl: mvi a,7Fh
        jmp flclr
sgnorv: mvi a,0FEh
        jmp flclr
sgdfg:  mvi a,37
        jmp sgcol
sgdbg:  mvi a,40
sgcol:  sui 30                  ; 30-37 — знак, 40-47 — фон
        rc
        lxi d,r_fg
        cpi 8
        jc sgc1
        sui 10
        rc
        cpi 8
        rnc
        lxi d,r_bg
sgc1:   lxi h,a2e
        add l
        mov l,a
        mvi a,0
        adc h
        mov h,a
        mov a,m
        stax d
        ret
a2e:    db 0,4,2,6,1,5,3,7      ; цвет ANSI -> EGA

inv:    mvi a,1
        call flset
        jmp mkattr
noinv:  mvi a,0FEh
        call flclr
        jmp mkattr
flset:  lxi h,r_fl
        ora m
        mov m,a
        ret
flclr:  lxi h,r_fl
        ana m
        mov m,a
        ret

reset:  call sgr0
        call mkattr
        lda r_mode
        ori 2
        sta r_mode
        call wmode
        ; на cls

; ------------------------------------------------------- экран
cls:    xra a
        sta r_top
        call settop
        mvi a,24
cl1:    push psw
        call clrrow
        pop psw
        dcr a
        jp cl1
home:   lxi h,0
        shld r_col
nowrap: xra a
        sta r_wrap
        ret

cr:     xra a
        sta r_col
        sta r_wrap
        ret

; Вниз; с нижней строки — прокрутка: верхняя строка буфера становится нижней.
lf:     xra a
        sta r_wrap
        lda r_row
        cpi 24
        jnc lf1
        inr a
        sta r_row
        ret
lf1:    lda r_top
        inr a
        cpi 25
        jc lf2
        xra a
lf2:    sta r_top
        call settop
        mvi a,24
; Очистить экранную строку A.
clrrow: mov d,a
        mvi e,80
        call cellde             ; HL — конец строки
; 80 знакомест до HL — пробелами текущего цвета. Портит A, DE.
clrend: lda r_attr
        mov d,a
        mvi a,10
cle1:   dcx h
        mov m,d
        dcx h
        mvi m,' '
        dcx h
        mov m,d
        dcx h
        mvi m,' '
        dcx h
        mov m,d
        dcx h
        mvi m,' '
        dcx h
        mov m,d
        dcx h
        mvi m,' '
        dcx h
        mov m,d
        dcx h
        mvi m,' '
        dcx h
        mov m,d
        dcx h
        mvi m,' '
        dcx h
        mov m,d
        dcx h
        mvi m,' '
        dcx h
        mov m,d
        dcx h
        mvi m,' '
        dcr a
        jnz cle1
        ret

; B знакомест с HL — пробелами текущего цвета.
fill:   lda r_attr
        mov c,a
fi1:    mvi m,' '
        inx h
        mov m,c
        inx h
        dcr b
        jnz fi1
        ret

; Вверх; с верхней строки — прокрутка вниз.
rlf:    xra a
        sta r_wrap
        lda r_row
        ora a
        jz rl1
        dcr a
        sta r_row
        ret
rl1:    lda r_top
        ora a
        jnz rl2
        mvi a,25
rl2:    dcr a
        sta r_top
        call settop
        xra a
        jmp clrrow

eos:    call eol
        lda r_row
es1:    inr a
        cpi 25
        rnc
        push psw
        call clrrow
        pop psw
        jmp es1
eol:    call cell
        lda r_col
        cma
        adi 81                  ; 80 - столбец
        mov b,a
        jmp fill
bos:    lda r_row
bs1:    dcr a
        jm bol
        push psw
        call clrrow
        pop psw
        jmp bs1
bol:    lda r_row
        mov d,a
        mvi e,0
        call cellde
        lda r_col
        inr a
        mov b,a
        jmp fill
erow:   lda r_row
        jmp clrrow

; HL — адрес знакоместа курсора (cell) или строки D, столбца E (cellde):
; SCREEN + 160 x ((строка + верх) mod 25) + 2 x столбец.
cell:   lhld r_col              ; L — столбец, H — строка
        xchg
cellde: push d
        lda r_top
        add d
        cpi 25
        jc ce1
        sui 25
ce1:    mov l,a
        mvi h,0
        dad h
        dad h
        dad h
        dad h
        dad h
        mov d,h
        mov e,l
        dad h
        dad h
        dad d
        pop d
        mvi d,0
        dad d
        dad d
        lxi d,SCREEN
        dad d
        ret

; Курсор: A — на сколько; up, left — назад до 0, down, right — вперёд до
; края.
up1:    mvi a,1
up:     lxi h,r_row
back:   mov b,a
        mov a,m
        sub b
        jnc mv1
        xra a
        jmp mv1
down1:  mvi a,1
down:   lxi h,r_row
        mvi c,25
fwd:    add m
        jc fw1
        cmp c
        jc mv1
fw1:    mov a,c
        dcr a
mv1:    mov m,a
        jmp nowrap
right1: mvi a,1
right:  lxi h,r_col
        mvi c,80
        jmp fwd
left1:  mvi a,1
left:   lxi h,r_col
        jmp back

tab:    lda r_col
        ori 7
        inr a
setcol: cpi 80
        jc sc1
        mvi a,79
sc1:    sta r_col
        jmp nowrap
setrow: cpi 25
        jc sr1
        mvi a,24
sr1:    sta r_row
        jmp nowrap

; Звонок — прежним выводом: у БСВВ он звучит, а на экран не пишет.
bell:   mvi c,7
        lhld r_out
        pchl

; ------------------------------------------------------- таблицы
ctab:   db 0
        dw nop0
        db 7
        dw bell
        db 8
        dw left1
        db 9
        dw tab
        db 0Ah
        dw lf
        db 0Bh
        dw home
        db 0Ch
        dw cls
        db 0Dh
        dw cr
        db 0Eh
        dw nop0
        db 0Fh
        dw nop0
        db 16h
        dw nop0
        db 18h
        dw right1
        db 19h
        dw up1
        db 1Ah
        dw down1
        db 1Bh
        dw esc
        db 1Fh
        dw cls
        db 0FFh
        dw outch

etab:   db 'A'
        dw up1
        db 'B'
        dw down1
        db 'C'
        dw right1
        db 'D'
        dw left1
        db 'H'
        dw home
        db 'J'
        dw eos
        db 'K'
        dw eol
        db 'E'
        dw cls
        db 'I'
        dw rlf
        db 'M'
        dw rlf
        db 'Y'
        dw esc_y
        db 'T'
        dw esc_y
        db 'P'
        dw esc_p
        db '('
        dw esc_cs
        db ')'
        dw esc_cs
        db '['
        dw csi
        db '6'
        dw inv
        db 'b'
        dw inv
        db 'p'
        dw inv
        db '7'
        dw noinv
        db 'a'
        dw noinv
        db 'q'
        dw noinv
        db 'c'
        dw reset
        db 0FFh
        dw nop0

ctab2:  db 'A'
        dw c_up
        db 'B'
        dw c_down
        db 'C'
        dw c_rt
        db 'D'
        dw c_lt
        db 'H'
        dw c_pos
        db 'f'
        dw c_pos
        db 'd'
        dw c_row
        db 'G'
        dw c_col
        db 'J'
        dw c_ed
        db 'K'
        dw c_el
        db 'm'
        dw c_sgr
        db 's'
        dw c_save
        db 'u'
        dw c_rest
        db 'h'
        dw c_hl
        db 'l'
        dw c_hl
        db 0FFh
        dw nop0

stab:   db 0
        dw sgr0
        db 1
        dw sgbold
        db 5
        dw sgblnk
        db 7
        dw sgrev
        db 22
        dw sgnob
        db 25
        dw sgnobl
        db 27
        dw sgnorv
        db 39
        dw sgdfg
        db 49
        dw sgdbg
        db 0FFh
        dw sgcol

; ------------------------------------------------------- данные
r_col:  db 0                    ; курсор: столбец, за ним строка (lhld r_col);
r_row:  db 0                    ; столбец верен в разборе и сверке (fixcol)
r_left: db 80                   ; колонок до края, считая курсор
r_sav:  dw 0                    ; ESC [ s
r_top:  db 0                    ; регистр 3
r_attr: db 7                    ; цвет знака
r_wrap: db 0                    ; перенос отложен
r_slow: db 0                    ; не 0 — следующему знаку нужен разбор
r_st:   dw st_norm
r_mode: db MODE                 ; регистр 0
r_fg:   db 7
r_bg:   db 0
r_fl:   db 0
r_skip: db 0
r_zero: db 0                    ; «очередь пуста» для опроса при kbchar
r_sptr: dw 0                    ; адрес знакоместа курсора при сверке,
r_pptr: dw 0                    ; при опросе клавиатуры
r_out:  dw 0                    ; прежние адреса F809h, F815h, F818h,
r_hex:  dw 0                    ; F803h, F812h, F81Bh
r_msg:  dw 0
r_kin:  dw 0
r_kst:  dw 0
r_kgt:  dw 0
r_csp:  dw 0                    ; SP вызывающего
r_pn:   db 0                    ; номер текущего параметра ESC [
r_q:    db 0                    ; признак '?'
r_pb:   db 0,0,0,0,0,0,0,0
r_pal:  dw 0                    ; L_F600, если загрузка палитры в обходе
r_palb: db 0,0,0                ; её прежние три байта
rend:
rstack  equ rend+48             ; глубже всего — ~20 байт разбора и ~12 байт
                                ; прерывания МикроДОС (опрос клавиш)

        .dephase
