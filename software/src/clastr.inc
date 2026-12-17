; Сделано tools/mkstr.py из sw/clastr.txt. Не править руками.
v_bar1:
        db 090h, 0A0h, 0A7h, 0A3h, 0AEh, 0A2h, 0AEh, 0E0h, 000h
v_bar2:
        db 091h, 0AFh, 0E0h, 0A0h, 0A2h, 0AAh, 0A0h, 000h
v_m11:
        db 08Dh, 0AEh, 0A2h, 0EBh, 0A9h, 020h, 0E0h, 0A0h, 0A7h, 0A3h, 0AEh, 0A2h, 0AEh, 0E0h, 020h, 020h
        db 020h, 020h, 020h, 020h, 020h, 093h, 091h, 02Bh, 04Ch, 000h
v_m12:
        db 08Fh, 0E0h, 0A5h, 0E0h, 0A2h, 0A0h, 0E2h, 0ECh, 020h, 0AEh, 0E2h, 0A2h, 0A5h, 0E2h, 020h, 020h
        db 020h, 020h, 020h, 020h, 020h, 093h, 091h, 02Bh, 034h, 000h
v_m13:
        db 082h, 0EBh, 0E5h, 0AEh, 0A4h, 020h, 0A2h, 020h, 08Eh, 091h, 020h, 020h, 020h, 020h, 020h, 020h
        db 020h, 020h, 020h, 020h, 020h, 093h, 091h, 02Bh, 051h, 000h
v_m21:
        db 08Ah, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h, 0A8h, 02Eh, 02Eh, 02Eh, 020h, 020h, 020h, 020h, 020h, 020h
        db 020h, 020h, 020h, 020h, 020h, 093h, 091h, 02Bh, 031h, 000h
v_m22:
        db 08Eh, 020h, 0AFh, 0E0h, 0AEh, 0A3h, 0E0h, 0A0h, 0ACh, 0ACh, 0A5h, 000h
v_sidle:
        db 0A3h, 0AEh, 0E2h, 0AEh, 0A2h, 000h
v_sdial:
        db 0E1h, 0AEh, 0A5h, 0A4h, 0A8h, 0ADh, 0A5h, 0ADh, 0A8h, 0A5h, 02Eh, 02Eh, 02Eh, 000h
v_swait:
        db 0AEh, 0E2h, 0A2h, 0A5h, 0E7h, 0A0h, 0A5h, 0E2h, 02Eh, 02Eh, 02Eh, 000h
v_back:
        db 0ADh, 0A0h, 0A7h, 0A0h, 0A4h, 000h
v_tkeys:
        db 08Ah, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h, 0A8h, 000h
