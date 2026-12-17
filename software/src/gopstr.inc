; Сделано tools/mkstr.py из sw/gopstr.txt. Не править руками.
v_bar1:
        db 080h, 0A4h, 0E0h, 0A5h, 0E1h, 000h
v_bar2:
        db 082h, 0A8h, 0A4h, 000h
v_bar3:
        db 091h, 0AFh, 0E0h, 0A0h, 0A2h, 0AAh, 0A0h, 000h
v_m11:
        db 08Eh, 0E2h, 0AAh, 0E0h, 0EBh, 0E2h, 0ECh, 020h, 0A0h, 0A4h, 0E0h, 0A5h, 0E1h, 02Eh, 02Eh, 02Eh
        db 020h, 020h, 020h, 020h, 020h, 020h, 093h, 091h, 02Bh, 032h, 000h
v_m12:
        db 087h, 0A0h, 0AAh, 0ABh, 0A0h, 0A4h, 0AAh, 0A8h, 02Eh, 02Eh, 02Eh, 000h
v_m13:
        db 084h, 0AEh, 0ACh, 0AEh, 0A9h, 000h
v_m14:
        db 08Dh, 0A0h, 0A7h, 0A0h, 0A4h, 020h, 020h, 020h, 020h, 020h, 020h, 020h, 020h, 020h, 020h, 020h
        db 020h, 020h, 020h, 020h, 020h, 020h, 087h, 081h, 000h
v_m15:
        db 08Eh, 0A1h, 0ADh, 0AEh, 0A2h, 0A8h, 0E2h, 0ECh, 000h
v_m16:
        db 091h, 0AEh, 0E5h, 0E0h, 0A0h, 0ADh, 0A8h, 0E2h, 0ECh, 020h, 0A2h, 020h, 0E4h, 0A0h, 0A9h, 0ABh
        db 02Eh, 02Eh, 02Eh, 020h, 020h, 020h, 093h, 091h, 02Bh, 033h, 000h
v_m17:
        db 08Fh, 0E0h, 0A5h, 0E0h, 0A2h, 0A0h, 0E2h, 0ECh, 020h, 020h, 020h, 020h, 020h, 020h, 020h, 020h
        db 020h, 020h, 020h, 020h, 020h, 020h, 093h, 091h, 02Bh, 034h, 000h
v_m18:
        db 082h, 0EBh, 0E5h, 0AEh, 0A4h, 020h, 0A2h, 020h, 08Eh, 091h, 020h, 020h, 020h, 020h, 020h, 020h
        db 020h, 020h, 020h, 020h, 020h, 020h, 093h, 091h, 02Bh, 051h, 000h
v_m21:
        db 08Ah, 0AEh, 0A4h, 0A8h, 0E0h, 0AEh, 0A2h, 0AAh, 0A0h, 020h, 038h, 020h, 0A1h, 0A8h, 0E2h, 02Eh
        db 02Eh, 02Eh, 000h
v_m31:
        db 08Ah, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h, 0A8h, 02Eh, 02Eh, 02Eh, 020h, 020h, 020h, 020h, 020h, 020h
        db 020h, 020h, 020h, 020h, 020h, 020h, 093h, 091h, 02Bh, 031h, 000h
v_m32:
        db 08Eh, 020h, 0AFh, 0E0h, 0AEh, 0A3h, 0E0h, 0A0h, 0ACh, 0ACh, 0A5h, 000h
v_taddr:
        db 080h, 0A4h, 0E0h, 0A5h, 0E1h, 03Ah, 020h, 0E5h, 0AEh, 0E1h, 0E2h, 05Bh, 03Ah, 0AFh, 0AEh, 0E0h
        db 0E2h, 05Dh, 05Bh, 02Fh, 0E2h, 0A8h, 0AFh, 020h, 0AFh, 0E3h, 0E2h, 0ECh, 05Dh, 000h
v_tbm:
        db 087h, 0A0h, 0AAh, 0ABh, 0A0h, 0A4h, 0AAh, 0A8h, 000h
