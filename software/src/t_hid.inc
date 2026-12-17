; Проверки (ручные): мышь KTSerg (порт D4h) и джойстики (0Eh/0Fh/2Eh/2Fh, УСПИД 27h).
; Обе показывают живое состояние на экране; АР2 - закончить (вердикт по тому, что успели).
;
; Мышь: OUT D4h,n выбирает регистр, IN D4h читает. Регистр 15 = 6Dh - мышь есть (иначе "нет"). Регистр 1 и 2 -
; курсор X и Y, регистр 8 - кнопки (разряды 0 левая, 1 правая, 2 средняя). ОК, когда курсор сдвинулся и были
; нажаты левая и правая. Сбой (АР2 раньше): L - что было: разряд 0 движение, 1 левая, 2 правая.
;
; Джойстики: активны нулем. «С»: 0 вправо, 1 влево, 2 вверх, 3 вниз, 6 и 7 кнопки (doc/REV5.md). Читаются 0Eh
; и 2Eh (джойстик 1), 0Fh и 2Fh (джойстик 2), УСПИД 27h только показывается. ОК, когда на одном из двух
; «С» побывали в нуле все шесть разрядов 0-3, 6, 7. АР2 до того: если ничего не менялось - "нет" (геймпада нет
; или порты молчат), иначе сбой, L = что видели (джойстик 1), H = джойстик 2.

hd_m:   ds 1                    ; мышь: x0, y0, флаги
hd_x0:  ds 1
hd_y0:  ds 1
hd_f:   ds 1
hd_s1:  ds 1                    ; джойстики: что видели в нуле
hd_s2:  ds 1
hd_o1:  ds 1                    ; побывавшие в единице
hd_o2:  ds 1

; A - 8 знаков 0/1, старший первым.
pbin:   mov b,a
        mvi c,8
pbn1:   mov a,b
        ral
        mov b,a
        mvi a,30h
        aci 0
        push b
        call putc
        pop b
        dcr c
        jnz pbn1
        ret

; Дождаться кадра и опросить клавиши. CF - нажата АР2.
hd_tick: ei
        hlt
        call kbd
        lda nk1
        ani 4
        rz
        stc
        ret

; A - регистр мыши -> A - значение.
ms_rd:  out 0D4h
        in 0D4h
        ret

t_mouse: mvi a,15
        call ms_rd
        cpi 6Dh
        jz tm0
        mvi a,R_NO
        lxi h,0
        ret
tm0:    xra a
        sta hd_f
        mvi a,1
        call ms_rd
        sta hd_x0
        mvi a,2
        call ms_rd
        sta hd_y0
        call blank
        xra a
        sta ccol
        sta crow
        lxi h,t_mtitle
        call puts
        mvi a,2
        mvi b,0
        call at
        lxi h,t_mxy
        call puts
        mvi a,4
        mvi b,0
        call at
        lxi h,t_mhelp
        call puts
        mvi a,9
        mvi b,0
        call at
        lxi h,t_mseen
        call puts
tm1:    mvi a,1
        call ms_rd
        mov d,a                 ; X
        mvi a,2
        call ms_rd
        mov e,a                 ; Y
        mvi a,8
        call ms_rd
        mov b,a                 ; кнопки
        push b
        push d
        mvi a,2
        sta crow
        mvi a,2
        sta ccol
        pop d
        push d
        mov a,d
        call phex2
        mvi a,8
        sta ccol
        pop d
        push d
        mov a,e
        call phex2
        mvi a,15
        sta ccol
        pop d
        pop b
        push b
        push d
        mov a,b                 ; левая, правая, средняя -> разряды 7, 6, 5 (слева направо)
        ani 1
        rrc
        mov c,a
        mov a,b
        ani 2
        rlc
        rlc
        rlc
        rlc
        rlc
        ora c
        mov c,a
        mov a,b
        ani 4
        rlc
        rlc
        rlc
        ora c
        call pbin3
        pop d
        pop b
        lda hd_x0
        cmp d
        jnz tm2
        lda hd_y0
        cmp e
        jz tm3
tm2:    lda hd_f
        ori 1
        sta hd_f
tm3:    mov a,b
        ani 1
        jz tm4
        lda hd_f
        ori 2
        sta hd_f
tm4:    mov a,b
        ani 2
        jz tm5
        lda hd_f
        ori 4
        sta hd_f
tm5:    mov a,b                 ; средняя кнопка (разряд 2 регистра 8): отметка 16, на вердикт не влияет
        ani 4
        jz tm5a
        lda hd_f
        ori 16
        sta hd_f
