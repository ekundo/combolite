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
; Restore не 0; 6 - Seek с ошибкой (H - дорожка); 7 - регистр дорожки после Seek не тот (H - что в нем);
; 8 - сектор с ошибкой в состоянии; 9 - длина сектора странная; 0Ah - индекса нет; 0Bh - период оборота
; не 200 мс (H - кадров за пять оборотов, надо 48..52); 0Ch - Read Address с ошибкой (H - состояние);
; 0Dh - в поле ID другой номер дорожки (H - найденный). H для 1-3, 5: прочитано.
;  5. Пять оборотов по индексу (Force Interrupt, разряд 1), время по кадрам: 300 об/мин.
;  6. Обход дорожек 0, 39, 79 нижней стороны и 79, 39, 0 верхней: Seek, Read Address (дорожка в поле ID),
;     чтение сектора 1. Список fd_list.
; Диск не получил ни одного обращения до шага 2 - они все без ввода.

f_cmd   equ 1Bh
f_trk   equ 1Ah
f_sec   equ 19h
f_dat   equ 18h
f_drv   equ 1Ch
f_cnt:  ds 2
fd_p:   ds 2                    ; указатель по списку fd_list
fd_t:   ds 1                    ; дорожка текущего шага
fd_fr:  ds 2                    ; счетчик кадров (его ведет fd_isr)
fd_t0:  ds 1
fd_old: ds 2
fd_id:  ds 8                    ; поле ID: дорожка, сторона, сектор, длина, CRC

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
        call fd_rot             ; обороты по индексу
        jc fd_bad2
        lxi h,fd_list           ; обход: сторона и дорожка, на каждой Seek, Read Address, чтение сектора 1
        shld fd_p
fs_n:   lhld fd_p
        mov a,m
        cpi 0FFh
        jz fd_ok
        inx h
        mov c,a                 ; сторона 0/1
        mov a,m
        inx h
        shld fd_p
        sta fd_t
        mov a,c
        ora a
        mvi a,34h               ; привод A, сторона 0
        jz fs_s
        mvi a,30h               ; сторона 1
fs_s:   out f_drv
        lda fd_t
        out f_dat
        mvi a,10h               ; Seek
        out f_cmd
        call f_wait
        mvi l,6
        jc fs_e
        ani 10h
        jnz fs_e
        in f_trk
        mov b,a
        lda fd_t
        cmp b
        mvi l,7
        mov h,b
        jnz fd_bad2             ; регистр дорожки не тот: H - что в нем
        call fd_ra              ; Read Address: шесть байт поля ID
        jc fd_bad2
        lda fd_id
        mov b,a
        lda fd_t
        cmp b
        mvi l,0Dh
        mov h,b
        jnz fd_bad2             ; в поле ID другой номер дорожки: H - найденный
        call fd_rs              ; чтение сектора 1
        jc fd_bad2
        jmp fs_n
fs_e:   lda fd_t                ; сбой на дорожке fd_t: H - она
        mov h,a
        jmp fd_bad2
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

; Сторона (0/1) и дорожка: 79 и 0 - края, 39 - середина. Сначала нижняя сторона по возрастанию, затем верхняя обратно:
; между соседними шаги длинные, голова ходит по всему диску.
fd_list: db 0,0, 0,39, 0,79, 1,79, 1,39, 1,0, 0FFh

; ЦИКЛЫ ПЕРЕДАЧИ ДОЛЖНЫ БЫТЬ <= ~60 ТАКТОВ НА БАЙТ: байт ДД приходит раз в 32 мкс, а 8080 на "Векторе" тянет около 2 МГц.
; Цикл с JMP и MOV M,A (70 тактов) теряет каждый пятый байт ("потеря данных"). Здесь так, как в МикроДОС: адрес цикла
; в HL, возврат из цикла через RNC на адрес, положенный в стек, переход назад через PCHL (5 тактов вместо 10).
fd_gap: mvi a,20                ; ~150 мкс: ВГ93 успевает выставить занят
fdg1:   dcr a
        jnz fdg1
        ret

