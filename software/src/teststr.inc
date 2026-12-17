; Сделано tools/mkstr.py из sw/teststr.txt. Не править руками.
t_title:
        db 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h, 065h, 03Ah, 020h, 0AFh, 0E0h, 0AEh, 0A2h, 0A5h
        db 0E0h, 0AAh, 0A0h, 020h, 0E3h, 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 000h
t_hint:
        db 018h, 019h, 020h, 082h, 08Ah, 02Dh, 0AFh, 0E3h, 0E1h, 0AAh, 020h, 046h, 031h, 02Dh, 0A2h, 0E1h
        db 0A5h, 020h, 080h, 090h, 032h, 02Dh, 0E1h, 0A1h, 0E0h, 0AEh, 0E1h, 000h
s_ok:
        db 08Eh, 08Ah, 000h
s_no:
        db 0ADh, 0A5h, 0E2h, 000h
s_bad:
        db 08Eh, 098h, 020h, 000h
n_mem:
        db 08Fh, 0A0h, 0ACh, 0EFh, 0E2h, 0ECh, 020h, 08Eh, 087h, 093h, 000h
n_kd1:
        db 08Ah, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh, 020h, 031h, 030h, 068h, 000h
n_kd2:
        db 08Ah, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh, 020h, 031h, 031h, 068h, 000h
n_pit:
        db 092h, 0A0h, 0A9h, 0ACh, 0A5h, 0E0h, 020h, 082h, 088h, 035h, 033h, 000h
n_uart:
        db 08Ch, 0AEh, 0A4h, 0A5h, 0ACh, 020h, 055h, 041h, 052h, 054h, 020h, 031h, 036h, 035h, 035h, 030h
        db 000h
n_fdc:
        db 08Ah, 0AEh, 0ADh, 0E2h, 0E0h, 0AEh, 0ABh, 0ABh, 0A5h, 0E0h, 020h, 082h, 083h, 039h, 033h, 000h
n_fdd:
        db 084h, 0A8h, 0E1h, 0AAh, 0AEh, 0A2h, 0AEh, 0A4h, 020h, 0A8h, 020h, 0A4h, 0A8h, 0E1h, 0AAh, 0A5h
        db 0E2h, 0A0h, 000h
n_hdd:
        db 082h, 0A8h, 0ADh, 0E2h, 020h, 049h, 044h, 045h, 020h, 028h, 08Dh, 086h, 08Ch, 084h, 029h, 000h
n_chan:
        db 08Ah, 0A0h, 0ADh, 0A0h, 0ABh, 020h, 045h, 053h, 050h, 020h, 0A8h, 020h, 053h, 044h, 000h
n_ppi:
        db 08Fh, 0AEh, 0E0h, 0E2h, 0EBh, 020h, 082h, 082h, 035h, 035h, 000h
n_ay:
        db 090h, 0A5h, 0A3h, 0A8h, 0E1h, 0E2h, 0E0h, 0EBh, 020h, 041h, 059h, 000h
n_snd:
        db 087h, 0A2h, 0E3h, 0AAh, 020h, 0ADh, 0A0h, 020h, 0E1h, 0ABh, 0E3h, 0E5h, 000h
t_sndh:
        db 087h, 0A2h, 0E3h, 0AAh, 03Ah, 020h, 0E7h, 0E2h, 0AEh, 020h, 0E1h, 0ABh, 0EBh, 0E8h, 0ADh, 0AEh
        db 03Fh, 000h
t_sndk:
        db 082h, 08Ah, 020h, 02Dh, 020h, 0E1h, 0ABh, 0EBh, 0E8h, 0ADh, 0AEh, 00Ah, 080h, 090h, 032h, 020h
        db 02Dh, 020h, 0ADh, 0A5h, 0E2h, 00Ah, 08Fh, 091h, 020h, 02Dh, 020h, 0A5h, 0E9h, 0A5h, 020h, 0E0h
        db 0A0h, 0A7h, 000h
n_sn0:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 041h, 059h, 02Ch, 020h, 0AAh, 0A0h
        db 0ADh, 0A0h, 0ABh, 020h, 041h, 000h
n_sn1:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 041h, 059h, 02Ch, 020h, 0AAh, 0A0h
        db 0ADh, 0A0h, 0ABh, 020h, 042h, 000h
n_sn2:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 041h, 059h, 02Ch, 020h, 0AAh, 0A0h
        db 0ADh, 0A0h, 0ABh, 020h, 043h, 000h
n_sn3:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 082h, 088h, 035h, 033h, 02Ch, 020h
        db 0AAh, 0A0h, 0ADh, 0A0h, 0ABh, 020h, 030h, 000h