v_keys:
        db 082h, 08Ah, 020h, 02Dh, 020h, 0E1h, 0AFh, 0E0h, 0AEh, 0E1h, 0A8h, 0E2h, 0ECh, 03Bh, 020h, 080h
        db 090h, 032h, 020h, 02Dh, 020h, 0E1h, 0E2h, 0A5h, 0E0h, 0A5h, 0E2h, 0ECh, 020h, 0E1h, 0E2h, 0E0h
        db 0AEh, 0AAh, 0E3h, 00Ah, 082h, 0ABh, 0A5h, 0A2h, 0AEh, 02Ch, 020h, 0A2h, 0AFh, 0E0h, 0A0h, 0A2h
        db 0AEh, 02Ch, 020h, 048h, 06Fh, 06Dh, 065h, 02Ch, 020h, 087h, 081h, 02Ch, 020h, 091h, 092h, 090h
        db 020h, 02Dh, 020h, 0AFh, 0E0h, 0A0h, 0A2h, 0AAh, 0A0h, 00Ah, 082h, 0A2h, 0A5h, 0E0h, 0E5h, 02Ch
        db 020h, 0A2h, 0ADh, 0A8h, 0A7h, 020h, 02Dh, 020h, 0A8h, 0E1h, 0E2h, 0AEh, 0E0h, 0A8h, 0EFh, 020h
        db 0A2h, 0A2h, 0AEh, 0A4h, 0A0h, 00Ah, 093h, 091h, 02Bh, 0A2h, 0A2h, 0A5h, 0E0h, 0E5h, 02Ch, 020h
        db 0A2h, 0ADh, 0A8h, 0A7h, 020h, 02Dh, 020h, 0ABh, 0A5h, 0ADh, 0E2h, 0A0h, 020h, 0ADh, 0A0h, 0A7h
        db 0A0h, 0A4h, 020h, 0A8h, 020h, 0A2h, 0AFh, 0A5h, 0E0h, 0F1h, 0A4h, 020h, 0ADh, 0A0h, 020h, 0E1h
        db 0E2h, 0E0h, 0AEh, 0AAh, 0E3h, 00Ah, 093h, 091h, 02Bh, 0A2h, 0ABh, 0A5h, 0A2h, 0AEh, 02Ch, 020h
        db 0A2h, 0AFh, 0E0h, 0A0h, 0A2h, 0AEh, 020h, 02Dh, 020h, 0ADh, 0A0h, 020h, 0E1h, 0E2h, 0E0h, 0A0h
        db 0ADh, 0A8h, 0E6h, 0E3h, 00Ah, 093h, 091h, 02Bh, 04Ch, 020h, 02Dh, 020h, 0ADh, 0AEh, 0A2h, 0EBh
        db 0A9h, 020h, 0E0h, 0A0h, 0A7h, 0A3h, 0AEh, 0A2h, 0AEh, 0E0h, 03Bh, 020h, 093h, 091h, 02Bh, 034h
        db 020h, 02Dh, 020h, 0AFh, 0E0h, 0A5h, 0E0h, 0A2h, 0A0h, 0E2h, 0ECh, 020h, 0AEh, 0E2h, 0A2h, 0A5h
        db 0E2h, 00Ah, 093h, 091h, 02Bh, 035h, 020h, 02Dh, 020h, 0ACh, 0A5h, 0ADh, 0EEh, 03Bh, 020h, 093h
        db 091h, 02Bh, 031h, 020h, 02Dh, 020h, 0EDh, 0E2h, 0A0h, 020h, 0E1h, 0AFh, 0E0h, 0A0h, 0A2h, 0AAh
        db 0A0h, 03Bh, 020h, 093h, 091h, 02Bh, 051h, 020h, 02Dh, 020h, 0A2h, 020h, 08Eh, 091h, 000h
v_tabout:
        db 08Eh, 020h, 0AFh, 0E0h, 0AEh, 0A3h, 0E0h, 0A0h, 0ACh, 0ACh, 0A5h, 000h
v_about:
        db 043h, 04Ch, 041h, 055h, 044h, 045h, 020h, 02Dh, 020h, 0E0h, 0A0h, 0A7h, 0A3h, 0AEh, 0A2h, 0AEh
        db 0E0h, 020h, 0E1h, 020h, 043h, 06Ch, 061h, 075h, 064h, 065h, 020h, 028h, 041h, 06Eh, 074h, 068h
        db 072h, 06Fh, 070h, 069h, 063h, 029h, 00Ah, 0E7h, 0A5h, 0E0h, 0A5h, 0A7h, 020h, 057h, 069h, 02Dh
        db 046h, 069h, 020h, 0ACh, 0AEh, 0A4h, 0A5h, 0ACh, 02Ch, 020h, 0AFh, 0AEh, 0E0h, 0E2h, 0EBh, 020h
        db 032h, 038h, 068h, 02Dh, 032h, 044h, 068h, 00Ah, 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h
        db 065h, 02Ch, 020h, 032h, 030h, 032h, 036h, 000h
v_nokey:
        db 08Dh, 0A5h, 0E2h, 020h, 0AAh, 0ABh, 0EEh, 0E7h, 0A0h, 03Ah, 020h, 0E1h, 0E2h, 0E0h, 0AEh, 0AAh
        db 0A0h, 020h, 04Bh, 045h, 059h, 020h, 073h, 06Bh, 02Dh, 061h, 06Eh, 074h, 02Dh, 02Eh, 02Eh, 02Eh
        db 020h, 0A2h, 020h, 043h, 04Ch, 041h, 055h, 044h, 045h, 02Eh, 049h, 04Eh, 049h, 000h
