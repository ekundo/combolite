; Сделано tools/mkstr.py из sw/setstr.txt и sw/setstren.txt. Не править руками.
; Две таблицы одной раскладки: метки -- в tabru, ту же строку по-английски отдаёт taben.
tabru:
s_title:
        db 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h, 065h, 020h, 02Dh, 020h, 0ADh, 0A0h, 0E1h, 0E2h
        db 0E0h, 0AEh, 0A9h, 0AAh, 0A0h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0EBh, 000h
s_hint:
        db 018h, 019h, 01Bh, 01Ah, 020h, 082h, 08Ah, 020h, 0A2h, 0EBh, 0A1h, 0AEh, 0E0h, 020h, 046h, 031h
        db 020h, 0E1h, 0AFh, 0E0h, 0A0h, 0A2h, 0AAh, 0A0h, 020h, 046h, 032h, 020h, 0E3h, 0ACh, 0AEh, 0ABh
        db 0E7h, 020h, 046h, 033h, 020h, 065h, 06Eh, 067h, 020h, 046h, 034h, 020h, 0A7h, 0A0h, 0AFh, 0A8h
        db 0E1h, 0ECh, 020h, 080h, 090h, 032h, 020h, 0A2h, 0EBh, 0E5h, 0AEh, 0A4h, 000h, 000h, 000h
t_0:
        db 087h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0E7h, 0A8h, 0AAh, 000h
t_3:
        db 087h, 0A2h, 0E3h, 0AAh, 000h, 000h
t_4:
        db 093h, 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 0A0h, 000h
t_7:
        db 091h, 0A5h, 0E2h, 0ECh, 000h, 000h, 000h, 000h
t_8:
        db 082h, 0EBh, 0E5h, 0AEh, 0A4h, 000h
l_boot:
        db 088h, 0E1h, 0E2h, 0AEh, 0E7h, 0ADh, 0A8h, 0AAh, 000h
l_auto:
        db 080h, 0A2h, 0E2h, 0AEh, 0A7h, 0A0h, 0AFh, 0E3h, 0E1h, 0AAh, 020h, 0AFh, 0AEh, 0E1h, 0ABh, 0A5h
        db 020h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0AAh, 0A8h, 000h
l_kdv1:
        db 020h, 020h, 0E1h, 0A1h, 0E0h, 0AEh, 0E1h, 020h, 0A8h, 0A7h, 020h, 0AEh, 0A1h, 0E0h, 0A0h, 0A7h
        db 0A0h, 020h, 0AFh, 0AEh, 020h, 001h, 082h, 082h, 08Eh, 084h, 02Bh, 081h, 08Bh, 08Ah, 001h, 000h
        db 000h
l_kds1:
        db 020h, 020h, 0E1h, 0AEh, 0E5h, 0E0h, 0A0h, 0ADh, 0EFh, 0E2h, 0ECh, 020h, 0A2h, 020h, 0AEh, 0A1h
        db 0E0h, 0A0h, 0A7h, 000h
l_kd1:
        db 020h, 020h, 0AEh, 0A1h, 0E0h, 0A0h, 0A7h, 000h
l_sys:
        db 020h, 020h, 0E1h, 0A8h, 0E1h, 0E2h, 0A5h, 0ACh, 0ADh, 0A0h, 0EFh, 020h, 0AEh, 0A1h, 0ABh, 0A0h
        db 0E1h, 0E2h, 0ECh, 020h, 028h, 0AEh, 0A1h, 0E0h, 0A0h, 0A7h, 020h, 02Eh, 066h, 064h, 064h, 029h
        db 000h
l_ord:
        db 08Fh, 0AEh, 0E0h, 0EFh, 0A4h, 0AEh, 0AAh, 020h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0AAh, 0A8h
        db 000h
l_key:
        db 08Fh, 0E0h, 0A8h, 020h, 0E3h, 0A4h, 0A5h, 0E0h, 0A6h, 0A0h, 0ADh, 0A8h, 0A8h, 000h
l_sp:
        db 020h, 000h
l_auth:
        db 080h, 0A2h, 0E2h, 0AEh, 0E0h, 03Ah, 020h, 085h, 0A2h, 0A3h, 0A5h, 0ADh, 0A8h, 0A9h, 020h, 08Ah
        db 0E3h, 0ADh, 0A4h, 0AEh, 02Ch, 020h, 032h, 030h, 032h, 036h, 000h
l_add:
        db 084h, 0AEh, 0A1h, 0A0h, 0A2h, 0A8h, 0E2h, 0ECh, 020h, 0AFh, 0E0h, 0A0h, 0A2h, 0A8h, 0ABh, 0AEh
        db 000h
l_addr:
        db 020h, 020h, 0A4h, 0AEh, 0A1h, 0A0h, 0A2h, 0A8h, 0E2h, 0ECh, 020h, 0AFh, 0E0h, 0A0h, 0A2h, 0A8h
        db 0ABh, 0AEh, 000h
l_adddev:
        db 08Dh, 0AEh, 0A2h, 0AEh, 0A5h, 020h, 0AFh, 0E0h, 0A0h, 0A2h, 0A8h, 0ABh, 0AEh, 03Ah, 020h, 0E3h
        db 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 0AEh, 000h
l_vga:
        db 020h, 020h, 0E0h, 0A5h, 0A6h, 0A8h, 0ACh, 000h
l_v0:
        db 020h, 020h, 0AAh, 0A0h, 0ADh, 0A0h, 0ABh, 020h, 041h, 000h, 000h, 000h
l_v1:
        db 020h, 020h, 0AAh, 0A0h, 0ADh, 0A0h, 0ABh, 020h, 042h, 000h, 000h, 000h
l_v2:
        db 020h, 020h, 0AAh, 0A0h, 0ADh, 0A0h, 0ABh, 020h, 043h, 000h, 000h, 000h
l_v3:
        db 020h, 020h, 0A3h, 0E0h, 0AEh, 0ACh, 0AAh, 0AEh, 0E1h, 0E2h, 0ECh, 000h
l_v4:
        db 084h, 0A8h, 0ADh, 0A0h, 0ACh, 0A8h, 0AAh, 020h, 028h, 050h, 043h, 030h, 029h, 000h
l_v5:
        db 020h, 020h, 0ABh, 0A5h, 0A2h, 0EBh, 0A9h, 000h
l_v6:
        db 020h, 020h, 0AFh, 0E0h, 0A0h, 0A2h, 0EBh, 0A9h, 000h
l_cpy:
        db 08Ah, 0AEh, 0AFh, 0A8h, 0E0h, 0AEh, 0A2h, 0E9h, 0A8h, 0AAh, 020h, 028h, 0AFh, 0AEh, 0E0h, 0E2h
        db 020h, 033h, 045h, 068h, 029h, 000h
l_dfdc:
        db 08Dh, 083h, 08Ch, 084h, 020h, 028h, 082h, 083h, 039h, 033h, 029h, 000h, 000h, 000h
l_dk1:
        db 08Ah, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh, 020h, 031h, 030h, 068h, 000h, 000h
l_dk2:
        db 08Ah, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh, 020h, 031h, 031h, 068h, 000h, 000h
l_dide:
        db 08Dh, 086h, 08Ch, 084h, 020h, 028h, 049h, 044h, 045h, 029h, 000h, 000h, 000h, 000h, 000h, 000h
l_day:
        db 041h, 059h, 000h
l_vi53:
        db 092h, 0A0h, 0A9h, 0ACh, 0A5h, 0E0h, 000h
l_dmir:
        db 082h, 0EBh, 0E5h, 0AEh, 0A4h, 020h, 056h, 047h, 041h, 020h, 028h, 0A7h, 0A5h, 0E0h, 0AAh, 0A0h
        db 0ABh, 0AEh, 020h, 08Eh, 087h, 093h, 029h, 000h
l_dblt:
        db 020h, 020h, 0A1h, 0ABh, 0A8h, 0E2h, 0E2h, 0A5h, 0E0h, 000h
l_cable:
        db 020h, 020h, 0E8h, 0ABh, 0A5h, 0A9h, 0E4h, 020h, 08Dh, 083h, 08Ch, 084h, 000h, 000h, 000h
l_swap:
        db 020h, 020h, 0AFh, 0AEh, 0E0h, 0EFh, 0A4h, 0AEh, 0AAh, 020h, 08Dh, 083h, 08Ch, 084h, 000h
l_rdy:
        db 020h, 020h, 0A3h, 0AEh, 0E2h, 0AEh, 0A2h, 0ADh, 0AEh, 0E1h, 0E2h, 0ECh, 020h, 08Dh, 083h, 08Ch
        db 084h, 000h
l_pc:
        db 020h, 020h, 0AFh, 0E0h, 0A5h, 0A4h, 0AAh, 0AEh, 0ACh, 0AFh, 0A5h, 0ADh, 0E1h, 0A0h, 0E6h, 0A8h
        db 0EFh, 020h, 028h, 0E8h, 0A0h, 0A3h, 0AEh, 0A2h, 029h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
l_pc44:
        db 020h, 020h, 0AFh, 0E0h, 0A5h, 0A4h, 0AAh, 0AEh, 0ACh, 0AFh, 0A5h, 0ADh, 0E1h, 0A0h, 0E6h, 0A8h
        db 0EFh, 020h, 0E1h, 020h, 034h, 034h, 02Dh, 0A9h, 020h, 0A4h, 0AEh, 0E0h, 0AEh, 0A6h, 0AAh, 0A8h
        db 000h
l_vfdl:
        db 020h, 020h, 0A2h, 0A8h, 0E0h, 0E2h, 0E3h, 0A0h, 0ABh, 0ECh, 0ADh, 0EBh, 0A9h, 000h
l_vfdf:
        db 020h, 020h, 0AEh, 0A1h, 0E0h, 0A0h, 0A7h, 000h
l_dmouse:
        db 08Ch, 0EBh, 0E8h, 0ECh, 000h, 000h
l_dpcm:
        db 050h, 043h, 04Dh, 000h
l_mouse:
        db 020h, 020h, 0A4h, 0ABh, 0EFh, 020h, 0ABh, 0A5h, 0A2h, 0E8h, 0A8h, 000h, 000h, 000h
l_wifi:
        db 057h, 069h, 02Dh, 046h, 069h, 000h
l_ssid:
        db 020h, 020h, 0A8h, 0ACh, 0EFh, 020h, 0E1h, 0A5h, 0E2h, 0A8h, 000h, 000h, 000h, 000h, 000h
l_wpass:
        db 020h, 020h, 0AFh, 0A0h, 0E0h, 0AEh, 0ABh, 0ECh, 000h, 000h, 000h
l_dav:
        db 057h, 065h, 062h, 044h, 041h, 056h, 020h, 028h, 0AAh, 0A0h, 0E0h, 0E2h, 0A0h, 020h, 0AFh, 0AEh
        db 020h, 0E1h, 0A5h, 0E2h, 0A8h, 029h, 000h, 000h, 000h, 000h, 000h
l_duser:
        db 020h, 020h, 0AFh, 0AEh, 0ABh, 0ECh, 0A7h, 0AEh, 0A2h, 0A0h, 0E2h, 0A5h, 0ABh, 0ECh, 000h
l_dpass:
        db 020h, 020h, 0AFh, 0A0h, 0E0h, 0AEh, 0ABh, 0ECh, 000h, 000h, 000h
l_wkey:
        db 08Ah, 0ABh, 0EEh, 0E7h, 020h, 0A2h, 0A5h, 0A1h, 02Dh, 0A8h, 0ADh, 0E2h, 0A5h, 0E0h, 0E4h, 0A5h
        db 0A9h, 0E1h, 0A0h, 000h
l_asave:
        db 091h, 0AEh, 0E5h, 0E0h, 0A0h, 0ADh, 0A8h, 0E2h, 0ECh, 020h, 0A8h, 020h, 0A2h, 0EBh, 0A9h, 0E2h
        db 0A8h, 020h, 028h, 001h, 046h, 034h, 001h, 029h, 000h
l_acanc:
        db 082h, 0EBh, 0A9h, 0E2h, 0A8h, 020h, 0A1h, 0A5h, 0A7h, 020h, 0E1h, 0AEh, 0E5h, 0E0h, 0A0h, 0ADh
        db 0A5h, 0ADh, 0A8h, 0EFh, 020h, 028h, 001h, 080h, 090h, 032h, 001h, 029h, 000h
l_adef:
        db 087h, 0ADh, 0A0h, 0E7h, 0A5h, 0ADh, 0A8h, 0EFh, 020h, 0AFh, 0AEh, 020h, 0E3h, 0ACh, 0AEh, 0ABh
        db 0E7h, 0A0h, 0ADh, 0A8h, 0EEh, 020h, 028h, 001h, 046h, 032h, 001h, 029h, 000h
