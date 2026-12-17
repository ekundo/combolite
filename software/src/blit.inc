; Окна поверх экрана через блиттер ESP (doc/BLITWIN.md). Общее у TERM.COM, IRC.COM, GOPHER.COM,
; CLAUDE.COM и MP3.COM, подключается рядом с win.inc.
;
; Есть блиттер (IN 3Fh: 5xh и разряд g = 08h) — окна рисуются не в видеопамять, а в слой блиттера
; (VGA; на телевизоре окон нет), копия экрана на квазидиск не нужна. Нет блиттера — win.inc работает
; как раньше (kdput/kdget).
;
; КОЛЬЦО команд — в куске экрана-копии (kdscp, kdsca): заголовок на 16 байт от kdsca, данные за ним
; (4080 байт по кругу). Режим холста 512 (байт 12 заголовка), слой без двойного буфера (OUT 3Fh,04h).
; Команды собираются в bb_buf и одним kdput уходят в кольцо, потом пишется указатель записи.
;
; ЗНАКИ — из атласов. Каждой паре цветов (атрибут: буква | фон << 2) — ресурс-холст r = 0..7, 32
; колонки x 80 строк. Ячейка знака — одна колонка (16 точек) x 10 строк, формат 1 (маска и четыре
; плана): шесть точек знака непрозрачные и несут свой фон, остальные десять — прозрачная маска.
; Ячейка знака code лежит в атласе по x = (code & 31) * 8 пар, верхняя строка 79 - (code >> 5) * 10;
; заливается по первому использованию (PUTR, 59 байт). Знак на экране — BLIT, 9 байт.
; Знак col строки row: x = 16 + 6 * col точек (поле слева 16 точек), верх — rowy(row).
;
; Нужны от программы: win.inc, rowy (text.inc), scroll, kdscp, kdsca, kdbank, kdput, kdget, FONTT
; (font6x10.inc), wline.

BBPORT  equ 3Fh

; Блиттер есть и жив? A = 1 — да.
bbdet:  in BBPORT
        mov b,a
        ani 0F0h
        cpi 50h
        jnz bbd0
        mov a,b
        ani 08h
        jz bbd0
        mvi a,1
        ret
bbd0:   xra a
        ret

; Дождаться, пока ящик (порт 3Fh, разряд 2) пуст. Не бесконечно.
bbwm:   lxi h,0
bbw1:   in BBPORT
        ani 04h
        rz
        dcx h
        mov a,h
        ora l
        jnz bbw1
        ret

; Включить блиттер для окон. CY — нет блиттера или он не ответил: окна пойдут прежним путём.
bbinit: lda bb_on
        ora a
        rnz                     ; уже включён (CY сброшен)
        call bbdet
        ora a
        jnz bbi1
        stc
        ret
bbi1:   lda kdscp               ; страница статики: банк (разряды 3-2) + 4 для диска D:
        mov b,a
        rrc
        rrc
        ani 3
        mov c,a
        mov a,b
        ani 80h
        jz bbi2
        mvi a,4
        add c
        mov c,a
bbi2:   mov a,c
        sta bb_pg
        lhld kdsca              ; заголовок — с точностью до 16 байт, за kdsca
        lxi d,0Fh
        dad d
        mov a,l
        ani 0F0h
        mov l,a
        shld bb_ha
        lxi h,bb_buf            ; заголовок кольца: нули, курсора нет, режим 512
        mvi b,16
        xra a
bbi3:   mov m,a
        inx h
        dcr b
        jnz bbi3
        lxi h,bb_buf+9
        mvi m,0FFh
        lxi h,bb_buf+12
        mvi m,1
        lda kdscp
        sta kdbank
        lhld bb_ha
        xchg
        lxi h,bb_buf
        lxi b,16
        di
        call kdput
        ei
        lda bb_pg               ; ящик: страница, заголовок, INIT
        ori 80h
        out BBPORT
        lda bb_ha+1
        ani 0Fh
        ori 0A0h
        out BBPORT
        call bbwm
        lda bb_ha
        rrc
        rrc
        rrc
        rrc
        ani 0Fh
        ori 0B0h
        out BBPORT
        lda bb_ha+1
        rrc
        rrc
        rrc
        rrc
        ani 0Fh
        ori 90h
        out BBPORT
        call bbwm
        mvi b,30                ; (до 30 кадров: ESP перед INIT выгружает прозрачную страницу слоя) ядро ESP отвечает версией 2 (есть TEXT) в байте 6 заголовка; нет — прежний путь
bbi8:   ei
        hlt
        push b
        call bbhdr
        pop b
        lda bb_tmp+6
        cpi 3
        jnc bbi9
        dcr b
        jnz bbi8
        mvi a,0FFh              ; STOP: кольцо забыть
        out BBPORT
        stc
        ret
bbi9:
        xra a
        sta bb_wp
        sta bb_wp+1
        sta bb_n
        lxi h,bb_buf
        shld bb_pt
        mvi a,1
        sta bb_on
        mvi a,22h               ; RESET: холст прозрачный, ресурсы и кэш забыты
        call bbp
        mvi a,04h               ; слой блиттера включён, двойного буфера нет
        out BBPORT
        xra a
        ret
