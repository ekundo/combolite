; Проверка: проигрыватель PCM (почта, порт 3Ch) и копировщик (порт 3Eh). fw/pcm_play.h, doc/COPY.md.
; Обе идут длинными командами: 80h, адрес блока параметров (младший, старший); блок и данные лежат в ОЗУ
; «Вектора» (ESP берет их из зеркала ОЗУ). Команда исполнена, когда переключился разряд 4 состояния;
; разряд 2 - не удалась. Без ESP разряд 4 не переключается: сбой "не дождались".
;
; Проигрыватель (t_pcm): 3Ch, разряды 7..6 нули и разряд 3 (есть) - иначе "нет". Ячейка 5: завести с длиной
; 1024 (0Ah), дописать 512 байт (02h, данные - начало этой программы), освободить (05h).
; Сбой: L - 1 завести: не дождались, 2 завести: ошибка, 3 дописать: не дождались, 4 дописать: ошибка,
; 5 освободить: не дождались, 6 освободить: ошибка.
;
; Копировщик (t_cpy): 3Eh, разряды 7..5 нули и разряд 3 - иначе "нет" (выключен в настройках или платы
; нет). Ячейка 5 длиной 1024 заводится проигрывателем; секторы 0 и 1 винта копируются в нее (блок:
; источник 1 винт, приемник 1 ячейка, номер 5, с байта 0, 1024 байта, 1 прогон: LBA 0, 2 сектора);
; разряд 4 - конец, разряд 2 - не удалось. Нужен винт с образом. Ячейка освобождается.
; Сбой: L - 1 ячейка не завелась, 2 копировщик не кончил, 3 копировщик с ошибкой, 4 ячейка не освободилась.

pm_h:   ds 1
pm_l:   ds 1
pm_s0:  ds 1

; Длинная команда: A - порт (3Ch или 3Eh), HL - адрес блока. Выход: CF - не дождались; иначе A - состояние
; порта после команды (разряд 2 - команда не удалась).
pm_cmd: sta pm_a1+1
        sta pm_a2+1
        sta pm_a3+1
        sta pm_a4+1
        sta pm_a5+1
        sta pm_a6+1
        mov a,h
        sta pm_h
        mov a,l
        sta pm_l
pm_a1:  in 3Ch
        ani 10h
        sta pm_s0
        call pm_w0
        rc
        mvi a,80h
pm_a2:  out 3Ch
        call pm_w0
        rc
        lda pm_l
pm_a3:  out 3Ch
        call pm_w0
        rc
        lda pm_h
pm_a4:  out 3Ch
        lxi b,0
        mvi d,8
pm_w1:
pm_a5:  in 3Ch
        mov e,a
        ani 10h
        mov h,a
        lda pm_s0
        cmp h
        jnz pm_ok
        dcx b
        mov a,b
        ora c
        jnz pm_w1
        dcr d
        jnz pm_w1
        stc
        ret
pm_ok:  mov a,e
        ora a
        ret
; Ждать, пока байт забран (разряд 0 = 0), до ~2 с. CF - не дождались.
pm_w0:  lxi b,0
        mvi d,2
pm_w2:
pm_a6:  in 3Ch
        rar
        rnc
        dcx b
        mov a,b
        ora c
        jnz pm_w2
        dcr d
        jnz pm_w2
        stc
        ret

; Шаг: HL - блок, C - код причины "не дождались" (ошибка - C+1), порт 3Ch. CF - сбой (L - причина).
pc_do:  push b
        mvi a,3Ch
        call pm_cmd
        pop b
        jc pd_to
        ani 4
        jnz pd_er
        ret                     ; CF сброшен ani
pd_to:  mov l,c
        stc
        ret
pd_er:  mov l,c
        inr l
        stc
        ret

pb_new: db 0Ah,5,0,4,0          ; завести ячейку 5, 1024 байта
pb_add: db 02h,5,0,1,0,2        ; дописать в 5: адрес 0100h, 512 байт
pb_free: db 05h,5               ; освободить 5
pb_cpy: db 1,1,5,0,0,0,4,0,1,0,0,0,0,2

t_pcm:  in 3Ch
        mov b,a
        ani 0C0h
        jnz pc_no
        mov a,b
        ani 8
        jz pc_no
        lxi h,pb_new
        mvi c,1
        call pc_do
        jc pc_bad
        lxi h,pb_add
        mvi c,3
        call pc_do
        jc pc_bad
        lxi h,pb_free
        mvi c,5
        call pc_do
        jc pc_bad
        mvi a,R_OK
        lxi h,0
        ret
pc_bad: mvi h,0
        push h
        lxi h,pb_free           ; ячейку 5 освободить и при сбое: следующая проверка заведет ее заново
        mvi c,5
        call pc_do
        pop h
        mvi a,R_BAD
        ret
pc_no:  mvi a,R_NO
        lxi h,0
        ret

t_cpy:  in 3Eh
        mov b,a
        ani 0E0h
        jnz pc_no
        mov a,b
        ani 8
        jz pc_no
        in 57h                  ; копируется с винта: без винта - нет, а не ошибка
        cpi 0FFh
        jz pc_no
        ora a
        jz pc_no
        in 3Ch                  ; ячейку заводит проигрыватель
        ani 0C8h
        cpi 8
        jnz pc_no
        lxi h,pb_new
        mvi c,1
        call pc_do
        jc pc_bad
        lxi h,pb_cpy
        mvi a,3Eh
        call pm_cmd
        mvi l,2
        jc cy_bad
        ani 4
        mvi l,3
        jnz cy_bad
        lxi h,pb_free
        mvi c,3
        call pc_do
        mvi l,4
        jc cy_bad
        mvi a,R_OK
        lxi h,0
        ret
cy_bad: mvi h,0
        push h
        lxi h,pb_free
        mvi c,3
        call pc_do              ; освободить в любом случае
        pop h
        mvi a,R_BAD
        ret