v_nobm:
        db 087h, 0A0h, 0AAh, 0ABh, 0A0h, 0A4h, 0AEh, 0AAh, 020h, 0ADh, 0A5h, 0E2h, 03Ah, 020h, 0E1h, 0E2h
        db 0E0h, 0AEh, 0AAh, 0A8h, 020h, 022h, 0A0h, 0A4h, 0E0h, 0A5h, 0E1h, 020h, 0ADh, 0A0h, 0A7h, 0A2h
        db 0A0h, 0ADh, 0A8h, 0A5h, 022h, 00Ah, 0A2h, 020h, 047h, 04Fh, 050h, 048h, 045h, 052h, 02Eh, 049h
        db 04Eh, 049h, 02Ch, 020h, 0AFh, 0A5h, 0E0h, 0A2h, 0A0h, 0EFh, 020h, 02Dh, 020h, 0A4h, 0AEh, 0ACh
        db 0AEh, 0A9h, 000h
v_tcs:
        db 08Ah, 0AEh, 0A4h, 0A8h, 0E0h, 0AEh, 0A2h, 0AAh, 0A0h, 020h, 038h, 020h, 0A1h, 0A8h, 0E2h, 000h
v_cs1:
        db 043h, 050h, 031h, 032h, 035h, 031h, 000h
v_cs2:
        db 04Bh, 04Fh, 049h, 038h, 02Dh, 052h, 000h
v_cs3:
        db 043h, 050h, 038h, 036h, 036h, 000h
v_turl:
        db 091h, 0E1h, 0EBh, 0ABh, 0AAh, 0A0h, 020h, 0ADh, 0A5h, 020h, 0ADh, 0A0h, 020h, 047h, 06Fh, 070h
        db 068h, 065h, 072h, 000h
v_ttel:
        db 054h, 065h, 06Ch, 06Eh, 065h, 074h, 000h
v_tel:
        db 09Dh, 0E2h, 0AEh, 020h, 074h, 065h, 06Ch, 06Eh, 065h, 074h, 020h, 02Dh, 020h, 0A2h, 020h, 054h
        db 045h, 052h, 04Dh, 02Eh, 043h, 04Fh, 04Dh, 03Ah, 020h, 041h, 054h, 044h, 054h, 000h
v_tkeys:
        db 08Ah, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h, 0A8h, 000h
