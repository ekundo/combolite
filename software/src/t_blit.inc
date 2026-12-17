; Проверка: блиттер ESP, порт 3Fh (doc/REV5.md, sw/blit.inc). Чтение: старший полубайт 5 - ящик блиттера
; есть, разряд 3 - "блиттер готов" (ставит прошивка ESP, где блиттер есть). Рисование и кольцо команд
; проверяет VIDTEST/окна (только VGA): глазами. Здесь - наличие и готовность.
; FFh или старший полубайт не 5 - "нет"; 5xh без разряда 3 - сбой, L = 1 (ESP жива, блиттера нет).
t_blit: in 3Fh
        mov b,a
        ani 0F0h
        cpi 50h
        jnz tb_no
        mov a,b
        ani 8
        jz tb_bad
        mvi a,R_OK
        lxi h,0
        ret
tb_bad: mvi a,R_BAD
        lxi h,1
        ret
tb_no:  mvi a,R_NO
        lxi h,0
        ret