v_hello:
        db 091h, 0AFh, 0E0h, 0A0h, 0E8h, 0A8h, 0A2h, 0A0h, 0A9h, 0E2h, 0A5h, 020h, 0A8h, 020h, 0A6h, 0ACh
        db 0A8h, 0E2h, 0A5h, 020h, 082h, 08Ah, 02Eh, 020h, 093h, 091h, 02Bh, 04Ch, 020h, 02Dh, 020h, 0ADh
        db 0AEh, 0A2h, 0EBh, 0A9h, 020h, 0E0h, 0A0h, 0A7h, 0A3h, 0AEh, 0A2h, 0AEh, 0E0h, 02Ch, 020h, 093h
        db 091h, 02Bh, 031h, 020h, 02Dh, 020h, 0AAh, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h, 0A8h, 000h
v_busy:
        db 084h, 0AEh, 0A6h, 0A4h, 0A8h, 0E2h, 0A5h, 0E1h, 0ECh, 020h, 0AEh, 0E2h, 0A2h, 0A5h, 0E2h, 0A0h
        db 020h, 0A8h, 0ABh, 0A8h, 020h, 0AFh, 0E0h, 0A5h, 0E0h, 0A2h, 0A8h, 0E2h, 0A5h, 03Ah, 020h, 093h
        db 091h, 02Bh, 034h, 000h
v_new:
        db 08Dh, 0AEh, 0A2h, 0EBh, 0A9h, 020h, 0E0h, 0A0h, 0A7h, 0A3h, 0AEh, 0A2h, 0AEh, 0E0h, 000h
v_drop:
        db 08Dh, 0A0h, 0E7h, 0A0h, 0ABh, 0AEh, 020h, 0E0h, 0A0h, 0A7h, 0A3h, 0AEh, 0A2h, 0AEh, 0E0h, 0A0h
        db 020h, 0A7h, 0A0h, 0A1h, 0EBh, 0E2h, 0AEh, 03Ah, 020h, 0ADh, 0A5h, 020h, 0A2h, 0ABh, 0A5h, 0A7h
        db 0A0h, 0A5h, 0E2h, 020h, 0A2h, 020h, 0AFh, 0A0h, 0ACh, 0EFh, 0E2h, 0ECh, 000h
v_fail:
        db 08Dh, 0A5h, 0E2h, 020h, 0E1h, 0A2h, 0EFh, 0A7h, 0A8h, 03Ah, 000h
v_noans:
        db 08Eh, 0E2h, 0A2h, 0A5h, 0E2h, 0A0h, 020h, 0ADh, 0A5h, 0E2h, 000h
v_apierr:
        db 08Eh, 0E8h, 0A8h, 0A1h, 0AAh, 0A0h, 020h, 041h, 050h, 049h, 03Ah, 000h
v_http:
        db 08Eh, 0E8h, 0A8h, 0A1h, 0AAh, 0A0h, 020h, 048h, 054h, 054h, 050h, 000h
v_again:
        db 082h, 0AEh, 0AFh, 0E0h, 0AEh, 0E1h, 020h, 0AEh, 0E1h, 0E2h, 0A0h, 0ABh, 0E1h, 0EFh, 020h, 0A2h
        db 020h, 0A8h, 0E1h, 0E2h, 0AEh, 0E0h, 0A8h, 0A8h, 020h, 0A2h, 0A2h, 0AEh, 0A4h, 0A0h, 03Ah, 020h
        db 0E1h, 0E2h, 0E0h, 0A5h, 0ABh, 0AAh, 0A0h, 020h, 0A2h, 0A2h, 0A5h, 0E0h, 0E5h, 000h
v_maxtok:
        db 08Eh, 0E2h, 0A2h, 0A5h, 0E2h, 020h, 0AEh, 0A1h, 0E0h, 0A5h, 0A7h, 0A0h, 0ADh, 03Ah, 020h, 0AAh
        db 0AEh, 0ADh, 0E7h, 0A8h, 0ABh, 0E1h, 0EFh, 020h, 06Dh, 061h, 078h, 05Fh, 074h, 06Fh, 06Bh, 065h
        db 06Eh, 073h, 000h
v_refuse:
        db 043h, 06Ch, 061h, 075h, 064h, 065h, 020h, 0ADh, 0A5h, 020h, 0E1h, 0E2h, 0A0h, 0ABh, 020h, 0AEh
        db 0E2h, 0A2h, 0A5h, 0E7h, 0A0h, 0E2h, 0ECh, 020h, 0ADh, 0A0h, 020h, 0EDh, 0E2h, 0AEh, 000h
