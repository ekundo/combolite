; Проверка (ручная): блиттер ESP, рисование и сравнение скорости с родным текстом (doc/BLITWIN.md, sw/blit.inc).
; Блиттер рисует поверх экрана слой, видимый только на VGA. Кольцо команд лежит в банке 3 квазидиска C: (порт 10h,
; окно 8000-9FFF): заголовок 16 байт с 8000h, за ним 4080 байт данных. Почта 3Fh: 80h|страница, A0h|разряды
; 11..8, B0h|7..4, 90h|15..12 (INIT). Ядро ESP отвечает версией не меньше 3 в байте 6 заголовка. Команды: RESET 22h,
; TEXT 08h (r FFh - встроенный шрифт 6x10), FILL 02h, SHOW 20h. Режим холста 512 (байт 12 заголовка).
;
; На экране слева родной текст (шрифт VGA 8x16, 11 строк), справа те же строки блиттером (6x10) и три цветные
; полосы (красная, зеленая, белая). Родной текст рисуется строка за строкой (около секунды), блиттер - одной
; пачкой. Внизу цифры: кадров на родной текст, кадров на выдачу команд блиттеру, кадров до того, как ESP их
; прочитала. ВК - всё нарисовано верно (ОК), АР2 - нет (сбой), ПС - повторить. Нет блиттера - "нет".
; Сбой: L = 1 - ESP не ответила на кольцо (версия < 3), 2 - ESP не прочитала команды за 3 с, 3 - АР2 (рисует не так).

BLN     equ 11                  ; строк текста
bl_wp:  ds 2
bl_pt:  ds 2
bl_t0:  ds 2
bl_t1:  ds 2
bl_t2:  ds 2
bl_t3:  ds 2
bl_t4:  ds 2
bl_ra:  ds 1                    ; своя переменная: ra занят циклом "все" в test.asm
bl_r:   ds 1
bl_k:   ds 1
bl_s:   ds 2
bl_have: ds 32                  ; знаки, уже залитые в атлас (по биту на код)
bl_buf: ds 700

; Прерывание на время проверки: считает кадр и оставляет прерывания разрешенными (isr теста их запрещает).
bisr:   push h
        lhld ticks
        inx h
        shld ticks
        pop h
        ei
        ret

blpal:  db 80h,07h,38h,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh

; Байт A - в буфер команд.
bl_pb:  push h
        lhld bl_pt
        mov m,a
        inx h
        shld bl_pt
        pop h
        ret

; Буфер команд - в кольцо, потом новый указатель записи в заголовок.
bl_flush: lhld bl_pt
        lxi d,bl_buf
        mov a,l
        sub e
        mov c,a
        mov a,h
        sbb d
        mov b,a                 ; BC - сколько
        ora c
        rz
        di
        mvi a,43h               ; банк 3, окно 8000-9FFF
        out 10h
        lhld bl_wp
        lxi d,8010h
        dad d
        xchg                    ; DE - куда
        lxi h,bl_buf
bf1:    mov a,m
        stax d
        inx h
        inx d
        dcx b
        mov a,b
        ora c
        jnz bf1
        lhld bl_pt              ; сколько записали
        lxi d,bl_buf
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a
        xchg
        lhld bl_wp
        dad d
        shld bl_wp
        mov a,l                 ; указатель записи - последним
        sta 8000h
        mov a,h
        sta 8001h
        xra a
        out 10h
        ei
        lxi h,bl_buf
        shld bl_pt
        ret

; HL = указатель чтения ESP (байты 2-3 заголовка).
bl_rp:  di
        mvi a,43h
        out 10h
        lda 8002h
        mov l,a
        lda 8003h
        mov h,a
        xra a
        out 10h
        ei
        ret

; Ждать пуст ящик (разряд 2 порта 3Fh), не вечно.
bl_mw:  lxi h,0
bmw1:   in 3Fh
        ani 4
        rz
        dcx h
        mov a,h
        ora l
        jnz bmw1
        ret

; Кольцо: заголовок, почта, ждать версию. CF - ESP не ответила.
bl_init: lxi h,0
        shld bl_wp
        lxi h,bl_buf
        shld bl_pt
        di
        mvi a,43h
        out 10h
        lxi h,8000h             ; заголовок: нули, курсора нет (байт 9), режим 512 (байт 12)
        mvi b,16
        xra a
bi1:    mov m,a
        inx h
        dcr b
        jnz bi1
        mvi a,0FFh
        sta 8009h
        mvi a,1
        sta 800Ch
        xra a
        out 10h
        ei
        mvi a,83h               ; страница 3
        out 3Fh
        mvi a,0A0h
        out 3Fh
        call bl_mw
        mvi a,0B0h
        out 3Fh
        mvi a,98h               ; INIT: заголовок по адресу 8000h
        out 3Fh
        call bl_mw
        mvi b,12