; Read Address (C0h): 6 байт в fd_id. CF - сбой: L=0Ch, H - состояние (0 - не дождались).
fd_ra:  lxi d,fd_id
        lxi h,fda3
        push h
        mvi a,0C0h
        out f_cmd
        lxi h,fda1
        call fd_gap
fda1:   in f_cmd                ; 60 тактов на байт
        rrc
        rnc                     ; занят снят: выход на fda3
        rrc
        jnc fda1
        in f_dat
        stax d
        inx d
        pchl
fda3:   in f_cmd
        ani 1Ch                 ; потеря данных, CRC, запись не найдена
        mov h,a
        jnz fda5
        xra a
        ret
fda5:   mvi l,0Ch
        stc
        ret

; Чтение сектора 1 текущей дорожки, байты только считаются (53 такта на байт).
; CF - сбой: L=8 - состояние с ошибкой (H - оно), L=9 - длина странная (H - число байт, старший разряд).
fd_rs:  mvi a,1
        out f_sec
        lxi d,0                 ; DE - принято байт
        lxi h,fdr3
        push h
        mvi a,80h
        out f_cmd
        lxi h,fdr1
        call fd_gap
fdr1:   in f_cmd
        rrc
        rnc                     ; занят снят: выход на fdr3
        rrc
        jnc fdr1
        in f_dat
        inx d
        pchl
fdr3:   in f_cmd
        ani 1Ch
        mvi l,8
        mov h,a
        jnz fdrx
        mov a,e
        ora a
        jnz fdr_len
        mov a,d
        cpi 1                   ; 256
        jz fdr_ok
        cpi 2                   ; 512
        jz fdr_ok
        cpi 4                   ; 1024
        jz fdr_ok
fdr_len: mvi l,9
        mov h,d
fdrx:   stc
        ret
fdr_ok: xra a
        ret

; Обороты: пять оборотов подряд по индексному импульсу, время считается кадрами (50 Гц, их считает fd_isr).
; 300 об/мин = 200 мс/оборот = 50 кадров за пять. Допуск 48..52 (кадры квантуют по 2%).
; CF - сбой: L=0Ah - индекса нет (или залип), L=0Bh - период не тот (H - кадров за пять оборотов).
fd_rot: lhld 39h
        shld fd_old
        lxi h,fd_isr
        shld 39h
        lxi h,0
        shld fd_fr
        mvi a,0D0h              ; Force Interrupt: в состоянии разряд 1 - индекс
        out f_cmd
        call f_dly
        ei
        call fd_edge
        jc fro_x
        lda fd_fr
        sta fd_t0
        mvi e,5
fro_l:  call fd_edge
        jc fro_x
        dcr e
        jnz fro_l
        di
        lda fd_t0
        mov b,a
        lda fd_fr
        sub b
        mov h,a
        cpi 48
        jc fro_b
        cpi 53
        jnc fro_b
        call fro_r
        xra a
        ret
fro_b:  mvi l,0Bh
        jmp fro_e
fro_x:  di
        mvi l,0Ah
        mvi h,0
fro_e:  call fro_r
        stc
        ret
fro_r:  push h                  ; вернуть обработчик кадра, как был
        lhld fd_old
        shld 39h
        pop h
        ret

; Дождаться одного индексного импульса: спад, затем фронт. CF - не дождались (~0,7 с на каждое ожидание).
fd_edge: lxi b,0
fde1:    in f_cmd
        ani 2
        jz fde2
        dcx b
        mov a,b
        ora c
        jnz fde1
        stc
        ret
fde2:    lxi b,0
fde3:    in f_cmd
        ani 2
        jnz fde4
        dcx b
        mov a,b
        ora c
        jnz fde3
        stc
        ret
fde4:    xra a
        ret

fd_isr: push h
        lhld fd_fr
        inx h
        shld fd_fr
        pop h
        ei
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