; Заголовок кольца (первые 8 байт: указатели, версия) — в bb_tmp.
bbhdr:  lda kdscp
        sta kdbank
        lhld bb_ha
        xchg
        lxi h,bb_tmp
        lxi b,8
        di
        call kdget
        ei
        ret

; Один байт A — в накопленные команды; кончилось место — в кольцо. Портит A, остальное цело.
bbp:    push h
        lhld bb_pt
        mov m,a
        inx h
        shld bb_pt
        lda bb_n
        inr a
        sta bb_n
        cpi BBBUF
        pop h
        rc
; Накопленные команды — в кольцо (ждёт место, пока ESP читает). Регистры целы.
bbfl:   push psw
        push b
        push d
        push h
        lda bb_n
        ora a
        jz bbf9
        mvi a,60
        sta bb_tmo
bbf1:   call bbhdr
        lhld bb_tmp+2           ; указатель чтения ESP; читать, пока два чтения подряд не совпали
        push h
        call bbhdr
        pop d
        lhld bb_tmp+2
        mov a,l
        cmp e
        jnz bbf1
        mov a,h
        cmp d
        jnz bbf1
        xchg                    ; DE = чтение; свободно = чтение - запись - 1 (по модулю 4080)
        lhld bb_wp
        mov a,e
        sub l
        mov l,a
        mov a,d
        sbb h
        mov h,a
        dcx h
        mov a,h
        ora a
        jp bbf3
        lxi d,4080
        dad d
bbf3:   lda bb_n
        mov e,a
        mvi d,0
        mov a,l
        sub e
        mov a,h
        sbb d
        jnc bbf4                ; места хватает
        lda bb_tmo
        ora a
        jz bbf9                 ; ESP не читает: команды теряем
        dcr a
        sta bb_tmo
        ei
        hlt
        jmp bbf1
bbf4:   lda bb_n                ; n байт с bb_wp: до конца кольца, потом с начала
        mov c,a
        mvi b,0
        lhld bb_wp
        lxi d,4080
        mov a,e
        sub l
        mov e,a
        mov a,d
        sbb h
        mov d,a                 ; DE = до конца кольца
        mov a,e
        sub c
        mov a,d
        sbb b
        jc bbf5                 ; не влезает: два куска
        lhld bb_wp
        xchg                    ; DE = смещение, BC = n
        lxi h,bb_buf
        call bbwr
        lda bb_n
        mov e,a
        mvi d,0
        lhld bb_wp
        dad d                   ; wp + n
        jmp bbf6
bbf5:   push b                  ; n
        push d                  ; сколько до конца
        mov b,d
        mov c,e
        lhld bb_wp
        xchg
        lxi h,bb_buf
        call bbwr
        pop d
        pop b
        mov a,c
        sub e
        mov c,a
        mov a,b
        sbb d
        mov b,a                 ; BC = n - до конца
        push b
        lxi h,bb_buf
        dad d                   ; откуда: bb_buf + до конца
        lxi d,0                 ; куда: начало данных кольца
        call bbwr
        pop h                   ; новый указатель
bbf6:   lxi d,0-4080            ; 4080 -> 0
        push h
        dad d
        jnc bbf7
        pop d
        jmp bbf8
bbf7:   pop h
bbf8:   shld bb_wp              ; новый указатель записи — после данных
        shld bb_tmp
        lda kdscp
        sta kdbank
        lhld bb_ha
        xchg
        lxi h,bb_tmp
        lxi b,2
        di
        call kdput
        ei
bbf9:   xra a
        sta bb_n
        lxi h,bb_buf
        shld bb_pt
        pop h
        pop d
        pop b
        pop psw
        ret

; HL — откуда, BC — сколько, DE — смещение в данных кольца. kdput пишет парами: нечётное
; доводится до чётного байтом за концом, он потом перепишется (указатель записи его не покрывает).
bbwr:   push h
        lhld bb_ha
        push d
        lxi d,16
        dad d
        pop d
        dad d
        xchg
        pop h
        mov a,c
        ani 1
        jz bbwr1
        inx b
bbwr1:  lda bb_bud              ; kdput идёт при запрещённых прерываниях, кадр при DI у «Вектора»
        dcr a                   ; пропадает, а с ним опрос клавиатуры: не больше 6 записей (до 80 байт)
        jnz bbwr2               ; на кадр, потом ждать кадр (как wrchunk)
        ei
        hlt
        mvi a,6
bbwr2:  sta bb_bud
        lda kdscp
        sta kdbank
        di
        call kdput
        ei
        ret