bi2:    ei
        hlt
        di
        mvi a,43h
        out 10h
        lda 8006h
        mov c,a
        xra a
        out 10h
        ei
        mov a,c
        cpi 3
        jnc bi3
        dcr b
        jnz bi2
        call bl_stop
        stc
        ret
bi3:    mvi a,04h               ; слой блиттера включен, двойного буфера нет
        out 3Fh
        xra a
        ret

bl_stop: di
        push h
        lxi h,isr
        shld 39h
        pop h
        mvi a,0FFh
        out 3Fh
        xra a
        out 3Fh
        ret

; Десятичное HL (до 999) тремя знаками в (ccol, crow).
pdec:   lxi d,-100
        call pd1
        lxi d,-10
        call pd1
        lxi d,-1
pd1:    mvi b,'0'
pd2:    push h
        dad d
        jnc pd3
        inr b
        inx sp
        inx sp
        jmp pd2
pd3:    pop h
        mov a,b
        push h
        push d
        call putc
        pop d
        pop h
        ret

; Знак A - в атлас блиттера (ресурс 0), если его там еще нет. Атлас и PUTR - как в seg16.inc (SETUP).
bl_hv:  mov c,a
        ani 7
        mov b,a
        mov a,c
        rrc
        rrc
        rrc
        ani 1Fh
        mov e,a
        mvi d,0
        lxi h,bl_have
        dad d
        mvi d,1                 ; D = 1 << (код & 7)
        inr b
bhm:    dcr b
        jz bhm2
        mov a,d
        add a
        mov d,a
        jmp bhm
bhm2:   mov a,m
        ana d
        rnz                     ; уже есть
        mov a,m
        ora d
        mov m,a
        push b
        lhld bl_pt              ; буфер почти полон - в кольцо
        lxi d,bl_buf+600
        mov a,l
        sub e
        mov a,h
        sbb d
        cnc bl_flush
        pop b
        mvi a,12h               ; PUTR: r 0, формат 3, 1 колонка, 16 строк, x, y, 64 байта
        call bl_pb
        xra a
        call bl_pb
        mvi a,3
        call bl_pb
        mvi a,1
        call bl_pb
        mvi a,16
        call bl_pb
        mov a,c                 ; x в парах = (код & 31) * 8
        ani 1Fh
        add a
        add a
        add a
        call bl_pb
        mov a,c                 ; y = 127 - 16 * (код >> 5)
        ani 0E0h
        rrc
        xri 7Fh
        call bl_pb
        mvi a,64
        call bl_pb
        xra a
        call bl_pb
        mov l,c                 ; планы 8000h, A000h - правые точки, C000h, E000h - левые
        mvi e,4
bhp:    mvi h,FONTV/256+16
        mov a,e
        cpi 3
        jnc bhq
        mvi h,FONTV/256
bhq:    mvi b,16
bhl:    mov a,m
        call bl_pb
        inr h
        dcr b
        jnz bhl
        dcr e
        jnz bhp
        ret

; Команда TEXT: образец (строка 0 или 1 по четности ряда A, 0..10) в правую половину, ряд A + 2.
bl_text: sta bl_r
        ani 1
        lxi h,t_bs0
        jz bt0
        lxi h,t_bs1
bt0:    shld bl_s
        mvi b,0                 ; B - сколько знаков
        push h
btn:    mov a,m
        ora a
        jz btn2
        inr b
        inx h
        jmp btn
btn2:   pop h
        mov a,b
        sta bl_k
btp:    mov a,m                 ; знаки - в атлас
        inx h
        push h
        push b
        call bl_hv
        pop b
        pop h
        dcr b
        jnz btp
        lhld bl_pt
        lxi d,bl_buf+640
        mov a,l
        sub e
        mov a,h
        sbb d
        cnc bl_flush
        mvi a,08h               ; TEXT: r 0, x 264 (колонка 33, флаг X_HI), y, 8, 8, 16, цвет 3, фон прозрачный
        call bl_pb
        xra a
        call bl_pb
        mvi a,8
        call bl_pb
        lda bl_r
        adi 2
        add a
        add a
        add a
        add a
        cma
        call bl_pb              ; y = 255 - 16 * (ряд + 2)
        mvi a,8
        call bl_pb
        mvi a,8
        call bl_pb
        mvi a,16
        call bl_pb
        mvi a,0Fh
        call bl_pb
        mvi a,0FFh
        call bl_pb
        mvi a,80h               ; флаги: X_HI
        call bl_pb
        lda bl_k
        call bl_pb
        lhld bl_s
        lda bl_k
        mov b,a