v_off:
        db 0A2h, 0EBh, 0AAh, 0ABh, 000h
v_on:
        db 0A2h, 0AAh, 0ABh, 000h
v_none:
        db 028h, 0ADh, 0A5h, 0E2h, 029h, 000h, 000h
v_wno:
        db 028h, 0ADh, 0A5h, 020h, 0A7h, 0A0h, 0A4h, 0A0h, 0ADh, 029h, 000h
v_knew:
        db 028h, 0E1h, 0AEh, 0A7h, 0A4h, 0A0h, 0E2h, 0ECh, 020h, 0ADh, 0AEh, 0A2h, 0EBh, 0A9h, 02Eh, 02Eh
        db 02Eh, 029h, 000h
v_kdone:
        db 0E1h, 0AEh, 0A7h, 0A4h, 0A0h, 0ADh, 000h, 000h
v_wyes:
        db 02Ah, 02Ah, 02Ah, 02Ah, 02Ah, 02Ah, 02Ah, 02Ah, 000h
v_dnon:
        db 028h, 0ADh, 0A8h, 0E7h, 0A5h, 0A3h, 0AEh, 029h, 000h, 000h
d_0:
        db 08Ah, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh, 020h, 031h, 030h, 068h, 000h, 000h
d_1:
        db 08Dh, 086h, 08Ch, 084h, 000h, 000h, 000h, 000h, 000h, 000h
d_2:
        db 08Dh, 083h, 08Ch, 084h, 000h, 000h, 000h
d_3:
        db 091h, 0A5h, 0E2h, 0ECh, 000h, 000h, 000h, 000h
d_4:
        db 08Fh, 08Fh, 087h, 093h, 02Dh, 0ACh, 0AEh, 0A4h, 0E3h, 0ABh, 0ECh, 000h
d_5:
        db 08Ch, 0A0h, 0A3h, 0ADh, 0A8h, 0E2h, 0AEh, 0E4h, 0AEh, 0ADh, 000h
d_6:
        db 08Ah, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh, 020h, 031h, 031h, 068h, 000h, 000h
d_7:
        db 094h, 0A0h, 0A9h, 0ABh, 020h, 0E1h, 020h, 0AAh, 0A0h, 0E0h, 0E2h, 0EBh, 02Eh, 02Eh, 02Eh, 000h
        db 000h, 000h
b_0:
        db 08Fh, 087h, 093h, 020h, 0ACh, 0A0h, 0E8h, 0A8h, 0ADh, 0EBh, 000h, 000h, 000h
b_1:
        db 08Fh, 087h, 093h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0EBh, 000h
b_2:
        db 08Fh, 087h, 093h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0EBh, 000h
g_0:
        db 051h, 035h, 030h, 03Ah, 020h, 031h, 032h, 038h, 030h, 078h, 031h, 030h, 032h, 034h, 02Ch, 020h
        db 035h, 03Ah, 034h, 02Ch, 020h, 035h, 030h, 020h, 083h, 0E6h, 000h
g_1:
        db 057h, 036h, 030h, 03Ah, 020h, 031h, 034h, 034h, 030h, 078h, 039h, 030h, 030h, 02Ch, 020h, 031h
        db 036h, 03Ah, 031h, 030h, 02Ch, 020h, 036h, 030h, 020h, 083h, 0E6h, 000h
g_2:
        db 051h, 036h, 030h, 03Ah, 020h, 031h, 032h, 038h, 030h, 078h, 031h, 030h, 032h, 034h, 02Ch, 020h
        db 035h, 03Ah, 034h, 02Ch, 020h, 036h, 030h, 020h, 083h, 0E6h, 000h
r_0:
        db 08Ah, 0AEh, 0ADh, 0E2h, 0A0h, 0AAh, 0E2h, 020h, 033h, 034h, 000h
r_1:
        db 088h, 0ADh, 0A4h, 0A5h, 0AAh, 0E1h, 000h
r_2:
        db 082h, 0E1h, 0A5h, 0A3h, 0A4h, 0A0h, 000h
c_0:
        db 053h, 068h, 075h, 067h, 061h, 072h, 074h, 000h
c_1:
        db 08Fh, 08Ah, 02Ch, 020h, 0E1h, 020h, 0AFh, 0A5h, 0E0h, 0A5h, 0AAh, 0E0h, 0E3h, 0E2h, 0AAh, 0AEh
        db 0A9h, 000h
o_0:
        db 08Fh, 0E0h, 0EFh, 0ACh, 0AEh, 0A9h, 000h
o_1:
        db 041h, 03Ah, 020h, 0A8h, 020h, 042h, 03Ah, 020h, 0AFh, 0A5h, 0E0h, 0A5h, 0E1h, 0E2h, 0A0h, 0A2h
        db 0ABh, 0A5h, 0ADh, 0EBh, 000h
f_0:
        db 08Dh, 0A5h, 0E2h, 000h, 000h
f_1:
        db 041h, 03Ah, 000h
f_2:
        db 042h, 03Ah, 000h
h_boot:
        db 08Fh, 087h, 093h, 020h, 0ACh, 0A0h, 0E8h, 0A8h, 0ADh, 0EBh, 03Ah, 020h, 001h, 080h, 090h, 032h
        db 001h, 020h, 0ADh, 0A5h, 020h, 0A2h, 0AEh, 0A9h, 0A4h, 0A5h, 0E2h, 03Bh, 020h, 053h, 045h, 054h
        db 055h, 050h, 02Eh, 043h, 04Fh, 04Dh, 020h, 0E1h, 020h, 0A4h, 0A8h, 0E1h, 0AAh, 0A0h, 020h, 0A8h
        db 0ABh, 0A8h, 020h, 0A2h, 0A5h, 0A1h, 02Dh, 0ACh, 0AEh, 0E0h, 0A4h, 0A0h, 000h
h_auto:
        db 08Fh, 0AEh, 0E1h, 0ABh, 0A5h, 020h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0AAh, 0A8h, 020h, 0AFh
        db 0ABh, 0A0h, 0E2h, 0A0h, 020h, 0E1h, 0A0h, 0ACh, 0A0h, 020h, 0A6h, 0ACh, 0F1h, 0E2h, 020h, 001h
        db 091h, 081h, 090h, 001h, 020h, 0A8h, 020h, 0A7h, 0A0h, 0AFh, 0E3h, 0E1h, 0AAh, 0A0h, 0A5h, 0E2h
        db 020h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A6h, 0A5h, 0ADh, 0ADh, 0AEh, 0A5h, 000h
h_kdv:
        db 001h, 082h, 082h, 08Eh, 084h, 02Bh, 081h, 08Bh, 08Ah, 001h, 020h, 0E1h, 020h, 0AAh, 0ABh, 0A0h
        db 0A2h, 0A8h, 0A0h, 0E2h, 0E3h, 0E0h, 0EBh, 020h, 0E1h, 0ADh, 0AEh, 0A2h, 0A0h, 020h, 0A7h, 0A0h
        db 0ABh, 0A8h, 0A2h, 0A0h, 0A5h, 0E2h, 020h, 0AAh, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh
        db 020h, 0A8h, 0A7h, 020h, 0AEh, 0A1h, 0E0h, 0A0h, 0A7h, 0A0h, 000h, 000h, 000h
h_kds:
        db 088h, 0A7h, 0ACh, 0A5h, 0ADh, 0A5h, 0ADh, 0A8h, 0EFh, 020h, 0EDh, 0E2h, 0AEh, 0A3h, 0AEh, 020h
        db 0AAh, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh, 0A0h, 020h, 0E1h, 0AEh, 0E5h, 0E0h, 0A0h
        db 0ADh, 0EFh, 0EEh, 0E2h, 0E1h, 0EFh, 020h, 0A2h, 020h, 0AEh, 0A1h, 0E0h, 0A0h, 0A7h, 020h, 0ADh
        db 0A0h, 020h, 0AAh, 0A0h, 0E0h, 0E2h, 0A5h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
h_kd1:
        db 08Eh, 0A1h, 0E0h, 0A0h, 0A7h, 020h, 02Eh, 065h, 064h, 064h, 020h, 0E1h, 020h, 0AAh, 0A0h, 0E0h
        db 0E2h, 0EBh, 020h, 0A4h, 0ABh, 0EFh, 020h, 0AAh, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh
        db 0A0h, 020h, 031h, 030h, 068h, 02Eh, 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0A2h, 0EBh
        db 0A1h, 0E0h, 0A0h, 0E2h, 0ECh, 000h, 000h, 000h, 000h
h_kd2:
        db 08Eh, 0A1h, 0E0h, 0A0h, 0A7h, 020h, 02Eh, 065h, 064h, 064h, 020h, 0E1h, 020h, 0AAh, 0A0h, 0E0h
        db 0E2h, 0EBh, 020h, 0A4h, 0ABh, 0EFh, 020h, 0AAh, 0A2h, 0A0h, 0A7h, 0A8h, 0A4h, 0A8h, 0E1h, 0AAh
        db 0A0h, 020h, 031h, 031h, 068h, 02Eh, 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0A2h, 0EBh
        db 0A1h, 0E0h, 0A0h, 0E2h, 0ECh, 000h, 000h, 000h, 000h
h_sys:
        db 038h, 030h, 020h, 0E1h, 0A5h, 0AAh, 0E2h, 0AEh, 0E0h, 0AEh, 0A2h, 020h, 0AEh, 0A1h, 0E0h, 0A0h
        db 0A7h, 0A0h, 020h, 02Eh, 066h, 064h, 064h, 03Ah, 020h, 0E1h, 020h, 0ADh, 0A8h, 0E5h, 020h, 0A3h
        db 0E0h, 0E3h, 0A7h, 0A8h, 0E2h, 0E1h, 0EFh, 020h, 08Eh, 091h, 020h, 08Dh, 086h, 08Ch, 084h, 02Eh
        db 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0A1h, 0E0h, 0A0h, 0E2h, 0ECh, 000h
h_ord:
        db 001h, 01Bh, 02Ch, 020h, 01Ah, 001h, 020h, 02Dh, 020h, 0ACh, 0A5h, 0E1h, 0E2h, 0AEh, 020h, 0E3h
        db 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 0A0h, 02Eh, 020h, 001h, 082h, 08Ah, 001h, 020h
        db 02Dh, 020h, 0A2h, 0AAh, 0ABh, 0EEh, 0E7h, 0A8h, 0E2h, 0ECh, 020h, 0A8h, 0ABh, 0A8h, 020h, 0A2h
        db 0EBh, 0AAh, 0ABh, 0EEh, 0E7h, 0A8h, 0E2h, 0ECh, 000h
h_key:
        db 001h, 01Bh, 02Ch, 020h, 01Ah, 001h, 020h, 02Dh, 020h, 0E3h, 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0E1h
        db 0E2h, 0A2h, 0AEh, 02Ch, 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0E3h, 0A4h, 0A0h, 0ABh
        db 0A8h, 0E2h, 0ECh, 02Eh, 020h, 001h, 080h, 090h, 032h, 001h, 020h, 02Dh, 020h, 0A2h, 0E1h, 0A5h
        db 0A3h, 0A4h, 0A0h, 020h, 0ADh, 0A0h, 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0AAh, 0A0h, 000h
h_add:
        db 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0ADh, 0AEh, 0A2h, 0AEh, 0A5h, 020h, 0AFh, 0E0h, 0A0h
        db 0A2h, 0A8h, 0ABh, 0AEh, 03Ah, 020h, 0E1h, 0ADh, 0A0h, 0E7h, 0A0h, 0ABh, 0A0h, 020h, 0AAh, 0ABh
        db 0A0h, 0A2h, 0A8h, 0E8h, 0A8h, 02Ch, 020h, 0AFh, 0AEh, 0E2h, 0AEh, 0ACh, 020h, 0E3h, 0E1h, 0E2h
        db 0E0h, 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 0AEh, 000h
h_vga:
        db 090h, 0A5h, 0A6h, 0A8h, 0ACh, 020h, 0A2h, 0EBh, 0E5h, 0AEh, 0A4h, 0A0h, 020h, 056h, 047h, 041h
        db 02Eh, 020h, 08Dh, 0AEh, 0A2h, 0EBh, 0A9h, 020h, 0E0h, 0A5h, 0A6h, 0A8h, 0ACh, 020h, 02Dh, 020h
        db 0AFh, 0AEh, 0E1h, 0ABh, 0A5h, 020h, 0A2h, 0EBh, 0E5h, 0AEh, 0A4h, 0A0h, 020h, 0A8h, 0A7h, 020h
        db 0ADh, 0A0h, 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0AAh, 0A8h, 000h
