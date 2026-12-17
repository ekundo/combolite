; Окна поверх экрана 80x25: меню, список, поле ввода, сообщение. Общее у
; TERM.COM и IRC.COM.
;
; ЭКРАН ПОД ОКНАМИ. Своей копии экрана у программ нет, поэтому перед первым
; окном видеопамять (32 КБ) целиком уходит на квазидиск (kdscp/kdsca, kd.inc), а
; когда окно закрывается, строки под ним возвращаются оттуда (wrows). Выход
; из окон (uileave) возвращает весь экран. Пока окна открыты, программа не
; читает модем: рисовать под окно некуда, байты ждут в модеме.
;
; КЛАВИШИ (wkey): коды keys.inc, F2..F5 — F2h..F5h, F1 — FEh.
;
; МЫШЬ (порт D4h, протокол KTSerg, hdl/mouse.v): есть, если регистр 15 —
; 6Dh. Пока окна ждут клавишу, указатель — обращённая ячейка (все четыре
; плоскости), перед рисованием он убирается. Щелчки — коды wkey: F6h —
; левая, F7h — правая; ячейка щелчка — m_r, m_c. Нет мыши — порт молчит
; (FFh), и всё работает с клавиатуры.
;
; Нужны от программы: kdscp/kdsca/kdbank, keys/keyq/keyn, seg и его переменные, cuoff,
; rflush, fillb, kdput/kdget, scroll; переменные w_* и wline (81 байт).

WA_WIN  equ 07h                 ; белый на бирюзовом
WA_SEL  equ 0Dh                 ; бирюзовый на белом: выбранное
WA_BAR  equ 08h                 ; чёрный на сером: строка меню
WA_FLD  equ 0Ch                 ; чёрный на белом: поле ввода
MPORT   equ 0D4h
K_LCLK  equ 0F6h                ; щелчки — коды wkey
K_RCLK  equ 0F7h

; ---------------------------------------------------------------- экран
; Войти в окна: экран — на квазидиск (один раз).
uienter:
        lda w_saved
        ora a
        rnz
        xra a                   ; очередь клавиш — окнам с начала
        sta keyn
        sta w_kq
        call rflush
        call cuoff
        .if BLITWIN
        call bbinit             ; блиттер (blit.inc): окна в слой, копия экрана не нужна
        jc ue_old
        mvi a,1
        sta w_saved
        ret
ue_old:
        .endif
        lda kdscp
        sta kdbank
        lhld kdsca
        xchg
        lxi h,8000h
        lxi b,8000h
        call kdputs
        mvi a,1
        sta w_saved
        ret

; Выйти из окон: экран — целиком назад.
uileave:
        lda w_saved
        ora a
        rz
        .if BLITWIN
        lda bb_on
        ora a
        jz ul_old
        call bbleave
        jmp ul_tail
ul_old:
        .endif
        lda kdscp
        sta kdbank
        lhld kdsca
        xchg
        lxi h,8000h
        lxi b,8000h
        call kdgets
ul_tail:
        xra a
        sta w_saved
        sta cvis                ; курсора на экране нет: его рисовали после копии
        sta uireq               ; УС+1..5, нажатые в окнах, — не в счёт
        lda w_kq                ; съеденное окнами — прочь, нажатое после —
        mov b,a                 ; программе: копия экрана идёт треть секунды
        lda keyn
        sub b
        mov c,a                 ; C — сколько осталось
        sta keyn
        xra a
        sta w_kq
        mov a,c
        ora a
        rz
        mov e,b
        mvi d,0
        lxi h,keyq
        dad d
        lxi d,keyq
qul1:   mov a,m
        stax d
        inx h
        inx d
        dcr c
        jnz qul1
        ret

; Строки экрана A..B — назад с квазидиска. В каждой из 128 страниц
; (плоскость x столбец байтов) это 10*(B-A+1) строк растра подряд, кольцом.
wrows:
        .if BLITWIN
        push psw
        lda bb_on
        ora a
        jz wr_old
        pop psw
        jmp bbrows
