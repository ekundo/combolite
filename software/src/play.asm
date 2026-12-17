; PLAY.COM — проигрыватель платы ComboLite rev5 с «Вектора», под МикроДОС.
;
;   PLAY            что сейчас: играет, стоит, ошибка
;   PLAY N          играть дорожку N (1..127) один раз
;   PLAY N L        играть по кругу
;   PLAY S, PLAY 0  стоп
;   PLAY ИМЯ.ТИП [L]  загрузить файл с диска в проигрыватель и играть
;
; Дорожка N — N-й по алфавиту файл (.wav, .mp3, .mod) в папке music на
; SD-карте платы. Порт 3Ch (hdl/pcm.v): запись — команда для ESP, чтение —
; {состояние от ESP, разряд 0 — команда ещё не забрана}. Команды и разряды
; состояния — fw/pcm_play.h.
;
; Файл с диска — так же, как это сделала бы игра со своей музыкой: файл
; читается кусками по 4 КБ в буфер в ОЗУ, каждый кусок — длинной командой
; «дописать в ячейку 1» (ESP берёт байты из зеркала ОЗУ), потом «играть
; ячейку 1». Подпрограммы ext и mail годятся в игру как есть.
;
; Сборка: npm run play (asm80, процессор I8080) -> sw/PLAY.COM.

BDOS    equ 5
TAIL    equ 80h
PPCM    equ 3Ch
ST_MAIL equ 1
ST_PLAY equ 2
ST_ERR  equ 4
ST_RDY  equ 8
ST_SEQ  equ 10h
DFCB    equ 5Ch
RECS    equ 32              ; записей по 128 байт в куске — 4 КБ

        .org 100h

start:  in PPCM
        mov b,a
        ani 0C0h            ; 7..6 — нули (разряд 5 — эффект режима игры)
        jnz noplay
        mov a,b
        ani ST_RDY
        jz noplay
        lda TAIL
        ora a
        jz status
        mov e,a             ; хвост командной строки — строка с нулём
        mvi d,0
        lxi h,TAIL+1
        dad d
        mvi m,0
        lxi h,TAIL+1
        call skipsp
        push h
        call hasdot
        pop h
        jz file
        mov a,m
        ani 0DFh
        cpi 'S'
        jz stop
        call number
        jc usage
        mov a,e
        ora a
        jz stop
        cpi 128
        jnc usage
        call skipsp
        mov a,m
        ani 0DFh
        cpi 'L'
        mov a,e
        jnz send
        ori 80h
        jmp send
stop:   xra a
send:   out PPCM
        lxi b,0             ; ждать, пока ESP заберёт: до ~1 с
wait:   in PPCM
        rrc
        jnc taken
        dcx b
        mov a,b
        ora c
        jnz wait
        lxi h,m_noesp
        jmp puts
taken:  lxi b,16384         ; состояние ESP пришлёт со следующим обменом
pause:  dcx b
        mov a,b
        ora c
        jnz pause

status: in PPCM
        mov b,a
        ani ST_ERR
        lxi h,m_err
        jnz puts
        mov a,b
        ani ST_PLAY
        lxi h,m_play
        jnz puts
        lxi h,m_stop
        jmp puts

noplay: lxi h,m_noplay
        jmp puts

; ------------------------------------------------------- файл с диска
; HL — начало имени в хвосте. Имя и тип уже в FCB (DFCB, 5Ch): их разобрала ОС.
file:   mvi b,0             ; флаги PLAY: разряд 0 — по кругу
fl1:    mov a,m             ; за именем — пробелы и, может быть, L
        ora a
        jz fl3
        cpi ' '
        inx h
        jnz fl1
fl2:    mov a,m
        cpi ' '
        jnz fl4
        inx h
        jmp fl2
fl4:    ani 0DFh
        cpi 'L'
        jnz fl3
        mvi b,1
fl3:    mov a,b
        sta flags
        xra a
        sta DFCB+12          ; EX
        sta DFCB+32          ; CR
        lxi d,DFCB
        mvi c,15            ; открыть
        call BDOS
        inr a
        lxi h,m_nofile
        jz puts
        mvi a,1             ; начать ячейку 1
        sta pblk
        sta pblk+1
        call ext
        jc lderr
        lxi h,m_load
        call puts