h_vol:
        db 083h, 0E0h, 0AEh, 0ACh, 0AAh, 0AEh, 0E1h, 0E2h, 0ECh, 020h, 030h, 02Eh, 02Eh, 031h, 035h, 02Ch
        db 020h, 01Bh, 020h, 0A8h, 020h, 01Ah, 020h, 02Dh, 020h, 0E1h, 0ABh, 0EBh, 0E8h, 0ADh, 0AEh, 020h
        db 0E1h, 0E0h, 0A0h, 0A7h, 0E3h, 02Ch, 020h, 0A7h, 0A2h, 0E3h, 0E7h, 0A8h, 0E2h, 020h, 0E2h, 0A5h
        db 0E1h, 0E2h, 000h
h_vi53:
        db 082h, 088h, 035h, 033h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0EBh, 03Ah, 020h, 0A2h, 0EBh, 0AAh, 0ABh
        db 020h, 02Dh, 020h, 0A7h, 0A2h, 0E3h, 0AAh, 020h, 0A8h, 020h, 0E2h, 0A0h, 0A9h, 0ACh, 0A5h, 0E0h
        db 020h, 0A4h, 0A0h, 0F1h, 0E2h, 020h, 0E1h, 0A0h, 0ACh, 0A0h, 020h, 0ACh, 0A0h, 0E8h, 0A8h, 0ADh
        db 0A0h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
h_cpy:
        db 08Ah, 0AEh, 0AFh, 0A8h, 0E0h, 0AEh, 0A2h, 0E9h, 0A8h, 0AAh, 020h, 028h, 0AFh, 0AEh, 0E0h, 0E2h
        db 020h, 033h, 045h, 068h, 029h, 03Ah, 020h, 0AFh, 0A5h, 0E0h, 0A5h, 0ADh, 0AEh, 0E1h, 020h, 0A4h
        db 0A0h, 0ADh, 0ADh, 0EBh, 0E5h, 020h, 0ACh, 0A5h, 0A6h, 0A4h, 0E3h, 020h, 0E3h, 0E1h, 0E2h, 0E0h
        db 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 0A0h, 0ACh, 0A8h, 000h
h_dev:
        db 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0A2h, 0AAh, 0ABh, 0EEh, 0E7h, 0A8h, 0E2h, 0ECh, 020h
        db 0A8h, 0ABh, 0A8h, 020h, 0A2h, 0EBh, 0AAh, 0ABh, 0EEh, 0E7h, 0A8h, 0E2h, 0ECh, 020h, 0E3h, 0E1h
        db 0E2h, 0E0h, 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 0AEh, 020h, 0ADh, 0A0h, 020h, 0E8h, 0A8h, 0ADh, 0A5h
        db 000h
h_cable:
        db 098h, 0ABh, 0A5h, 0A9h, 0E4h, 03Ah, 020h, 053h, 068h, 075h, 067h, 061h, 072h, 074h, 020h, 0A8h
        db 0ABh, 0A8h, 020h, 08Fh, 08Ah, 020h, 0E1h, 020h, 0AFh, 0A5h, 0E0h, 0A5h, 0AAh, 0E0h, 0E3h, 0E2h
        db 0AAh, 0AEh, 0A9h, 020h, 028h, 033h, 02Ch, 035h, 022h, 020h, 0E1h, 020h, 044h, 053h, 030h, 02Ch
        db 020h, 044h, 053h, 031h, 029h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
h_swap:
        db 041h, 03Ah, 020h, 0A8h, 020h, 042h, 03Ah, 020h, 0ADh, 0A0h, 0AEh, 0A1h, 0AEh, 0E0h, 0AEh, 0E2h
        db 020h, 02Dh, 020h, 0AFh, 0AEh, 0A4h, 020h, 033h, 02Ch, 035h, 022h, 020h, 0E1h, 020h, 044h, 053h
        db 031h, 020h, 0ADh, 0A0h, 0ACh, 0A5h, 0E0h, 0E2h, 0A2h, 0AEh, 020h, 0A8h, 0ABh, 0A8h, 020h, 0E8h
        db 0ABh, 0A5h, 0A9h, 0E4h, 020h, 08Fh, 08Ah, 000h
h_rdy:
        db 08Eh, 0E2h, 0AAh, 0E3h, 0A4h, 0A0h, 020h, 082h, 083h, 039h, 033h, 020h, 0A1h, 0A5h, 0E0h, 0F1h
        db 0E2h, 020h, 0A3h, 0AEh, 0E2h, 0AEh, 0A2h, 0ADh, 0AEh, 0E1h, 0E2h, 0ECh, 03Ah, 020h, 0AAh, 0AEh
        db 0ADh, 0E2h, 0A0h, 0AAh, 0E2h, 020h, 033h, 034h, 02Ch, 020h, 0A8h, 0ADh, 0A4h, 0A5h, 0AAh, 0E1h
        db 02Ch, 020h, 0A2h, 0E1h, 0A5h, 0A3h, 0A4h, 0A0h, 000h, 000h, 000h
h_pc:
        db 08Fh, 0E0h, 0A5h, 0A4h, 0AAh, 0AEh, 0ACh, 0AFh, 0A5h, 0ADh, 0E1h, 0A0h, 0E6h, 0A8h, 0EFh, 020h
        db 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A8h, 02Ch, 020h, 0E8h, 0A0h, 0A3h, 0A8h, 020h, 0AFh, 0AEh, 020h
        db 036h, 032h, 02Ch, 035h, 020h, 0ADh, 0E1h, 020h, 028h, 030h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0AAh
        db 0ABh, 0EEh, 0E7h, 0A5h, 0ADh, 0A0h, 029h, 000h
h_pc44:
        db 08Fh, 0E0h, 0A5h, 0A4h, 0AAh, 0AEh, 0ACh, 0AFh, 0A5h, 0ADh, 0E1h, 0A0h, 0E6h, 0A8h, 0EFh, 020h
        db 0E2h, 0AEh, 0ABh, 0ECh, 0AAh, 0AEh, 020h, 0E1h, 020h, 034h, 034h, 02Dh, 0A9h, 020h, 0A4h, 0AEh
        db 0E0h, 0AEh, 0A6h, 0AAh, 0A8h, 000h
h_vfdl:
        db 082h, 0A8h, 0E0h, 0E2h, 0E3h, 0A0h, 0ABh, 0ECh, 0ADh, 0EBh, 0A9h, 020h, 08Dh, 083h, 08Ch, 084h
        db 020h, 0A2h, 0ACh, 0A5h, 0E1h, 0E2h, 0AEh, 020h, 041h, 03Ah, 020h, 0A8h, 0ABh, 0A8h, 020h, 042h
        db 03Ah, 02Eh, 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0A1h, 0E0h, 0A0h, 0E2h
        db 0ECh, 000h
h_vfdf:
        db 08Eh, 0A1h, 0E0h, 0A0h, 0A7h, 020h, 02Eh, 066h, 064h, 064h, 020h, 0A2h, 0A8h, 0E0h, 0E2h, 0E3h
        db 0A0h, 0ABh, 0ECh, 0ADh, 0AEh, 0A3h, 0AEh, 020h, 08Dh, 083h, 08Ch, 084h, 02Eh, 020h, 001h, 082h
        db 08Ah, 001h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0A1h, 0E0h, 0A0h, 0E2h, 0ECh, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
h_dmouse:
        db 08Ch, 0EBh, 0E8h, 0ECh, 020h, 0E1h, 020h, 055h, 053h, 042h, 03Ah, 020h, 0A2h, 0EBh, 0AAh, 0ABh
        db 0EEh, 0E7h, 0A5h, 0ADh, 0ADh, 0A0h, 0EFh, 020h, 0ADh, 0A5h, 020h, 0A2h, 0A8h, 0A4h, 0ADh, 0A0h
        db 020h, 0AFh, 0E0h, 0AEh, 0A3h, 0E0h, 0A0h, 0ACh, 0ACh, 0A0h, 0ACh, 020h, 082h, 0A5h, 0AAh, 0E2h
        db 0AEh, 0E0h, 0A0h, 000h
h_dpcm:
        db 050h, 043h, 04Dh, 020h, 028h, 0ACh, 0E3h, 0A7h, 0EBh, 0AAh, 0A0h, 02Ch, 020h, 0A7h, 0A2h, 0E3h
        db 0AAh, 0A8h, 020h, 0A8h, 0A3h, 0E0h, 029h, 03Ah, 020h, 0A2h, 0EBh, 0AAh, 0ABh, 020h, 02Dh, 020h
        db 0ADh, 0A5h, 020h, 0A8h, 0A3h, 0E0h, 0A0h, 0A5h, 0E2h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h, 000h
h_mouse:
        db 08Bh, 0A5h, 0A2h, 0A0h, 0EFh, 020h, 0A8h, 020h, 0AFh, 0E0h, 0A0h, 0A2h, 0A0h, 0EFh, 020h, 0AAh
        db 0ADh, 0AEh, 0AFh, 0AAh, 0A8h, 020h, 0ACh, 0EBh, 0E8h, 0A8h, 020h, 0ACh, 0A5h, 0ADh, 0EFh, 0EEh
        db 0E2h, 0E1h, 0EFh, 020h, 0ACh, 0A5h, 0E1h, 0E2h, 0A0h, 0ACh, 0A8h, 000h
h_wifi:
        db 091h, 0A5h, 0E2h, 0ECh, 020h, 0A8h, 0A7h, 020h, 0ADh, 0A0h, 0A9h, 0A4h, 0A5h, 0ADh, 0ADh, 0EBh
        db 0E5h, 020h, 0A8h, 0ABh, 0A8h, 020h, 0E1h, 0A2h, 0AEh, 0EFh, 02Eh, 020h, 08Fh, 0E0h, 0A8h, 0ACh
        db 0A5h, 0ADh, 0A8h, 0E2h, 0E1h, 0EFh, 020h, 0AFh, 0AEh, 0E1h, 0ABh, 0A5h, 020h, 001h, 046h, 034h
        db 001h, 000h
h_wpass:
        db 08Fh, 0A0h, 0E0h, 0AEh, 0ABh, 0ECh, 020h, 0E1h, 0A5h, 0E2h, 0A8h, 03Ah, 020h, 001h, 082h, 08Ah
        db 001h, 020h, 02Dh, 020h, 0A2h, 0A2h, 0A5h, 0E1h, 0E2h, 0A8h, 020h, 0A7h, 0A0h, 0ADh, 0AEh, 0A2h
        db 0AEh, 02Eh, 020h, 08Fh, 0ABh, 0A0h, 0E2h, 0AEh, 0A9h, 020h, 0ADh, 0A5h, 020h, 0AFh, 0AEh, 0AAh
        db 0A0h, 0A7h, 0EBh, 0A2h, 0A0h, 0A5h, 0E2h, 0E1h, 0EFh, 000h, 000h, 000h, 000h, 000h
h_dav:
        db 084h, 0AEh, 0E1h, 0E2h, 0E3h, 0AFh, 020h, 0AAh, 020h, 0AAh, 0A0h, 0E0h, 0E2h, 0A5h, 020h, 0AFh
        db 0ABh, 0A0h, 0E2h, 0EBh, 020h, 0AFh, 0AEh, 020h, 057h, 065h, 062h, 044h, 041h, 056h, 000h
h_duser:
        db 088h, 0ACh, 0EFh, 020h, 0A4h, 0ABh, 0EFh, 020h, 0A2h, 0E5h, 0AEh, 0A4h, 0A0h, 020h, 0AFh, 0AEh
        db 020h, 057h, 065h, 062h, 044h, 041h, 056h, 02Eh, 020h, 087h, 0A0h, 0AFh, 0A8h, 0E8h, 0A5h, 0E2h
        db 0E1h, 0EFh, 020h, 0AFh, 0AEh, 0E1h, 0ABh, 0A5h, 020h, 001h, 046h, 034h, 001h, 000h
h_dpass:
        db 08Fh, 0A0h, 0E0h, 0AEh, 0ABh, 0ECh, 020h, 057h, 065h, 062h, 044h, 041h, 056h, 03Ah, 020h, 001h
        db 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0A2h, 0A2h, 0A5h, 0E1h, 0E2h, 0A8h, 02Eh, 020h, 08Dh, 0E3h
        db 0A6h, 0A5h, 0ADh, 020h, 0A2h, 0ACh, 0A5h, 0E1h, 0E2h, 0A5h, 020h, 0E1h, 020h, 0A8h, 0ACh, 0A5h
        db 0ADh, 0A5h, 0ACh, 000h