wr_old: pop psw
        .endif
        sta w_r0
        mov a,b
        sta w_r1
        lda w_r0                ; n = 10 * (B - A + 1)
        mov c,a
        mov a,b
        sub c
        inr a
        mov c,a
        add a
        add a
        add c
        add a
        sta w_n10
        lda w_r1                ; lo = scroll - TOPGAP - 10*B - 9
        mov c,a
        add a
        add a
        add c
        add a
        mov c,a
        lda scroll
        sub c
        sui 9+TOPGAP
        sta w_lo
        mvi a,80h
wr1:    sta w_pg
        lda w_lo                ; первый кусок: от lo до конца страницы или n
        mov c,a
        cma
        inr a                   ; 256 - lo (0 — значит 256)
        mov b,a
        lda w_n10
        cmp b
        jc wr2                  ; n <= 256 - lo: один кусок
        jz wr2
        mov a,c
        ora a
        lda w_n10
        jz wr2                  ; lo = 0: тоже один
        mov a,b                 ; два куска: 256 - lo, потом n - (256 - lo)
        call wrchunk
        lda w_n10
        sub b
        mvi c,0
        jmp wr3
wr2:    lda w_n10
wr3:    call wrchunk
        lda w_pg
        inr a
        jnz wr1
        ret
; Кусок страницы w_pg: с байта C, A байт (A >= 1). B цел. Куски идут под DI,
; поэтому не больше ~600 байт на кадр (w_bud, по 16 байт; kdget — около 60
; тактов на байт), потом — ждать кадр:
; кадр при DI у «Вектора» пропадает.
wrchunk:
        push psw
        rrc
        rrc
        rrc
        rrc
        ani 0Fh
        inr a                   ; сколько 16-байтных долей
        mov e,a
        lda w_bud
        sub e
        jnc qwb1
        ei
        hlt
        mvi a,37
        sub e
qwb1:   sta w_bud
        pop psw
        push b
        mov e,a                 ; BC — сколько
        mvi d,0
        push d
        lda w_pg
        mov h,a
        mov l,c                 ; HL — куда
        mov a,h                 ; DE — откуда: kdsca + (HL - 8000h)
        sui 80h
        mov d,a
        mov e,l
        push h
        lhld kdsca
        dad d
        xchg
        pop h
        pop b
        lda kdscp
        sta kdbank
        di
        call kdget
        ei
        pop b
        ret

; ---------------------------------------------------------------- рисование
; wline, B знаков, — в строку A с колонки C цветом D.
wput:
        .if BLITWIN
        push psw
        lda bb_on
        ora a
        jz wp_old
        pop psw
        lxi h,wline
        jmp bbwput
wp_old: pop psw
        .endif
        sta dr
        mov a,c
        sta dc
        mov a,b
        sta dn
        sta sg_n
        mov a,d
        sta dat
        lxi h,wline
        jmp seg

; wline — B знаков A.
wfillb: lxi h,wline
        jmp fillb

; Строку HL (до нуля или 0Ah) — в wline с позиции E (не дальше 80).
; HL — за строкой (на нуле или после 0Ah), E — за последним знаком.
wcat:   mov a,m
        ora a
        rz
        inx h
        cpi 10
        rz
        push h
        mov c,a
        mov a,e
        cpi 80
        jnc qwc1
        mvi d,0
        lxi h,wline
        dad d
        mov m,c
        inr e
qwc1:    pop h
        jmp wcat

; Рамка окна: w_r, w_c — угол, w_h, w_w — размер, w_a — цвет, HL —
; заголовок (0 — без).
wbox:   shld w_ttl
        lda w_w                 ; верх: ╔═ заголовок ═╗
        mov b,a
        mvi a,0CDh
        call wfillb
        mvi a,0C9h
        sta wline
        lda w_w
        dcr a
        mov e,a
        mvi d,0
        lxi h,wline
        dad d
        mvi m,0BBh
        lhld w_ttl
        mov a,h
        ora l
        jz wb1
        mvi a,' '
        sta wline+2
        mvi e,3
        call wcat
        mov a,e
        mov l,a
        mvi h,0
        lxi d,wline
        dad d
        mvi m,' '