; ========== текст
; Цепочка знаков окна (вместо seg): A — строка, C — колонка, B — сколько, D — цвет, HL — знаки. bbwput — и сразу на экран
; (SHOW и кольцо), bbwput1 — только в накопленные команды (bbsend потом, например раз на кадр).
; Недостающие знаки — в атлас (PUTR), потом одна команда TEXT (08h): r, x, y, cw, adv, h, fg, bg, f, n + коды.
bbwput: call bbwput1
bbsend: mvi a,20h               ; SHOW: слой сменится с ближайшего кадра VGA
        call bbp
        jmp bbfl
bbwput1:
        shld bb_sp
        mov e,a
        mov a,b
        ora a
        rz
        sta bb_k
        mov a,c
        sta bb_c
        mov a,d
        sta bb_a
        mvi a,1
        sta bb_dirty
        mov a,e
        call rowy               ; A — верхняя строка памяти строки экрана
        sta bb_y
        mvi a,08h               ; TEXT: встроенный шрифт ядра (r = FFh), цвета знака и фона, n знаков
        call bbp
        mvi a,0FFh
        call bbp
        lda bb_c                ; x = 16 + 6 * колонка, больше 255 — с флагом X_HI
        mov l,a
        mvi h,0
        dad h
        mov d,h
        mov e,l
        dad h
        dad d
        lxi d,16
        dad d
        mvi b,0
        mov a,h
        ora a
        jz bbt3
        mvi b,80h
bbt3:   mov a,l
        call bbp
        lda bb_y
        call bbp
        mvi a,6                 ; ширина знака и шаг — 6 точек, высота — 10
        call bbp
        mvi a,6
        call bbp
        mvi a,10
        call bbp
        lda bb_a                ; цвет знака — разряды 1..0
        call bbcol
        lda bb_a                ; фон — разряды 3..2
        rrc
        rrc
        call bbcol
        mov a,b                 ; флаги
        call bbp
        lda bb_k
        call bbp
        lhld bb_sp
        lda bb_k
        mov b,a
bbt4:   mov a,m
        inx h
        call bbp
        dcr b
        jnz bbt4
        ret
; Цвет v = A & 3 -> c = v | v << 2 (как у FILL в режиме 512) — в команду.
bbcol:  ani 3
        mov c,a
        add a
        add a
        ora c
        jmp bbp

        .if BBCURSOR
; Курсор мыши: стрелка в ячейке (m_pr, m_pc) — поля заголовка 7..9 (ESP читает их сама), без перерисовки.
bbcur:  lda m_pc
        mov b,a
        add a
        add b                   ; 3 * колонка
        adi 8                   ; x в парах = (16 + 6 * колонка) / 2
        sta bb_tmp
        lda m_pr
        call rowy
        sta bb_tmp+1
        mvi a,0FEh              ; встроенная стрелка ядра
        sta bb_tmp+2
        xra a
        sta bb_tmp+3            ; байт 10 заголовка — как был (0)
        lhld bb_ha
        lxi d,7
        dad d
        xchg
        lxi h,bb_tmp
        lxi b,4
        lda kdscp
        sta kdbank
        di
        call kdput
        ei
        ret
        .endif

; ========== стирание и выход
; FILL прозрачным (x = 0, w = 32 колонки): A — верхняя строка y, D — высота h (0 — 256), и SHOW.
bbfill: mov e,a
        mvi a,02h
        call bbp
        xra a
        call bbp
        mov a,e
        call bbp
        mvi a,32
        call bbp
        mov a,d
        call bbp
        mvi a,0FFh
        call bbp
        mvi a,20h
        call bbp
        jmp bbfl

; Выйти из окон: слой стереть целиком, выключить, STOP (до того, как кусок квазидиска получит другое дело).
bbleave:
        mvi a,0FFh              ; FILL y = 255, h = 0 (256 строк): весь слой
        mvi d,0
        call bbfill
        call bbwait
        xra a                   ; слой выключен
        out BBPORT
        jmp bbstp2
; Только остановить блиттер (слой остаётся как есть): SETUP перед выходом, пока на экране последнее сообщение.
bbstop: call bbwait
bbstp2: mvi a,0FFh              ; STOP: ESP забыла кольцо
        out BBPORT
        xra a
        sta bb_on
        ret
bbwait: mvi b,3                 ; три кадра: ESP дочитывает кольцо
bbl1:   ei
        hlt
        dcr b
        jnz bbl1
        ret

; ========== переменные
bb_on:  db 0                    ; 1 — окна идут через блиттер
bb_pg:  db 0                    ; страница кольца (0..7)
bb_ha:  dw 0                    ; адрес заголовка кольца в странице
bb_wp:  dw 0                    ; указатель записи (0..4079)
bb_bud: db 6                    ; сколько записей в кольцо ещё можно сделать до ожидания кадра
bb_n:   db 0                    ; байт команд в bb_buf
bb_pt:  dw 0                    ; куда ляжет следующий байт
bb_tmo: db 0
bb_k:   db 0
bb_r:   db 0
bb_c:   db 0
bb_a:   db 0
bb_y:   db 0
bb_sp:  dw 0                    ; откуда знаки
bb_dirty: db 0                  ; есть команды без SHOW
bb_tmp: ds 8
