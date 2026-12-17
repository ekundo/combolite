; TXTDEMO.COM — показ текстового режима 80x25 платы ComboLite rev5
; (doc/TEXT.md): рамки псевдографикой (одинарные, двойные и их стыки), все
; 16 x 8 сочетаний цвета знака и фона, кириллица CP866, мигание, курсор.
;
; Режим включает сама, без TEXT.COM. Экран — свой, 4000 байт за программой
; (основное ОЗУ, в зеркало платы попадает). Любая клавиша — выход: режим
; выключен, рамка чёрная. Если загружен TEXT, он вернёт свой экран сам: при
; следующей сверке (ПКК ждёт команду) увидит, что режим выключен, и поставит
; свои регистры.
;
; Запись палитры «Вектора» выключает режим (doc/TEXT.md), а T-72 после
; каждого тёплого старта 256 кадров (5 с) пишет палитру из прерывания. Сразу
; после загрузки или из SUB режим погас бы, поэтому перед включением palok
; дописывает палитру ОС за один кадр.
;
; Сборка: npm run txtdemo (asm80, процессор I8080) -> sw/TXTDEMO.COM.

BDOS    equ 5
TXS     equ 3Dh                 ; номер регистра / состояние
TXD     equ 3Eh                 ; значение регистра
CURR    equ 23                  ; курсор — за приглашением в строке 23
CURC    equ 44

        .org 100h

start:  in TXS
        ani 0FEh
        cpi 0A0h
        lxi h,m_nomod
        jnz puts
        lxi h,m_look            ; на телевизор (или в консоль TEXT)
        call puts
        mvi c,12                ; номер версии — ради TEXT: он выставит свой
        call BDOS               ; курсор сейчас, а не поверх нашего, когда
                                ; мы спросим клавиатуру
        lxi h,buf               ; весь экран — до включения: зеркало знает
        lxi b,2000              ; только записанное
f0:     mvi m,' '
        inx h
        mvi m,17h
        inx h
        dcx b
        mov a,b
        ora c
        jnz f0
        lxi h,script
        call run
        call grid
        lxi h,buf               ; регистры 1-6, потом режим
        mvi b,1
        mov a,l
        call wreg
        inr b
        mov a,h
        call wreg
        inr b
        xra a
        call wreg               ; 3: верхняя строка
        inr b
        mvi a,CURC
        call wreg               ; 4, 5: курсор
        inr b
        mvi a,CURR
        call wreg
        inr b
        mvi a,1
        call wreg               ; 6: рамка синяя
        call palok
        mvi b,0
        mvi a,7
        call wreg               ; 0: текст, курсор, мигание
key:    mvi c,6                 ; клавиша без эха
        mvi e,0FFh
        call BDOS
        ora a
        jz key
        mvi b,6
        xra a
        call wreg               ; рамка чёрная
        mvi b,0
        ; на wreg: режим выключен, выход в ОС

; Регистр B <- A.
wreg:   push psw
        mov a,b
        out TXS
        pop psw
        out TXD
        ret

; Если прерывание T-72 ещё пишет палитру (вектор 0039h — на загрузке палитры,
; L_F600 в сборках ImproverX), её счётчик кадров — в 1: следующее прерывание
; запишет палитру последний раз и само уйдёт на L_F630. Ждём его. Чужую ОС
; не трогаем: узнаём T-72 по коду, как TEXT.COM.
palok:  lhld 39h
        lxi d,p_pal
        mvi b,12
pk1:    ldax d
        cmp m
        rnz
        inx d
        inx h
        dcr b
        jnz pk1
        lxi d,32-12             ; L_F600+32: LXI H,счётчик; DCR M
        dad d
        mov a,m
        cpi 21h
        rnz
        inx h
        mov e,m
        inx h
        mov d,m
        inx h
        mov a,m
        cpi 35h
        rnz
        mvi a,1
        stax d
        ei
        hlt
        ret

p_pal:  db 0F5h,0D5h,0E5h,2Ah,0BFh,0FFh,11h,0Fh,10h,7Bh,0D3h,02h

; Строка с HL до нуля — через BDOS 2.
puts:   mov a,m
        inx h
        ora a
        rz
        push h
        mov e,a
        mvi c,2
        call BDOS
        pop h
        jmp puts

; HL — адрес знакоместа строки D, столбца E. DE сохраняются.
at:     push d
        mov l,d
        mvi h,0
        dad h
        dad h
        dad h
        dad h
        dad h
        mov d,h
        mov e,l
        dad h
        dad h
        dad d                   ; 160 x строка
        pop d
        push d
        mvi d,0
        dad d
        dad d
        lxi d,buf
        dad d
        pop d
        ret