wb1:    lda w_r
        mov b,a
        call wbline
        lda w_w                 ; середина: ║ пусто ║
        mov b,a
        mvi a,' '
        call wfillb
        mvi a,0BAh
        sta wline
        lda w_w
        dcr a
        mov e,a
        mvi d,0
        lxi h,wline
        dad d
        mvi m,0BAh
        lda w_h
        sui 2
        mov c,a
        lda w_r
        inr a
        mov b,a
wb2:    mov a,c
        ora a
        jz wb3
        push b
        call wbline
        pop b
        inr b
        dcr c
        jmp wb2
wb3:    push b                  ; низ: ╚═╝
        lda w_w
        mov b,a
        mvi a,0CDh
        call wfillb
        mvi a,0C8h
        sta wline
        lda w_w
        dcr a
        mov e,a
        mvi d,0
        lxi h,wline
        dad d
        mvi m,0BCh
        pop b
; wline (w_w знаков) — в строку B с w_c цветом w_a.
wbline: lda w_w
        mov e,a
        lda w_c
        mov c,a
        lda w_a
        mov d,a
        mov a,b
        mov b,e
        jmp wput

; Текст HL (до нуля или 0Ah) — в строку B с колонки C, ширина E (добито
; пробелами), цвет D. HL — за текстом.
; wtextp — то же с полем в знак слева и справа: пункт списка, подсветка
; выбранного не липнет к первой букве.
wtextp: dcr c
        inr e
        inr e
        mvi a,1
        jmp qwt0
wtext:  xra a
qwt0:   sta w_toff
        shld w_tp
        mov a,b
        sta w_trow
        mov a,c
        sta w_tcol
        mov a,d
        sta w_tat
        mov a,e
        sta w_twid
        mov b,e
        mvi a,' '
        call wfillb
        lda w_toff
        mov e,a
        lhld w_tp
        call wcat
        shld w_tp
        lda w_twid
        mov b,a
        lda w_tcol
        mov c,a
        lda w_tat
        mov d,a
        lda w_trow
        call wput
        lhld w_tp
        ret

; Окно по центру: w_h, w_w заданы -> w_r, w_c.
wcenter:
        lda w_h
        mov b,a
        mvi a,25
        sub b
        ora a
        rar
        sta w_r
        lda w_w
        mov b,a
        mvi a,80
        sub b
        ora a
        rar
        sta w_c
        ret

; Закрыть окно: строки под ним — назад.
wclose: lda w_r
        mov b,a
        lda w_h
        add b
        dcr a
        mov b,a
        lda w_r
        jmp wrows

; ---------------------------------------------------------------- клавиши
; Следующая клавиша или щелчок: A — код. Пока ждём — указатель мыши.
wkey:   call wkey0
        push psw
        call mhide
        pop psw
        ret
wkey0:  lda w_kq
        mov b,a
        lda keyn
        cmp b
        jnz wk2
        xra a
        sta keyn
        sta w_kq
wk1:    call keys
        call mtick
        rc                      ; щелчок
        lda keyn
        ora a
        jnz wkey0
        ei                      ; нечего — до кадра: частый опрос с DI в keys
        hlt                     ; терял бы кадры, а с ними нажатия
        jmp wk1
wk2:    mov e,b
        mvi d,0
        lxi h,keyq
        dad d
        mov a,m
        inr b
        mov c,a
        mov a,b
        sta w_kq
        mov a,c
        cpi 0FFh
        rnz
        call wkey0              ; FFh n -> F0h + n
        adi 0F0h
        ret

; ---------------------------------------------------------------- мышь
; Есть ли мышь -> w_mouse; кнопки — отпущенными.
minit:  mvi a,0Fh
        out MPORT
        in MPORT
        cpi 6Dh
        mvi a,0
        jnz mi1
        inr a
