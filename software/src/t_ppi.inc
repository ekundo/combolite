; Проверка: две ВВ55 «Вектора» - порты 00h-03h (клавиатура, экран, палитра) и 04h-07h (разъем ПУ).
; Управляющее слово 80h: все три порта на вывод; чтение вывода отдает защелку. Каждый из шести
; портов (A, B, C у каждой) получает 00, FF, 55, AA и читается обратно: ловит обрыв и залипание
; линий данных и выборки. Запись в 02h/03h прокручивает экран и перекрашивает бордюр, в 05h-07h
; щелкает Covox: после проверки hwinit возвращает исходное (88h, прокрутка FFh).
; Порядок портов у «Вектора» обратный: управляющее слово - база, C - база+1, B - база+2, A - база+3.
; Сбой: H - порт, L - что прочитано.

pp_b:   ds 1
pp_n:   ds 1
pp_pt:  ds 1

t_ppi:  xra a
        call pp_base
        jc tp_bad
        mvi a,4
        call pp_base
        jc tp_bad
        mvi a,R_OK
        lxi h,0
        ret
tp_bad: mvi a,R_BAD
        ret

; A - база порта. CF - сбой (H - порт, L - прочитано).
pp_base: sta pp_b
        sta pp_oc+1
        mvi a,80h
pp_oc:  out 00h
        mvi a,1
        sta pp_n
pb1:    lda pp_b
        mov b,a
        lda pp_n
        add b
        sta pp_o+1
        sta pp_i+1
        sta pp_pt
        mvi c,0
        call pp_t
        rc
        mvi c,0FFh
        call pp_t
        rc
        mvi c,55h
        call pp_t
        rc
        mvi c,0AAh
        call pp_t
        rc
        lda pp_n
        inr a
        sta pp_n
        cpi 4
        jnz pb1
        xra a
        ret

pp_t:   mov a,c
pp_o:   out 01h
pp_i:   in 01h
        cmp c
        mov l,a
        rz
        lda pp_pt
        mov h,a
        stc
        ret