tm5a:   mvi a,3                 ; колесо (регистр 3, смещение с прошлого чтения): отметка 8, не обязательно
        call ms_rd
        ora a
        jz tm5b
        lda hd_f
        ori 8
        sta hd_f
tm5b:   lda hd_f                ; отметки: +/- напротив пяти строк
        mvi b,10
        mvi c,1
tm6:    push psw
        push b
        mov a,b
        sta crow
        mvi a,10
        sta ccol
        pop b
        pop psw
        push psw
        push b
        ana c
        mvi a,'-'
        jz tm7
        mvi a,'+'
tm7:    call putc
        pop b
        pop psw
        inr b
        mov d,a
        mov a,c
        add a
        mov c,a
        mov a,d
        mov d,a
        mov a,b
        cpi 15
        mov a,d
        jnz tm6
        lda hd_f
        ani 7                   ; колесо и средняя кнопка - по желанию
        cpi 7
        jz tm_ok
        call hd_tick
        jnc tm1
        lda hd_f
        ani 7
        mov l,a
        mvi h,0
        mvi a,R_BAD
        ret
tm_ok:  call blank
        mvi a,R_OK
        lxi h,0
        ret

; Три старших разряда A (ставшие 7..5) как 0/1.
pbin3:  mov b,a
        mvi c,3
pb3:    mov a,b
        ral
        mov b,a
        mvi a,30h
        aci 0
        push b
        call putc
        pop b
        dcr c
        jnz pb3
        ret

; Накопить за один опрос: hd_s - разряды, побывавшие в нуле, hd_o - побывавшие в единице
; (джойстик 1 = 0Eh и 2Eh вместе, джойстик 2 = 0Fh и 2Fh). Разряд "менялся", если был и 0, и 1:
; шина, застрявшая в нуле или единице, нажатием не считается. Вызывается между рисованием строк,
; иначе короткое нажатие терялось (один проход рисования - около 0,25 с).
hj_acc: in 0Eh
        mov b,a
        in 2Eh
        ana b
        mov c,a                 ; единица на обоих адресах
        cma
        mov b,a                 ; нуль хотя бы на одном
        lda hd_s1
        ora b
        sta hd_s1
        lda hd_o1
        ora c
        sta hd_o1
        in 0Fh
        mov b,a
        in 2Fh
        ana b
        mov c,a
        cma
        mov b,a
        lda hd_s2
        ora b
        sta hd_s2
        lda hd_o2
        ora c
        sta hd_o2
        ret

; Менялось у джойстика 1 (HL = hd_s1/hd_o1) -> A
hj_ch1: lda hd_s1
        mov b,a
        lda hd_o1
        ana b
        ani 0CFh
        ret
hj_ch2: lda hd_s2
        mov b,a
        lda hd_o2
        ana b
        ani 0CFh
        ret

t_joy:  xra a
        sta hd_s1
        sta hd_s2
        sta hd_o1
        sta hd_o2
        call blank
        xra a
        sta ccol
        sta crow
        lxi h,t_jtitle
        call puts
        mvi a,1
        mvi b,5
        call at
        lxi h,t_jleg
        call puts
        mvi a,2
        mvi b,0
        call at
        lxi h,t_jports
        call puts
        mvi a,9
        mvi b,0
        call at
        lxi h,t_jhelp
        call puts
tj1:    call hj_acc
        mvi a,2
        sta crow
        mvi a,5
        sta ccol
        in 0Eh
        call pbin
        call hj_acc
        mvi a,3
        sta crow
        mvi a,5
        sta ccol
        in 0Fh
        call pbin
        call hj_acc
        mvi a,4
        sta crow
        mvi a,5
        sta ccol
        in 2Eh
        call pbin
        call hj_acc
        mvi a,5
        sta crow
        mvi a,5
        sta ccol
        in 2Fh
        call pbin
        call hj_acc
        mvi a,6
        sta crow
        mvi a,5
        sta ccol
        in 27h
        call pbin
        call hj_acc
        mvi a,7
        sta crow
        mvi a,5
        sta ccol
        call hj_ch1
        cma                     ; что осталось увидеть: 1 - еще не было
        ani 0CFh
        call pbin
        call hj_acc
        mvi a,8
        sta crow
        mvi a,5
        sta ccol
        call hj_ch2
        cma
        ani 0CFh
        call pbin
        call hj_ch1
        cpi 0CFh
        jz tj_ok
        call hj_ch2
        cpi 0CFh
        jz tj_ok
        call hd_tick
        jnc tj1
        call hj_ch2
        mov h,a
        call hj_ch1
        mov l,a
        ora h
        mvi a,R_NO
        rz
        mvi a,R_BAD
        ret
tj_ok:  call blank
        mvi a,R_OK
        lxi h,0
        ret