mi1:    sta w_mouse
        mvi a,3                 ; нажатые при входе — не щелчок
        sta m_bold
        ret
; Выключить контроллер (как после сброса).
mexit:  lda w_mouse
        ora a
        rz
        mvi a,0FFh
        out MPORT
        ret

; Координаты -> m_r, m_c (ячейка), кнопки -> m_b (0 — левая, 1 — правая).
mpoll:  mvi a,1                 ; X: 0..255 пар точек, колонка = (X-8)/3
        out MPORT
        in MPORT
        sui 8
        jnc qmp1
        xra a
qmp1:    mvi b,0FFh
mp2:    inr b
        sui 3
        jnc mp2
        mov a,b
        cpi 80
        jc mp3
        mvi a,79
mp3:    sta m_c
        mvi a,2                 ; Y: вверх — плюс, верх экрана — FFh
        out MPORT
        in MPORT
        cma
        .if TOPGAP
        sui TOPGAP              ; строка 0 — с TOPGAP-й строки растра
        jnc mp3a
        xra a
mp3a:
        .endif
        mvi b,0FFh
mp4:    inr b
        sui 10
        jnc mp4
        mov a,b
        cpi 25
        jc mp5
        mvi a,24
mp5:    sta m_r
        mvi a,8
        out MPORT
        in MPORT
        ani 3
        sta m_b
        ret

; Шаг мыши в окнах: указатель — за мышью; нажатие кнопки — CY и код.
mtick:  lda w_mouse
        ora a
        rz
        call mpoll
        lda m_vis               ; сдвинулась или не показан — перерисовать
        ora a
        jz mt1
        lda m_r
        mov b,a
        lda m_pr
        cmp b
        jnz mt1
        lda m_c
        mov b,a
        lda m_pc
        cmp b
        jz mt2
mt1:    call mhide
        lda m_r
        sta m_pr
        lda m_c
        sta m_pc
        call mxor
        mvi a,1
        sta m_vis
mt2:    lda m_bold              ; новые нажатия
        cma
        mov b,a
        lda m_b
        sta m_bold
        ana b
        rz
        rrc
        mvi a,K_LCLK
        rc
        mvi a,K_RCLK
        stc
        ret

; Без окон: правая кнопка — заявка на меню (uireq = 5).
mterm:  lda w_mouse
        ora a
        rz
        mvi a,8
        out MPORT
        in MPORT
        ani 3
        mov b,a
        lda m_bold
        cma
        ana b
        mov c,a
        mov a,b
        sta m_bold
        mov a,c
        ani 2
        rz
        mvi a,5
        sta uireq
        ret

; Указатель — прочь, если показан.
mhide:  lda m_vis
        ora a
        rz
        xra a
        sta m_vis
        .if BLITWIN
        lda bb_on               ; курсор блиттера не мешает рисованию: убирать не нужно
        rnz
        .endif
; Ячейку (m_pr, m_pc) обратить: все 10 строк растра, все четыре плоскости.
mxor:
        .if BLITWIN
        lda bb_on
        ora a
        jnz bbcur               ; блиттер: курсор — поля заголовка кольца, не обращение ячейки
        .endif
        lda m_pr
        sta dr
        lda m_pc
        sta dc
        call geom
        mvi c,4
mx1:    push h
        mvi b,10
mx2:    lda cm1
        xra m
        mov m,a
        lda cross
        ora a
        jz mx3
        inr h
        lda cm2
        xra m
        mov m,a
        dcr h
mx3:    dcr l
        dcr b
        jnz mx2
        pop h
        mov a,h
        adi 20h
        mov h,a
        dcr c
        jnz mx1
        ret

; Щелчок внутри окна (w_r, w_c, w_h, w_w)? Z — да.
minwin: lda w_r
        mov b,a
        lda m_r
        sub b
        jc mi9
        mov b,a
        lda w_h
        cmp b
        jc mi9
        jz mi9
        lda w_c
        mov b,a
        lda m_c
        sub b
        jc mi9
        mov b,a
        lda w_w
        cmp b
        jc mi9
        jz mi9
        xra a
        ret