v_cut:
        db 08Fh, 0E0h, 0A5h, 0E0h, 0A2h, 0A0h, 0ADh, 0AEh, 000h
j_b1:
        db 07Bh, 022h, 06Dh, 06Fh, 064h, 065h, 06Ch, 022h, 03Ah, 022h, 000h
j_b2:
        db 022h, 02Ch, 022h, 06Dh, 061h, 078h, 05Fh, 074h, 06Fh, 06Bh, 065h, 06Eh, 073h, 022h, 03Ah, 032h
        db 030h, 034h, 038h, 02Ch, 022h, 073h, 074h, 072h, 065h, 061h, 06Dh, 022h, 03Ah, 074h, 072h, 075h
        db 065h, 02Ch, 022h, 074h, 068h, 069h, 06Eh, 06Bh, 069h, 06Eh, 067h, 022h, 03Ah, 07Bh, 022h, 074h
        db 079h, 070h, 065h, 022h, 03Ah, 022h, 064h, 069h, 073h, 061h, 062h, 06Ch, 065h, 064h, 022h, 07Dh
        db 02Ch, 022h, 063h, 061h, 063h, 068h, 065h, 05Fh, 063h, 06Fh, 06Eh, 074h, 072h, 06Fh, 06Ch, 022h
        db 03Ah, 07Bh, 022h, 074h, 079h, 070h, 065h, 022h, 03Ah, 022h, 065h, 070h, 068h, 065h, 06Dh, 065h
        db 072h, 061h, 06Ch, 022h, 07Dh, 02Ch, 022h, 073h, 079h, 073h, 074h, 065h, 06Dh, 022h, 03Ah, 022h
        db 000h
j_sys:
        db 059h, 06Fh, 075h, 020h, 061h, 072h, 065h, 020h, 043h, 06Ch, 061h, 075h, 064h, 065h, 02Ch, 020h
        db 074h, 061h, 06Ch, 06Bh, 069h, 06Eh, 067h, 020h, 077h, 069h, 074h, 068h, 020h, 061h, 020h, 075h
        db 073h, 065h, 072h, 020h, 06Fh, 066h, 020h, 061h, 020h, 056h, 065h, 063h, 074h, 06Fh, 072h, 02Dh
        db 030h, 036h, 043h, 02Ch, 020h, 061h, 020h, 053h, 06Fh, 076h, 069h, 065h, 074h, 020h, 038h, 02Dh
        db 062h, 069h, 074h, 020h, 068h, 06Fh, 06Dh, 065h, 020h, 063h, 06Fh, 06Dh, 070h, 075h, 074h, 065h
        db 072h, 020h, 066h, 072h, 06Fh, 06Dh, 020h, 031h, 039h, 038h, 037h, 02Ch, 020h, 06Fh, 06Eh, 020h
        db 061h, 06Eh, 020h, 038h, 030h, 02Dh, 063h, 06Fh, 06Ch, 075h, 06Dh, 06Eh, 020h, 074h, 065h, 078h
        db 074h, 020h, 073h, 063h, 072h, 065h, 065h, 06Eh, 02Eh, 020h, 052h, 065h, 070h, 06Ch, 079h, 020h
        db 069h, 06Eh, 020h, 070h, 06Ch, 061h, 069h, 06Eh, 020h, 074h, 065h, 078h, 074h, 03Ah, 020h, 06Eh
        db 06Fh, 020h, 04Dh, 061h, 072h, 06Bh, 064h, 06Fh, 077h, 06Eh, 02Ch, 020h, 06Eh, 06Fh, 020h, 074h
        db 061h, 062h, 06Ch, 065h, 073h, 02Ch, 020h, 06Eh, 06Fh, 020h, 065h, 06Dh, 06Fh, 06Ah, 069h, 02Eh
        db 020h, 054h, 068h, 065h, 020h, 066h, 06Fh, 06Eh, 074h, 020h, 068h, 061h, 073h, 020h, 06Fh, 06Eh
        db 06Ch, 079h, 020h, 04Ch, 061h, 074h, 069h, 06Eh, 020h, 061h, 06Eh, 064h, 020h, 043h, 079h, 072h
        db 069h, 06Ch, 06Ch, 069h, 063h, 020h, 06Ch, 065h, 074h, 074h, 065h, 072h, 073h, 02Ch, 020h, 064h
        db 069h, 067h, 069h, 074h, 073h, 020h, 061h, 06Eh, 064h, 020h, 063h, 06Fh, 06Dh, 06Dh, 06Fh, 06Eh
        db 020h, 070h, 075h, 06Eh, 063h, 074h, 075h, 061h, 074h, 069h, 06Fh, 06Eh, 02Eh, 020h, 04Bh, 065h
        db 065h, 070h, 020h, 072h, 065h, 070h, 06Ch, 069h, 065h, 073h, 020h, 073h, 068h, 06Fh, 072h, 074h
        db 020h, 075h, 06Eh, 06Ch, 065h, 073h, 073h, 020h, 061h, 073h, 06Bh, 065h, 064h, 020h, 066h, 06Fh
        db 072h, 020h, 06Dh, 06Fh, 072h, 065h, 02Eh, 020h, 052h, 065h, 070h, 06Ch, 079h, 020h, 069h, 06Eh
        db 020h, 074h, 068h, 065h, 020h, 06Ch, 061h, 06Eh, 067h, 075h, 061h, 067h, 065h, 020h, 074h, 068h
        db 065h, 020h, 075h, 073h, 065h, 072h, 020h, 077h, 072h, 069h, 074h, 065h, 073h, 020h, 069h, 06Eh
        db 02Eh, 000h
