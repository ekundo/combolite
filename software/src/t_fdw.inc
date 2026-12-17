; Проверка (ручная): запись сектора ВГ93, привод A. ПИШЕТ НА ДИСКЕТУ: дорожка 2, сторона 0, сектор 5. Порядок:
; прочитать сектор в 7000h; записать его побитно инвертированным; прочитать в 7400h, сверить; записать прежний,
; прочитать, сверить. В конце сектор такой же, как был. Перед началом экран просит подтверждения
; (ВК - начать, АР2 - отмена: результата нет, строка пустая). Нет диска, не готов или защита записи (бит 6): "нет".
; Сбой: L - 1 прочитать исходный, 2 запись инвертированного, 3 чтение не сошлось с записанным, 4 возврат
; прежнего, 5 возврат не сошелся, 6 перемещение на дорожку 2, 7 сектор остался испорчен (при любом сбое после первой записи
; тест сам пробует вернуть исходный до 3 раз); H - состояние ВГ93.

fw_n:   ds 2
fw_len: ds 2                    ; длина сектора, как прочитали исходный
fw_dirty: ds 1                  ; 1 - сектор на диске мог быть изменен (после первой записи)
fw_try: ds 1

; Читать сектор: HL - буфер. Выход: CF=0; A - состояние; fw_n - сколько байт.
; Горячая фаза как в МикроДОС (см. fd_gap в t_fdc.inc): байт раз в 32 мкс, цикл не длиннее 60 тактов.
fw_rd:  push h                  ; начало буфера
        xchg                    ; DE - буфер
        lxi h,fwr_e
        push h
        mvi a,5
        out f_sec
        mvi a,80h
        out f_cmd
        lxi h,fwr1
        call fd_gap
fwr1:   in f_cmd
        rrc
        rnc                     ; занят снят: выход на fwr_e
        rrc
        jnc fwr1
        in f_dat
        stax d
        inx d
        pchl
fwr_e:  pop h                   ; начало буфера: принято = DE - HL
        mov a,e
        sub l
        mov e,a
        mov a,d
        sbb h
        mov d,a
        xchg
        shld fw_n
        in f_cmd
        ora a
        ret

; Писать сектор: HL - буфер. Выход: CF=0; A - состояние. Цикл как в МикроДОС: DRQ опрашивается чаще.
fw_wr:  xchg                    ; DE - буфер
        lxi h,fww_e
        push h
        mvi a,5
        out f_sec
        mvi a,0A0h
        out f_cmd
        mvi c,2                 ; маска DRQ
        lxi h,fww1
        call fd_gap
fww1:   in f_cmd
        ana c
        jnz fww_d
        in f_cmd
        ana c
        jnz fww_d
        in f_cmd
        rrc
        rnc                     ; занят снят: выход на fww_e
        rrc
        jnc fww1
fww_d:  ldax d
        out f_dat
        inx d
        pchl
fww_e:  in f_cmd
        ora a
        ret

; Вернуть исходный сектор из 7000h (до 3 попыток): записать, прочитать в 7400h, сверить. CF - не вышло.
fw_undo: mvi a,3
        sta fw_try
fu1:    mvi a,0D0h
        out f_cmd
        call f_dly
        lhld fw_len
        shld fw_n
        lxi h,7000h
        call fw_wr
        jc fu2
        ani 7Ch
        jnz fu2
        lxi h,7400h
        call fw_rd
        jc fu2
        ani 1Ch
        jnz fu2
        call fw_c60
        jnz fu2
        xra a
        sta fw_dirty
        ret                     ; CF = 0
fu2:    lda fw_try
        dcr a
        sta fw_try
        jnz fu1
        stc
        ret

t_fdw:  call blank
        xra a
        sta ccol
        sta crow
        lxi h,t_wtitle
        call puts
        mvi a,2
        mvi b,0
        call at
        lxi h,t_wwarn
        call puts