v_keys:
        db 082h, 0A2h, 0A5h, 0E0h, 0E5h, 02Ch, 020h, 0A2h, 0ADh, 0A8h, 0A7h, 020h, 02Dh, 020h, 0AFh, 0E3h
        db 0ADh, 0AAh, 0E2h, 020h, 0ACh, 0A5h, 0ADh, 0EEh, 020h, 0A8h, 0ABh, 0A8h, 020h, 0E1h, 0E2h, 0E0h
        db 0AEh, 0AAh, 0A0h, 03Bh, 020h, 0E6h, 0A8h, 0E4h, 0E0h, 0EBh, 020h, 02Dh, 020h, 0AFh, 0E3h, 0ADh
        db 0AAh, 0E2h, 020h, 0AFh, 0AEh, 020h, 0ADh, 0AEh, 0ACh, 0A5h, 0E0h, 0E3h, 00Ah, 082h, 0ABh, 0A5h
        db 0A2h, 0AEh, 02Ch, 020h, 0A2h, 0AFh, 0E0h, 0A0h, 0A2h, 0AEh, 020h, 02Dh, 020h, 0E1h, 0E2h, 0E0h
        db 0A0h, 0ADh, 0A8h, 0E6h, 0A0h, 03Bh, 020h, 048h, 06Fh, 06Dh, 065h, 02Ch, 020h, 091h, 092h, 090h
        db 020h, 02Dh, 020h, 0ADh, 0A0h, 0E7h, 0A0h, 0ABh, 0AEh, 02Ch, 020h, 0AAh, 0AEh, 0ADh, 0A5h, 0E6h
        db 00Ah, 082h, 08Ah, 020h, 02Dh, 020h, 0AEh, 0E2h, 0AAh, 0E0h, 0EBh, 0E2h, 0ECh, 03Bh, 020h, 087h
        db 081h, 020h, 02Dh, 020h, 0ADh, 0A0h, 0A7h, 0A0h, 0A4h, 00Ah, 080h, 090h, 032h, 020h, 02Dh, 020h
        db 0AFh, 0E0h, 0A5h, 0E0h, 0A2h, 0A0h, 0E2h, 0ECh, 020h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0AAh
        db 0E3h, 020h, 0A8h, 0ABh, 0A8h, 020h, 0ADh, 0A0h, 0A7h, 0A0h, 0A4h, 00Ah, 093h, 091h, 02Bh, 032h
        db 020h, 02Dh, 020h, 0A0h, 0A4h, 0E0h, 0A5h, 0E1h, 03Bh, 020h, 093h, 091h, 02Bh, 033h, 020h, 02Dh
        db 020h, 0E1h, 0AEh, 0E5h, 0E0h, 0A0h, 0ADh, 0A8h, 0E2h, 0ECh, 020h, 0A2h, 020h, 0E4h, 0A0h, 0A9h
        db 0ABh, 00Ah, 093h, 091h, 02Bh, 034h, 020h, 02Dh, 020h, 0AFh, 0E0h, 0A5h, 0E0h, 0A2h, 0A0h, 0E2h
        db 0ECh, 03Bh, 020h, 093h, 091h, 02Bh, 035h, 020h, 02Dh, 020h, 0ACh, 0A5h, 0ADh, 0EEh, 03Bh, 020h
        db 093h, 091h, 02Bh, 031h, 020h, 02Dh, 020h, 0EDh, 0E2h, 0A0h, 020h, 0E1h, 0AFh, 0E0h, 0A0h, 0A2h
        db 0AAh, 0A0h, 00Ah, 093h, 091h, 02Bh, 051h, 020h, 02Dh, 020h, 0A2h, 020h, 08Eh, 091h, 00Ah, 08Ch
        db 0EBh, 0E8h, 0ECh, 03Ah, 020h, 0ABh, 0A5h, 0A2h, 0A0h, 0EFh, 020h, 02Dh, 020h, 0AEh, 0E2h, 0AAh
        db 0E0h, 0EBh, 0E2h, 0ECh, 02Ch, 020h, 0E1h, 0E0h, 0A5h, 0A4h, 0ADh, 0EFh, 0EFh, 020h, 0A8h, 020h
        db 022h, 03Ch, 022h, 020h, 0A2h, 0ADh, 0A8h, 0A7h, 0E3h, 020h, 02Dh, 020h, 0ADh, 0A0h, 0A7h, 0A0h
        db 0A4h, 02Ch, 00Ah, 0AAh, 0AEh, 0ABh, 0A5h, 0E1h, 0AEh, 020h, 02Dh, 020h, 0ABh, 0A8h, 0E1h, 0E2h
        db 0A0h, 0E2h, 0ECh, 02Ch, 020h, 0AFh, 0E0h, 0A0h, 0A2h, 0A0h, 0EFh, 020h, 02Dh, 020h, 0ACh, 0A5h
        db 0ADh, 0EEh, 00Ah, 08Ch, 0A5h, 0E2h, 0AAh, 0A8h, 03Ah, 020h, 044h, 049h, 052h, 020h, 0ACh, 0A5h
        db 0ADh, 0EEh, 02Ch, 020h, 054h, 058h, 054h, 020h, 0E2h, 0A5h, 0AAh, 0E1h, 0E2h, 02Ch, 020h, 041h
        db 053h, 04Bh, 020h, 0AFh, 0AEh, 0A8h, 0E1h, 0AAh, 02Ch, 00Ah, 042h, 049h, 04Eh, 020h, 049h, 04Dh
        db 047h, 020h, 053h, 04Eh, 044h, 020h, 044h, 04Fh, 043h, 020h, 02Dh, 020h, 0E4h, 0A0h, 0A9h, 0ABh
        db 020h, 0ADh, 0A0h, 020h, 0A4h, 0A8h, 0E1h, 0AAh, 000h
v_tabout:
        db 08Eh, 020h, 0AFh, 0E0h, 0AEh, 0A3h, 0E0h, 0A0h, 0ACh, 0ACh, 0A5h, 000h
