# Terminus Font 4.49.1: 256 знаков для CP866 8x16

Шрифт текстового режима 80x25 (`doc/TEXT.md`). Отсюда `tools/mkfont866.py`
собирает `fw/font866.c`: ESP заливает его в статику платы и отдаёт браузеру
(`/api/font`).

| | |
|---|---|
| источник | <https://sourceforge.net/projects/terminus-font/files/terminus-font-4.49/terminus-font-4.49.1.tar.gz> |
| sha256 архива | `d961c1b781627bf417f9b340693d64fc219e0113ad3a3af1a3424c7aa373ef79` |
| файл | `ter-u16v.bdf` -- 8x16, вес VGA (для консоли на ЭЛТ VGA) |
| варианты автора | `alt/dv1.diff` (русские «в» и «д»: без него «в» высокая, «д» как g), `alt/td1.diff` (тильда) |
| авторы | Copyright (C) 2020 Dimitar Toshkov Zhekov, with Reserved Font Name "Terminus Font" |
| лицензия | SIL Open Font License 1.1 (`OFL.TXT`, копия из архива) |

`cp866.hex` -- 255 знаков, которые нужны CP866 (значки CP437 на 01h-1Fh,
ASCII, кириллица, псевдографика, Ёё, № и прочее), переписаны из `.bdf` в
строки вида `.hex` (код юникода, 32 шестнадцатеричные цифры); точки без
правок. Пересобрать его:

    tar xzf terminus-font-4.49.1.tar.gz && cd terminus-font-4.49.1
    patch -p1 -i alt/dv1.diff && patch -p1 -i alt/td1.diff
    python3 tools/mkfont866.py --from .../terminus-font-4.49.1/ter-u16v.bdf

OFL разрешает встраивать шрифт в программы и менять его. У Terminus есть
зарезервированное имя «Terminus Font»: мой изменённый набор так не
называется (в прошивке это `font866`), лицензия и авторы идут вместе с ним --
этот каталог и шапка `fw/font866.c`.