fwk:    ei
        hlt
        call kbd
        lda nk1
        ani 4
        jnz fw_cancel
        lda nk0
        ani 4
        jz fwk
        mvi a,34h
        out f_drv
        mvi a,0D0h
        out f_cmd
        call f_dly
        xra a
        sta fw_dirty
        out f_cmd               ; Restore
        call f_wait
        jc fw_no
        ani 80h
        jz fw_rdy
        call f_rdy              ; индекс мог не успеть: готовность выставляется по нему
        jc fw_no
fw_rdy:
        mvi a,2                 ; на дорожку 2
        out f_dat
        mvi a,10h
        out f_cmd
        call f_wait
        mvi l,6
        jc fw_bad
        ani 10h
        mvi l,6
        jnz fw_bad2
        mvi a,2
        out f_trk
        lxi h,7000h             ; 1. исходный
        call fw_rd
        mvi l,1
        jc fw_bad
        mov h,a
        ani 1Ch
        mvi l,1
        jnz fw_bad2
        lhld fw_n               ; длина 256/512/1024
        shld fw_len
        mov a,h
        ora a
        jz fw_no
        lxi h,7000h             ; 2. инвертированная копия в 7800h, запись
        lxi d,7800h
        push h
        lhld fw_n
        mov b,h
        mov c,l
        pop h
fwi:    mov a,m
        cma
        stax d
        inx h
        inx d
        dcx b
        mov a,b
        ora c
        jnz fwi
        mvi a,1                 ; с этого момента сектор на диске может быть испорчен
        sta fw_dirty
        lxi h,7800h
        call fw_wr
        mvi l,2
        jc fw_bad
        mov h,a
        ani 40h                 ; защита записи
        jnz fw_no
        mov a,h
        ani 7Ch                 ; включая сбой записи (разряд 5)
        mvi l,2
        jnz fw_bad2
        lxi h,7400h             ; 3. прочитать, сверить с 7800h
        call fw_rd
        mvi l,3
        jc fw_bad
        mov h,a
        ani 1Ch                 ; ошибки чтения: CRC, потеря данных, запись не найдена
        mvi l,3
        jnz fw_bad2
        call fw_c68
        mvi l,3
        jnz fw_badr
        lxi h,7000h             ; 4. вернуть исходный
        call fw_wr
        mvi l,4
        jc fw_bad
        mov h,a
        ani 7Ch
        mvi l,4
        jnz fw_bad2
        lxi h,7400h             ; 5. прочитать, сверить с 7000h
        call fw_rd
        mvi l,5
        jc fw_bad
        mov h,a
        ani 1Ch
        mvi l,5
        jnz fw_bad2
        call fw_c60
        mvi l,5
        jnz fw_badr
        xra a
        sta fw_dirty
        mvi a,0D0h
        out f_cmd
        call blank
        mvi a,R_OK
        lxi h,0
        ret
fw_cancel: xra a                ; отмена до начала: результат не менять (строка пустая)
        lxi h,0
        ret
fw_no:  mvi a,0D0h
        out f_cmd
        call blank
        mvi a,R_NO
        lxi h,0
        ret
fw_bad: mvi h,0
fw_bad2: push h
        lda fw_dirty
        ora a
        jz fb2
        call fw_undo            ; вернуть исходный сектор, если записи уже были
        jnc fb2
        pop h
        mvi l,7                 ; сектор остался испорченным
        jmp fb3
fb2:    pop h
fb3:    mvi a,0D0h
        out f_cmd
        call blank
        mvi a,R_BAD
        ret
fw_badr: mvi h,0
        jmp fw_bad2

; 7400h против 7800h (инверсная копия), fw_n байт. Z - равны.
fw_c68: lxi d,7800h
        jmp fw_cc
fw_c60: lxi d,7000h
fw_cc:  push d
        lhld fw_n
        xchg                    ; DE - прочитано
        lhld fw_len             ; HL - должно быть
        mov a,l
        cmp e
        jnz fwc_x
        mov a,h
        cmp d
        jnz fwc_x
        mov b,h
        mov c,l
        pop d
        lxi h,7400h
fwc2:   ldax d
        cmp m
        rnz
        inx h
        inx d
        dcx b
        mov a,b
        ora c
        jnz fwc2
        xra a
        ret
fwc_x:  pop d                   ; длина не та: сектор не сошелся
        mvi a,1
        ora a
        ret