mi9:    ori 1
        ret

; ---------------------------------------------------------------- сообщение
; Окно с текстом DE (строки через 0Ah) и заголовком HL; любая клавиша.
wmsg:   shld w_ttl
        xchg
        shld w_txt
        mvi b,0                 ; ширина — по самой длинной строке, строки
        mvi c,1
        mvi e,0
wm1:    mov a,m
        inx h
        ora a
        jz wm3
        cpi 10
        jnz wm2
        inr c
        mvi e,0
        jmp wm1
wm2:    inr e
        mov a,e
        cmp b
        jc wm1
        mov b,a
        jmp wm1
wm3:    mov a,b                 ; шире экрана не бывать: длинное обрежется
        cpi 75
        jc qwm4
        mvi b,74
qwm4:   mov a,b
        adi 4
        sta w_w
        mov a,c                 ; и выше экрана — тоже
        cpi 21
        jc qwm5
        mvi c,20
qwm5:   mov a,c
        adi 4
        sta w_h
        mov a,b
        sta w_tw
        call wcenter
        mvi a,WA_WIN
        sta w_a
        call uienter
        lhld w_ttl
        call wbox
        lhld w_txt
        lda w_r
        adi 2
        mov b,a
wm4:    mov a,m
        ora a
        jz wm5
        lda w_r                 ; строки — только внутри рамки
        mov c,a
        lda w_h
        add c
        dcr a
        dcr a
        cmp b
        jz wm5
        jc wm5
        push b
        lda w_c
        adi 2
        mov c,a
        lda w_tw
        mov e,a
        mvi d,WA_WIN
        call wtext
        pop b
        inr b
        jmp wm4
wm5:    call wkey
        jmp wclose

; ---------------------------------------------------------------- список
; Выбор из w_n строк: w_item(A) -> HL. Заголовок HL. Ширина — w_tw (текст).
; A — номер, CY — отказ (АР2).
wlist:  shld w_ttl
        xra a
        sta w_sel
        sta w_top
        lda w_n                 ; видно до 15
        cpi 16
        jc wl0
        mvi a,15
wl0:    sta w_vis
        adi 2
        sta w_h
        lda w_tw
        adi 4
        sta w_w
        call wcenter
        mvi a,WA_WIN
        sta w_a
        call uienter
        lhld w_ttl
        call wbox
wl1:    call wldraw
        call wkey
        cpi K_RCLK
        jz wlno
        cpi K_LCLK
        jz wlclk
        cpi 0F8h                ; вверх
        jz wlup
        cpi 0F9h                ; вниз
        jz wldn
        cpi 13
        jz wlok
        cpi 1Bh
        jnz wl1
wlno:   call wclose
        stc
        ret
wlclk:  call minwin             ; мимо окна — отказ
        jnz wlno
        lda w_r                 ; строка списка — выбор
        mov b,a
        lda m_r
        sub b
        jz wl1                  ; рамка
        dcr a
        mov b,a
        lda w_vis
        cmp b
        jz wl1
        jc wl1
        lda w_top
        add b
        mov b,a
        lda w_n
        cmp b
        jz wl1
        jc wl1
        mov a,b
        sta w_sel
        jmp wlok
wlok:   call wclose
        lda w_sel
        ora a
        ret
wlup:   lda w_sel
        ora a
        jz wl1
        dcr a
        sta w_sel
        mov b,a
        lda w_top
        cmp b
        jc wl1
        jz wl1
        mov a,b
        sta w_top
        jmp wl1
wldn:   lda w_n
        mov b,a
        lda w_sel
        inr a
        cmp b
        jnc wl1
        sta w_sel
        mov b,a                 ; ниже видимого — сдвиг
        lda w_top
        mov c,a
        lda w_vis
        add c
        cmp b
        jnz wl1
        lda w_top
        inr a
        sta w_top
        jmp wl1
