; Проверка (ручная): двойная буферизация VGA, порт 3Fh (doc/DBUF.md). Бегущие вертикальные полосы
; перерисовываются целиком каждый кадр (около 100 мс: дольше луча). Клавиша 1 включает и выключает режим:
; бордюр зеленый - двойной буфер включен (VGA показывает только готовые кадры, полосы целые), красный -
; выключен (кадр по лучу: на VGA видны разрывы, полоса "ломается"). ВК - чисто (включенный режим без
; разрывов): ОК; АР2 - рвет даже с буфером: сбой. Нет платы (3Fh не 5xh) - "нет".
; Телевизор показывает ОЗУ как есть, разрывы на нем в обоих режимах.
; Сбой: L = 1.

db_on:  ds 1
db_ph:  ds 1
db_sp:  ds 2
db_h:   ds 1                    ; старшие байты начала плоскости при заливке

; Бордюр в режиме 512 (по наблюдениям на коде 1, 2 и 0Ah): одна точка берет запись палитры по младшим двум
; разрядам кода (код & 3), другая - по старшим двум на их месте (код & 0Ch: 0, 4, 8, 12). Сплошной красный -
; код 5 (записи 1 и 4), сплошной зеленый - код 0Ah (записи 2 и 8): эти записи одного цвета.
; Записи 5 и 10 - для VGA платы: там бордюр берется по самому коду (запись 5 или 10), а не по правилу Emu80 выше;
; без них бордюр был белым (17.12.2026, фото с монитора). В Emu80 эти записи не читаются, картинка прежняя.
dbpal:  db 0,07h,38h,0FFh,07h,07h,0FFh,0FFh,38h,0FFh,38h,0FFh,0FFh,0FFh,0FFh,0FFh

t_dbuf: in 3Fh
        ani 0F0h
        cpi 50h
        jnz db_no
        call blank
        xra a
        sta ccol
        sta crow
        lxi h,t_dbtitle
        call puts
        mvi a,2
        mvi b,0
        call at
        lxi h,t_dbhelp
        call puts
dbw:    ei
        hlt
        call kbd
        lda nk1                 ; АР2 до начала: выйти, результат не менять (A = 0 - строка пустая)
        ani 4
        jnz db_cancel
        lda nk0
        ani 4
        jz dbw
        mvi a,1
        sta db_on
        xra a
        sta db_ph
        lxi h,dbpal
        call setpal
        mvi a,1                 ; режим: VGA показывает готовые кадры
        out 3Fh
dbl:    ei                      ; опрос клавиш - только в обратном ходе: порт B на ввод обнуляет бордюр и режим,
        hlt                     ; в случайный момент кадра это линия на экране
        call kbd
        lda db_on               ; бордюр: зеленый или красный. Коды 0Ah и 5 - из-за режима 512:
                                ; красный 5, зеленый 0Ah (см. dbpal)
        ora a
        mvi a,5
        jz dbc
        mvi a,0Ah
dbc:    sta bdr                 ; kbd держит этот бордюр, а не обнуляет
        ori VMODE
        out VV_B
        lda nk0
        ani 4                   ; ВК - чисто, но только при включенном режиме
        jz db_k1
        lda db_on
        ora a
        jnz db_ok
db_k1:
        lda nk1
        ani 4                   ; АР2 - рвет
        jnz db_bad
        lda nk2
        ani 2                   ; клавиша 1
        jz dbf
        lda db_on
        xri 1
        sta db_on
        mvi a,1
        jnz dbn                 ; включили: войти в режим
        xra a                   ; выключили
dbn:    out 3Fh
dbf:    lda db_on
        ora a
        jz dbd
        lxi b,0                 ; ждать, пока плата снимет прошлый кадр (бит 1), не вечно
dbq:    in 3Fh
        ani 2
        jz dbd
        dcx b
        mov a,b
        ora c
        jnz dbq
dbd:    call db_draw
        lda db_on
        ora a
        jz dbl
        mvi a,3                 ; кадр готов
        out 3Fh
        jmp dbl
db_ok:  call db_off
        mvi a,R_OK
        lxi h,0
        ret
db_bad: call db_off
        mvi a,R_BAD
        lxi h,1
        ret
db_cancel: xra a
        lxi h,0
        ret
db_no:  mvi a,R_NO
        lxi h,0
        ret
db_off: xra a
        sta bdr
        out 3Fh
        mvi a,VMODE
        out VV_B
        call blank
        ret

; Кадр: вертикальные полосы шириной 4 колонки, сдвиг на колонку за кадр, во все четыре плоскости.
db_draw: lxi h,0
        dad sp
        shld db_sp
        di
        lda db_ph
        inr a
        sta db_ph
        mvi a,80h
        sta db_h
dbp:    xra a
        mov e,a                 ; E - колонка 0..31
dbc1:   lda db_ph
        add e
        ani 4
        mvi a,0
        jz dbv
        mvi a,0FFh
dbv:    mov d,a                 ; значение полосы
        mov a,e                 ; SP = (плоскость + колонка + 1) * 256: заливка идет вниз
        mov b,a
        lda db_h
        add b
        inr a
        mov h,a
        mvi l,0
        sphl
        mov h,d
        mov l,d
        mvi c,16
dbs:    push h
        push h
        push h
        push h
        push h
        push h
        push h
        push h
        dcr c
        jnz dbs
        inr e
        mov a,e
        cpi 32
        jnz dbc1
        lda db_h
        adi 20h
        sta db_h
        jnz dbp
        lhld db_sp
        sphl
        ei
        ret
