; HDDBENCH.COM — сколько стоит чтение одного сектора винта по портам 50h-58h
; (READ SECTOR 20h, LBA 28, дисковод 0). Нужен, чтобы понять, почему листание
; списка дискет в FM идёт медленно: список читает по 9 секторов с каждой из 19
; дискет (восемь секторов каталога и сектор метки).
;
; Три замера, в каждом D x 9 секторов (D = min(число дискет из заголовка винта, 19)),
; по три прохода:
;   A  подряд идущие секторы с LBA 82: одна дискета, читаются подряд
;   B  как FM: у каждой из D дискет секторы 0..7 каталога и сектор 1568 (метка),
;      LBA = 82 + 1570*(N-1) + k; на каждой дискете плата открывает другой образ
;   C  один и тот же сектор 82 снова и снова
; Разница B и A — цена перехода между образами на плате; C — потолок цепочки
; «Вектор — ПЛИС — ESP» без карты.
;
; Время — по кадровому прерыванию (50 Гц), как в CONBENCH: программа встаёт в
; цепочку на 0038h и перед каждым сектором проверяет, что МикроДОС не
; переписала переход. Точность — один кадр (20 мс) на проход из 100-170 секторов.
; Читает только, ничего не пишет. Запускать без запущенных программ, которые
; ходят на винт; плата с FM/NC в это время на SD ничего не меняет.
;
; Сборка: npm run hddbench (asm80, процессор I8080) -> sw/HDDBENCH.COM.

BDOS    equ 5
VEC     equ 38h
NDISK   equ 19
NSEC    equ 9
STRIDE  equ 1570
FIRST   equ 82

        .org 100h

start:  lxi h,0
        shld lba
        di
        lda VEC
        cpi 0C3h
        lxi h,eiret
        jnz hook1
        lhld VEC+1
hook1:  shld chain
        lda VEC
        sta oldop
        lhld VEC+1
        shld oldarg
        mvi a,0C3h
        sta VEC
        lxi h,tick
        shld VEC+1
        ei

        lxi d,m_head
        call str
        ; привод есть?
        in 57h
        cpi 0FFh
        jz nodrv
        ora a
        jz nodrv
        ; число дискет — из заголовка (сектор 0, смещение 84h)
        lxi h,0
        shld lba
        call rdsec
        jc fail
        lhld buf+84h
        mov a,h
        ora l
        jz nodisk
        mov a,h
        ora a
        jnz many
        mov a,l
        cpi NDISK
        jc fewer
many:   mvi a,NDISK
fewer:  sta nd
        lxi d,m_nd
        call str
        lda nd
        mov l,a
        mvi h,0
        call pdec
        lxi d,m_nd2
        call str

        xra a
        sta mode
        lxi d,m_a
        call str
        call bench
        mvi a,1
        sta mode
        lxi d,m_b
        call str
        call bench
        mvi a,2
        sta mode
        lxi d,m_c
        call str
        call bench
        jmp done

nodrv:  lxi d,m_nodrv
        call str
        jmp done
nodisk: lxi d,m_nodisk
        call str
        jmp done
fail:   lxi d,m_err
        call str
        lhld lba
        call pdec
        lxi d,m_crlf
        call str

done:   di
        lda oldop
        sta VEC
        cpi 0C3h
        lhld chain
        jz unh1
        lhld oldarg
unh1:   shld VEC+1
        ei
        jmp 0

; ------------------------------------------------------------ замер режима mode
; Три прохода, в каждом: кадры, мс на сектор с десятой.
bench:  mvi a,3
        sta rpt
bp:     lda nd              ; секторов в проходе = nd * 9
        mov c,a
        lxi h,0
        lxi d,NSEC
bn:     dad d
        dcr c
        jnz bn
        shld nsec
        di
        lxi h,0
        shld cnt
        ei
        xra a
        sta dn
bd:     xra a
        sta jn
bj:     call chk
        call mklba
        call rdsec
        jc fail1
        lda jn
        inr a
        sta jn
        cpi NSEC
        jc bj
        lda dn
        inr a
        sta dn
        lxi h,nd
        cmp m
        jc bd
        di
        lhld cnt
        ei
        shld fr
        ; кадры
        call pdec
        lxi d,m_fr
        call str
        ; мс на сектор x10 = кадры * 200 / секторов
        lhld fr
        mov a,h
        ora l
        jz bz
        mov b,h
        mov c,l
        lxi h,0
        lxi d,200
bm:     dad d
        dcx b
        mov a,b
        ora c
        jnz bm
        lxi b,0             ; частное
        xchg                ; DE = делимое
        lhld nsec
        xchg                ; HL = делимое, DE = секторов
bdv:    mov a,l             ; HL -= DE, пока не станет меньше
        sub e
        mov a,h
        sbb d
        jc bdone
        mov a,l
        sub e
        mov l,a
        mov a,h
        sbb d
        mov h,a
        inx b
        jmp bdv
bdone:  mov h,b
        mov l,c
        jmp bpr
bz:     lxi h,0
bpr:    ; HL = мс*10: целая часть и десятая
        lxi d,0
        lxi b,10
bq:     mov a,l
        sub c
        mov a,h
        sbb b
        jc bqd
        mov a,l
        sub c
        mov l,a
        mov a,h
        sbb b
        mov h,a
        inx d
        jmp bq
