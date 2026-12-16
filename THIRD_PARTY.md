# Чужой код в составе

Все, что не перечислено здесь, написано для ComboLite и распространяется под
GNU GPL v3 ([LICENSE](LICENSE)), плата — под CERN-OHL-S v2
([hardware/LICENSE](hardware/LICENSE)).

## ПЛИС

| что | где в репозитории | откуда | условия |
|---|---|---|---|
| подставной загрузчик `boots` v3.0 (2 КБ) | `fpga/hdl/vendor/boots3/`, постоянной в `fpga/hdl/boot_rom.v` | Тимошенко А. В. (TIMSoft), [caglrc.cc/scalar/ware/540](https://caglrc.cc/scalar/ware/540/), `boots3.zip`; sha256 `BOOTS.BIN` — `cb5a7173f4a6abbd34721eba42b13914e653720daa89f370201716983ca97d6c`. Моя правка — `BOOTSq.bin` (исходник `bootq.asm`): выбор устройства и запрос к ESP | freeware: «может распространяться свободно при условии отсутствия прямой коммерческой выгоды» (`BOOTS.TXT`, п. 1); подробности — `fpga/hdl/vendor/boots3/README.md` |
| ядро контроллера дисковода, совместимое с КР1818ВГ93 | `fpga/hdl/vendor/fdc1793/` | IanPo (zx-pk.ru) — исходное ядро для компьютера Firefly; andykarpov — переработка для Karabas-Go; solegstar — [github.com/solegstar/FDC1793-Emul](https://github.com/solegstar/FDC1793-Emul); мои правки поверх него — [github.com/ekundo/FDC1793-Emul](https://github.com/ekundo/FDC1793-Emul); модуль CRC — генератор Easics NV | лицензия авторами не указана, шапки файлов сохранены |
| ядро звука YM2149 | `fpga/hdl/ym2149.v` — перевод с VHDL на Verilog | `quartus/src/ay/ym2149.vhd` из [svofski/vector06c-lesshadoks](https://github.com/svofski/vector06c-lesshadoks) | у файла автор и лицензия не указаны; репозиторий в целом — модифицированная BSD (ниже) |
| обвязка AY | `fpga/hdl/ay_iface.v` | `quartus/src/ay/ayglue.v` из svofski/vector06c-lesshadoks | модифицированная BSD (ниже) |
| страницы квазидиска | `fpga/hdl/kvaz_sram.v` | `kvaz.v` из svofski/vector06c-lesshadoks (В. Славинский, поддержка расширений Баркаря — И. Городецкий) | модифицированная BSD (ниже) |
| подавитель дребезга `purifier` | `fpga/hdl/vu_bus.v` | `vu_bus.v` из svofski/vector06c-lesshadoks | модифицированная BSD (ниже) |

Интерфейс USB-мыши на порту `D4h` повторяет контроллер KTSerg (тема
«Вектор-06Ц. подключение USB-мыши» на zx-pk.ru), чтобы работали программы,
написанные под него; код свой.

### Модифицированная BSD (В. Славинский)

```
Copyright (c) 2007, 2008  Viacheslav Slavinsky

All rights reserved.

Redistribution and use in source and binary forms, with or without modification, 
are permitted provided that the following conditions are met:

	Redistributions of source code must retain the above copyright notice, this 
	list of conditions and the following disclaimer.

	Redistributions in binary form must reproduce the above copyright notice, 
	this list of conditions and the following disclaimer in the documentation 
	and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## Прошивка ESP

| что | где в репозитории | откуда | условия |
|---|---|---|---|
| декодер MP3 minimp3 | `firmware/vendor/minimp3/` | [github.com/lieff/minimp3](https://github.com/lieff/minimp3) | CC0 1.0, текст — `firmware/vendor/minimp3/LICENSE` |
| проигрыватель модулей micromod | `firmware/vendor/micromod/` | Martin Cameron, [github.com/martincameron/micromod](https://github.com/martincameron/micromod) | модифицированная BSD (3 пункта), текст — `firmware/vendor/micromod/licence.txt` |
| шрифт Terminus 4.49.1 (CP866, 8x16) | `firmware/vendor/terminus/`, таблица в `firmware/font866.c` | Dimitar Zhekov, [terminus-font.sourceforge.net](https://terminus-font.sourceforge.net) | SIL Open Font License 1.1, текст — `firmware/vendor/terminus/OFL.TXT` |
| ядро блиттера | `firmware/vendor/blit2/` | то же ядро, что в эмуляторах «Вектора» автора ComboLite; с расширением TEXT, описанным в `firmware/vendor/blit2/README.txt` | GNU GPL v3, как весь репозиторий |

## Веб-интерфейс

| что | где в репозитории | откуда | условия |
|---|---|---|---|
| Preact 10.24.3 и hooks | `www/vendor/preact.mjs`, `www/vendor/hooks.mjs` | [preactjs.com](https://preactjs.com), файлы без изменений | MIT |
| htm 3.1.1 | `www/vendor/htm.mjs` | [github.com/developit/htm](https://github.com/developit/htm), файл без изменений | Apache-2.0 |
| шрифт PxPlus IBM VGA 8x16 (`WebPlus_IBM_VGA_8x16.woff`) | `www/vendor/ibmvga.woff` | VileR, The Ultimate Oldschool PC Font Pack 2.2, [int10h.org/oldschool-pc-fonts](https://int10h.org/oldschool-pc-fonts/) | Creative Commons Attribution-ShareAlike 4.0 |

Откуда что взято и как проверено — `www/vendor/README.md`.

## Программы для «Вектора»

Исполняемые файлы в `software/` — свои. Шрифт 6x10 в `TERM.COM` и других
программах — misc-fixed 6x10 из набора ucs-fonts Маркуса Куна (общественное
достояние: в файле `6x10.bdf` строка «Public domain terminal emulator font»).
