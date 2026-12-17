; Проверка (ручная): звук. Источники смесителя по очереди: AY A, B, C, ВИ53 (канал 0), бипер PC0 (порт C
; ВВ55), PCM левый и правый (тон из ESP, кадр TONE 17h). На экране - какой источник играет; ВК -
; слышно, АР2 - не слышно, ПС - сыграть еще раз. Ответ "не слышно" - сбой с номером источника
; (H = номер 0..8, L = 1). Каждый источник выключается перед следующим.
; В "все" не входит (флаг 1 в таблице): ждет человека.
;
; Запись источника - 8 байт: имя, начать, тик (каждый кадр), остановить.

SN_N    equ 9
sn_i:   ds 1
sn_e:   ds 2
sn_sv:  ds 8                    ; громкости смесителя 3Dh до проверки

; Запомнить громкости всех восьми источников и поставить 15: убранный в морде или SETUP уровень
; дал бы ложное "не слышно".
sn_save: lxi h,sn_sv
        mvi c,0
ss1:    mov a,c
        add a
        add a
        add a
        add a
        ori 80h                 ; только выбрать источник
        out 3Dh
        in 3Dh
        ani 0Fh
        mov m,a
        inx h
        mov a,c
        add a
        add a
        add a
        add a
        ori 0Fh
        out 3Dh
        inr c
        mov a,c
        cpi 8
        jnz ss1
        ret

sn_rest: lxi h,sn_sv
        mvi c,0
sr1:    mov a,c
        add a
        add a
        add a
        add a
        ora m
        out 3Dh
        inx h
        inr c
        mov a,c
        cpi 8
        jnz sr1
        ret

t_snd:  call sn_save
        xra a
        sta sn_i
sn1:    call blank
        xra a
        sta crow
        sta ccol
        lxi h,t_sndh
        call puts
        lda sn_i
        mov l,a
        mvi h,0
        dad h
        dad h
        dad h
        lxi d,sn_tab
        dad d
        shld sn_e
        mvi a,2
        sta crow
        xra a
        sta ccol
        lhld sn_e
        mov e,m
        inx h
        mov d,m
        xchg
        call puts               ; имя
        mvi a,5
        sta crow
        xra a
        sta ccol
        lxi h,t_sndk
        call puts
        call sn_go
sn3:    ei
        hlt
        call kbd
        call sn_tick
        lda nk0
        ani 4                   ; ВК - слышно
        jnz sn_yes
        lda nk1
        ani 4                   ; АР2 - не слышно
        jnz sn_no
        lda nk0
        ani 2                   ; ПС - еще раз
        jz sn3
        call sn_stop
        call sn_go
        jmp sn3
sn_yes: call sn_stop
        lda sn_i
        inr a
        sta sn_i
        cpi SN_N
        jnz sn1
        call sn_rest
        call blank
        mvi a,R_OK
        lxi h,0
        ret
sn_no:  call sn_stop
        call sn_rest
        call blank
        lda sn_i
        mov h,a
        mvi l,1
        mvi a,R_BAD
        ret

; Вызвать подпрограмму записи sn_e со смещением +2 (начать), +4 (тик), +6 (остановить).
sn_go:  lhld sn_e
        inx h
        inx h
        jmp sn_call
sn_tick: lhld sn_e
        inx h
        inx h
        inx h
        inx h
        jmp sn_call
sn_stop: lhld sn_e
        mvi a,6
        add l
        mov l,a
        jnc sn_call
        inr h
sn_call: mov e,m
        inx h
        mov d,m
        xchg
        pchl
sn_nop: ret

; AY: все три громкости 0Fh, период 80h (около 850 Гц), регистр 7 - какой канал включить (бит 0 - A).
ay_w:   out 15h
        mov a,b
        out 14h
        ret
sn_ay:  mov c,a                 ; A - значение регистра 7
        mvi b,80h
        xra a
        call ay_w               ; R0 = 80h
        mvi b,0
        mvi a,1
        call ay_w
        mvi b,80h
        mvi a,2
        call ay_w
        mvi b,0
        mvi a,3
        call ay_w
        mvi b,80h
        mvi a,4
        call ay_w
        mvi b,0
        mvi a,5
        call ay_w
        mvi b,0Fh
        mvi a,8
        call ay_w
        mvi a,9
        call ay_w
        mvi a,10
        call ay_w
        mov b,c
        mvi a,7
        jmp ay_w
sn_aya: mvi a,0FEh
        jmp sn_ay
sn_ayb: mvi a,0FDh
        jmp sn_ay
sn_ayc: mvi a,0FBh
        jmp sn_ay
sn_ayx: mvi b,0FFh              ; AY тихо
        mvi a,7
        call ay_w
        mvi b,0
        mvi a,8
        call ay_w
        mvi a,9
        call ay_w
        mvi a,10
        jmp ay_w

; ВИ53, счетчик 0: режим 3, делитель 1500 (1 кГц).
sn_pit: mvi a,36h
        out 08h
        mvi a,0DCh
        out 0Bh
        mvi a,5
        out 0Bh
        ret
sn_pitx: mvi a,30h              ; режим 0: выход в ноль, потом счет кончится - выход в единицу, тихо
        out 08h
        mvi a,1
        out 0Bh
        xra a
        out 0Bh
        ret

; Бипер PC0: за кадр меняется 36 раз, пауза ~0,5 мс (3 кГц от такта кадра 50 Гц на слух - тональный треск).
sn_pc:  ret
sn_pct: mvi b,36
spc1:   mvi a,1
        out 01h
        mvi c,20