n_sn4:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 0A1h, 0A8h, 0AFh, 0A5h, 0E0h, 020h
        db 050h, 043h, 030h, 000h
n_sn5:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 050h, 043h, 04Dh, 02Ch, 020h, 0ABh
        db 0A5h, 0A2h, 0EBh, 0A9h, 000h
n_sn6:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 050h, 043h, 04Dh, 02Ch, 020h, 0AFh
        db 0E0h, 0A0h, 0A2h, 0EBh, 0A9h, 000h
n_mix:
        db 091h, 0ACh, 0A5h, 0E1h, 0A8h, 0E2h, 0A5h, 0ABh, 0ECh, 020h, 033h, 044h, 068h, 000h
n_pcm:
        db 08Fh, 0E0h, 0AEh, 0A8h, 0A3h, 0E0h, 0EBh, 0A2h, 0A0h, 0E2h, 0A5h, 0ABh, 0ECh, 020h, 050h, 043h
        db 04Dh, 000h
n_cpy:
        db 08Ah, 0AEh, 0AFh, 0A8h, 0E0h, 0AEh, 0A2h, 0E9h, 0A8h, 0AAh, 020h, 033h, 045h, 068h, 000h
n_blit:
        db 081h, 0ABh, 0A8h, 0E2h, 0E2h, 0A5h, 0E0h, 020h, 033h, 046h, 068h, 000h
n_vid:
        db 082h, 0A8h, 0A4h, 0A5h, 0AEh, 000h
n_mouse:
        db 08Ch, 0EBh, 0E8h, 0ECh, 020h, 044h, 034h, 068h, 000h
n_joy:
        db 084h, 0A6h, 0AEh, 0A9h, 0E1h, 0E2h, 0A8h, 0AAh, 0A8h, 000h
t_mtitle:
        db 08Ch, 0EBh, 0E8h, 0ECh, 03Ah, 020h, 0AFh, 0E0h, 0AEh, 0A2h, 0A5h, 0E0h, 0AAh, 0A0h, 000h
t_mxy:
        db 058h, 03Dh, 020h, 020h, 020h, 020h, 059h, 03Dh, 020h, 020h, 020h, 020h, 08Ah, 0ADh, 03Dh, 000h
t_mhelp:
        db 084h, 0A2h, 0A8h, 0A3h, 0A0h, 0A9h, 0E2h, 0A5h, 020h, 0ACh, 0EBh, 0E8h, 0ECh, 02Ch, 020h, 0ADh
        db 0A0h, 0A6h, 0ACh, 0A8h, 0E2h, 0A5h, 020h, 0ABh, 0A5h, 0A2h, 0E3h, 0EEh, 020h, 0A8h, 020h, 0AFh
        db 0E0h, 0A0h, 0A2h, 0E3h, 0EEh, 020h, 0AAh, 0ADh, 0AEh, 0AFh, 0AAh, 0A8h, 02Eh, 00Ah, 08Ah, 0AEh
        db 0ABh, 0A5h, 0E1h, 0AEh, 020h, 0A8h, 020h, 0E1h, 0E0h, 0A5h, 0A4h, 0ADh, 0EFh, 0EFh, 020h, 0AAh
        db 0ADh, 0AEh, 0AFh, 0AAh, 0A0h, 020h, 02Dh, 020h, 0AFh, 0AEh, 020h, 0A6h, 0A5h, 0ABh, 0A0h, 0ADh
        db 0A8h, 0EEh, 02Eh, 020h, 080h, 090h, 032h, 020h, 02Dh, 020h, 0A7h, 0A0h, 0AAh, 0AEh, 0ADh, 0E7h
        db 0A8h, 0E2h, 0ECh, 000h
t_mseen:
        db 081h, 0EBh, 0ABh, 0AEh, 03Ah, 00Ah, 0A4h, 0A2h, 0A8h, 0A6h, 0A5h, 0ADh, 0A8h, 0A5h, 00Ah, 0ABh
        db 0A5h, 0A2h, 0A0h, 0EFh, 00Ah, 0AFh, 0E0h, 0A0h, 0A2h, 0A0h, 0EFh, 00Ah, 0AAh, 0AEh, 0ABh, 0A5h
        db 0E1h, 0AEh, 00Ah, 0E1h, 0E0h, 0A5h, 0A4h, 0ADh, 0EFh, 0EFh, 000h
t_jtitle:
        db 084h, 0A6h, 0AEh, 0A9h, 0E1h, 0E2h, 0A8h, 0AAh, 0A8h, 03Ah, 020h, 0AFh, 0E0h, 0AEh, 0A2h, 0A5h
        db 0E0h, 0AAh, 0A0h, 000h
