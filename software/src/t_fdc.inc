; Две проверки ВГ93, привод A (порты 18h-1Ch): t_fdc - сам контроллер, t_fdd - привод с дискетой.
; Контроллер: шаг 1 ниже. Привод: шаги 2-4 (с 16.12.2026 отдельно: контроллер на плате есть всегда, привод и дискета
; бывают не подключены). На плате контроллер ведет ESP, дискета - образ.
;  1. Сброс команды (Force Interrupt D0h) и регистры 19h, 1Ah, 18h: запись и чтение 00, FF, 55, AA.
;     Это без диска и без привода: ловит обрыв шины и залипание.
;  2. Дальше нужен диск (образ в приводе A): Restore (00h) не должен виснуть дольше ~4 с. Не готов или
;     команда не кончилась - "нет" (диска нет), проверка на этом заканчивается без ошибки.
;  3. TR00 (разряд 2 состояния) стоит, регистр дорожки 0; Seek (10h) на дорожку 3: нет ошибки поиска,
;     регистр дорожки 3; Restore обратно.
;  4. Read Sector (80h): дорожка 0, сектор 1, принято 256, 512 или 1024 байт, без CRC, потери данных
;     и "запись не найдена" в конце.
; Сбой: L - причина: 1, 2, 3 - регистры 19h, 1Ah, 18h; 4 - Restore без TR00; 5 - регистр дорожки после
; Restore не 0; 6 - Seek с ошибкой; 7 - регистр дорожки после Seek не 3; 8 - сектор с ошибкой в
; состоянии; 9 - длина сектора странная; H - значение, на котором споткнулись (для 1-3, 5, 7: прочитано).
; Диск не получил ни одного обращения до шага 2 - они все без ввода.

f_cmd   equ 1Bh
f_trk   equ 1Ah
f_sec   equ 19h
f_dat   equ 18h
f_drv   equ 1Ch
f_cnt:  ds 2

t_fdc:  mvi a,34h               ; привод A, сторона 0
        out f_drv
        mvi a,0D0h              ; Force Interrupt: команда сброшена
        out f_cmd
        call f_dly
        mvi a,f_sec
        call f_reg
        mvi l,1
        jc fd_bad2
        mvi a,f_trk
        call f_reg
        mvi l,2
        jc fd_bad2
        mvi a,f_dat
        call f_reg
        mvi l,3
        jc fd_bad2
        mvi a,0D0h              ; контроллер жив: регистры держат значения, команду принимает
        out f_cmd
        mvi a,R_OK
        lxi h,0
        ret

; Привод A с дискетой: Restore, Seek, чтение сектора. Нет привода или дискеты - "нет", не ошибка.
t_fdd:  mvi a,34h               ; привод A, сторона 0
        out f_drv
        mvi a,0D0h
        out f_cmd
        call f_dly
        xra a                   ; Restore
        out f_cmd
        call f_wait
        jc fd_no                ; команда не кончилась: нет привода или диска
        ani 80h
        jz fd_rdy
        call f_rdy              ; индекс мог не успеть: готовность выставляется по нему
        jc fd_no                ; не готов
fd_rdy:
        in f_cmd
        ani 4                   ; TR00
        mvi l,4
        jz fd_bad
        in f_trk
        ora a
        mvi l,5
        mov h,a
        jnz fd_bad2
        mvi a,3                 ; Seek на дорожку 3
        out f_dat
        mvi a,10h
        out f_cmd
        call f_wait
        mvi l,6
        jc fd_bad
        ani 10h
        jnz fd_bad
        in f_trk
        mov h,a
        cpi 3
        mvi l,7
        jnz fd_bad2
        xra a
        out f_cmd
        call f_wait
        mvi l,4
        jc fd_bad
        mvi a,1                 ; сектор 1 дорожки 0
        out f_sec
        lxi h,0
        shld f_cnt
        lxi d,0                 ; DE - принято байт
        mvi a,80h
        out f_cmd
        lxi b,0                 ; тайм-аут на молчание: ~0,7 с (только до первого байта)
fd_r1:  in f_cmd
        rrc
        jnc fd_r3               ; занят снят: готово
        rrc
        jc fd_hot               ; DRQ
        dcx b
        mov a,b
        ora c
        jnz fd_r1
        mvi l,8
        mvi h,0
        mvi a,R_BAD
        ret
; Горячая фаза без счетчиков: байт ДД приходит раз в 32 мкс, обычный цикл со счетом не успевает.
fd_hot: in f_dat
        inx d
fd_hb:  in f_cmd
        rrc
        jnc fd_r3
        rrc
        jnc fd_hb
        jmp fd_hot
fd_r3:  xchg
        shld f_cnt
        in f_cmd                ; состояние заново: rrc его испортил
        mov d,a
fd_rd:  mov a,d
        ani 1Ch
        mvi l,8
        mov h,a
        jnz fd_bad2
        lhld f_cnt
        mov a,h
        cpi 1                   ; 256 = 0100h
        jnz fd_l2
        mov a,l
        ora a
        jz fd_ok
fd_l2:  lhld f_cnt
        mov a,h
        cpi 2                   ; 512 = 0200h
        jnz fd_l3
        mov a,l
        ora a
        jz fd_ok
fd_l3:  lhld f_cnt
        mov a,h
        cpi 4                   ; 1024 = 0400h
        jnz fd_l4
        mov a,l
        ora a
        jz fd_ok
fd_l4:  lhld f_cnt
        mvi a,R_BAD
        mvi l,9
        ret
fd_ok:  mvi a,0D0h
        out f_cmd
        mvi a,R_OK
        lxi h,0
        ret
fd_no:  mvi a,0D0h
        out f_cmd
        mvi a,R_NO
        lxi h,0
        ret
fd_bad: mvi h,0
fd_bad2: mvi a,0D0h
        out f_cmd
        mvi a,R_BAD
        ret

; Пауза после команды (без привода хватит для сброса): ~10 мс.
f_dly:  lxi b,400
fdl:    dcx b
        mov a,b
        ora c
        jnz fdl
        ret

; Ждать конца команды (разряд 0 состояния = 0), до ~4 с. Выход: A - состояние, CF - не дождались.
f_wait: lxi b,0
        mvi d,4
fw1:    in f_cmd
        mov e,a
        rar
        jnc fw2
        dcx b
        mov a,b
        ora c
        jnz fw1
        dcr d
        jnz fw1
        stc
        ret
fw2:    mov a,e
        ora a
        ret

; Регистр A (порт): записать и прочитать 00, FF, 55, AA. CF - сбой; H - прочитано.
f_reg:  sta fr_o+1
        sta fr_i+1
        mvi c,0
        call fr_p
        rc
        mvi c,0FFh
        call fr_p
        rc
        mvi c,55h
        call fr_p
        rc
        mvi c,0AAh
fr_p:   mov a,c
fr_o:   out 1Ah
fr_i:   in 1Ah
        cmp c
        mov h,a
        rz
        stc
        ret

; Ждать готовность (разряд 7 состояния = 0), до ~3 с. CF - не дождались.
f_rdy:  lxi b,0
        mvi d,3
frd1:   in f_cmd
        ora a
        rp
        dcx b
        mov a,b
        ora c
        jnz frd1
        dcr d
        jnz frd1
        stc
        ret