chunk:  lxi h,buf
        mvi b,RECS
rdrec:  push b
        push h
        xchg
        mvi c,26            ; адрес обмена — очередная запись буфера
        call BDOS
        lxi d,DFCB
        mvi c,20            ; читать запись
        call BDOS
        pop h
        pop b
        ora a
        jnz last
        lxi d,128
        dad d
        dcr b
        jnz rdrec
        call append         ; B = 0 — кусок целиком
        jc lderr
        jmp chunk
last:   call append         ; B — сколько записей куска не прочитано
        jc lderr
        mvi a,3             ; играть ячейку 1
        sta pblk
        lda flags
        sta pblk+2
        call ext
        jc lderr
        jmp status

lderr:  lxi h,m_lderr
        jmp puts

; Дописать в ячейку 1 кусок буфера: RECS - B записей по 128 байт. CF — ошибка.
append: mvi a,RECS
        sub b
        rz                  ; пустой кусок (CF = 0: A не меньше B)
        mov l,a
        mvi h,0
        dad h               ; x 128
        dad h
        dad h
        dad h
        dad h
        dad h
        dad h
        shld pblk+4
        lxi h,buf
        shld pblk+2
        mvi a,2
        sta pblk
        ; на ext

; Длинная команда по блоку pblk: 80h и адрес блока в почту, потом ждать,
; пока переключится разряд 4. CF — ошибка (разряд 2) или ESP не ответила.
ext:    in PPCM
        ani ST_SEQ
        sta seq0
        mvi a,80h
        call mail
        rc
        lxi h,pblk
        mov a,l
        call mail
        rc
        mov a,h
        call mail
        rc
        lxi b,0
extw:   in PPCM
        ani ST_SEQ
        mov e,a
        lda seq0
        cmp e
        jnz extd
        dcx b
        mov a,b
        ora c
        jnz extw
        stc
        ret
extd:   in PPCM
        ani ST_ERR
        rz
        stc
        ret

; Байт в почту и ждать, пока ESP заберёт (разряд 0 погаснет). CF — не забрала.
mail:   out PPCM
        lxi b,0
mailw:  in PPCM
        rrc
        rnc
        dcx b
        mov a,b
        ora c
        jnz mailw
        stc
        ret

; ZF — в слове с HL до пробела или конца есть точка.
hasdot: mov a,m
        ora a
        jz hd1
        cpi ' '
        jz hd1
        cpi '.'
        rz
        inx h
        jmp hasdot
hd1:    ori 1               ; ZF = 0
        ret
usage:  lxi h,m_usage
        ; на puts

; Строка с нулём на экран; в конце — выход в ОС.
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

skipsp: mov a,m
        cpi ' '
        rnz
        inx h
        jmp skipsp

; Десятичное число с HL в E; HL — за ним. CF — цифр нет или больше 255.
number: mvi e,0
        mov a,m
        sui '0'
        cpi 10
        cmc
        rc
num1:   mov a,m
        sui '0'
        cpi 10
        jnc num2
        mov d,a
        mov a,e
        cpi 26
        cmc
        rc
        add a               ; E * 10 + цифра
        mov c,a
        add a
        add a
        add c
        add d
        rc
        mov e,a
        inx h
        jmp num1
num2:   ora a
        ret

m_noplay: db "No PCM player: ComboLite rev5 with the player firmware is needed",13,10,0
m_nofile: db "No such file",13,10,0
m_load:   db "Loading...",13,10,0
m_lderr:  db "The player refused: out of memory, or the file is not WAV, MP3 or MOD",13,10,0
m_noesp:  db "The board's ESP did not take the command",13,10,0
m_err:    db "Error: no such track in the music folder, or the file cannot be played",13,10,0
m_play:   db "Playing",13,10,0
m_stop:   db "Stopped",13,10,0
m_usage:  db "PLAY [N [L] | NAME.EXT [L] | S]: play track N (1..127) of the music",13,10
          db "folder or a file from the disk once or in a loop (L); S or 0 - stop;",13,10
          db "no arguments - what is playing",13,10,0

flags:  db 0
seq0:   db 0
pblk:   db 0,1,0,0,0,0      ; блок параметров: операция, ячейка, слово, слово
buf:                        ; 4 КБ буфера кусков — за программой