h_wkey:
        db 08Ah, 0ABh, 0EEh, 0E7h, 020h, 0A2h, 0A5h, 0A1h, 02Dh, 0A8h, 0ADh, 0E2h, 0A5h, 0E0h, 0E4h, 0A5h
        db 0A9h, 0E1h, 0A0h, 03Ah, 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0E1h, 0AEh, 0A7h, 0A4h
        db 0A0h, 0E2h, 0ECh, 020h, 0ADh, 0AEh, 0A2h, 0EBh, 0A9h, 02Ch, 020h, 0AFh, 0AEh, 0AAh, 0A0h, 0A6h
        db 0A5h, 0E2h, 0E1h, 0EFh, 020h, 0AEh, 0A4h, 0A8h, 0ADh, 020h, 0E0h, 0A0h, 0A7h, 000h
h_asave:
        db 087h, 0A0h, 0AFh, 0A8h, 0E1h, 0A0h, 0E2h, 0ECh, 020h, 0A8h, 0A7h, 0ACh, 0A5h, 0ADh, 0A5h, 0ADh
        db 0A8h, 0EFh, 020h, 0ADh, 0A0h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0E3h, 020h, 0A8h, 020h, 0AFh, 0A5h
        db 0E0h, 0A5h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0A8h, 0E2h, 0ECh, 020h, 0ACh, 0A0h, 0E8h, 0A8h
        db 0ADh, 0E3h, 000h, 000h, 000h, 000h, 000h
h_acanc:
        db 093h, 0A9h, 0E2h, 0A8h, 020h, 0A1h, 0A5h, 0A7h, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A8h, 03Ah
        db 020h, 0A5h, 0E9h, 0F1h, 020h, 0E0h, 0A0h, 0A7h, 020h, 001h, 080h, 090h, 032h, 001h, 02Ch, 020h
        db 0A5h, 0E1h, 0ABh, 0A8h, 020h, 0A5h, 0E1h, 0E2h, 0ECh, 020h, 0A8h, 0A7h, 0ACh, 0A5h, 0ADh, 0A5h
        db 0ADh, 0A8h, 0EFh, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
h_adef:
        db 082h, 0E1h, 0A5h, 020h, 0A7h, 0ADh, 0A0h, 0E7h, 0A5h, 0ADh, 0A8h, 0EFh, 020h, 02Dh, 020h, 0AAh
        db 020h, 0A7h, 0A0h, 0A2h, 0AEh, 0A4h, 0E1h, 0AAh, 0A8h, 0ACh, 020h, 028h, 0A7h, 0A0h, 0AFh, 0A8h
        db 0E1h, 0ECh, 020h, 02Dh, 020h, 001h, 046h, 034h, 001h, 029h, 000h, 000h
m_read:
        db 097h, 0E2h, 0A5h, 0ADh, 0A8h, 0A5h, 020h, 0ADh, 0A0h, 0E1h, 0E2h, 0E0h, 0AEh, 0A5h, 0AAh, 020h
        db 0AFh, 0ABh, 0A0h, 0E2h, 0EBh, 02Eh, 02Eh, 02Eh, 000h, 000h
m_nobrd:
        db 08Dh, 0A5h, 0E2h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0EBh, 020h, 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch
        db 069h, 074h, 065h, 03Ah, 020h, 0AFh, 0AEh, 0E0h, 0E2h, 0EBh, 020h, 032h, 038h, 068h, 02Dh, 032h
        db 044h, 068h, 020h, 0ACh, 0AEh, 0ABh, 0E7h, 0A0h, 0E2h, 02Eh, 020h, 091h, 0A1h, 0E0h, 0AEh, 0E1h
        db 0ECh, 0E2h, 0A5h, 020h, 0ACh, 0A0h, 0E8h, 0A8h, 0ADh, 0E3h, 02Eh, 000h, 000h
m_noesp:
        db 08Fh, 0ABh, 0A0h, 0E2h, 0A0h, 020h, 0ADh, 0A5h, 020h, 0AEh, 0E2h, 0A2h, 0A5h, 0E7h, 0A0h, 0A5h
        db 0E2h, 02Eh, 020h, 091h, 0A1h, 0E0h, 0AEh, 0E1h, 0ECh, 0E2h, 0A5h, 020h, 0ACh, 0A0h, 0E8h, 0A8h
        db 0ADh, 0E3h, 02Eh, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
m_noans:
        db 08Fh, 0ABh, 0A0h, 0E2h, 0A0h, 020h, 0ADh, 0A5h, 020h, 0AEh, 0E2h, 0A2h, 0A5h, 0E2h, 0A8h, 0ABh
        db 0A0h, 02Eh, 020h, 091h, 0A1h, 0E0h, 0AEh, 0E1h, 0ECh, 0E2h, 0A5h, 020h, 0ACh, 0A0h, 0E8h, 0A8h
        db 0ADh, 0E3h, 02Eh, 000h, 000h, 000h, 000h, 000h, 000h
m_saving:
        db 087h, 0A0h, 0AFh, 0A8h, 0E1h, 0ECh, 020h, 0ADh, 0A0h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0E3h, 02Eh
        db 02Eh, 02Eh, 000h, 000h, 000h, 000h, 000h, 000h
m_err:
        db 08Fh, 0ABh, 0A0h, 0E2h, 0A0h, 020h, 0AEh, 0E2h, 0AAh, 0A0h, 0A7h, 0A0h, 0ABh, 0A0h, 03Ah, 020h
        db 0AFh, 0E0h, 0AEh, 0A2h, 0A5h, 0E0h, 0ECh, 0E2h, 0A5h, 020h, 0A7h, 0ADh, 0A0h, 0E7h, 0A5h, 0ADh
        db 0A8h, 0EFh, 02Eh, 020h, 08Dh, 0A5h, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A0h, 0ADh, 0AEh, 000h
m_davp:
        db 057h, 065h, 062h, 044h, 041h, 056h, 03Ah, 020h, 0ADh, 0E3h, 0A6h, 0ADh, 0EBh, 020h, 0A8h, 0ACh
        db 0EFh, 020h, 0A8h, 020h, 0AFh, 0A0h, 0E0h, 0AEh, 0ABh, 0ECh, 02Eh, 020h, 08Dh, 0A5h, 020h, 0A7h
        db 0A0h, 0AFh, 0A8h, 0E1h, 0A0h, 0ADh, 0AEh, 000h, 000h, 000h, 000h, 000h, 000h, 000h
m_chg:
        db 088h, 0A7h, 0ACh, 0A5h, 0ADh, 0A5h, 0ADh, 0A8h, 0EFh, 03Ah, 020h, 001h, 046h, 034h, 001h, 020h
        db 02Dh, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A0h, 0E2h, 0ECh, 02Ch, 020h, 001h, 080h, 090h, 032h
        db 001h, 020h, 0A5h, 0E9h, 0F1h, 020h, 0E0h, 0A0h, 0A7h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0A9h, 0E2h
        db 0A8h, 020h, 0A1h, 0A5h, 0A7h, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A8h, 000h
m_bye:
        db 08Fh, 0A5h, 0E0h, 0A5h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0AAh, 0A0h, 020h, 0ACh, 0A0h, 0E8h
        db 0A8h, 0ADh, 0EBh, 02Eh, 02Eh, 02Eh, 000h, 000h, 000h, 000h
m_noexit:
        db 08Fh, 0ABh, 0A0h, 0E2h, 0A0h, 020h, 0ADh, 0A5h, 020h, 0AEh, 0E2h, 0A2h, 0A5h, 0E2h, 0A8h, 0ABh
        db 0A0h, 020h, 0ADh, 0A0h, 020h, 0A2h, 0EBh, 0E5h, 0AEh, 0A4h, 02Eh, 020h, 091h, 0A1h, 0E0h, 0AEh
        db 0E1h, 0ECh, 0E2h, 0A5h, 020h, 0ACh, 0A0h, 0E8h, 0A8h, 0ADh, 0E3h, 03Ah, 020h, 001h, 082h, 082h
        db 08Eh, 084h, 02Bh, 091h, 081h, 090h, 001h, 000h
m_tape:
        db 08Ch, 0A0h, 0A3h, 0ADh, 0A8h, 0E2h, 0AEh, 0E4h, 0AEh, 0ADh, 020h, 02Dh, 020h, 0E0h, 0A5h, 0A7h
        db 0A5h, 0E0h, 0A2h, 020h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0E7h, 0A8h, 0AAh, 0A0h, 02Ch, 020h
        db 0A2h, 0EBh, 0AAh, 0ABh, 0EEh, 0E7h, 0A8h, 0E2h, 0ECh, 020h, 0ADh, 0A5h, 0ABh, 0ECh, 0A7h, 0EFh
        db 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
m_dis:
        db 08Dh, 0A5h, 0A4h, 0AEh, 0E1h, 0E2h, 0E3h, 0AFh, 0ADh, 0AEh, 03Ah, 020h, 0A8h, 0E1h, 0E2h, 0AEh
        db 0E7h, 0ADh, 0A8h, 0AAh, 020h, 0A7h, 0A0h, 0A3h, 0E0h, 0E3h, 0A7h, 0AAh, 0A8h, 020h, 02Dh, 020h
        db 08Fh, 087h, 093h, 020h, 0ACh, 0A0h, 0E8h, 0A8h, 0ADh, 0EBh, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h
m_disdev:
        db 08Dh, 0A5h, 0A4h, 0AEh, 0E1h, 0E2h, 0E3h, 0AFh, 0ADh, 0AEh, 03Ah, 020h, 0E3h, 0E1h, 0E2h, 0E0h
        db 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 0AEh, 020h, 0A2h, 0EBh, 0AAh, 0ABh, 0EEh, 0E7h, 0A5h, 0ADh, 0AEh
        db 000h
m_other:
        db 028h, 0A4h, 0E0h, 0E3h, 0A3h, 0A0h, 0EFh, 020h, 0E1h, 0A5h, 0E2h, 0ECh, 02Eh, 02Eh, 02Eh, 029h
        db 000h, 000h, 000h
t_ssid:
        db 088h, 0ACh, 0EFh, 020h, 0E1h, 0A5h, 0E2h, 0A8h, 000h, 000h, 000h, 000h, 000h
t_pass:
        db 08Fh, 0A0h, 0E0h, 0AEh, 0ABh, 0ECh, 020h, 0E1h, 0A5h, 0E2h, 0A8h, 000h, 000h, 000h, 000h, 000h
        db 000h
t_duser:
        db 088h, 0ACh, 0EFh, 020h, 057h, 065h, 062h, 044h, 041h, 056h, 000h, 000h
t_dpass:
        db 08Fh, 0A0h, 0E0h, 0AEh, 0ABh, 0ECh, 020h, 057h, 065h, 062h, 044h, 041h, 056h, 000h, 000h, 000h
t_key:
        db 08Dh, 0A0h, 0A6h, 0A8h, 0ACh, 0A0h, 0A9h, 0E2h, 0A5h, 020h, 0AAh, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h
        db 0A8h, 020h, 0AAh, 0A0h, 0AAh, 020h, 0AFh, 0AEh, 0AFh, 0A0h, 0ABh, 0AEh, 000h
t_keyshow:
        db 08Dh, 0AEh, 0A2h, 0EBh, 0A9h, 020h, 0AAh, 0ABh, 0EEh, 0E7h, 02Ch, 020h, 0A7h, 0A0h, 0AFh, 0A8h
        db 0E8h, 0A8h, 0E2h, 0A5h, 020h, 0A5h, 0A3h, 0AEh, 000h
p_in:
        db 082h, 08Ah, 020h, 0AFh, 0E0h, 0A8h, 0ADh, 0EFh, 0E2h, 0ECh, 020h, 020h, 020h, 080h, 090h, 032h
        db 020h, 0AEh, 0E2h, 0ACh, 0A5h, 0ADh, 0A0h, 020h, 020h, 020h, 087h, 081h, 020h, 0E1h, 0E2h, 0A5h
        db 0E0h, 0A5h, 0E2h, 0ECh, 000h
p_keyc:
        db 080h, 090h, 032h, 020h, 0AEh, 0E2h, 0ACh, 0A5h, 0ADh, 0A0h, 000h
p_keyo:
        db 082h, 08Ah, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A0h, 0E2h, 0ECh, 020h, 020h, 020h, 080h, 090h
        db 032h, 020h, 0AEh, 0E2h, 0ACh, 0A5h, 0ADh, 0A0h, 000h
m_list:
        db 097h, 0E2h, 0A5h, 0ADh, 0A8h, 0A5h, 020h, 0E1h, 0AFh, 0A8h, 0E1h, 0AAh, 0A0h, 020h, 0AEh, 0A1h
        db 0E0h, 0A0h, 0A7h, 0AEh, 0A2h, 02Eh, 02Eh, 02Eh, 000h
