; Свободное место квазидисков (порты 10h и 11h) — программе как память.
; Общее у TERM.COM, IRC.COM, GOPHER.COM, MP3.COM и CLAUDE.COM.
;
; ДИСК МикроДОС T-72 на квазидиске (её BIOS, L_E3DB; tools/kdimg.py в клоне CO):
; 236 блоков по 1 КБ, каталог — блоки 0 и 1 (64 записи по 32 байта). Записи
; лежат от верха квазидиска вниз: запись r < 32 — с 3EF80h - 80h*r, дальше —
; с 39F80h - 80h*(r - 32). Каталог поэтому — банк 3, E800h-EFFFh, а блок 235
; — самое начало квазидиска, 0000h-03FFh банка 0. У каждой записи r — сумма
; её 128 байт, дважды, в 3F000h + 2r: каталогу — F000h-F01Fh банка 3. ОС
; отдаёт блоки с младших номеров, и свободное место копится у последних — в
; начале квазидиска. Блок b (4..235) лежит ровно по адресу (235 - b) КБ:
; подряд идущие блоки — подряд идущие адреса. RDS работает поверх той же
; МикроДОС, но при запуске заводит скрытые RDS.SYS (блоки 180-195:
; A000h-DFFFh банка 0, там её BDOS и BIOS) и COMMAND.SYS — так что в самом
; конце свободно только 40 КБ.
;
; ДВА ДИСКА. C: — квазидиск порта 10h, D: — порта 11h (второй у платы и у
; Баркаря). T-72 знает оба (диск 3 — «КД 11»), раскладка и DPB у них одни:
; 236 блоков, каталог там же. ESP при включении (настройка kdfmt) пишет
; пустой каталог обоим. Регистр 11h у ОС в покое — 0: её драйвер, обращаясь
; к D:, пишет 0 в 10h, свой режим в 11h, а после — 0 в 11h и 23h в 10h
; (_E200h.asm, L_E332). Поэтому ответа DIAG для 11h не нужно: на выходе
; программа пишет туда 0, как сама ОС.
;
; kdcheck ищет куски, каждый целиком в одном банке одного диска: 32 КБ под
; экран (kdscp, kdsca), 11 КБ под копию ОС (kdosp, kdosa) и KDHIST КБ (kdhp,
; kdha), если нужен, — каждый сперва на C:, не нашёлся — на D:. C: первым:
; хватает места там — программа ведёт себя как до D: и второй диск даже не
; читает. На диске — с конца, где свободно чаще. Нет места — пишет, сколько
; свободно на каждом, и выходит. Блоки остаются свободными для ОС: каталог и
; файлы не трогаются, а содержимое свободных блоков ОС не проверяет. Сам
; поиск — в kdchk.inc: он нужен только до захвата машины.
;
; C: без каталога МикроДОС — программа не работает (m_nokd): ОС не та. D:
; берётся, только если на нём каталог МикроДОС и суммы его записей сходятся
; (как их проверяет сама ОС): квазидиск 11h бывает занят чужим (CO держит там
; своё), а без второго квазидиска или с выключенным чтение по 11h даёт
; основную память E800h-F01Fh — там у T-72 её BDOS и BIOS, каталогом они не
; сойдутся. Чистый диск после ESP — каталог из E5h с суммами 80h — свободен
; целиком. Определять D: по INFO канала (узел kvaz2) не нужно: выключенный
; узел, чужой квазидиск на машине и стенд без платы проверка каталога
; различает сама, а пишет программа только в свободные блоки найденного
; каталога.
;
; kdscan (kdd: 0 — C:, 1 — D:) читает каталог и считает свободные блоки
; (kdfree, kdfre2, КБ) по карте занятых (KDM, за каталогом в DIRBUF).
;
; Доступ — как у самого драйвера: подмена стека (разряд 4 регистра, банк в
; разрядах 3-2) и PUSH/POP. Кусок помнит байт: разряды 4-2 — регистр,
; разряд 7 — диск D: (порт 11h; в самом регистре разряд 7 — окно E000h, туда
; он не пишется). kdbank — байт куска, его ставит вызывающий. В подмене —
; только один квазидиск: на один цикл стека отвечают оба, и у платы главнее
; 10h (hdl/top.v), так что для D: в 10h пишется 0. После обмена оба регистра
; — 0: вне ОС окна закрыты (machine.inc, takeover). На это время прерывания
; должны быть запрещены — kdput и kdget их не трогают, это забота
; вызывающего.
;
; Нужны от программы: KDNEED (КБ), kd_v1, kd_v2, kd_sp, kd_t, kd_d, kdbank,
; kdscp, kdsca, kdosp, kdosa, KDHIST (КБ истории, 0 — нет; есть — ещё kdhp,
; kdha), oldkvaz (регистр 10h у ОС, от diag — kdscan до захвата возвращает
; его), DIRBUF (2 КБ + 100 байт, хоть в видеопамяти: при ОС 8000h-93FFh
; ничьи; за каталогом — рабочее kdcheck, KDM),
; m_nokd, m_kdfree, m_kdd, m_kdfr, m_kdno, m_kdneed, m_kdkb, fatal, puts, pdec,
; fillb; для kdputs и kdgets — keys.

        .include kdio.inc

; То же по 1,5 КБ за кадр, сразу после него (HLT): при DI кадр у
; «Вектора» пропадает, а с ним опрос клавиатуры, так что DI не должен
; накрывать начало кадра. Между кусками — и опрос клавиш (keys): за треть
; секунды копии их нажимают несколько, а защёлка отдала бы их разом, в порядке
; матрицы. Нужен обработчик кадра. BC — кратно 200h.
kdputs: mov a,b
        ora c
        rz
        ei                      ; кусок — сразу после кадра: до следующего
        hlt                     ; кадра 1,5 КБ успевают, и кадр не теряется
        push h
        lxi h,kdp5
        shld kdcp+1
        pop h
        call kdc2
        jmp kdputs
kdgets: mov a,b
        ora c
        rz
        ei
        hlt
        push h
        lxi h,kdg5
        shld kdcp+1
        pop h
        call kdc2
        jmp kdgets
; До 1,5 КБ за кадр: три куска по 512 байт под DI (около 36 тыс. тактов из
; 59904 — обработчику кадра и keys хватает), потом опрос клавиш.
kdc2:   call kdc1
        mov a,b
        ora c
        cnz kdc1
        mov a,b
        ora c
        cnz kdc1
        push h
        push d
        push b
        call keys
        pop b
        pop d
        pop h
        ret
kdc1:   push h
        push d
        push b
        di
kdcp:   call kdp5               ; заплатка: kdp5 или kdg5
        ei
        pop b
        pop d
        pop h
        jmp kdadv
; Ровно 512 байт, развёрнуто по 8 слов: вдвое быстрее kdput и kdget. kdp5:
; HL — откуда, DE — куда (банк kdbank); kdg5: DE — откуда, HL — куда.
; Прерывания запрещены. У «Вектора» (такты по 4) это около 12 тыс. тактов из
; 59904 кадра.
kdp5:   call kdsel
        push h
        xchg
        lxi b,200h
        dad b
        shld kd_t               ; конец на квазидиске
        pop h
        dad b
        xchg                    ; DE — конец источника
        lxi h,0
        dad sp
        shld kd_sp
        lhld kd_t
        sphl
        xchg
        lda kd_v1
        out KVAZ1
        lda kd_v2
        out KVAZ2
        mvi c,32
qkp5:
        dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcx h
        mov d,m
        dcx h
        mov e,m
        push d
        dcr c
        jnz qkp5
        xra a
        out KVAZ1
        out KVAZ2
        lhld kd_sp
        sphl
        ret
kdg5:   call kdsel
        shld kd_d
        xchg
        shld kd_t
        lxi h,0
        dad sp
        shld kd_sp
        lhld kd_t
        sphl
        lhld kd_d
        lda kd_v1
        out KVAZ1
        lda kd_v2
        out KVAZ2
        mvi c,32
qkg5:
        pop d
        mov m,e
        inx h
        mov m,d
        inx h
        pop d
        mov m,e
        inx h
        mov m,d
        inx h
        pop d
        mov m,e
        inx h
        mov m,d
        inx h
        pop d
        mov m,e
        inx h
        mov m,d
        inx h
        pop d
        mov m,e
        inx h
        mov m,d
        inx h
        pop d
        mov m,e
        inx h
        mov m,d
        inx h
        pop d
        mov m,e
        inx h
        mov m,d
        inx h
        pop d
        mov m,e
        inx h
        mov m,d
        inx h
        dcr c
        jnz qkg5
        xra a
        out KVAZ1
        out KVAZ2
        lhld kd_sp
        sphl
        ret

; HL += 200h, DE += 200h, BC -= 200h. (Адрес возврата через PSW не
; прятать: у 8080 часть разрядов флагов постоянна, байт испортится.)
kdadv:  push d
        lxi d,200h
        dad d
        xthl
        dad d
        xchg
        pop h
        mov a,b
        sui 2
        mov b,a
        ret