t_jports:
        db 030h, 045h, 068h, 00Ah, 030h, 046h, 068h, 00Ah, 032h, 045h, 068h, 00Ah, 032h, 046h, 068h, 00Ah
        db 032h, 037h, 068h, 00Ah, 04Ah, 031h, 00Ah, 04Ah, 032h, 000h
t_jleg:
        db 042h, 041h, 02Eh, 02Eh, 019h, 018h, 01Bh, 01Ah, 000h
t_jhelp:
        db 08Dh, 0A0h, 0A6h, 0ACh, 0A8h, 0E2h, 0A5h, 020h, 0A2h, 020h, 0AAh, 0A0h, 0A6h, 0A4h, 0E3h, 0EEh
        db 020h, 0E1h, 0E2h, 0AEh, 0E0h, 0AEh, 0ADh, 0E3h, 020h, 0A8h, 020h, 0AEh, 0A1h, 0A5h, 020h, 0AAh
        db 0ADh, 0AEh, 0AFh, 0AAh, 0A8h, 020h, 028h, 0AEh, 0A4h, 0ADh, 0AEh, 0A3h, 0AEh, 020h, 0A4h, 0A6h
        db 0AEh, 0A9h, 0E1h, 0E2h, 0A8h, 0AAh, 0A0h, 029h, 02Eh, 00Ah, 080h, 090h, 032h, 020h, 02Dh, 020h
        db 0A7h, 0A0h, 0AAh, 0AEh, 0ADh, 0E7h, 0A8h, 0E2h, 0ECh, 02Eh, 00Ah, 04Ah, 031h, 02Ch, 020h, 04Ah
        db 032h, 03Ah, 020h, 0A5h, 0A4h, 0A8h, 0ADh, 0A8h, 0E6h, 0EBh, 020h, 02Dh, 020h, 0E7h, 0E2h, 0AEh
        db 020h, 0A5h, 0E9h, 0A5h, 020h, 0ADh, 0A5h, 020h, 0ADh, 0A0h, 0A6h, 0A0h, 0E2h, 0AEh, 000h
n_kbd:
        db 08Ah, 0ABh, 0A0h, 0A2h, 0A8h, 0A0h, 0E2h, 0E3h, 0E0h, 0A0h, 000h
n_sn7:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 082h, 088h, 035h, 033h, 02Ch, 020h
        db 0AAh, 0A0h, 0ADh, 0A0h, 0ABh, 020h, 031h, 000h
n_sn8:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 03Ah, 020h, 082h, 088h, 035h, 033h, 02Ch, 020h
        db 0AAh, 0A0h, 0ADh, 0A0h, 0ABh, 020h, 032h, 000h
n_fdw:
        db 087h, 0A0h, 0AFh, 0A8h, 0E1h, 0ECh, 020h, 0ADh, 0A0h, 020h, 0A4h, 0A8h, 0E1h, 0AAh, 0A5h, 0E2h
        db 0E3h, 000h
t_wtitle:
        db 087h, 0A0h, 0AFh, 0A8h, 0E1h, 0ECh, 020h, 0E1h, 0A5h, 0AAh, 0E2h, 0AEh, 0E0h, 0A0h, 020h, 0ADh
        db 0A0h, 020h, 0A4h, 0A8h, 0E1h, 0AAh, 0A5h, 0E2h, 0E3h, 000h
t_wwarn:
        db 08Fh, 0A8h, 0E8h, 0A5h, 0E2h, 020h, 0A2h, 020h, 0A4h, 0AEh, 0E0h, 0AEh, 0A6h, 0AAh, 0E3h, 020h
        db 032h, 02Ch, 020h, 0E1h, 0A5h, 0AAh, 0E2h, 0AEh, 0E0h, 020h, 035h, 020h, 0A4h, 0A8h, 0E1h, 0AAh
        db 0AEh, 0A2h, 0AEh, 0A4h, 0A0h, 020h, 041h, 020h, 0A8h, 020h, 0A2h, 0AEh, 0A7h, 0A2h, 0E0h, 0A0h
        db 0E9h, 0A0h, 0A5h, 0E2h, 020h, 0A2h, 0E1h, 0A5h, 020h, 0AAh, 0A0h, 0AAh, 00Ah, 0A1h, 0EBh, 0ABh
        db 0AEh, 02Eh, 020h, 08Dh, 0E3h, 0A6h, 0ADh, 0A0h, 020h, 0A4h, 0A8h, 0E1h, 0AAh, 0A5h, 0E2h, 0A0h
        db 02Eh, 00Ah, 00Ah, 082h, 08Ah, 020h, 02Dh, 020h, 0ADh, 0A0h, 0E7h, 0A0h, 0E2h, 0ECh, 00Ah, 080h
        db 090h, 032h, 020h, 02Dh, 020h, 0AEh, 0E2h, 0ACh, 0A5h, 0ADh, 0A0h, 000h