spc2:   dcr c
        jnz spc2
        xra a
        out 01h
        mvi c,20
spc3:   dcr c
        jnz spc3
        dcr b
        jnz spc1
        ret
sn_pcx: xra a
        out 01h
        ret

; PCM: маленький WAV (11025 Гц, 8 бит, стерео, 2700 отсчетов, прямоугольник около 500 Гц в одном канале) строится в ОЗУ
; за образом программы и уходит в ячейку 5 длинными командами 0Ah, 02h, 03h (как у игры, fw/pcm_play.h), потом
; играет. Так проверяются почта 3Ch, зеркало ОЗУ, декодер WAV, кольцо и смеситель. Громкость PCM в смесителе (3Dh,
; источники 5 и 6) на время ставится в 15. sn_ch: 0 - левый канал, 1 - правый.
SN_FR   equ 2700
sn_ch:  ds 1
sn_buf: ds 2
sn_v5:  ds 1
sn_v6:  ds 1
sn_bl:  db 0Ah,5,44h,15h,0     ; завести ячейку 5, 5444 байта
sn_ba:  db 02h,5,0,0,44h,15h   ; дописать: адрес (патч), 5444 байта
sn_bp:  db 03h,5,0             ; играть ячейку 5 один раз
sn_bf:  db 05h,5               ; освободить ячейку 5
sn_hd:  db 'R','I','F','F',3Ch,15h,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0
        db 11h,2Bh,0,0,22h,56h,0,0,2,0,8,0,'d','a','t','a',18h,15h,0,0

sn_pl:  xra a
        jmp sn_pcm
sn_pr:  mvi a,1
sn_pcm: sta sn_ch
        in 3Ch                  ; проигрыватель есть?
        ani 0C8h
        cpi 8
        rnz
        lxi h,imgend            ; буфер - со страницы за образом
        inr h
        mvi l,0
        shld sn_buf
        xchg
        lxi h,sn_hd             ; заголовок WAV
        mvi b,44
snq1:    mov a,m
        stax d
        inx h
        inx d
        dcr b
        jnz snq1
        lxi h,SN_FR             ; отсчеты: счетчик HL, B - счет до смены, C - уровень
        mvi b,11
        mvi c,28
snq2:    push h
        lda sn_ch
        ora a
        mov a,c
        jz snq3
        mvi a,128               ; правый канал: левый тихий, правый - тон
        stax d
        inx d
        mov a,c
        stax d
        inx d
        jmp snq4
snq3:    stax d                  ; левый канал: тон, правый тихий
        inx d
        mvi a,128
        stax d
        inx d
snq4:    pop h
        dcr b
        jnz snq5
        mvi b,11
        mov a,c
        cpi 28
        mvi c,228
        jz snq5
        mvi c,28
snq5:    dcx h
        mov a,h
        ora l
        jnz snq2
        lhld sn_buf             ; адрес данных в блок 02h
        shld sn_ba+2
        in 3Dh                  ; громкость PCM: запомнить и поставить 15
        mvi a,0D0h              ; только выбрать источник 5 (разряд 7, источник в 6..4)
        out 3Dh
        in 3Dh
        ani 0Fh
        sta sn_v5
        mvi a,0E0h              ; источник 6
        out 3Dh
        in 3Dh
        ani 0Fh
        sta sn_v6
        mvi a,5Fh
        out 3Dh
        mvi a,6Fh
        out 3Dh
        lxi h,sn_bf             ; освободить прежнюю (стоп), потом заново
        mvi c,7
        call pc_do
        lxi h,sn_bl
        mvi c,1
        call pc_do
        rc
        lxi h,sn_ba
        mvi c,3
        call pc_do
        rc
        lxi h,sn_bp
        mvi c,5
        jmp pc_do
sn_pcmx: in 3Ch
        ani 0C8h
        cpi 8
        rnz
        lxi h,sn_bf
        mvi c,7
        call pc_do
        lda sn_v5               ; громкость обратно
        ori 50h
        out 3Dh
        lda sn_v6
        ori 60h
        out 3Dh
        ret

sn_pit1: mvi a,76h             ; ВИ53 счетчик 1, режим 3, делитель 1000 (1,5 кГц)
        out 08h
        mvi a,0E8h
        out 0Ah
        mvi a,3
        out 0Ah
        ret
sn_pit1x: mvi a,70h
        out 08h
        mvi a,1
        out 0Ah
        xra a
        out 0Ah
        ret
sn_pit2: mvi a,0B6h            ; ВИ53 счетчик 2, режим 3, делитель 750 (2 кГц)
        out 08h
        mvi a,0EEh
        out 09h
        mvi a,2
        out 09h
        ret
sn_pit2x: mvi a,0B0h
        out 08h
        mvi a,1
        out 09h
        xra a
        out 09h
        ret

sn_tab: dw n_sn0, sn_aya, sn_nop, sn_ayx
        dw n_sn1, sn_ayb, sn_nop, sn_ayx
        dw n_sn2, sn_ayc, sn_nop, sn_ayx
        dw n_sn3, sn_pit, sn_nop, sn_pitx
        dw n_sn4, sn_pc, sn_pct, sn_pcx
        dw n_sn5, sn_pl, sn_nop, sn_pcmx
        dw n_sn6, sn_pr, sn_nop, sn_pcmx
        dw n_sn7, sn_pit1, sn_nop, sn_pit1x
        dw n_sn8, sn_pit2, sn_nop, sn_pit2x
