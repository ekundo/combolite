; Проверка: НЖМД (IDE, порты 50h-58h). На плате команды исполняет ESP по образу на SD-карте.
;  1. 57h: FFh или 00h - привода нет (порты молчат), "нет".
;  2. Привод 0 (56h = E0h), ждать BSY=0, DRDY (разряд 6).
;  3. IDENTIFY DEVICE (ECh): DRQ, 256 слов; слово 0 без разряда 15 (ATA), емкость не 0 (слова 60-61 или геометрия 1, 3, 6).
;  4. READ SECTOR (20h) секторы LBA 0, 1, 0, 1: у каждого в конце нет DRQ и ERR; повторные чтения
;     дают те же данные (ловит гонку владения буфером: был дефект - отдавалась копия
;     следующего сектора).
; Сбой: L - причина: 1 - BSY не снимается, 2 - команда без DRQ (IDENTIFY или READ), 3 - IDENTIFY:
; не ATA или емкость 0, 5 - повторное чтение не совпало, 6 - в конце команды DRQ или ERR;
; H - номер сектора (для READ).
; Буферы: 7000h (IDENTIFY и сектор A), 7200h (сектор B), 7400h (повтор A), 7600h (повтор B).
; Выше образа (он кончается около 6900h, imgend): ниже 7000h буферы затирали переменные и таблицу результатов.

HBUF    equ 7000h
h_lba:  ds 1

t_hdd:  in 57h
        cpi 0FFh
        jz hd_no
        ora a
        jz hd_no
        ani 0C0h                ; ни BSY, ни DRDY: образа нет (ESP отдает 30h)
        jz hd_no
        mvi a,0E0h
        out 56h
        call h_wait
        mvi l,1
        jc hd_bad
        ani 40h
        mvi l,1
        jz hd_bad
        mvi a,0ECh              ; IDENTIFY
        out 57h
        lxi d,HBUF
        call h_rd
        mov a,l
        ora a
        jz hd_i1
        mvi h,0                 ; L - причина из h_rd
        mvi a,R_BAD
        ret
hd_i1:  lda HBUF+1
        ani 80h                 ; слово 0, разряд 15 - старший байт
        mvi l,3
        mvi h,0
        jnz hd_bad
        lhld HBUF+120           ; слова 60-61 (LBA секторов): есть - емкость известна
        xchg
        lhld HBUF+122
        mov a,h
        ora l
        ora d
        ora e
        jnz hd_cap
        lhld HBUF+2             ; нет: геометрия CHS, слова 1, 3, 6 не нули
        mov a,h
        ora l
        jz hd_nocap
        lhld HBUF+6
        mov a,h
        ora l
        jz hd_nocap
        lhld HBUF+12
        mov a,h
        ora l
        jnz hd_cap
hd_nocap:
        mvi l,3
        mvi h,0
        jmp hd_bad
hd_cap:
        xra a                   ; секторы 0,1,0,1
        sta h_lba
        lxi d,HBUF
        call h_sec
        rc
        lxi d,HBUF+200h
        call h_sec
        rc
        lxi d,HBUF+400h
        call h_sec
        rc
        lxi d,HBUF+600h
        call h_sec
        rc
        lxi h,HBUF              ; 0 против 0
        lxi d,HBUF+400h
        call h_cmp
        mvi h,0
        jc hd_c5
        lxi h,HBUF+200h         ; 1 против 1
        lxi d,HBUF+600h
        call h_cmp
        mvi h,1
        jc hd_c5
        mvi a,R_OK
        lxi h,0
        ret
hd_c5:  mvi l,5
        jmp hd_bad2
hd_no:  mvi a,R_NO
        lxi h,0
        ret
hd_bad: mvi h,0
hd_bad2: mvi a,R_BAD
        ret

; Прочитать сектор h_lba в DE, потом h_lba = 1 - h_lba. CF - сбой (A, HL готовы).
h_sec:  push d
        mvi a,1
        out 52h
        lda h_lba
        out 53h
        xra a
        out 54h
        out 55h
        mvi a,0E0h
        out 56h
        mvi a,20h
        out 57h
        pop d
        call h_rd
        mov a,l
        ora a
        jnz hs_bad
        lda h_lba
        xri 1
        sta h_lba
        xra a
        ret
hs_bad: lda h_lba
        mov h,a
        mvi a,R_BAD
        stc
        ret

; Ответ команды: BSY снять, DRQ, 256 слов в DE, в конце ни DRQ, ни ERR. Выход: L - 0 или причина
; (1 - BSY, 2 - нет DRQ, 6 - в конце DRQ или ERR; 4 - то же, что 2, для READ), HL - целиком.
h_rd:   push d
        call h_wait
        pop d
        mvi l,1
        rc
        ani 8                   ; DRQ
        mvi l,2
        rz
        mvi b,0                 ; 256 слов: младший байт с 50h, старший с 58h
hr1:    in 50h
        stax d
        inx d
        in 58h
        stax d
        inx d
        dcr b
        jnz hr1
        call h_wait
        mvi l,1
        rc
        ani 9                   ; DRQ или ERR
        mvi l,6
        rnz
        mvi l,0
        ret

; Ждать BSY = 0 (разряд 7), до ~4 с. Выход: A - состояние, CF - не дождались.
h_wait: lxi b,0
        mvi d,4
hw1:    in 57h
        mov e,a
        ora a
        jp hw2
        dcx b
        mov a,b
        ora c
        jnz hw1
        dcr d
        jnz hw1
        stc
        ret
hw2:    mov a,e
        ora a
        ret

; 512 байт HL и DE равны? CF - различаются.
h_cmp:  lxi b,512
hc1:    ldax d
        cmp m
        jnz hc2
        inx h
        inx d
        dcx b
        mov a,b
        ora c
        jnz hc1
        xra a
        ret
hc2:    stc
        ret