; Знак A цветом attr — в cur, cur — дальше. Регистры сохраняются.
putch:  push h
        push d
        lhld cur
        mov m,a
        inx h
        mov d,a
        lda attr
        mov m,a
        mov a,d
        inx h
        shld cur
        pop d
        pop h
        ret

; Сценарий с HL: 1 стр кол — куда; 2 цвет; 3 знаки... 0 — строка; 4 знак
; число — повтор; 5 стр1 кол1 стр2 кол2, адрес вида — рамка с пустым
; нутром; 0 — конец.
run:    mov a,m
        inx h
        ora a
        rz
        dcr a
        jz r_at
        dcr a
        jz r_attr
        dcr a
        jz r_txt
        dcr a
        jz r_rep
r_box:  mov d,m
        inx h
        mov e,m
        inx h
        mov a,m
        inx h
        sub d
        dcr a
        sta b_h                 ; строк внутри
        mov a,m
        inx h
        sub e
        dcr a
        sta b_w                 ; знаков внутри
        mov c,m
        inx h
        mov b,m
        inx h
        push h
        mov h,b
        mov l,c
        shld b_st
        call at
        shld cur
        lhld b_st
        call bline              ; верх
bx1:    lxi h,b_h
        dcr m
        jm bx2
        inr d
        call at
        shld cur
        lhld b_st
        inx h
        inx h
        inx h
        call bline              ; бока и нутро
        jmp bx1
bx2:    inr d
        call at
        shld cur
        lhld b_st
        lxi b,6
        dad b
        call bline              ; низ
        pop h
        jmp run

; Строка рамки по HL: левый знак, средний b_w раз, правый.
bline:  mov a,m
        inx h
        call putch
        lda b_w
        mov b,a
        mov a,m
        inx h
bl1:    call putch
        dcr b
        jnz bl1
        mov a,m
        jmp putch

r_at:   mov d,m
        inx h
        mov e,m
        inx h
        push h
        call at
        shld cur
        pop h
        jmp run
r_attr: mov a,m
        inx h
        sta attr
        jmp run
r_txt:  mov a,m
        inx h
        ora a
        jz run
        call putch
        jmp r_txt
r_rep:  mov a,m
        inx h
        mov b,m
        inx h
rp1:    call putch
        dcr b
        jnz rp1
        jmp run

; 8 строк — фон 0..7, в строке 16 знакомест — цвет знака 0..F его цифрой.
grid:   mvi d,4
        mvi c,0
gr1:    mvi e,3
        call at
        shld cur
        mvi a,1Fh
        sta attr
        mov a,c
        adi '0'
        call putch
        mvi a,':'
        call putch
        mvi a,' '
        call putch
        mvi b,0
gr2:    mov a,c
        rlc
        rlc
        rlc
        rlc
        ora b
        sta attr
        mvi a,' '
        call putch
        mov a,b
        cpi 10
        jc gr3
        adi 7
gr3:    adi '0'
        call putch
        inr b
        mov a,b
        cpi 16
        jnz gr2
        inr d
        inr c
        mov a,c
        cpi 8
        jnz gr1
        ret

; Виды рамок: верх (угол, линия, угол), бок, пусто, бок, низ.
sty_d:  db 0C9h,0CDh,0BBh,0BAh,20h,0BAh,0C8h,0CDh,0BCh
sty_s:  db 0DAh,0C4h,0BFh,0B3h,20h,0B3h,0C0h,0C4h,0D9h