v_about:
        db 047h, 04Fh, 050h, 048h, 045h, 052h, 020h, 02Dh, 020h, 047h, 06Fh, 070h, 068h, 065h, 072h, 02Dh
        db 0AAh, 0ABh, 0A8h, 0A5h, 0ADh, 0E2h, 020h, 057h, 069h, 02Dh, 046h, 069h, 020h, 0ACh, 0AEh, 0A4h
        db 0A5h, 0ACh, 0A0h, 00Ah, 0AFh, 0AEh, 0E0h, 0E2h, 0EBh, 020h, 032h, 038h, 068h, 02Dh, 032h, 044h
        db 068h, 020h, 028h, 055h, 041h, 052h, 054h, 020h, 031h, 036h, 035h, 035h, 030h, 029h, 00Ah, 043h
        db 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h, 065h, 02Ch, 020h, 032h, 030h, 032h, 036h, 000h
v_sdial:
        db 0ADh, 0A0h, 0A1h, 0AEh, 0E0h, 02Eh, 02Eh, 02Eh, 000h
v_sload:
        db 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0AAh, 0A0h, 000h
v_kb:
        db 08Ah, 081h, 000h
v_shup:
        db 0AEh, 0E2h, 0A1h, 0AEh, 0A9h, 02Eh, 02Eh, 02Eh, 000h
v_sempty:
        db 0AFh, 0E3h, 0E1h, 0E2h, 0AEh, 000h
v_strunc:
        db 0AEh, 0A1h, 0E0h, 0A5h, 0A7h, 0A0h, 0ADh, 0AEh, 03Ah, 020h, 0A1h, 0AEh, 0ABh, 0ECh, 0E8h, 0A5h
        db 020h, 033h, 032h, 020h, 08Ah, 081h, 000h
v_sfail:
        db 0ADh, 0A5h, 0E2h, 020h, 0E1h, 0A2h, 0EFh, 0A7h, 0A8h, 03Ah, 000h
v_sstart:
        db 0ADh, 0A0h, 0A7h, 0A0h, 0A4h, 020h, 0ADh, 0A5h, 0AAh, 0E3h, 0A4h, 0A0h, 000h
v_badurl:
        db 0A0h, 0A4h, 0E0h, 0A5h, 0E1h, 020h, 0ADh, 0A5h, 020h, 0AFh, 0AEh, 0ADh, 0EFh, 0E2h, 000h
v_tsrch:
        db 08Fh, 0AEh, 0A8h, 0E1h, 0AAh, 000h
v_snum:
        db 0AFh, 0E3h, 0ADh, 0AAh, 0E2h, 000h
v_tfile:
        db 091h, 0AEh, 0E5h, 0E0h, 0A0h, 0ADh, 0A8h, 0E2h, 0ECh, 020h, 0AAh, 0A0h, 0AAh, 020h, 05Bh, 0A4h
        db 0A8h, 0E1h, 0AAh, 03Ah, 05Dh, 0A8h, 0ACh, 0EFh, 02Eh, 0E2h, 0A8h, 0AFh, 000h
v_fbad:
        db 0A8h, 0ACh, 0EFh, 020h, 0E4h, 0A0h, 0A9h, 0ABh, 0A0h, 020h, 0ADh, 0A5h, 020h, 0A3h, 0AEh, 0A4h
        db 0A8h, 0E2h, 0E1h, 0EFh, 000h
v_fmake:
        db 0E4h, 0A0h, 0A9h, 0ABh, 020h, 0ADh, 0A5h, 020h, 0A7h, 0A0h, 0A2h, 0A5h, 0E1h, 0E2h, 0A8h, 000h
v_ftime:
        db 0ACh, 0AEh, 0A4h, 0A5h, 0ACh, 020h, 0ACh, 0AEh, 0ABh, 0E7h, 0A8h, 0E2h, 02Ch, 020h, 0AEh, 0E2h
        db 0ACh, 0A5h, 0ADh, 0A0h, 000h
v_fcan:
        db 0AEh, 0E2h, 0ACh, 0A5h, 0ADh, 0A5h, 0ADh, 0AEh, 000h
v_fdisk:
        db 0AEh, 0E8h, 0A8h, 0A1h, 0AAh, 0A0h, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A8h, 020h, 0ADh, 0A0h
        db 020h, 0A4h, 0A8h, 0E1h, 0AAh, 000h
v_fok:
        db 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A0h, 0ADh, 000h
