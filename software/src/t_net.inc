; Проверка (по сети, в "все" не входит): что видно с «Вектора» через модем ESP (doc/MODEM.md) и кадры канала.
;  1. AT -> OK (иначе "нет": модема нет).
;  2. ATDT example.com:80 -> CONNECT (до ~20 с): Wi-Fi подключен, DNS и TCP работают.
;  3. HEAD / HTTP/1.0 -> в ответе "HTTP/": данные идут в обе стороны.
;  4. Сервер закрывает соединение -> NO CARRIER, модем в командном режиме.
;  5. ATDT example.com:443 -> CONNECT: ESP поднял TLS (без шифрования данных «Вектору» не нужно).
;  6. Разъединение (+++ и ATH), AT -> OK.
;  7. Кадр FILE kind 2, i 0: сети Wi-Fi в эфире (скан), статус 0.
; Адрес - example.com (IANA, держится годами); без интернета проверка 2 не пройдет: сбой, а не "нет".
; Сбой: L - номер шага. Нужны интернет, Wi-Fi платы, свободный канал (кадры, если был AT*CL, уйдут в модем).

uw_n:   ds 2
uw_c:   ds 2
uw_t:   ds 1
uw_k:   ds 1

; Ждать в потоке модема строку HL (0 - конец), D - сколько секунд тишины терпеть. CF - не дождались.
u_wait: shld uw_n
        shld uw_c
        mov a,d
        sta uw_t
uwr:    lda uw_t
        mov d,a
        lxi b,0
uw1:    in PLSR
        rar
        jc uw2
        dcx b
        mov a,b
        ora c
        jnz uw1
        dcr d
        jnz uw1
        stc
        ret
uw2:    in PDATA
        mov e,a
        lhld uw_c
        mov a,m
        cmp e
        jnz uw3
        inx h
        shld uw_c
        mov a,m
        ora a
        jnz uwr
        xra a                   ; нашли
        ret
uw3:    lhld uw_n               ; мимо: сначала, этот байт - возможно первый
        shld uw_c
        mov a,m
        cmp e
        jnz uwr
        inx h
        shld uw_c
        jmp uwr

; Пауза A кадров (50 Гц).
u_dly:  mov b,a
udl:    ei
        hlt
        dcr b
        jnz udl
        ret

; Разъединить: тишина, +++, тишина, ATH. CF - после AT не пришло OK.
u_hup:  mvi a,70
        call u_dly
        lxi h,u_plus
        call u_tx
        mvi a,70
        call u_dly
        call u_fl
        lxi h,u_ath
        call u_tx
        mvi d,3
        lxi h,u_okw
        call u_wait
        ret

u_plus: db '+','+','+',0
u_ath:  db 'A','T','H',0Dh,0
u_okw:  db 'O','K',0
u_conn: db 'CONNECT',0
u_http: db 'HTTP/',0
u_nocar: db 'NO CARRIER',0
u_d80:  db 'A','T','D','T',' ','e','x','a','m','p','l','e','.','c','o','m',':','8','0',0Dh,0
u_d443: db 'A','T','D','T',' ','e','x','a','m','p','l','e','.','c','o','m',':','4','4','3',0Dh,0
u_head: db 'H','E','A','D',' ','/',' ','H','T','T','P','/','1','.','0',0Dh,0Ah
        db 'H','o','s','t',':',' ','e','x','a','m','p','l','e','.','c','o','m',0Dh,0Ah,0Dh,0Ah,0

t_net:  in PLSR
        ani 9Eh
        mvi a,R_NO
        lxi h,0
        jnz tn_ret
        xra a
        out PIER
        mvi a,3
        out PLCR
        out PMCR
        mvi a,6
        out PFCR
        call u_fl
        mvi a,3                 ; модем после включения может молчать на первую команду: до трех попыток
        sta uw_k
tn_a:   call u_fl
        lxi h,u_at
        call u_tx
        mvi l,1
        jc tn_bad
        mvi d,2
        lxi h,u_okw
        call u_wait
        jnc tn_b
        lda uw_k
        dcr a
        sta uw_k
        jnz tn_a
        mvi l,1
        jmp tn_bad
tn_b:   call u_fl
        lxi h,u_atz             ; модем в исходное, на случай прошлой программы
        call u_tx
        mvi l,1
        jc tn_bad
        mvi d,3
        lxi h,u_okw
        call u_wait
        mvi l,1
        jc tn_bad
        call u_fl
        lxi h,u_d80
        call u_tx
        mvi l,2
        jc tn_bad
        mvi d,20
        lxi h,u_conn
        call u_wait
        mvi l,2
        jc tn_bad
        lxi h,u_head
        call u_tx
        mvi l,3
        jc tn_bad
        mvi d,10
        lxi h,u_http
        call u_wait
        mvi l,3
        jc tn_bad
        mvi d,10
        lxi h,u_nocar
        call u_wait
        mvi l,4
        jc tn_bad
        call u_fl
        lxi h,u_d443
        call u_tx
        mvi l,5
        jc tn_bad
        mvi d,20
        lxi h,u_conn
        call u_wait
        mvi l,5
        jc tn_bad
        call u_hup
        mvi l,6
        jc tn_bad
        mvi a,6                 ; Wi-Fi в эфире: очистка, AT*CL - кадры канала
        out PFCR
        call u_fl
        lxi h,u_atcl
        call u_tx
        mvi l,7
        jc tn_bad
        lxi h,c_dat
        mvi a,2
        sta c_dat
        xra a
        sta c_dat+1
        mvi a,8                 ; скан Wi-Fi: ответ позже секунды
        sta c_to
        mvi a,11h
        mvi b,2
        call c_req
        push psw
        mvi a,1
        sta c_to
        mvi a,6                 ; назад в модем
        out PFCR
        pop psw
        mvi l,7
        jc tn_bad
        lda c_rb
        ora a
        jz tn_ok                ; 0 - есть сети
        cpi 1                   ; 1 - VS_OP: прошивка без скана (rev4, эмулятор)
        jz tn_ok
        cpi 4                   ; 4 - VS_VALUE: сетей в эфире нет
        mvi l,7
        jnz tn_bad
tn_ok:  mvi a,R_OK
        lxi h,0
        ret
tn_bad: mov a,l                ; сбой после соединения (L 3..5): разъединить, иначе модем остается на сервере
        cpi 3
        jc tn_b1
        cpi 6
        jnc tn_b1
        push h
        call u_hup              ; без соединения вернет ERROR: безвредно
        pop h
tn_b1:  mvi h,0
        mvi a,6
        out PFCR
        mvi a,R_BAD
tn_ret: ret