script: db 1,0,0, 2,30h, 4,20h,80
        db 1,0,20, 3
        db "ComboLite rev5: text mode 80x25 on VGA",0
        ; цвета
        db 2,1Fh, 5,2,1,13,38
        dw sty_d
        db 1,2,4, 3," 16 x 8 colors ",0
        db 1,3,3, 3,"fg  0 1 2 3 4 5 6 7 8 9 A B C D E F",0
        db 1,12,3, 3,"rows: background 0..7",0
        ; кириллица
        db 2,1Eh, 5,2,41,13,78
        dw sty_s
        db 1,2,44, 3
        db 20h,90h,0E3h,0E1h,0E1h,0AAh,0A8h,0A9h,20h,0          ; " Русский "
        db 1,3,43, 3
        db 8Ah,0A8h,0E0h,0A8h,0ABh,0ABh,0A8h,0E6h,0A0h,20h,0A2h,20h,43h,50h,38h,36h
        db 36h,3Ah,0                                            ; Кириллица в CP866:
        db 1,4,43, 2,1Fh, 3
        db 80h,81h,82h,83h,84h,85h,86h,87h,88h,89h,8Ah,8Bh,8Ch,8Dh,8Eh,8Fh
        db 90h,91h,92h,93h,94h,95h,96h,97h,98h,99h,9Ah,9Bh,9Ch,9Dh,9Eh,9Fh,0
        db 1,5,43, 3
        db 0A0h,0A1h,0A2h,0A3h,0A4h,0A5h,0A6h,0A7h,0A8h,0A9h,0AAh,0ABh,0ACh,0ADh,0AEh,0AFh
        db 0E0h,0E1h,0E2h,0E3h,0E4h,0E5h,0E6h,0E7h,0E8h,0E9h,0EAh,0EBh,0ECh,0EDh,0EEh,0EFh,0
        db 1,6,43, 3
        db 0F0h,0F1h,20h,0F2h,0F3h,20h,0F4h,0F5h,20h,0F6h,0F7h,20h,0F8h,0F9h,0FAh,0FBh
        db 0FCh,0FDh,0FEh,0                                     ; Ёё Єє Її Ўў °∙·√№¤■
        db 2,1Eh, 1,7,41, 3,0C3h,0, 4,0C4h,36, 3,0B4h,0         ; стык одинарных
        db 1,8,43, 2,1Bh, 3
        db 91h,0EAh,0A5h,0E8h,0ECh,20h,0A6h,0A5h,20h,0A5h,0E9h,0F1h,20h,0EDh,0E2h,0A8h
        db 0E5h,20h,0ACh,0EFh,0A3h,0AAh,0A8h,0E5h,0              ; Съешь же ещё этих мягких
        db 1,9,43, 3
        db 0E4h,0E0h,0A0h,0ADh,0E6h,0E3h,0A7h,0E1h,0AAh,0A8h,0E5h,20h,0A1h,0E3h,0ABh,0AEh
        db 0AAh,2Ch,20h,0A4h,0A0h,20h,0A2h,0EBh,0AFh,0A5h,0A9h,20h,0E7h,0A0h,0EEh,2Eh,0
                                                                ; французских булок, да выпей чаю.
        db 2,1Eh, 1,10,41, 3,0C6h,0, 4,0CDh,36, 3,0B5h,0        ; двойная в одинарной
        db 1,11,43, 4,0B0h,4, 4,0B1h,4, 4,0B2h,4, 4,0DBh,4, 3,20h,0
        db 4,0DFh,4, 4,0DCh,4, 3,20h,0DDh,0DEh,20h,0FEh,0
        ; таблица из двойной и одинарной линий
        db 2,1Fh, 1,15,1, 3,0C9h,0, 4,0CDh,18, 3,0D1h,0, 4,0CDh,17, 3,0BBh,0
        db 1,16,1, 3,0BAh,20h,87h,0ADh,0A0h,0AAh,0                      ; ║ Знак
        db 4,20h,13, 3,0B3h,20h,96h,0A2h,0A5h,0E2h,0, 4,20h,12, 3,0BAh,0 ; │ Цвет  ║
        db 1,17,1, 3,0C7h,0, 4,0C4h,18, 3,0C5h,0, 4,0C4h,17, 3,0B6h,0
        db 1,18,1, 3,0BAh,20h,0, 2,8Eh, 3,"Blinking text",0, 2,1Fh, 4,20h,4
        db 3,0B3h," attr 8Eh",0, 4,20h,8, 3,0BAh,0
        db 1,19,1, 3,0BAh,20h,0, 2,0Fh, 3,"Bright on black",0, 2,1Fh, 4,20h,2
        db 3,0B3h," attr 0Fh",0, 4,20h,8, 3,0BAh,0
        db 1,20,1, 3,0BAh,20h,0, 4,0C4h,16, 3,20h,0B3h,20h,0, 4,0CDh,15, 3,20h,0BAh,0
        db 1,21,1, 3,0C8h,0, 4,0CDh,18, 3,0CFh,0, 4,0CDh,17, 3,0BCh,0
        ; курсор и прочее
        db 2,1Fh, 5,15,41,21,78
        dw sty_s
        db 1,15,44, 3," Cursor and registers ",0
        db 1,16,43, 3,"Cursor blinks every 16 frames,",0
        db 1,17,43, 3,"blinking text every 32.",0
        db 1,18,43, 3,"Register 6: border color.",0
        db 1,19,43, 3,"Registers 7, 8: EGA palette.",0
        db 1,20,43, 3,"Register 3: hardware scroll.",0
        db 1,CURR,1, 2,1Fh, 3,"Press any key to exit; the cursor is here: ",0
        db 1,24,0, 2,70h, 4,20h,80
        db 1,24,1, 3,"TXTDEMO   ports 3Dh/3Eh   screen 4000 bytes in main RAM   CP866",0
        db 0

m_nomod: db "TXTDEMO: no 80x25 text mode here (port 3Dh): ComboLite rev5 is needed",13,10,0
m_look:  db "TXTDEMO: look at the VGA monitor, any key exits",13,10,0

cur:    dw 0
attr:   db 0
b_w:    db 0
b_h:    db 0
b_st:   dw 0
buf:                            ; экран, 4000 байт — за программой