; Строки списка.
wldraw: mvi c,0
wd1:    mov a,c
        lxi h,w_vis
        cmp m
        rnc
        push b
        lda w_top
        add c
        mov b,a
        lda w_n
        cmp b
        mvi d,WA_WIN
        jc wd3                  ; за концом — пусто
        jz wd3
        lda w_sel
        cmp b
        jnz wd2
        mvi d,WA_SEL
wd2:    push d
        mov a,b
        lhld w_item
        call wcall
        pop d
        jmp wd4
wd3:    lxi h,w_empty
wd4:    pop b
        push b
        lda w_r
        add c
        inr a
        mov b,a
        lda w_c
        adi 2
        mov c,a
        lda w_tw
        mov e,a
        call wtextp
        pop b
        inr c
        jmp wd1
wcall:  pchl
w_empty: db 0

; ---------------------------------------------------------------- поле ввода
; Строка в wbuf (до w_max знаков, с нулём). Заголовок HL. CY — отказ.
winput: shld w_ttl
        mvi a,5
        sta w_h
        mvi a,54
        sta w_w
        mvi a,50
        sta w_tw
        call wcenter
        mvi a,WA_WIN
        sta w_a
        call uienter
        lhld w_ttl
        call wbox
        lxi h,wbuf              ; курсор — в конец
        mvi b,0
wi0:    mov a,m
        ora a
        jz wi1
        inx h
        inr b
        jmp wi0
wi1:    mov a,b
        sta w_len
        mvi a,0FEh              ; первый раз — всё поле
        sta w_dlen
wi2:    call widraw
        call wkey
        cpi 13
        jz wiok
        cpi 1Bh
        jz wino
        cpi K_RCLK
        jz wino
        cpi K_LCLK
        jnz wi2a
        call minwin
        jnz wino
        jmp wi2
wi2a:
        cpi 8
        jz wibs
        cpi 7Fh
        jz wibs
        cpi 20h
        jc wi2
        cpi 0F2h
        jnc wi2
        cpi 0B0h                ; УС+стрелки — не знаки
        jc qwi3
        cpi 0B4h
        jc wi2
qwi3:
        mov c,a
        lda w_max
        mov b,a
        lda w_len
        cmp b
        jnc wi2
        mov e,a
        mvi d,0
        lxi h,wbuf
        dad d
        mov m,c
        inx h
        mvi m,0
        inr a
        sta w_len
        jmp wi2
wibs:   lda w_len
        ora a
        jz wi2
        dcr a
        sta w_len
        mov e,a
        mvi d,0
        lxi h,wbuf
        dad d
        mvi m,0
        jmp wi2
wiok:   call wcurs
        call wclose
        ora a
        ret
wino:   call wcurs
        call wclose
        stc
        ret