j_b3:
        db 022h, 02Ch, 022h, 06Dh, 065h, 073h, 073h, 061h, 067h, 065h, 073h, 022h, 03Ah, 05Bh, 000h
j_b4:
        db 05Dh, 07Dh, 000h
j_user:
        db 07Bh, 022h, 072h, 06Fh, 06Ch, 065h, 022h, 03Ah, 022h, 075h, 073h, 065h, 072h, 022h, 02Ch, 022h
        db 063h, 06Fh, 06Eh, 074h, 065h, 06Eh, 074h, 022h, 03Ah, 022h, 000h
j_ass:
        db 07Bh, 022h, 072h, 06Fh, 06Ch, 065h, 022h, 03Ah, 022h, 061h, 073h, 073h, 069h, 073h, 074h, 061h
        db 06Eh, 074h, 022h, 02Ch, 022h, 063h, 06Fh, 06Eh, 074h, 065h, 06Eh, 074h, 022h, 03Ah, 022h, 000h
j_end:
        db 022h, 07Dh, 02Ch, 000h
w_delta:
        db 022h, 074h, 079h, 070h, 065h, 022h, 03Ah, 022h, 063h, 06Fh, 06Eh, 074h, 065h, 06Eh, 074h, 05Fh
        db 062h, 06Ch, 06Fh, 063h, 06Bh, 05Fh, 064h, 065h, 06Ch, 074h, 061h, 022h, 000h
w_mdelta:
        db 022h, 074h, 079h, 070h, 065h, 022h, 03Ah, 022h, 06Dh, 065h, 073h, 073h, 061h, 067h, 065h, 05Fh
        db 064h, 065h, 06Ch, 074h, 061h, 022h, 000h
w_errev:
        db 022h, 074h, 079h, 070h, 065h, 022h, 03Ah, 022h, 065h, 072h, 072h, 06Fh, 072h, 022h, 000h
w_text:
        db 022h, 074h, 065h, 078h, 074h, 022h, 03Ah, 022h, 000h
w_maxt:
        db 022h, 073h, 074h, 06Fh, 070h, 05Fh, 072h, 065h, 061h, 073h, 06Fh, 06Eh, 022h, 03Ah, 022h, 06Dh
        db 061h, 078h, 05Fh, 074h, 06Fh, 06Bh, 065h, 06Eh, 073h, 022h, 000h
w_refu:
        db 022h, 073h, 074h, 06Fh, 070h, 05Fh, 072h, 065h, 061h, 073h, 06Fh, 06Eh, 022h, 03Ah, 022h, 072h
        db 065h, 066h, 075h, 073h, 061h, 06Ch, 022h, 000h
w_msg:
        db 022h, 06Dh, 065h, 073h, 073h, 061h, 067h, 065h, 022h, 03Ah, 022h, 000h