m_nofile:
        db 08Eh, 0A1h, 0E0h, 0A0h, 0A7h, 0AEh, 0A2h, 020h, 0ADh, 0A5h, 0E2h, 03Ah, 020h, 0ADh, 0E3h, 0A6h
        db 0ADh, 0A0h, 020h, 0AAh, 0A0h, 0E0h, 0E2h, 0A0h, 020h, 053h, 044h, 000h, 000h, 000h, 000h, 000h
m_next:
        db 084h, 0A0h, 0ABh, 0A5h, 0A5h, 03Ah, 020h, 0A2h, 0EBh, 0A1h, 0E0h, 0A0h, 0E2h, 0ECh, 020h, 0E3h
        db 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0E1h, 0E2h, 0A2h, 0AEh, 02Fh, 0AFh, 0E0h, 0AEh, 0A3h, 0E0h, 0A0h
        db 0ACh, 0ACh, 0E3h, 000h
m_back:
        db 08Dh, 0A0h, 0A7h, 0A0h, 0A4h, 020h, 0AAh, 020h, 0AAh, 0ABh, 0A0h, 0A2h, 0A8h, 0E8h, 0A0h, 0ACh
        db 000h
m_defs:
        db 087h, 0A0h, 0A2h, 0AEh, 0A4h, 0E1h, 0AAh, 0A8h, 0A5h, 020h, 0A7h, 0ADh, 0A0h, 0E7h, 0A5h, 0ADh
        db 0A8h, 0EFh, 02Eh, 020h, 001h, 046h, 034h, 001h, 020h, 02Dh, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h
        db 0A0h, 0E2h, 0ECh, 000h
p_hint:
        db 082h, 08Ah, 020h, 0A2h, 0EBh, 0A1h, 0E0h, 0A0h, 0E2h, 0ECh, 020h, 020h, 020h, 080h, 090h, 032h
        db 020h, 0AEh, 0E2h, 0ACh, 0A5h, 0ADh, 0A0h, 000h
s_help:
        db 08Dh, 0A0h, 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0AAh, 0A0h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0EBh, 020h
        db 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h, 065h, 02Eh, 020h, 08Fh, 0ABh, 0A0h, 0E2h, 0A0h
        db 020h, 0E5h, 0E0h, 0A0h, 0ADh, 0A8h, 0E2h, 020h, 0ADh, 0A0h, 0E1h, 0E2h, 0E0h, 0AEh, 0A9h, 0AAh
        db 0A8h, 02Eh, 00Ah, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0A1h, 0E0h, 0A0h, 0E2h
        db 0ECh, 020h, 0A8h, 0A7h, 020h, 0E1h, 0AFh, 0A8h, 0E1h, 0AAh, 0A0h, 02Ch, 020h, 0A2h, 0AAh, 0ABh
        db 0EEh, 0E7h, 0A8h, 0E2h, 0ECh, 020h, 0A8h, 0ABh, 0A8h, 020h, 0A2h, 0EBh, 0AAh, 0ABh, 0EEh, 0E7h
        db 0A8h, 0E2h, 0ECh, 02Eh, 00Ah, 001h, 092h, 080h, 081h, 001h, 02Ch, 020h, 001h, 087h, 081h, 001h
        db 020h, 02Dh, 020h, 0E1h, 0ABh, 0A5h, 0A4h, 0E3h, 0EEh, 0E9h, 0A0h, 0EFh, 020h, 0A8h, 020h, 0AFh
        db 0E0h, 0AEh, 0E8h, 0ABh, 0A0h, 0EFh, 020h, 0E1h, 0E2h, 0E0h, 0A0h, 0ADh, 0A8h, 0E6h, 0A0h, 02Eh
        db 00Ah, 00Ah, 001h, 046h, 032h, 001h, 020h, 02Dh, 020h, 0A7h, 0A0h, 0A2h, 0AEh, 0A4h, 0E1h, 0AAh
        db 0A8h, 0A5h, 020h, 0A7h, 0ADh, 0A0h, 0E7h, 0A5h, 0ADh, 0A8h, 0EFh, 02Eh, 00Ah, 001h, 046h, 033h
        db 001h, 020h, 02Dh, 020h, 0EFh, 0A7h, 0EBh, 0AAh, 020h, 028h, 0E0h, 0E3h, 0E1h, 0E1h, 0AAh, 0A8h
        db 0A9h, 02Fh, 0A0h, 0ADh, 0A3h, 0ABh, 0A8h, 0A9h, 0E1h, 0AAh, 0A8h, 0A9h, 029h, 02Eh, 00Ah, 001h
        db 046h, 034h, 001h, 020h, 02Dh, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A0h, 0E2h, 0ECh, 020h, 0ADh
        db 0A0h, 020h, 0AFh, 0ABh, 0A0h, 0E2h, 0E3h, 020h, 0A8h, 020h, 0AFh, 0A5h, 0E0h, 0A5h, 0A7h, 0A0h
        db 0A3h, 0E0h, 0E3h, 0A7h, 0A8h, 0E2h, 0ECh, 020h, 0ACh, 0A0h, 0E8h, 0A8h, 0ADh, 0E3h, 02Eh, 00Ah
        db 001h, 080h, 090h, 032h, 001h, 020h, 02Dh, 020h, 0A2h, 0EBh, 0A9h, 0E2h, 0A8h, 020h, 0A1h, 0A5h
        db 0A7h, 020h, 0A7h, 0A0h, 0AFh, 0A8h, 0E1h, 0A8h, 020h, 028h, 0A5h, 0E1h, 0ABh, 0A8h, 020h, 0A5h
        db 0E1h, 0E2h, 0ECh, 020h, 0A8h, 0A7h, 0ACh, 0A5h, 0ADh, 0A5h, 0ADh, 0A8h, 0EFh, 02Ch, 020h, 0ADh
        db 0A0h, 0A6h, 0A0h, 0E2h, 0ECh, 020h, 0A4h, 0A2h, 0A0h, 0A6h, 0A4h, 0EBh, 029h, 02Eh, 000h