s_run:
        db 0A8h, 0A4h, 0A5h, 0E2h, 02Eh, 02Eh, 02Eh, 000h
t_sum1:
        db 088h, 0E2h, 0AEh, 0A3h, 03Ah, 020h, 08Eh, 08Ah, 020h, 000h
t_sum2:
        db 020h, 020h, 08Eh, 098h, 020h, 000h
t_sum3:
        db 020h, 020h, 0ADh, 0A5h, 0E2h, 020h, 000h
t_ktitle:
        db 08Ah, 0ABh, 0A0h, 0A2h, 0A8h, 0A0h, 0E2h, 0E3h, 0E0h, 0A0h, 03Ah, 020h, 0AAh, 0A0h, 0E0h, 0E2h
        db 0A0h, 020h, 0ADh, 0A0h, 0A6h, 0A0h, 0E2h, 0EBh, 0E5h, 020h, 0AAh, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h
        db 000h
t_khelp:
        db 08Dh, 0A0h, 0A6h, 0A8h, 0ACh, 0A0h, 0A9h, 0E2h, 0A5h, 020h, 0AAh, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h
        db 0A8h, 03Ah, 020h, 0ADh, 0A0h, 0A6h, 0A0h, 0E2h, 0A0h, 0EFh, 020h, 0AFh, 0AEh, 0EFh, 0A2h, 0A8h
        db 0E2h, 0E1h, 0EFh, 020h, 0ADh, 0A0h, 020h, 0AAh, 0A0h, 0E0h, 0E2h, 0A5h, 02Eh, 020h, 02Ah, 020h
        db 02Dh, 020h, 0A4h, 0A5h, 0E0h, 0A6h, 0A8h, 0E2h, 0A5h, 00Ah, 0E1h, 0A5h, 0A9h, 0E7h, 0A0h, 0E1h
        db 02Eh, 020h, 080h, 090h, 032h, 020h, 02Dh, 020h, 0A7h, 0A0h, 0AAh, 0AEh, 0ADh, 0E7h, 0A8h, 0E2h
        db 0ECh, 000h
n_net:
        db 091h, 0A5h, 0E2h, 0ECh, 020h, 057h, 069h, 02Dh, 046h, 069h, 020h, 0A8h, 020h, 054h, 04Ch, 053h
        db 000h
n_dbuf:
        db 084h, 0A2h, 0AEh, 0A9h, 0ADh, 0AEh, 0A9h, 020h, 0A1h, 0E3h, 0E4h, 0A5h, 0E0h, 020h, 056h, 047h
        db 041h, 000h
t_dbtitle:
        db 084h, 0A2h, 0AEh, 0A9h, 0ADh, 0AEh, 0A9h, 020h, 0A1h, 0E3h, 0E4h, 0A5h, 0E0h, 03Ah, 020h, 0AFh
        db 0E0h, 0AEh, 0A2h, 0A5h, 0E0h, 0AAh, 0A0h, 020h, 0ADh, 0A0h, 020h, 0A3h, 0ABh, 0A0h, 0A7h, 000h
t_dbhelp:
        db 082h, 08Ah, 020h, 02Dh, 020h, 0ADh, 0A0h, 0E7h, 0A0h, 0E2h, 0ECh, 02Eh, 020h, 084h, 0A0h, 0ABh
        db 0ECh, 0E8h, 0A5h, 020h, 0A1h, 0A5h, 0A3h, 0E3h, 0E2h, 020h, 0AFh, 0AEh, 0ABh, 0AEh, 0E1h, 0EBh
        db 02Eh, 020h, 031h, 020h, 02Dh, 020h, 0A2h, 0AAh, 0ABh, 0EEh, 0E7h, 0A8h, 0E2h, 0ECh, 02Fh, 0A2h
        db 0EBh, 0AAh, 0ABh, 0EEh, 0E7h, 0A8h, 0E2h, 0ECh, 00Ah, 0A1h, 0E3h, 0E4h, 0A5h, 0E0h, 03Ah, 020h
        db 0A1h, 0AEh, 0E0h, 0A4h, 0EEh, 0E0h, 020h, 0A7h, 0A5h, 0ABh, 0A5h, 0ADh, 0EBh, 0A9h, 020h, 02Dh
        db 020h, 0A2h, 0AAh, 0ABh, 0EEh, 0E7h, 0A5h, 0ADh, 02Ch, 020h, 0AAh, 0E0h, 0A0h, 0E1h, 0ADh, 0EBh
        db 0A9h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0AAh, 0ABh, 0EEh, 0E7h, 0A5h, 0ADh, 020h, 028h, 0E0h, 0A2h
        db 0A5h, 0E2h, 00Ah, 0AAh, 0A0h, 0A4h, 0E0h, 029h, 02Eh, 020h, 082h, 08Ah, 020h, 02Dh, 020h, 0E7h
        db 0A8h, 0E1h, 0E2h, 0AEh, 02Ch, 020h, 080h, 090h, 032h, 020h, 02Dh, 020h, 0E0h, 0A2h, 0A5h, 0E2h
        db 02Eh, 000h