bt1:    mov a,m
        inx h
        call bl_pb
        dcr b
        jnz bt1
        ret

t_bl:   in 3Fh
        mov b,a
        ani 0F0h
        cpi 50h
        jnz tl_no
        mov a,b
        ani 8
        jz tl_no
tl_go:  call blank
        lxi h,blpal
        call setpal
        xra a
        sta ccol
        sta crow
        lxi h,t_bltitle
        call puts
        lxi h,bisr
        shld 39h
        call bl_init
        jnc tl1
        call bl_stop
        call blank
        mvi h,0
        mvi l,1
        mvi a,R_BAD
        ret
tl1:    ei
        mvi a,1                 ; подписи колонок
        sta crow
        sta ccol
        lxi h,t_bnat
        call puts
        mvi a,1
        sta crow
        mvi a,33
        sta ccol
        lxi h,t_bblit
        call puts
        lhld ticks              ; родной текст, строка за строкой
        shld bl_t0
        xra a
        sta bl_ra
tl2:    lda bl_ra
        adi 2
        sta crow
        mvi a,1
        sta ccol
        lda bl_ra
        ani 1
        lxi h,t_bs0
        jz tl2a
        lxi h,t_bs1
tl2a:   call puts
        lda bl_ra
        inr a
        sta bl_ra
        cpi BLN
        jnz tl2
        lhld ticks
        shld bl_t1
        di
        mvi a,22h               ; блиттер: RESET, атлас, строки, SHOW
        call bl_pb
        mvi a,10h               ; RES 0, 32, 128: атлас знаков 8x16
        call bl_pb
        xra a
        call bl_pb
        mvi a,32
        call bl_pb
        mvi a,128
        call bl_pb
        lxi h,bl_have
        mvi b,32
        xra a
thc:    mov m,a
        inx h
        dcr b
        jnz thc
        xra a
        sta bl_ra
tl3:    lda bl_ra
        call bl_text
        lda bl_ra
        inr a
        sta bl_ra
        cpi BLN
        jnz tl3
        mvi a,20h               ; SHOW
        call bl_pb
        call bl_flush
        lhld ticks
        shld bl_t2
        mvi b,150               ; ждать, пока ESP прочитала до указателя записи: до 3 с
tl4:    push b
        call bl_rp
        xchg
        lhld bl_wp
        mov a,l
        cmp e
        jnz tl5
        mov a,h
        cmp d
        jnz tl5
        pop b
        jmp tl6
tl5:    ei
        hlt
        pop b
        dcr b
        jnz tl4
        call bl_stop
        call blank
        mvi h,0
        mvi l,2
        mvi a,R_BAD
        ret
tl6:    lhld ticks
        shld bl_t3
        mvi a,13                ; цифры
        sta crow
        mvi a,1
        sta ccol
        lxi h,t_bres1
        call puts
        lhld bl_t1
        xchg
        lhld bl_t0
        mov a,e
        sub l
        mov l,a
        mov a,d
        sbb h
        mov h,a
        call pdec
        mvi a,14
        sta crow
        mvi a,1
        sta ccol
        lxi h,t_bres2
        call puts
        lhld bl_t2
        xchg
        lhld bl_t1
        mov a,e
        sub l
        mov l,a
        mov a,d
        sbb h
        mov h,a
        call pdec
        mvi a,14
        sta crow
        mvi a,33
        sta ccol
        lxi h,t_bres3
        call puts
        lhld bl_t3
        xchg
        lhld bl_t2
        mov a,e
        sub l
        mov l,a
        mov a,d
        sbb h
        mov h,a
        call pdec
        mvi a,15
        mvi b,0
        call at
        lxi h,t_bhint
        call puts
tlk:    ei
        hlt
        lxi h,blpal             ; палитра в обратном ходе, как в frame
        call setpal
        call kbd
        lda nk0
        ani 4                   ; ВК - верно
        jnz tl_ok
        lda nk1
        ani 4                   ; АР2 - не так
        jnz tl_bad
        lda nk0
        ani 2                   ; ПС - еще раз
        jz tlk
        call bl_stop
        jmp tl_go
tl_ok:  call bl_stop
        call blank
        mvi a,R_OK
        lxi h,0
        ret
tl_bad: call bl_stop
        call blank
        mvi h,0
        mvi l,3
        mvi a,R_BAD
        ret
tl_no:  mvi a,R_NO
        lxi h,0
        ret