; Поле: хвост, что влезает в 50, и курсор за ним.
widraw: call wcurs
        lda w_len               ; знак добавлен или стёрт — одна клетка: целое
        cpi 49                  ; поле рисуется дольше кадра, и нажатия за это
        jnc widf                ; время склеились бы (СС от «#» — следующей)
        mov c,a
        lda w_dlen
        sub c
        cpi 1                   ; стёрт: клетка len — пустая
        mov a,c
        jz wid3
        lda w_dlen
        sub c
        cpi 0FFh                ; добавлен: клетка len-1
        jnz widf
        mov a,c
        dcr a
wid3:   mov e,a
        mvi d,0
        lxi h,wbuf
        dad d
        lda w_c
        adi 2
        add e
        mov c,a
        lda w_r
        adi 2
        mov b,a
        mvi e,1
        mvi d,WA_FLD
        call wtext
        jmp wid4
widf:   lda w_len
        sui 49
        jnc wid1
        xra a
wid1:   mov e,a
        mvi d,0
        lxi h,wbuf
        dad d
        lda w_r
        adi 2
        mov b,a
        lda w_c
        adi 2
        mov c,a
        mvi e,50
        mvi d,WA_FLD
        call wtext
wid4:   lda w_len
        sta w_dlen
        lda w_len               ; курсор
        cpi 49
        jc wid2
        mvi a,49
wid2:   mov b,a
        lda w_c
        adi 2
        add b
        sta cur_c
        lda w_r
        adi 2
        sta cur_r
        mvi a,1
        sta w_cur
        jmp curxor
; Курсор поля — прочь, если стоит.
wcurs:  lda w_cur
        ora a
        rz
        xra a
        sta w_cur
        jmp curxor

; ---------------------------------------------------------------- меню
; Строка меню и выпадающие списки: w_menus — таблица: dw заголовок, dw
; пункты (db сколько, dw строки...); dw 0 — конец. A — выбор: номер
; меню * 16 + пункт; CY — отказ.
wmenu:  call uienter
        xra a
        sta w_mi
wmn0:   call wmbar
        call wmdrop
wmn1:   call wkey
        cpi K_RCLK
        jz wmno
        cpi K_LCLK
        jz wmclk
        cpi 0FBh                ; влево
        jz wmlt
        cpi 0FAh                ; вправо
        jz wmrt
        cpi 0F8h
        jz wmup
        cpi 0F9h
        jz wmdn
        cpi 13
        jz wmok
        cpi 1Bh
        jnz wmn1
wmno:   call uileave
        stc
        ret
; Щелчок: по строке меню — другое меню, по списку — выбор, мимо — отказ.
wmclk:  lda m_r
        ora a
        jnz wmc3
        lda w_mcnt              ; какое меню: последнее, чья колонка <= m_c
        mov c,a
        mvi b,0
        mvi d,0FFh
wmc1:   mov a,b
        cmp c
        jnc wmc2
        mov e,b
        push d
        mvi d,0
        lxi h,w_mcol
        dad d
        pop d
        lda m_c
        cmp m
        jc wmc2
        mov d,b
        inr b
        jmp wmc1
wmc2:   mov a,d
        cpi 0FFh
        jz wmn1
        lxi h,w_mi
        cmp m
        jz wmn1
        push psw
        call wmshut
        pop psw
        jmp wmset
wmc3:   call minwin
        jnz wmno
        lda w_r
        mov b,a
        lda m_r
        sub b
        jz wmn1                 ; рамка
        dcr a
        mov b,a
        lda w_n
        cmp b
        jz wmn1
        jc wmn1
        mov a,b
        sta w_sel
        jmp wmok
wmok:   call uileave
        lda w_mi
        rlc
        rlc
        rlc
        rlc
        mov b,a
        lda w_sel
        ora b
        ora a
        ret
wmlt:   call wmshut
        lda w_mi
        ora a
        jz wmlt1
        dcr a
        jmp wmset
wmlt1:  lda w_mcnt
        dcr a
        jmp wmset
wmrt:   call wmshut
        lda w_mcnt
        mov b,a
        lda w_mi
        inr a
        cmp b
        jc wmset
        xra a
wmset:  sta w_mi
        jmp wmn0
wmup:   lda w_sel
        ora a
        jz wmn1
        dcr a
        sta w_sel
        call wmitems
        jmp wmn1
wmdn:   lda w_n
        mov b,a
        lda w_sel
        inr a
        cmp b
        jnc wmn1
        sta w_sel
        call wmitems
        jmp wmn1
; Закрыть выпадающий список (строки под ним — назад).
wmshut: jmp wclose

; Строка меню в строке 0: пункты через два пробела, текущий — выделен.
wmbar:  mvi b,80
        mvi a,' '
        call wfillb
        lhld w_menus
        mvi e,1
        mvi c,0                 ; номер меню
wmb1:   mov a,m
        inx h
        mov d,m
        inx h
        inx h
        inx h
        push h
        mov l,a
        mov h,d
        ora h
        jz wmb2
        mov a,e                 ; колонка начала пункта — для списка
        sta w_col
        push h
        mov e,c
        mvi d,0
        lxi h,w_mcol
        dad d
        lda w_col
        mov m,a
        mov e,a
        pop h
        inr e
        push b
        call wcat
        pop b
        inr e
        pop h
        inr c
        jmp wmb1
wmb2:   pop h
        mov a,c
        sta w_mcnt
        mvi a,0                 ; вся строка
        mvi c,0
        mvi b,80
        mvi d,WA_BAR
        call wput
        lda w_mi                ; текущий пункт — поверх, выделенным
        call wmhdr
        mov a,c
        mov b,e
        mov c,a
        mvi d,WA_WIN
        xra a
        jmp wput
; Заголовок меню A: HL — он, C — колонка, E — ширина с полями; wline — он.
wmhdr:  push psw
        mov e,a
        mvi d,0
        lxi h,w_mcol
        dad d
        mov c,m                 ; с поля перед текстом, как в строке меню
        pop psw
        call wmtab
        mov a,m
        inx h
        mov h,m
        mov l,a
        push b
        push h
        mvi b,20
        mvi a,' '
        call wfillb
        pop h
        mvi e,1
        call wcat
        inr e
        pop b
        ret
; Строка таблицы меню A -> HL на неё.
wmtab:  lhld w_menus
        add a
        add a
        mov e,a
        mvi d,0
        dad d
        ret

; Выпадающий список текущего меню: рамка под заголовком, пункты.
wmdrop: xra a
        sta w_sel
        lda w_mi
        call wmtab
        inx h
        inx h
        mov a,m
        inx h
        mov h,m
        mov l,a                 ; HL — пункты: db сколько, dw строки
        mov a,m
        inx h
        sta w_n
        shld w_its
        mvi b,0                 ; ширина — по самой длинной
        mov c,a
wdp1:   mov a,c
        ora a
        jz wdp3
        push b
        mov a,m
        inx h
        push h
        mov h,m
        mov l,a
        mvi e,0
wdp2:   mov a,m
        inx h
        ora a
        jz wdp2a
        inr e
        jmp wdp2
wdp2a:  pop h
        inx h
        pop b
        mov a,e
        cmp b
        jc wdp2b
        mov b,a
wdp2b:  dcr c
        jmp wdp1
wdp3:   mov a,b
        sta w_tw
        adi 4
        sta w_w
        lda w_n
        adi 2
        sta w_h
        mvi a,1
        sta w_r
        lda w_mi
        mov e,a
        mvi d,0
        lxi h,w_mcol
        dad d
        mov a,m
        dcr a
        sta w_c
        mov b,a                 ; не за правый край
        lda w_w
        add b
        cpi 81
        jc wdp4
        mvi a,80
        lxi h,w_w
        sub m
        sta w_c
wdp4:   mvi a,WA_WIN
        sta w_a
        lxi h,0
        call wbox
; Пункты списка.
wmitems:
        mvi c,0
wmi1:   lda w_n
        cmp c
        rz
        rc
        push b
        mov a,c
        add a
        mov e,a
        mvi d,0
        lhld w_its
        dad d
        mov a,m
        inx h
        mov h,m
        mov l,a
        mvi d,WA_WIN
        lda w_sel
        cmp c
        jnz wmi2
        mvi d,WA_SEL
wmi2:   lda w_r
        add c
        inr a
        mov b,a
        lda w_c
        adi 2
        mov c,a
        lda w_tw
        mov e,a
        call wtextp
        pop b
        inr c
        jmp wmi1

        .if BLITWIN
; Строки экрана A..B (последняя — B) в слое блиттера — прозрачными. Вместо wrows.
bbrows: sta bb_r
        mov a,b
        sta bb_k
        lda bb_r
        call rowy
        sta bb_y
        lda bb_k
        mov b,a
        lda bb_r
        mov c,a
        mov a,b
        sub c
        inr a                   ; сколько строк знаков
        mov c,a
        add a
        add a
        add c
        add a                   ; 10 строк растра на знак
        mov d,a
        lda bb_y
        jmp bbfill
        .endif