n_bl:
        db 081h, 0ABh, 0A8h, 0E2h, 0E2h, 0A5h, 0E0h, 03Ah, 020h, 0E0h, 0A8h, 0E1h, 0AEh, 0A2h, 0A0h, 0ADh
        db 0A8h, 0A5h, 000h
t_bltitle:
        db 081h, 0ABh, 0A8h, 0E2h, 0E2h, 0A5h, 0E0h, 03Ah, 020h, 0E1h, 0ABh, 0A5h, 0A2h, 0A0h, 020h, 0E0h
        db 0AEh, 0A4h, 0ADh, 0AEh, 0A9h, 020h, 0E2h, 0A5h, 0AAh, 0E1h, 0E2h, 02Ch, 020h, 0E1h, 0AFh, 0E0h
        db 0A0h, 0A2h, 0A0h, 020h, 0E2h, 0AEh, 0E2h, 020h, 0A6h, 0A5h, 020h, 0E7h, 0A5h, 0E0h, 0A5h, 0A7h
        db 020h, 045h, 053h, 050h, 000h
t_bhint:
        db 082h, 08Ah, 020h, 02Dh, 020h, 0E1h, 0AEh, 0A2h, 0AFh, 0A0h, 0A4h, 0A0h, 0A5h, 0E2h, 020h, 020h
        db 020h, 080h, 090h, 032h, 020h, 02Dh, 020h, 0ADh, 0A5h, 020h, 0E1h, 0AEh, 0A2h, 0AFh, 0A0h, 0A4h
        db 0A0h, 0A5h, 0E2h, 020h, 020h, 020h, 08Fh, 091h, 020h, 02Dh, 020h, 0A5h, 0E9h, 0A5h, 020h, 0E0h
        db 0A0h, 0A7h, 000h
t_bnat:
        db 090h, 0AEh, 0A4h, 0ADh, 0AEh, 0A9h, 020h, 0E2h, 0A5h, 0AAh, 0E1h, 0E2h, 000h
t_bblit:
        db 081h, 0ABh, 0A8h, 0E2h, 0E2h, 0A5h, 0E0h, 020h, 045h, 053h, 050h, 000h
t_bs0:
        db 080h, 081h, 082h, 083h, 084h, 085h, 086h, 087h, 088h, 08Ah, 08Bh, 08Ch, 08Dh, 08Eh, 020h, 030h
        db 031h, 032h, 033h, 034h, 035h, 000h
t_bs1:
        db 0A0h, 0A1h, 0A2h, 0A3h, 0A4h, 0A5h, 0A6h, 0A7h, 0A8h, 0AAh, 0ABh, 0ACh, 0ADh, 0AEh, 020h, 036h
        db 037h, 038h, 039h, 000h
t_bres1:
        db 090h, 0AEh, 0A4h, 0ADh, 0AEh, 0A9h, 020h, 0E2h, 0A5h, 0AAh, 0E1h, 0E2h, 02Ch, 020h, 0AAh, 0A0h
        db 0A4h, 0E0h, 0AEh, 0A2h, 03Ah, 020h, 000h
t_bres2:
        db 081h, 0ABh, 0A8h, 0E2h, 0E2h, 0A5h, 0E0h, 020h, 0A2h, 0EBh, 0A4h, 0A0h, 0ABh, 02Ch, 020h, 0AAh
        db 0A0h, 0A4h, 0E0h, 0AEh, 0A2h, 03Ah, 020h, 000h
t_bres3:
        db 0A4h, 0AEh, 0E8h, 0ABh, 0AEh, 020h, 0A4h, 0AEh, 020h, 045h, 053h, 050h, 03Ah, 020h, 000h