bqd:    mov a,l
        sta tenth
        xchg
        call pdec
        mvi c,'.'
        call putc
        lda tenth
        adi '0'
        mov c,a
        call putc
        lxi d,m_ms
        call str
        lda rpt
        dcr a
        sta rpt
        jnz bp
        ret
fail1:  pop h               ; снять адрес возврата из bench
        jmp fail

; ------------------------------------------------------------ LBA по режиму
; mode 0: 82 + d*9 + j; 1: 82 + 1570*d + (j=8 ? 1568 : j); 2: 82.
mklba:  lda mode
        cpi 2
        jz mk2
        cpi 1
        jz mk1
        lxi h,FIRST
        lda jn
        mov e,a
        mvi d,0
        dad d
        lda dn
        mov b,a
        inr b
mk0:    dcr b
        jz mkst
        lxi d,NSEC
        dad d
        jmp mk0
mk1:    lxi h,FIRST
        lda dn
        mov b,a
        inr b
mk1a:   dcr b
        jz mk1b
        lxi d,STRIDE
        dad d
        jmp mk1a
mk1b:   lda jn
        cpi 8
        jnz mk1c
        lxi d,1568
        dad d
        jmp mkst
mk1c:   mov e,a
        mvi d,0
        dad d
        jmp mkst
mk2:    lxi h,FIRST
mkst:   shld lba
        ret

; ------------------------------------------------------------ сектор lba -> buf
; CF — сбой. Ждёт BSY=0 и DRQ, читает 256 слов (младший байт с 50h, старший с 58h).
rdsec:  mvi a,1
        out 52h
        lda lba
        out 53h
        lda lba+1
        out 54h
        xra a
        out 55h
        mvi a,0E0h
        out 56h
        mvi a,20h
        out 57h
        call wait
        rc
        ani 8               ; DRQ
        stc
        rz
        lxi h,buf
        mvi b,0
rs1:    in 50h
        mov m,a
        inx h
        in 58h
        mov m,a
        inx h
        dcr b
        jnz rs1
        call wait
        rc
        ani 9               ; DRQ или ERR в конце
        stc
        rnz
        xra a
        ret

; Ждать BSY=0 (разряд 7) до ~4 с. Выход A — состояние, CF — не дождались.
wait:   lxi b,0
        mvi d,4
w1:     in 57h
        ora a
        rp
        dcx b
        mov e,a
        mov a,b
        ora c
        mov a,e
        jnz w1
        dcr d
        jnz w1
        stc
        ret

; ------------------------------------------------------------ прерывание
tick:   push psw
        push h
        lhld cnt
        inx h
        shld cnt
        pop h
        pop psw
        db 0C3h             ; JMP на прежний обработчик
chain:  dw 0
eiret:  ei
        ret

; На 0039h не мы — ОС переписала переход: он и есть продолжение цепочки.
chk:    push h
        lhld VEC+1
        mov a,l
        cpi tick & 0FFh
        jnz chk1
        mov a,h
        cpi tick / 256
        jz chk2
chk1:   di
        lhld VEC+1
        shld chain
        lxi h,tick
        shld VEC+1
        ei
chk2:   pop h
        ret

; ------------------------------------------------------------ вывод
str:    mvi c,9
        jmp BDOS

putc:   mvi e,0
        mov e,c
        mvi c,2
        jmp BDOS

; HL — десятичное число без нулей впереди.
pdec:   xra a
        sta nz
        lxi b,-10000
        call pd1
        lxi b,-1000
        call pd1
        lxi b,-100
        call pd1
        lxi b,-10
        call pd1
        mov a,l
        adi '0'
        mov c,a
        mvi a,1
        sta nz
        jmp putc
pd1:    mvi d,0
pd2:    push h
        dad b
        jnc pd3
        inr d
        inx sp
        inx sp
        jmp pd2             ; HL уже уменьшен; старое значение со стека выброшено
pd3:    pop h
        mov a,d
        ora a
        jnz pd4
        lda nz
        ora a
        rz
pd4:    adi '0'
        push h
        push b
        mov c,a
        call putc
        pop b
        pop h
        mvi a,1
        sta nz
        ret

m_head: db 13,10,"HDDBENCH: READ SECTOR through ports 50h-58h",13,10,'$'
m_nodrv: db "no drive (port 57h silent)",13,10,'$'
m_nodisk: db "disk count in header is 0",13,10,'$'
m_err:  db "read error at LBA $"
m_crlf: db 13,10,'$'
m_nd:   db "disks used: $"
m_nd2:  db " x 9 sectors per pass",13,10,'$'
m_a:    db "A sequential, one disk:",13,10,'$'
m_b:    db "B like FM (8 dir + label per disk):",13,10,'$'
m_c:    db "C one sector repeatedly:",13,10,'$'
m_fr:   db " frames = $"
m_ms:   db " ms per sector",13,10,'$'

lba:    dw 0
mode:   db 0
nd:     db 0
dn:     db 0
jn:     db 0
rpt:    db 0
nsec:   dw 0
fr:     dw 0
cnt:    dw 0
oldop:  db 0
oldarg: dw 0
tenth:  db 0
nz:     db 0

fin:
buf     equ fin