taben:
        db 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h, 065h, 020h, 02Dh, 020h, 062h, 06Fh, 061h, 072h
        db 064h, 020h, 073h, 065h, 074h, 075h, 070h, 000h, 000h, 000h, 000h, 000h
        db 018h, 019h, 01Bh, 01Ah, 020h, 092h, 080h, 081h, 020h, 070h, 061h, 067h, 065h, 020h, 082h, 08Ah
        db 020h, 070h, 069h, 063h, 06Bh, 020h, 046h, 031h, 020h, 068h, 065h, 06Ch, 070h, 020h, 046h, 032h
        db 020h, 072h, 065h, 073h, 065h, 074h, 020h, 046h, 033h, 020h, 0E0h, 0E3h, 0E1h, 020h, 046h, 034h
        db 020h, 073h, 061h, 076h, 065h, 020h, 080h, 090h, 032h, 020h, 065h, 078h, 069h, 074h, 000h
        db 042h, 06Fh, 06Fh, 074h, 000h, 000h, 000h, 000h, 000h, 000h
        db 053h, 06Fh, 075h, 06Eh, 064h, 000h
        db 044h, 065h, 076h, 069h, 063h, 065h, 073h, 000h, 000h, 000h, 000h
        db 04Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 000h
        db 045h, 078h, 069h, 074h, 000h, 000h
        db 053h, 06Fh, 075h, 072h, 063h, 065h, 000h, 000h, 000h
        db 041h, 075h, 074h, 06Fh, 073h, 074h, 061h, 072h, 074h, 020h, 061h, 066h, 074h, 065h, 072h, 020h
        db 06Ch, 06Fh, 061h, 064h, 069h, 06Eh, 067h, 000h, 000h, 000h
        db 020h, 020h, 072h, 065h, 073h, 065h, 074h, 020h, 066h, 072h, 06Fh, 06Dh, 020h, 069h, 06Dh, 061h
        db 067h, 065h, 020h, 06Fh, 06Eh, 020h, 001h, 082h, 082h, 08Eh, 084h, 02Bh, 081h, 08Bh, 08Ah, 001h
        db 000h
        db 020h, 020h, 073h, 061h, 076h, 065h, 020h, 074h, 06Fh, 020h, 069h, 06Dh, 061h, 067h, 065h, 000h
        db 000h, 000h, 000h, 000h
        db 020h, 020h, 069h, 06Dh, 061h, 067h, 065h, 000h
        db 020h, 020h, 073h, 079h, 073h, 074h, 065h, 06Dh, 020h, 061h, 072h, 065h, 061h, 020h, 028h, 02Eh
        db 066h, 064h, 064h, 020h, 069h, 06Dh, 061h, 067h, 065h, 029h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h
        db 042h, 06Fh, 06Fh, 074h, 020h, 06Fh, 072h, 064h, 065h, 072h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h
        db 057h, 068h, 069h, 06Ch, 065h, 020h, 068h, 06Fh, 06Ch, 064h, 069h, 06Eh, 067h, 000h
        db 020h, 000h
        db 041h, 075h, 074h, 068h, 06Fh, 072h, 03Ah, 020h, 045h, 076h, 067h, 065h, 06Eh, 079h, 020h, 04Bh
        db 075h, 06Eh, 064h, 06Fh, 02Ch, 020h, 032h, 030h, 032h, 036h, 000h
        db 041h, 064h, 064h, 020h, 072h, 075h, 06Ch, 065h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h
        db 020h, 020h, 061h, 064h, 064h, 020h, 072h, 075h, 06Ch, 065h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h
        db 04Eh, 065h, 077h, 020h, 072h, 075h, 06Ch, 065h, 03Ah, 020h, 064h, 065h, 076h, 069h, 063h, 065h
        db 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 020h, 020h, 06Dh, 06Fh, 064h, 065h, 000h, 000h
        db 020h, 020h, 063h, 068h, 061h, 06Eh, 06Eh, 065h, 06Ch, 020h, 041h, 000h
        db 020h, 020h, 063h, 068h, 061h, 06Eh, 06Eh, 065h, 06Ch, 020h, 042h, 000h
        db 020h, 020h, 063h, 068h, 061h, 06Eh, 06Eh, 065h, 06Ch, 020h, 043h, 000h
        db 020h, 020h, 076h, 06Fh, 06Ch, 075h, 06Dh, 065h, 000h, 000h, 000h, 000h
        db 053h, 070h, 065h, 061h, 06Bh, 065h, 072h, 020h, 028h, 050h, 043h, 030h, 029h, 000h
        db 020h, 020h, 06Ch, 065h, 066h, 074h, 000h, 000h
        db 020h, 020h, 072h, 069h, 067h, 068h, 074h, 000h, 000h
        db 043h, 06Fh, 070h, 069h, 065h, 072h, 020h, 028h, 070h, 06Fh, 072h, 074h, 020h, 033h, 045h, 068h
        db 029h, 000h, 000h, 000h, 000h, 000h
        db 046h, 06Ch, 06Fh, 070h, 070h, 079h, 020h, 028h, 082h, 083h, 039h, 033h, 029h, 000h
        db 051h, 075h, 061h, 073h, 069h, 02Dh, 064h, 069h, 073h, 06Bh, 020h, 031h, 030h, 068h, 000h
        db 051h, 075h, 061h, 073h, 069h, 02Dh, 064h, 069h, 073h, 06Bh, 020h, 031h, 031h, 068h, 000h
        db 048h, 061h, 072h, 064h, 020h, 064h, 069h, 073h, 06Bh, 020h, 028h, 049h, 044h, 045h, 029h, 000h
        db 041h, 059h, 000h
        db 054h, 069h, 06Dh, 065h, 072h, 000h, 000h
        db 056h, 047h, 041h, 020h, 06Fh, 075h, 074h, 070h, 075h, 074h, 020h, 028h, 052h, 041h, 04Dh, 020h
        db 06Dh, 069h, 072h, 072h, 06Fh, 072h, 029h, 000h
        db 020h, 020h, 062h, 06Ch, 069h, 074h, 074h, 065h, 072h, 000h
        db 020h, 020h, 066h, 06Ch, 06Fh, 070h, 070h, 079h, 020h, 063h, 061h, 062h, 06Ch, 065h, 000h
        db 020h, 020h, 064h, 072h, 069h, 076h, 065h, 020h, 06Fh, 072h, 064h, 065h, 072h, 000h, 000h
        db 020h, 020h, 066h, 06Ch, 06Fh, 070h, 070h, 079h, 020h, 072h, 065h, 061h, 064h, 079h, 000h, 000h
        db 000h, 000h
        db 020h, 020h, 077h, 072h, 069h, 074h, 065h, 020h, 070h, 072h, 065h, 063h, 06Fh, 06Dh, 070h, 065h
        db 06Eh, 073h, 061h, 074h, 069h, 06Fh, 06Eh, 020h, 028h, 073h, 074h, 065h, 070h, 073h, 029h, 000h
        db 020h, 020h, 070h, 072h, 065h, 063h, 06Fh, 06Dh, 070h, 065h, 06Eh, 073h, 061h, 074h, 069h, 06Fh
        db 06Eh, 020h, 066h, 072h, 06Fh, 06Dh, 020h, 074h, 072h, 061h, 063h, 06Bh, 020h, 034h, 034h, 000h
        db 000h
        db 020h, 020h, 076h, 069h, 072h, 074h, 075h, 061h, 06Ch, 000h, 000h, 000h, 000h, 000h
        db 020h, 020h, 069h, 06Dh, 061h, 067h, 065h, 000h
        db 04Dh, 06Fh, 075h, 073h, 065h, 000h
        db 050h, 043h, 04Dh, 000h
        db 020h, 020h, 06Ch, 065h, 066h, 074h, 02Dh, 068h, 061h, 06Eh, 064h, 065h, 064h, 000h
        db 057h, 069h, 02Dh, 046h, 069h, 000h
        db 020h, 020h, 06Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 020h, 06Eh, 061h, 06Dh, 065h, 000h
        db 020h, 020h, 070h, 061h, 073h, 073h, 077h, 06Fh, 072h, 064h, 000h
        db 057h, 065h, 062h, 044h, 041h, 056h, 020h, 028h, 063h, 061h, 072h, 064h, 020h, 06Fh, 076h, 065h
        db 072h, 020h, 06Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 029h, 000h
        db 020h, 020h, 075h, 073h, 065h, 072h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 020h, 020h, 070h, 061h, 073h, 073h, 077h, 06Fh, 072h, 064h, 000h
        db 057h, 065h, 062h, 020h, 055h, 049h, 020h, 06Bh, 065h, 079h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h
        db 053h, 061h, 076h, 065h, 020h, 061h, 06Eh, 064h, 020h, 065h, 078h, 069h, 074h, 020h, 028h, 001h
        db 046h, 034h, 001h, 029h, 000h, 000h, 000h, 000h, 000h
        db 045h, 078h, 069h, 074h, 020h, 077h, 069h, 074h, 068h, 06Fh, 075h, 074h, 020h, 073h, 061h, 076h
        db 069h, 06Eh, 067h, 020h, 028h, 001h, 080h, 090h, 032h, 001h, 029h, 000h, 000h
        db 046h, 061h, 063h, 074h, 06Fh, 072h, 079h, 020h, 064h, 065h, 066h, 061h, 075h, 06Ch, 074h, 073h
        db 020h, 028h, 001h, 046h, 032h, 001h, 029h, 000h, 000h, 000h, 000h, 000h, 000h
        db 06Fh, 066h, 066h, 000h, 000h
        db 06Fh, 06Eh, 000h, 000h
        db 028h, 06Eh, 06Fh, 06Eh, 065h, 029h, 000h
        db 028h, 06Eh, 06Fh, 074h, 020h, 073h, 065h, 074h, 029h, 000h, 000h
        db 028h, 063h, 072h, 065h, 061h, 074h, 065h, 020h, 06Eh, 065h, 077h, 02Eh, 02Eh, 02Eh, 029h, 000h
        db 000h, 000h, 000h
        db 063h, 072h, 065h, 061h, 074h, 065h, 064h, 000h
        db 02Ah, 02Ah, 02Ah, 02Ah, 02Ah, 02Ah, 02Ah, 02Ah, 000h
        db 028h, 06Eh, 06Fh, 074h, 068h, 069h, 06Eh, 067h, 029h, 000h
        db 051h, 075h, 061h, 073h, 069h, 02Dh, 064h, 069h, 073h, 06Bh, 020h, 031h, 030h, 068h, 000h
        db 048h, 061h, 072h, 064h, 020h, 064h, 069h, 073h, 06Bh, 000h
        db 046h, 06Ch, 06Fh, 070h, 070h, 079h, 000h
        db 04Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 000h
        db 052h, 04Fh, 04Dh, 020h, 06Dh, 06Fh, 064h, 075h, 06Ch, 065h, 000h, 000h
        db 054h, 061h, 070h, 065h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 051h, 075h, 061h, 073h, 069h, 02Dh, 064h, 069h, 073h, 06Bh, 020h, 031h, 031h, 068h, 000h
        db 046h, 069h, 06Ch, 065h, 020h, 066h, 072h, 06Fh, 06Dh, 020h, 063h, 061h, 072h, 064h, 02Eh, 02Eh
        db 02Eh, 000h
        db 042h, 075h, 069h, 06Ch, 074h, 02Dh, 069h, 06Eh, 020h, 052h, 04Fh, 04Dh, 000h
        db 042h, 06Fh, 061h, 072h, 064h, 020h, 052h, 04Fh, 04Dh, 000h
        db 042h, 06Fh, 061h, 072h, 064h, 020h, 052h, 04Fh, 04Dh, 000h
        db 051h, 035h, 030h, 03Ah, 020h, 031h, 032h, 038h, 030h, 078h, 031h, 030h, 032h, 034h, 02Ch, 020h
        db 035h, 03Ah, 034h, 02Ch, 020h, 035h, 030h, 020h, 048h, 07Ah, 000h
        db 057h, 036h, 030h, 03Ah, 020h, 031h, 034h, 034h, 030h, 078h, 039h, 030h, 030h, 02Ch, 020h, 031h
        db 036h, 03Ah, 031h, 030h, 02Ch, 020h, 036h, 030h, 020h, 048h, 07Ah, 000h
        db 051h, 036h, 030h, 03Ah, 020h, 031h, 032h, 038h, 030h, 078h, 031h, 030h, 032h, 034h, 02Ch, 020h
        db 035h, 03Ah, 034h, 02Ch, 020h, 036h, 030h, 020h, 048h, 07Ah, 000h
        db 050h, 069h, 06Eh, 020h, 033h, 034h, 000h, 000h, 000h, 000h, 000h
        db 049h, 06Eh, 064h, 065h, 078h, 000h, 000h
        db 041h, 06Ch, 077h, 061h, 079h, 073h, 000h
        db 053h, 068h, 075h, 067h, 061h, 072h, 074h, 000h
        db 050h, 043h, 02Ch, 020h, 074h, 077h, 069h, 073h, 074h, 065h, 064h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h
        db 04Eh, 06Fh, 072h, 06Dh, 061h, 06Ch, 000h
        db 053h, 077h, 061h, 070h, 070h, 065h, 064h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h, 000h
        db 04Eh, 06Fh, 06Eh, 065h, 000h
        db 041h, 03Ah, 000h
        db 042h, 03Ah, 000h
        db 04Dh, 061h, 063h, 068h, 069h, 06Eh, 065h, 020h, 052h, 04Fh, 04Dh, 03Ah, 020h, 06Eh, 06Fh, 020h
        db 041h, 052h, 032h, 020h, 065h, 06Eh, 074h, 072h, 079h, 03Bh, 020h, 072h, 075h, 06Eh, 020h, 053h
        db 045h, 054h, 055h, 050h, 02Eh, 043h, 04Fh, 04Dh, 020h, 066h, 072h, 06Fh, 06Dh, 020h, 064h, 069h
        db 073h, 06Bh, 02Fh, 077h, 065h, 062h, 020h, 055h, 049h, 000h, 000h, 000h, 000h
        db 041h, 066h, 074h, 065h, 072h, 020h, 06Ch, 06Fh, 061h, 064h, 069h, 06Eh, 067h, 020h, 074h, 068h
        db 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 070h, 072h, 065h, 073h, 073h, 065h, 073h, 020h
        db 052h, 045h, 053h, 045h, 054h, 020h, 061h, 06Eh, 064h, 020h, 073h, 074h, 061h, 072h, 074h, 073h
        db 020h, 074h, 068h, 065h, 020h, 070h, 072h, 06Fh, 067h, 072h, 061h, 06Dh, 000h
        db 001h, 082h, 082h, 08Eh, 084h, 02Bh, 081h, 08Bh, 08Ah, 001h, 020h, 06Fh, 06Eh, 020h, 06Bh, 065h
        db 079h, 062h, 06Fh, 061h, 072h, 064h, 020h, 072h, 065h, 06Ch, 06Fh, 061h, 064h, 073h, 020h, 074h
        db 068h, 065h, 020h, 071h, 075h, 061h, 073h, 069h, 02Dh, 064h, 069h, 073h, 06Bh, 020h, 066h, 072h
        db 06Fh, 06Dh, 020h, 069h, 074h, 073h, 020h, 069h, 06Dh, 061h, 067h, 065h, 000h
        db 043h, 068h, 061h, 06Eh, 067h, 065h, 073h, 020h, 06Fh, 066h, 020h, 074h, 068h, 069h, 073h, 020h
        db 071h, 075h, 061h, 073h, 069h, 02Dh, 064h, 069h, 073h, 06Bh, 020h, 061h, 072h, 065h, 020h, 073h
        db 061h, 076h, 065h, 064h, 020h, 074h, 06Fh, 020h, 069h, 074h, 073h, 020h, 069h, 06Dh, 061h, 067h
        db 065h, 020h, 06Fh, 06Eh, 020h, 074h, 068h, 065h, 020h, 063h, 061h, 072h, 064h, 000h
        db 02Eh, 065h, 064h, 064h, 020h, 069h, 06Dh, 061h, 067h, 065h, 020h, 066h, 072h, 06Fh, 06Dh, 020h
        db 074h, 068h, 065h, 020h, 063h, 061h, 072h, 064h, 020h, 066h, 06Fh, 072h, 020h, 071h, 075h, 061h
        db 073h, 069h, 02Dh, 064h, 069h, 073h, 06Bh, 020h, 031h, 030h, 068h, 02Eh, 020h, 001h, 082h, 08Ah
        db 001h, 020h, 02Dh, 020h, 070h, 069h, 063h, 06Bh, 000h
        db 02Eh, 065h, 064h, 064h, 020h, 069h, 06Dh, 061h, 067h, 065h, 020h, 066h, 072h, 06Fh, 06Dh, 020h
        db 074h, 068h, 065h, 020h, 063h, 061h, 072h, 064h, 020h, 066h, 06Fh, 072h, 020h, 071h, 075h, 061h
        db 073h, 069h, 02Dh, 064h, 069h, 073h, 06Bh, 020h, 031h, 031h, 068h, 02Eh, 020h, 001h, 082h, 08Ah
        db 001h, 020h, 02Dh, 020h, 070h, 069h, 063h, 06Bh, 000h
        db 046h, 069h, 072h, 073h, 074h, 020h, 038h, 030h, 020h, 073h, 065h, 063h, 074h, 06Fh, 072h, 073h
        db 020h, 06Fh, 066h, 020h, 02Eh, 066h, 064h, 064h, 03Ah, 020h, 074h, 068h, 065h, 020h, 04Fh, 053h
        db 020h, 062h, 06Fh, 06Fh, 074h, 073h, 020h, 066h, 072h, 06Fh, 06Dh, 020h, 074h, 068h, 065h, 06Dh
        db 02Eh, 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 070h, 069h, 063h, 06Bh, 000h, 000h, 000h
        db 001h, 01Bh, 02Ch, 020h, 01Ah, 001h, 020h, 02Dh, 020h, 073h, 06Ch, 06Fh, 074h, 020h, 06Fh, 066h
        db 020h, 074h, 068h, 065h, 020h, 064h, 065h, 076h, 069h, 063h, 065h, 02Eh, 020h, 001h, 082h, 08Ah
        db 001h, 020h, 02Dh, 020h, 065h, 06Eh, 061h, 062h, 06Ch, 065h, 020h, 06Fh, 072h, 020h, 064h, 069h
        db 073h, 061h, 062h, 06Ch, 065h, 000h, 000h, 000h, 000h
        db 001h, 01Bh, 02Ch, 020h, 01Ah, 001h, 020h, 02Dh, 020h, 064h, 065h, 076h, 069h, 063h, 065h, 02Ch
        db 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 064h, 065h, 06Ch, 065h, 074h, 065h, 020h, 072h
        db 075h, 06Ch, 065h, 02Eh, 020h, 001h, 080h, 090h, 032h, 001h, 020h, 069h, 073h, 020h, 061h, 06Ch
        db 077h, 061h, 079h, 073h, 020h, 073h, 065h, 074h, 075h, 070h, 000h, 000h, 000h, 000h
        db 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 06Eh, 065h, 077h, 020h, 072h, 075h, 06Ch, 065h, 03Ah
        db 020h, 06Bh, 065h, 079h, 073h, 020h, 066h, 069h, 072h, 073h, 074h, 02Ch, 020h, 074h, 068h, 065h
        db 06Eh, 020h, 074h, 068h, 065h, 020h, 064h, 065h, 076h, 069h, 063h, 065h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 056h, 047h, 041h, 020h, 06Fh, 075h, 074h, 070h, 075h, 074h, 020h, 06Dh, 06Fh, 064h, 065h, 02Eh
        db 020h, 041h, 020h, 06Eh, 065h, 077h, 020h, 06Dh, 06Fh, 064h, 065h, 020h, 061h, 070h, 070h, 06Ch
        db 069h, 065h, 073h, 020h, 061h, 066h, 074h, 065h, 072h, 020h, 06Ch, 065h, 061h, 076h, 069h, 06Eh
        db 067h, 020h, 073h, 065h, 074h, 075h, 070h, 000h, 000h, 000h
        db 056h, 06Fh, 06Ch, 075h, 06Dh, 065h, 020h, 030h, 02Eh, 02Eh, 031h, 035h, 02Ch, 020h, 01Bh, 020h
        db 061h, 06Eh, 064h, 020h, 01Ah, 020h, 02Dh, 020h, 061h, 020h, 074h, 065h, 073h, 074h, 020h, 073h
        db 06Fh, 075h, 06Eh, 064h, 020h, 070h, 06Ch, 061h, 079h, 073h, 020h, 061h, 074h, 020h, 06Fh, 06Eh
        db 063h, 065h, 000h
        db 042h, 06Fh, 061h, 072h, 064h, 020h, 056h, 049h, 035h, 033h, 020h, 074h, 069h, 06Dh, 065h, 072h
        db 03Ah, 020h, 06Fh, 066h, 066h, 020h, 02Dh, 020h, 074h, 068h, 065h, 020h, 06Dh, 061h, 063h, 068h
        db 069h, 06Eh, 065h, 020h, 06Dh, 061h, 06Bh, 065h, 073h, 020h, 074h, 069h, 06Dh, 065h, 072h, 020h
        db 061h, 06Eh, 064h, 020h, 073h, 06Fh, 075h, 06Eh, 064h, 000h
        db 043h, 06Fh, 070h, 069h, 065h, 072h, 020h, 028h, 070h, 06Fh, 072h, 074h, 020h, 033h, 045h, 068h
        db 029h, 03Ah, 020h, 06Dh, 06Fh, 076h, 065h, 073h, 020h, 064h, 061h, 074h, 061h, 020h, 062h, 065h
        db 074h, 077h, 065h, 065h, 06Eh, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 064h, 065h, 076h, 069h
        db 063h, 065h, 073h, 000h, 000h, 000h, 000h, 000h, 000h
        db 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 065h, 06Eh, 061h, 062h, 06Ch, 065h, 020h, 06Fh, 072h
        db 020h, 064h, 069h, 073h, 061h, 062h, 06Ch, 065h, 020h, 074h, 068h, 065h, 020h, 064h, 065h, 076h
        db 069h, 063h, 065h, 020h, 06Fh, 06Eh, 020h, 074h, 068h, 065h, 020h, 062h, 075h, 073h, 000h, 000h
        db 000h
        db 043h, 061h, 062h, 06Ch, 065h, 020h, 070h, 069h, 06Eh, 073h, 03Ah, 020h, 053h, 068h, 075h, 067h
        db 061h, 072h, 074h, 020h, 06Fh, 072h, 020h, 050h, 043h, 020h, 074h, 077h, 069h, 073h, 074h, 065h
        db 064h, 020h, 028h, 033h, 02Eh, 035h, 022h, 020h, 064h, 072h, 069h, 076h, 065h, 020h, 077h, 069h
        db 074h, 068h, 020h, 044h, 053h, 030h, 02Ch, 020h, 044h, 053h, 031h, 029h, 000h
        db 041h, 03Ah, 020h, 061h, 06Eh, 064h, 020h, 042h, 03Ah, 020h, 073h, 077h, 061h, 070h, 070h, 065h
        db 064h, 02Ch, 020h, 066h, 06Fh, 072h, 020h, 061h, 020h, 033h, 02Eh, 035h, 022h, 020h, 064h, 072h
        db 069h, 076h, 065h, 020h, 068h, 061h, 072h, 064h, 02Dh, 077h, 069h, 072h, 065h, 064h, 020h, 074h
        db 06Fh, 020h, 044h, 053h, 031h, 000h, 000h, 000h
        db 057h, 068h, 065h, 072h, 065h, 020h, 082h, 083h, 039h, 033h, 020h, 074h, 061h, 06Bh, 065h, 073h
        db 020h, 072h, 065h, 061h, 064h, 079h, 020h, 066h, 072h, 06Fh, 06Dh, 03Ah, 020h, 070h, 069h, 06Eh
        db 020h, 033h, 034h, 02Ch, 020h, 069h, 06Eh, 064h, 065h, 078h, 020h, 06Fh, 072h, 020h, 061h, 06Ch
        db 077h, 061h, 079h, 073h, 020h, 072h, 065h, 061h, 064h, 079h, 000h
        db 057h, 072h, 069h, 074h, 065h, 020h, 070h, 072h, 065h, 063h, 06Fh, 06Dh, 070h, 065h, 06Eh, 073h
        db 061h, 074h, 069h, 06Fh, 06Eh, 02Ch, 020h, 073h, 074h, 065h, 070h, 073h, 020h, 06Fh, 066h, 020h
        db 036h, 032h, 02Eh, 035h, 020h, 06Eh, 073h, 020h, 028h, 030h, 020h, 02Dh, 020h, 06Fh, 066h, 066h
        db 029h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 050h, 072h, 065h, 063h, 06Fh, 06Dh, 070h, 065h, 06Eh, 073h, 061h, 074h, 069h, 06Fh, 06Eh, 020h
        db 066h, 072h, 06Fh, 06Dh, 020h, 074h, 072h, 061h, 063h, 06Bh, 020h, 034h, 034h, 020h, 06Fh, 06Eh
        db 06Ch, 079h, 000h, 000h, 000h, 000h
        db 056h, 069h, 072h, 074h, 075h, 061h, 06Ch, 020h, 066h, 06Ch, 06Fh, 070h, 070h, 079h, 020h, 069h
        db 06Eh, 073h, 074h, 065h, 061h, 064h, 020h, 06Fh, 066h, 020h, 041h, 03Ah, 020h, 06Fh, 072h, 020h
        db 042h, 03Ah, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h
        db 02Eh, 066h, 064h, 064h, 020h, 069h, 06Dh, 061h, 067h, 065h, 020h, 06Fh, 066h, 020h, 074h, 068h
        db 065h, 020h, 076h, 069h, 072h, 074h, 075h, 061h, 06Ch, 020h, 066h, 06Ch, 06Fh, 070h, 070h, 079h
        db 02Eh, 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 070h, 069h, 063h, 06Bh, 020h, 066h, 072h
        db 06Fh, 06Dh, 020h, 061h, 020h, 06Ch, 069h, 073h, 074h, 000h
        db 055h, 053h, 042h, 020h, 06Dh, 06Fh, 075h, 073h, 065h, 03Ah, 020h, 077h, 068h, 065h, 06Eh, 020h
        db 06Fh, 066h, 066h, 02Ch, 020h, 070h, 072h, 06Fh, 067h, 072h, 061h, 06Dh, 073h, 020h, 073h, 065h
        db 065h, 020h, 06Eh, 06Fh, 020h, 06Dh, 06Fh, 075h, 073h, 065h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h
        db 050h, 043h, 04Dh, 020h, 070h, 06Ch, 061h, 079h, 065h, 072h, 020h, 028h, 06Dh, 075h, 073h, 069h
        db 063h, 02Ch, 020h, 067h, 061h, 06Dh, 065h, 020h, 073h, 06Fh, 075h, 06Eh, 064h, 073h, 029h, 03Ah
        db 020h, 06Fh, 066h, 066h, 020h, 02Dh, 020h, 06Eh, 06Fh, 074h, 068h, 069h, 06Eh, 067h, 020h, 070h
        db 06Ch, 061h, 079h, 073h, 000h
        db 04Ch, 065h, 066h, 074h, 020h, 061h, 06Eh, 064h, 020h, 072h, 069h, 067h, 068h, 074h, 020h, 06Dh
        db 06Fh, 075h, 073h, 065h, 020h, 062h, 075h, 074h, 074h, 06Fh, 06Eh, 073h, 020h, 061h, 072h, 065h
        db 020h, 073h, 077h, 061h, 070h, 070h, 065h, 064h, 000h, 000h, 000h, 000h
        db 041h, 020h, 06Ch, 069h, 073h, 074h, 065h, 064h, 020h, 06Fh, 072h, 020h, 06Fh, 077h, 06Eh, 020h
        db 06Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 02Eh, 020h, 041h, 070h, 070h, 06Ch, 069h, 065h, 064h
        db 020h, 06Fh, 06Eh, 020h, 001h, 046h, 034h, 001h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h
        db 04Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 020h, 070h, 061h, 073h, 073h, 077h, 06Fh, 072h, 064h
        db 03Ah, 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 074h, 079h, 070h, 065h, 020h, 061h, 067h
        db 061h, 069h, 06Eh, 02Eh, 020h, 054h, 068h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 06Eh
        db 065h, 076h, 065h, 072h, 020h, 073h, 068h, 06Fh, 077h, 073h, 020h, 069h, 074h, 000h
        db 043h, 061h, 072h, 064h, 020h, 061h, 063h, 063h, 065h, 073h, 073h, 020h, 06Fh, 076h, 065h, 072h
        db 020h, 057h, 065h, 062h, 044h, 041h, 056h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 057h, 065h, 062h, 044h, 041h, 056h, 020h, 06Ch, 06Fh, 067h, 069h, 06Eh, 020h, 06Eh, 061h, 06Dh
        db 065h, 02Eh, 020h, 053h, 061h, 076h, 065h, 064h, 020h, 061h, 066h, 074h, 065h, 072h, 020h, 001h
        db 046h, 034h, 001h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 057h, 065h, 062h, 044h, 041h, 056h, 020h, 070h, 061h, 073h, 073h, 077h, 06Fh, 072h, 064h, 03Ah
        db 020h, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 074h, 079h, 070h, 065h, 020h, 069h, 074h, 02Eh
        db 020h, 04Eh, 065h, 065h, 064h, 073h, 020h, 074h, 068h, 065h, 020h, 06Eh, 061h, 06Dh, 065h, 020h
        db 074h, 06Fh, 06Fh, 000h
        db 057h, 065h, 062h, 020h, 055h, 049h, 020h, 06Bh, 065h, 079h, 03Ah, 020h, 001h, 082h, 08Ah, 001h
        db 020h, 02Dh, 020h, 063h, 072h, 065h, 061h, 074h, 065h, 020h, 06Eh, 065h, 077h, 02Ch, 020h, 073h
        db 068h, 06Fh, 077h, 06Eh, 020h, 06Fh, 06Eh, 063h, 065h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 057h, 072h, 069h, 074h, 065h, 020h, 074h, 068h, 065h, 020h, 063h, 068h, 061h, 06Eh, 067h, 065h
        db 073h, 020h, 074h, 06Fh, 020h, 074h, 068h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 061h
        db 06Eh, 064h, 020h, 072h, 065h, 073h, 074h, 061h, 072h, 074h, 020h, 074h, 068h, 065h, 020h, 06Dh
        db 061h, 063h, 068h, 069h, 06Eh, 065h, 000h
        db 04Ch, 065h, 061h, 076h, 065h, 020h, 077h, 069h, 074h, 068h, 06Fh, 075h, 074h, 020h, 073h, 061h
        db 076h, 069h, 06Eh, 067h, 03Ah, 020h, 070h, 072h, 065h, 073h, 073h, 020h, 001h, 080h, 090h, 032h
        db 001h, 020h, 074h, 077h, 069h, 063h, 065h, 020h, 069h, 066h, 020h, 074h, 068h, 065h, 072h, 065h
        db 020h, 061h, 072h, 065h, 020h, 063h, 068h, 061h, 06Eh, 067h, 065h, 073h, 000h
        db 041h, 06Ch, 06Ch, 020h, 076h, 061h, 06Ch, 075h, 065h, 073h, 020h, 062h, 061h, 063h, 06Bh, 020h
        db 074h, 06Fh, 020h, 066h, 061h, 063h, 074h, 06Fh, 072h, 079h, 020h, 028h, 073h, 061h, 076h, 065h
        db 020h, 077h, 069h, 074h, 068h, 020h, 001h, 046h, 034h, 001h, 029h, 000h
        db 052h, 065h, 061h, 064h, 069h, 06Eh, 067h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 073h, 065h
        db 074h, 074h, 069h, 06Eh, 067h, 073h, 02Eh, 02Eh, 02Eh, 000h
        db 04Eh, 06Fh, 020h, 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h, 065h, 020h, 062h, 06Fh, 061h
        db 072h, 064h, 03Ah, 020h, 070h, 06Fh, 072h, 074h, 073h, 020h, 032h, 038h, 068h, 02Dh, 032h, 044h
        db 068h, 020h, 061h, 072h, 065h, 020h, 073h, 069h, 06Ch, 065h, 06Eh, 074h, 02Eh, 020h, 052h, 065h
        db 073h, 065h, 074h, 020h, 06Dh, 061h, 063h, 068h, 069h, 06Eh, 065h, 02Eh, 000h
        db 054h, 068h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 064h, 06Fh, 065h, 073h, 020h, 06Eh
        db 06Fh, 074h, 020h, 061h, 06Eh, 073h, 077h, 065h, 072h, 02Eh, 020h, 052h, 065h, 073h, 065h, 074h
        db 020h, 074h, 068h, 065h, 020h, 06Dh, 061h, 063h, 068h, 069h, 06Eh, 065h, 02Eh, 000h
        db 054h, 068h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 064h, 069h, 064h, 020h, 06Eh, 06Fh
        db 074h, 020h, 061h, 06Eh, 073h, 077h, 065h, 072h, 02Eh, 020h, 052h, 065h, 073h, 065h, 074h, 020h
        db 06Dh, 061h, 063h, 068h, 069h, 06Eh, 065h, 02Eh, 000h
        db 057h, 072h, 069h, 074h, 069h, 06Eh, 067h, 020h, 074h, 06Fh, 020h, 074h, 068h, 065h, 020h, 062h
        db 06Fh, 061h, 072h, 064h, 02Eh, 02Eh, 02Eh, 000h
        db 054h, 068h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 072h, 065h, 066h, 075h, 073h, 065h
        db 064h, 03Ah, 020h, 063h, 068h, 065h, 063h, 06Bh, 020h, 074h, 068h, 065h, 020h, 076h, 061h, 06Ch
        db 075h, 065h, 073h, 02Eh, 020h, 04Eh, 06Fh, 074h, 020h, 073h, 061h, 076h, 065h, 064h, 000h, 000h
        db 057h, 065h, 062h, 044h, 041h, 056h, 020h, 06Eh, 065h, 065h, 064h, 073h, 020h, 061h, 020h, 06Eh
        db 061h, 06Dh, 065h, 020h, 061h, 06Eh, 064h, 020h, 061h, 020h, 070h, 061h, 073h, 073h, 077h, 06Fh
        db 072h, 064h, 02Eh, 020h, 04Eh, 06Fh, 074h, 020h, 073h, 061h, 076h, 065h, 064h, 000h
        db 043h, 068h, 061h, 06Eh, 067h, 065h, 073h, 03Ah, 020h, 001h, 046h, 034h, 001h, 020h, 02Dh, 020h
        db 073h, 061h, 076h, 065h, 02Ch, 020h, 001h, 080h, 090h, 032h, 001h, 020h, 061h, 067h, 061h, 069h
        db 06Eh, 020h, 02Dh, 020h, 06Ch, 065h, 061h, 076h, 065h, 020h, 077h, 069h, 074h, 068h, 06Fh, 075h
        db 074h, 020h, 073h, 061h, 076h, 069h, 06Eh, 067h, 000h, 000h, 000h, 000h, 000h
        db 052h, 065h, 073h, 074h, 061h, 072h, 074h, 069h, 06Eh, 067h, 020h, 074h, 068h, 065h, 020h, 06Dh
        db 061h, 063h, 068h, 069h, 06Eh, 065h, 02Eh, 02Eh, 02Eh, 000h
        db 054h, 068h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 064h, 069h, 064h, 020h, 06Eh, 06Fh
        db 074h, 020h, 061h, 06Eh, 073h, 077h, 065h, 072h, 02Eh, 020h, 052h, 065h, 073h, 065h, 074h, 020h
        db 074h, 068h, 065h, 020h, 06Dh, 061h, 063h, 068h, 069h, 06Eh, 065h, 03Ah, 020h, 001h, 082h, 082h
        db 08Eh, 084h, 02Bh, 091h, 081h, 090h, 001h, 000h
        db 054h, 061h, 070h, 065h, 020h, 069h, 073h, 020h, 074h, 068h, 065h, 020h, 06Ch, 06Fh, 061h, 064h
        db 065h, 072h, 027h, 073h, 020h, 06Ch, 061h, 073h, 074h, 020h, 072h, 065h, 073h, 06Fh, 072h, 074h
        db 03Ah, 020h, 069h, 074h, 020h, 063h, 061h, 06Eh, 06Eh, 06Fh, 074h, 020h, 062h, 065h, 020h, 073h
        db 077h, 069h, 074h, 063h, 068h, 065h, 064h, 020h, 06Fh, 066h, 066h, 000h
        db 055h, 06Eh, 061h, 076h, 061h, 069h, 06Ch, 061h, 062h, 06Ch, 065h, 03Ah, 020h, 074h, 068h, 065h
        db 020h, 062h, 06Fh, 06Fh, 074h, 020h, 073h, 06Fh, 075h, 072h, 063h, 065h, 020h, 069h, 073h, 020h
        db 074h, 068h, 065h, 020h, 062h, 075h, 069h, 06Ch, 074h, 02Dh, 069h, 06Eh, 020h, 052h, 04Fh, 04Dh
        db 000h
        db 055h, 06Eh, 061h, 076h, 061h, 069h, 06Ch, 061h, 062h, 06Ch, 065h, 03Ah, 020h, 074h, 068h, 065h
        db 020h, 064h, 065h, 076h, 069h, 063h, 065h, 020h, 069h, 073h, 020h, 06Fh, 066h, 066h, 000h, 000h
        db 000h
        db 028h, 06Fh, 074h, 068h, 065h, 072h, 020h, 06Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 02Eh, 02Eh
        db 02Eh, 029h, 000h
        db 04Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 020h, 06Eh, 061h, 06Dh, 065h, 000h
        db 04Eh, 065h, 074h, 077h, 06Fh, 072h, 06Bh, 020h, 070h, 061h, 073h, 073h, 077h, 06Fh, 072h, 064h
        db 000h
        db 057h, 065h, 062h, 044h, 041h, 056h, 020h, 075h, 073h, 065h, 072h, 000h
        db 057h, 065h, 062h, 044h, 041h, 056h, 020h, 070h, 061h, 073h, 073h, 077h, 06Fh, 072h, 064h, 000h
        db 050h, 072h, 065h, 073h, 073h, 020h, 06Bh, 065h, 079h, 073h, 020h, 061h, 074h, 020h, 072h, 061h
        db 06Eh, 064h, 06Fh, 06Dh, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
        db 04Eh, 065h, 077h, 020h, 06Bh, 065h, 079h, 02Ch, 020h, 077h, 072h, 069h, 074h, 065h, 020h, 069h
        db 074h, 020h, 064h, 06Fh, 077h, 06Eh, 000h, 000h, 000h
        db 082h, 08Ah, 020h, 061h, 063h, 063h, 065h, 070h, 074h, 020h, 020h, 020h, 080h, 090h, 032h, 020h
        db 063h, 061h, 06Eh, 063h, 065h, 06Ch, 020h, 020h, 020h, 087h, 081h, 020h, 065h, 072h, 061h, 073h
        db 065h, 000h, 000h, 000h, 000h
        db 080h, 090h, 032h, 020h, 063h, 061h, 06Eh, 063h, 065h, 06Ch, 000h
        db 082h, 08Ah, 020h, 073h, 061h, 076h, 065h, 020h, 020h, 020h, 080h, 090h, 032h, 020h, 063h, 061h
        db 06Eh, 063h, 065h, 06Ch, 000h, 000h, 000h, 000h, 000h
        db 052h, 065h, 061h, 064h, 069h, 06Eh, 067h, 020h, 069h, 06Dh, 061h, 067h, 065h, 020h, 06Ch, 069h
        db 073h, 074h, 02Eh, 02Eh, 02Eh, 000h, 000h, 000h, 000h
        db 04Eh, 06Fh, 020h, 069h, 06Dh, 061h, 067h, 065h, 073h, 03Ah, 020h, 061h, 06Eh, 020h, 053h, 044h
        db 020h, 063h, 061h, 072h, 064h, 020h, 069h, 073h, 020h, 06Eh, 065h, 065h, 064h, 065h, 064h, 000h
        db 04Eh, 065h, 078h, 074h, 03Ah, 020h, 070h, 069h, 063h, 06Bh, 020h, 064h, 065h, 076h, 069h, 063h
        db 065h, 020h, 06Fh, 072h, 020h, 070h, 072h, 06Fh, 067h, 072h, 061h, 06Dh, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h
        db 042h, 061h, 063h, 06Bh, 020h, 074h, 06Fh, 020h, 06Bh, 065h, 079h, 073h, 000h, 000h, 000h, 000h
        db 000h
        db 046h, 061h, 063h, 074h, 06Fh, 072h, 079h, 020h, 076h, 061h, 06Ch, 075h, 065h, 073h, 02Eh, 020h
        db 001h, 046h, 034h, 001h, 020h, 02Dh, 020h, 073h, 061h, 076h, 065h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 000h
        db 082h, 08Ah, 020h, 070h, 069h, 063h, 06Bh, 020h, 020h, 020h, 080h, 090h, 032h, 020h, 063h, 061h
        db 06Eh, 063h, 065h, 06Ch, 000h, 000h, 000h, 000h
        db 043h, 06Fh, 06Dh, 062h, 06Fh, 04Ch, 069h, 074h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h
        db 073h, 065h, 074h, 075h, 070h, 02Eh, 020h, 054h, 068h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h
        db 020h, 073h, 074h, 06Fh, 072h, 065h, 073h, 020h, 074h, 068h, 065h, 020h, 073h, 065h, 074h, 074h
        db 069h, 06Eh, 067h, 073h, 02Eh, 00Ah, 001h, 082h, 08Ah, 001h, 020h, 02Dh, 020h, 070h, 069h, 063h
        db 06Bh, 020h, 066h, 072h, 06Fh, 06Dh, 020h, 061h, 020h, 06Ch, 069h, 073h, 074h, 02Ch, 020h, 065h
        db 06Eh, 061h, 062h, 06Ch, 065h, 020h, 06Fh, 072h, 020h, 064h, 069h, 073h, 061h, 062h, 06Ch, 065h
        db 02Eh, 00Ah, 001h, 092h, 080h, 081h, 001h, 02Ch, 020h, 001h, 087h, 081h, 001h, 020h, 02Dh, 020h
        db 06Eh, 065h, 078h, 074h, 020h, 061h, 06Eh, 064h, 020h, 070h, 072h, 065h, 076h, 069h, 06Fh, 075h
        db 073h, 020h, 070h, 061h, 067h, 065h, 02Eh, 00Ah, 00Ah, 001h, 046h, 032h, 001h, 020h, 02Dh, 020h
        db 066h, 061h, 063h, 074h, 06Fh, 072h, 079h, 020h, 076h, 061h, 06Ch, 075h, 065h, 073h, 02Eh, 00Ah
        db 001h, 046h, 033h, 001h, 020h, 02Dh, 020h, 06Ch, 061h, 06Eh, 067h, 075h, 061h, 067h, 065h, 020h
        db 028h, 052h, 075h, 073h, 073h, 069h, 061h, 06Eh, 02Fh, 045h, 06Eh, 067h, 06Ch, 069h, 073h, 068h
        db 029h, 02Eh, 00Ah, 001h, 046h, 034h, 001h, 020h, 02Dh, 020h, 077h, 072h, 069h, 074h, 065h, 020h
        db 074h, 06Fh, 020h, 074h, 068h, 065h, 020h, 062h, 06Fh, 061h, 072h, 064h, 020h, 061h, 06Eh, 064h
        db 020h, 072h, 065h, 073h, 074h, 061h, 072h, 074h, 020h, 074h, 068h, 065h, 020h, 06Dh, 061h, 063h
        db 068h, 069h, 06Eh, 065h, 02Eh, 00Ah, 001h, 080h, 090h, 032h, 001h, 020h, 02Dh, 020h, 06Ch, 065h
        db 061h, 076h, 065h, 020h, 077h, 069h, 074h, 068h, 06Fh, 075h, 074h, 020h, 073h, 061h, 076h, 069h
        db 06Eh, 067h, 020h, 028h, 074h, 077h, 069h, 063h, 065h, 020h, 069h, 066h, 020h, 074h, 068h, 065h
        db 072h, 065h, 020h, 061h, 072h, 065h, 020h, 063h, 068h, 061h, 06Eh, 067h, 065h, 073h, 029h, 02Eh
        db 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h
tabend:
