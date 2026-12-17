; Порты «Вектора» и модема. Общее у TERM.COM и IRC.COM.

PDATA   equ 28h                 ; модем, UART 16550 (doc/MODEM.md): RBR/THR
PIER    equ 29h
PFCR    equ 2Ah
PLCR    equ 2Bh
PMCR    equ 2Ch
PLSR    equ 2Dh
SYNC    equ 0A5h                ; кадры настроек платы (fw/vchan.h)
OP_DIAG equ 04h                 ; запрос: регистр 10h и палитра

VV_CTL  equ 00h                 ; ВВ55 «Вектора»
VV_C    equ 01h
VV_B    equ 02h
VV_A    equ 03h
PALPORT equ 0Ch
KVAZ1   equ 10h
KVAZ2   equ 11h

MODE512 equ 10h                 ; порт B: режим 512, бордюр — ячейка 0
