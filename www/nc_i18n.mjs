/* Русский для NC (www/nc.mjs). Ключ — английская строка, как в www/i18n.mjs;
 * чего нет здесь, NC ищет в словаре проводника (RU оттуда), поэтому общие
 * строки — настройки платы, состояние привода, отказы раскладчика — тут не
 * повторяются. Полноту сверяет tools/test_nc.mjs.
 *
 * ~ отмечает горячую букву пункта меню и кнопки. В русском она своя, и
 * нажимать её можно и в английской раскладке: NC сверяет клавишу по месту
 * на клавиатуре (ЙЦУКЕН, см. nc_tui.mjs, hot_eq). */
export const NC_RU = {
  'mode:': 'режим:',
  /* страницы SETUP.COM (sw/setstr.txt): подписи, значения и вложенность как там */
  'Built-in ROM': 'ПЗУ машины',
  'Board ROM': 'ПЗУ платы',
  'Autostart after loading': 'Автозапуск после загрузки',
  'Floppy (ВГ93)': 'НГМД (ВГ93)',
  'floppy cable': 'шлейф НГМД',
  'Shugart': 'Shugart',
  'PC, twisted': 'ПК, с перекруткой',
  'drive order': 'порядок НГМД',
  'Normal': 'Прямой',
  'Swapped': 'A: и B: переставлены',
  'floppy ready': 'готовность НГМД',
  'Pin 34': 'Контакт 34',
  'Index': 'Индекс',
  'Always': 'Всегда',
  'write precompensation (steps)': 'предкомпенсация (шагов)',
  'precompensation from track 44': 'предкомпенсация с 44-й дорожки',
  'Hard disk (IDE)': 'НЖМД (IDE)',
  'Q50: 1280x1024, 5:4, 50 Hz': 'Q50: 1280x1024, 5:4, 50 Гц',
  'W60: 1440x900, 16:10, 60 Hz': 'W60: 1440x900, 16:10, 60 Гц',
  'Q60: 1280x1024, 5:4, 60 Hz': 'Q60: 1280x1024, 5:4, 60 Гц',
  'blitter': 'блиттер',
  'Copier (port 3Eh)': 'Копировщик (порт 3Eh)',
  'left-handed': 'для левши',
  'AY': 'AY',
  'channel A': 'канал A',
  'channel B': 'канал B',
  'channel C': 'канал C',
  'volume': 'громкость',
  'Speaker (PC0)': 'Динамик (PC0)',
  'PCM': 'PCM',
  'left': 'левый',
  'right': 'правый',
  'reset from image on ВВОД+БЛК': 'сброс из образа по ВВОД+БЛК',
  'save to image': 'сохранять в образ',
  'system area (.fdd image)': 'системная область (образ .fdd)',
  'virtual': 'виртуальный',
  'None': 'Нет',
  'Help': 'Помощь', 'View': 'Чтение', 'Quit': 'Выход',

  /* общие кнопки */
  '~O~K': '~Д~а', 'Error': 'Ошибка', '~Y~es': '~Д~а', '~N~o': '~Н~ет', '~C~ancel': '~О~тмена',
  '~C~lose': '~З~акрыть', '~S~ave': '~С~охранить',

  /* диски */
  'ComboLite HD': 'ComboLite HD',
  'Archive in this browser tab': 'архив во вкладке браузера',
  'Files from this computer': 'файлы с этого компьютера',
  'SD card of the board': 'SD-карта платы',
  '<no hard disk>': '<нет НЖМД>', 'update the firmware': 'обновите прошивку', 'vector.hdd': 'vector.hdd',
  'no /fdd': 'нет /fdd',
  'The board does not keep the hard disk as the folder /fdd of disk images. Update the board firmware: Options → Update.':
    'Плата не ведёт НЖМД папкой образов дискет /fdd. Обновите прошивку платы: Настройки → Обновление.',
  'The hard disk on the card is the image vector.hdd. NC works only with the folder /fdd: put the disks there as .fdd files and remove vector.hdd.':
    'НЖМД на карте — образ vector.hdd. NC работает только с папкой /fdd: положите дискеты туда файлами .fdd и уберите vector.hdd.',
  'No hard disk: no SD card in the board or no .fdd images in the folder /fdd on it. Ctrl-R rereads.':
    'НЖМД нет: в плате нет SD-карты или в её папке /fdd нет образов .fdd. Ctrl-R — перечитать.',
  '<reading…>': '<чтение…>',
  '<save>': '<сохранить>', 'download .zip': 'скачать .zip',
  '<choose>': '<выбрать>', 'from computer': 'с компьютера',
  '<no card>': '<нет карты>', 'needs rev5': 'нужна rev5',
  '<WebDAV>': '<WebDAV>', 'sign in': 'войти',
  'QD 10h': 'Квазидиск 10h', 'QD 11h': 'Квазидиск 11h', 'system': 'система',

  /* WebDAV */
  'WebDAV refused the name or password': 'WebDAV не принял имя или пароль',
  'WebDAV': 'WebDAV',
  'Name and password of WebDAV on the board (Options → SD card → WebDAV). Kept in this tab only.':
    'Имя и пароль WebDAV платы (Настройки → WebDAV). Хранятся только в этой вкладке.',
  'User:    ': 'Имя:    ',
  'Password:': 'Пароль: ',
  'WebDAV is off on the board: Options → WebDAV': 'WebDAV на плате выключен: Настройки → WebDAV',
  'The card as a network folder: Finder, Explorer, davfs2; only with its own name and password.':
    'Карта как сетевая папка: Finder, Проводник, davfs2; только со своим именем и паролем.',
  'open the card over WebDAV': 'открыть карту по WebDAV',
  'Basic over plain HTTP: the password travels in the clear, keep the board on your own network':
    'Basic по незащищённому HTTP: пароль идёт открытым текстом, используйте плату только в доверенной сети',
  'address: %1': 'адрес: %1',
  'set a name and password first': 'сначала задайте имя и пароль',
  'WebDAV needs both a user name and a password': 'WebDAV нужны и имя, и пароль',

  /* меню */
  '~L~eft': '~Л~евая', '~R~ight': '~П~равая', '~F~iles': '~Ф~айл', '~D~isk': '~Д~иск',
  '~C~ommands': '~К~оманды', '~O~ptions': '~Н~астройки',
  '~H~elp': '~П~омощь', 'Co~m~puter menu': '~М~еню ПЭВМ', '~V~iew': '~Ч~тение',
  '~A~ttributes': '~А~трибуты', '~C~opy': '~К~опировать', '~R~ename or move': '~П~ереименовать',
  'Ma~k~e directory': '~Н~овый каталог', '~D~elete': '~У~далить',
  '~S~elect group': '~В~ыделить группу', '~U~nselect group': '~С~нять выделение',
  '~I~nvert selection': '~О~братить выделение', '~Q~uit': 'В~ы~ход',
  '~L~abel or swap disk': '~М~етка или номер', '~E~rase disk': '~О~чистить диск',
  '~C~heck disk': '~П~роверить диск', '~D~isk to image': 'Диск в ~о~браз',
  '~B~oard programs to disk': 'Программы ~п~латы на диск',
  '~R~eread all': 'П~е~речитать всё',
  '~F~ind file': '~П~оиск файла', '~S~wap panels': 'Пом~е~нять панели',
  '~V~ector screen': '~Э~кран ПЭВМ', 'Co~m~puter…': 'ПЭ~В~М…', 'Fl~o~ppy drive…': '~Н~ГМД…',
  'Save ~a~rchive .zip': '~С~охранить архив .zip', '~W~indows': '~W~indows',
  '~C~onfiguration…': '~К~онфигурация…', 'Lo~a~der…': '~З~агрузчик…', '~D~evices…': '~У~стройства…', 'S~o~und…': '~З~вук…',
  '~N~etwork…': '~С~еть…', '~D~rive…': '~Н~акопитель…', 'D~r~ive…': 'На~к~опитель…', '~U~pdate…': '~О~бновление…',
  '~L~anguage: %1': '~Я~зык: %1',
  '~B~rief': '~К~ратко', '~F~ull': '~П~одробно', '~I~nfo': '~И~нформация',
  '~N~ame': 'По ~и~мени', '~E~xtension': 'По ~т~ипу', '~S~ize': 'По ~р~азмеру', '~U~nsorted': '~Б~ез сортировки',
  '~R~e-read': 'П~е~речитать',

  /* панель */
  'Vector touched the disk: Ctrl-R': 'Вектор писал на диск: Ctrl-R',
  'Name': 'Имя', 'Size': 'Размер', 'Label': 'Метка', 'Info': 'Сведения',
  '%1 bytes in %2': '%1 байт в %2',
  '%1 free': 'свободно %1',
  '►UP--DIR◄': '►ВВЕРХ◄', '►SUB-DIR◄': '►КАТАЛОГ◄',
  'ComboLite': 'ComboLite', 'Drive': 'Накопитель', 'Source': 'Источник', 'Capacity': 'Ёмкость',
  'Wi-Fi': 'Wi-Fi', 'Disk': 'Диск', 'Used': 'Занято', 'Free': 'Свободно', 'Free entries': 'Свободных записей',
  'Damaged': 'Повреждено', 'Archive': 'Архив', 'Select': 'Выделить', 'Unselect': 'Снять выделение',

  /* копия и прочее */
  'reading disk %1…': 'чтение диска %1…',
  'reading %1…': 'чтение %1…',
  'the card can be read only over WebDAV: Options → WebDAV': 'карту можно читать только по WebDAV: Настройки → WebDAV',
  'the card can be written only over WebDAV: Options → WebDAV': 'на карту можно писать только по WebDAV: Настройки → WebDAV',
  'copy the files inside the folder, not the folder': 'копируйте файлы из папки, а не саму папку',
  'no drive %1:': 'нет диска %1:', 'no drive %1': 'нет диска %1', 'no disk %1': 'нет диска %1',
  'no such folder: %1': 'нет такого каталога: %1',
  'Rename/Move': 'Переименование', 'Copy': 'Копия', 'Move': 'Перенос',
  'Rename or move %1 to:': 'Переименовать или перенести %1 в:',
  'Copy %1 to:': 'Копировать %1 в:',
  '~R~ename/Move': '~П~еренести',
  'only files can move between user areas': 'между областями переносятся только файлы',
  'a new name fits only one file': 'новое имя годится только для одного файла',
  'writing disk %1…': 'запись диска %1…',
  'copied, but the source stayed: %1': 'скопировано, но источник остался: %1',
  'writing %1…': 'запись %1…',
  'say which disk: HDD:\\1F\\': 'укажите диск: HDD:\\1F\\',
  'the root holds disks, not files: open a disk first': 'в корне НЖМД диски, а не файлы: откройте диск',
  'Disk image': 'Образ диска',
  'Disk %1 holds %2. Replace them all with the image %3?': 'На диске %1 %2. Заменить всё образом %3?',
  '~R~eplace': '~З~аменить',
  '%1 tail sectors dropped': 'отброшено секторов в хвосте: %1',
  '%1 already on disk %2: %3': '%1 уже на диске %2: %3',
  '~O~verwrite': '~З~аменить', '~S~kip': '~П~ропустить',
  'Erase disk': 'Очистка диска',
  '~R~emove': '~У~брать', 'Delete': 'Удаление',
  'Do you wish to delete %1?': 'Удалить %1?',
  'erasing disk %1…': 'очистка диска %1…',
  'deleting %1…': 'удаление %1…',
  'user areas live in the root of a disk': 'области пользователя заводятся в корне диска',
  'Make directory': 'Новый каталог',
  'A user area of disk %1, 1..%2. It stays until it holds a file.':
    'Область пользователя диска %1, 1..%2. В каталоге диска она появится с первым файлом.',
  'USER': 'USER', 'Name:': 'Имя:',
  'File attributes': 'Атрибуты файла',
  'Read only (R/O)': 'Только чтение (R/O)',
  'System (SYS), hidden from DIR': 'Системный (SYS), DIR его не показывает',
  '~S~et': '~У~становить',
  'Label:      ': 'Метка:      ',
  'Swap with:  ': 'Обмен с:    ',
  'the label holds a character KOI-8 does not have': 'в метке знак, которого нет в КОИ-8',
  'writing the label…': 'запись метки…',
  'Swap disks': 'Обмен дисков', 'Swap disks %1 and %2?': 'Поменять местами диски %1 и %2?',
  '~S~wap': '~П~оменять', 'swapping %1 and %2…': 'обмен дисков %1 и %2…',
  'stand on a disk of HDD:': 'встаньте на диск в HDD:',
  'System entries': 'Системных записей', 'Damaged, safe': 'Повреждено, безопасно',
  'Damaged, risky': 'Повреждено, опасно',
  'Risky entries point at blocks of a file and are left alone.': 'Опасные записи указывают на блоки другого файла и не изменяются.',
  '~R~epair': '~И~справить', 'Check disk %1': 'Проверка диска %1', '%1 freed': 'освобождено: %1',
  'open a disk of HDD: first': 'сначала откройте диск в HDD:',
  'Board programs': 'Программы платы', 'Put %1 on disk %2?': 'Скопировать %1 на диск %2?', '~P~ut': '~С~копировать',

  /* просмотр */
  'bytes': 'байт', 'Unwrap': 'Длинные', 'Wrap': 'Перенос', 'Text': 'Текст', 'Hex': 'Hex',

  /* поиск */
  'Find file': 'Поиск файла', 'Searches all disks of HDD:, by name or label.': 'Ищет по всем дискам HDD:, по имени или метке.',
  'File(s) to find:': 'Что искать:', '~S~tart': '~И~скать',
  'Still reading the disks; the result may be short.': 'Диски ещё читаются, найдено может быть не всё.',
  'No files found': 'Ничего не найдено', 'Find file: %1': 'Поиск: %1', '~G~o to': '~П~ерейти',
  'The archive is empty: copy disks or files to ZIP: first.': 'Архив пуст: скопируйте в ZIP: диски или файлы.',

  /* машина */
  'the board has no FPGA answering': 'ПЛИС платы не отвечает',
  'ВВОД+БЛК — restart from ROM': 'ВВОД+БЛК — перезапуск из ПЗУ',
  'СБР+БЛК — restart from RAM': 'СБР+БЛК — перезапуск из ОЗУ',
  'The screen of the Vector': 'Экран «Вектора»',
  'Computer': 'ПЭВМ', 'Restart the Vector from ROM?': 'Перезапустить «Вектор» из ПЗУ?',
  'Restart the Vector from RAM?': 'Перезапустить «Вектор» из ОЗУ?',
  '~R~estart': '~П~ерезапустить', 'Loader': 'Загрузчик',
  'this board does not mirror the screen': 'эта плата не снимает экран',
  'The screen of the Vector · %1 frames a second · %2 · F: full screen · any other key returns': 'Экран «Вектора» · %1 кадров в секунду · %2 · F — на весь экран · другая клавиша — назад',
  'S: sound is on': 'S: звук включён', 'S: sound is off': 'S: звук выключен',
  'the board cannot press the computer keys': 'плата не может нажимать клавиши ПЭВМ',

  /* плата */
  'Devices': 'Устройства', 'Sound': 'Звук', 'status line on the screen': 'строка состояния на экране',
 'Format quasi-disks C: and D: at power-on': 'Форматировать квазидиски C: и D: при включении', 'Quasi-disks': 'Квазидиски', 'Copier and mouse': 'Копировщик и мышь', '~F~loppy ↔ image': '~Д~искета ↔ образ',
 'Quasi-disk 10h': 'Квазидиск 10h', 'Quasi-disk 11h': 'Квазидиск 11h',
  'HDD': 'НЖМД', 'VGA output (RAM mirror)': 'Выход VGA (зеркало ОЗУ)', 'Timer': 'Таймер ВИ53',
  /* карта */
  'folder fdd, %1 disks': 'папка fdd, дисков: %1', 'Re~s~can fdd': '~П~ерестроить fdd', 'QD ~1~0h…': '~К~Д 10h…', 'QD 1~1~h…': 'КД 1~1~h…', 'no SD card in the board': 'в плате нет SD-карты',
  'The Vector sees the new count after a restart.': '«Вектор» увидит новое число после перезапуска.',
  'Save quasi-disk %1': 'Сохранение квазидиска %1',
  'Changes go back to their images by themselves when enabled; here — now, or into a new image.':
    'Если включено, изменения уходят в свои образы сами; здесь — сейчас или в новый образ.',
  'New image:': 'Новый образ:', '~N~ow': '~С~ейчас', 'Save ~a~s': 'В ~н~овый',
  'saved': 'сохранено', 'saved as %1': 'сохранено в %1',
  'System tracks of the HDD from it': 'Системные дорожки НЖМД отсюда',
  'Into the virtual drive as A:': 'В виртуальный НГМД как A:',
  'Into the virtual drive as B:': 'В виртуальный НГМД как B:',
  'Write it onto the floppy in A:': 'Записать на дискету в A:',
  'Write it onto the floppy in B:': 'Записать на дискету в B:',
  'Quasi-disk 10h from it': 'Квазидиск 10h отсюда', 'Quasi-disk 11h from it': 'Квазидиск 11h отсюда',
  'Floppy drive': 'НГМД',
  'Write %1 onto the floppy in %2? It must be formatted for the Vector; what is on it is lost.':
    'Записать %1 на дискету в %2? Она должна быть размечена под «Вектор»; что на ней было, пропадёт.',
  '~W~rite': '~З~аписать', 'Drive:': 'Привод:', 'Image in fdd/:': 'Образ в fdd/:',
  'Reading makes this image on the card; writing puts it on a floppy formatted for the Vector.':
    'Чтение создаёт этот образ на карте; запись переносит его на дискету, размеченную под «Вектор».',
  '~F~loppy → image': '~Д~искета → образ', '~I~mage → floppy': '~О~браз → дискета',
  'name the image': 'назовите образ', 'no %1 in fdd/': 'в fdd/ нет %1', '%1 exists. Replace it?': '%1 уже есть. Заменить?',
  'reading the floppy: cylinder %1 of %2': 'чтение дискеты: цилиндр %1 из %2',
  'writing the floppy: cylinder %1 of %2': 'запись дискеты: цилиндр %1 из %2',
  '%1: done, %2 tracks': '%1: готово, дорожек %2',
  '%1: the Vector touched the drive, stopped — try again': '%1: «Вектор» обратился к НГМД, остановлено — повторите',
  '%1: the Vector was using the drive, not started': '%1: НГМД был занят «Вектором», не начато',
  '%1: failed at cylinder %2, side %3, sector %4 (status %5)': '%1: сбой на цилиндре %2, стороне %3, секторе %4 (состояние %5)',

  /* сеть, накопитель, обновление */
  'Network': 'Сеть', 'Signal': 'Сигнал', 'Firmware': 'Прошивка',
  'The scan takes a couple of seconds and holds the board.': 'Поиск длится несколько секунд, в это время плата занята.',
  'The ~a~ir': '~С~канировать', 'The ~l~og': '~Л~ог', '~F~orget': 'С~б~рос', 'The air': 'Сети поблизости', 'The log': 'Лог',
  'State': 'Состояние', 'Serial': 'Номер', 'Sector': 'Сектор', 'Writes': 'Запись',
  'Update': 'Обновление', 'Nothing new in the release': 'В выпуске нового нет',
  '~I~nstall and restart': '~У~становить и перезапустить',

  /* конфигурация */
  'Configuration': 'Конфигурация', 'Screen colors:': 'Цвета экрана:', 'Color': 'Цветной',
  'Black & White': 'Чёрно-белый', 'Laptop': 'Ноутбук', 'Language:': 'Язык:',
  'Default UI:': 'UI по умолчанию:',
  'The default UI is now %1. Go there now?': 'Теперь UI по умолчанию — %1. Перейти?',
  'Hide empty disks': 'Скрывать пустые диски', 'Clock': 'Часы', 'Key bar': 'Строка клавиш',

  /* выход, команды, опрос */
  'Norton Commander': 'Norton Commander', 'Leave NC for Windows?': 'Выйти из NC в Windows?',
  'Bad command or file name': 'Неверная команда или имя файла',
  'labels…': 'метки…', 'reading %1 of %2': 'чтение %1 из %2',
  'The Vector touched the disk': '«Вектор» писал на диск',
  'The Vector wrote to the disk itself — what you see may be stale. Reread?':
    '«Вектор» сам писал на диск — показанное могло устареть. Перечитать?',
  '~R~eread': '~П~еречитать',
  'The board secret — printed to its console on first start. Needed once: the session key is derived from it and lives until this tab is closed.':
    'Ключ доступа платы — она выводит его в консоль при первом запуске. Нужен один раз: из него выводится сеансовый ключ, он действует до закрытия вкладки.',
  'Secret:': 'Ключ доступа:', '~S~ign in': '~В~ойти', '~J~oin': '~П~одключиться', '~L~ook again': '~О~бновить',

  /* НЖМД-папка rev4: дискеты — файлы /fdd/NNNN_Метка.fdd */
  '~N~ew disk': '~Н~овый диск', 'Ren~u~mber disks': 'Перенумеро~в~ать диски',
  'Disk set changed: restart the Vector': 'Набор дисков изменён: перезапустите «Вектор»',
  'Folder /fdd changed: Ctrl-R': 'Папка /fdd изменилась: Ctrl-R',
  'File': 'Файл', 'File:': 'Файл:', 'at the start': 'в начало', 'stays': 'на месте',
  'Unfinished change': 'Недоделанная правка',
  'A change of the disk set was interrupted: %1 of %2 renames done. Finish it?':
    'Правка набора дисков прервалась: сделано %1 переименований из %2. Доделать?',
  '~F~inish': '~Д~оделать', '~D~rop': '~Б~росить',
  'renaming: %1 of %2': 'переименование: %1 из %2',
  'The folder /fdd was changed past NC: the board rebuilt the list of disks. Look at it and try again.':
    'Папку /fdd меняли мимо NC: плата пересобрала список дисков. Проверьте его и повторите.',
  'Renumber disks': 'Перенумеровать диски',
  'All disk names already follow the scheme.': 'Имена всех дисков уже по схеме.',
  'Disk names in /fdd do not follow the scheme “NNNN_Label.fdd”. A new disk, a move or a delete renames disks by number, so first all of them get names by the scheme:':
    'Имена дисков в /fdd не по схеме «NNNN_Метка.fdd». Новый диск, перенос и удаление переименовывают диски по номерам, поэтому сначала все получат имена по схеме:',
  'Names by the scheme “NNNN_Label.fdd”: the number of the disk and its label. The order and the numbers stay.':
    'Имена по схеме «NNNN_Метка.fdd»: номер диска и его метка. Порядок и номера не меняются.',
  '%1 to rename. Without it only the label and swapping are at hand.':
    'Переименовать: %1. Без этого доступны только метка и обмен местами.',
  '~R~ename': '~П~ереименовать',
  'System tracks': 'Системные дорожки',
  'Disk %1 becomes the first one, and the system area of the hard disk is taken from it. Its system tracks are empty: the Vector will not boot from the hard disk. Go on?':
    'Диск %1 станет первым, и системная область НЖМД берётся из него. Его системные дорожки пусты: с НЖМД «Вектор» не загрузится. Продолжить?',
  'Disk %1 becomes the first one, and the system area of the hard disk (what the Vector boots) is taken from it. Its system tracks differ from the present ones. Go on?':
    'Диск %1 станет первым, и системная область НЖМД (с неё грузится «Вектор») берётся из него. Его системные дорожки не такие, как нынешние. Продолжить?',
  '~G~o on': '~П~родолжить',
  'The Vector reads the set of disks at start: restart it when it is not working with the disk.':
    '«Вектор» читает набор дисков при старте: перезапустите его, когда он не работает с НЖМД.',
  '~R~estart now': '~П~ерезапустить',
  'Disks %1..%2 get numbers one higher.': 'Номера дисков %1..%2 увеличатся на 1.',
  'the hard disk holds at most %1 disks': 'на НЖМД не больше %1 дисков',
  'New disk': 'Новый диск', 'Place after:': 'Поставить за:', 'Move after:': 'Перенести за:',
  'An empty disk with the system tracks of the hard disk. The disks after it get numbers one higher.':
    'Пустой диск с системными дорожками НЖМД. Номера дисков за ним увеличатся на 1.',
  'C~r~eate': '~С~оздать', 'writing the image…': 'запись образа…',
  'Disk %1 made.': 'Диск %1 создан.', 'Disks %1..%2 made.': 'Диски %1..%2 созданы.',
  '%1 as new disks of HDD:': '%1 — новыми дисками HDD:',
  'The disks after them get new numbers.': 'Диски за ними получат новые номера.',
  'Disks after them get numbers %1 higher.': 'Номера дисков за ними увеличились на %1.',
  'Delete disk': 'Удаление диска',
  'Delete disk %1 — the image file and its label? The disks after it get lower numbers. Erase only clears its files and keeps the number.':
    'Удалить диск %1 — файл образа и метку? Номера дисков за ним уменьшатся. «Только очистить» стирает его файлы и оставляет номер.',
  '~E~rase only': 'Только ~о~чистить',
  'Deleted: %1.': 'Удалено: %1.', 'Disks after %1 got lower numbers.': 'Номера дисков за %1 уменьшились.',
  'A move or a swap renames the image files by their new numbers, labels go along.':
    'Перенос и обмен переименовывают файлы образов по новым номерам, метки едут с ними.',
  'either move or swap, not both': 'либо перенос, либо обмен, не оба сразу',
  'Label of disk %1 written.': 'Метка диска %1 записана.',
  'Disks %1 and %2 swapped.': 'Диски %1 и %2 поменялись местами.',
  'Disk %1 is now %2.': 'Диск %1 теперь %2.',
  'Disks %1..%2 got numbers one lower.': 'Номера дисков %1..%2 уменьшились на 1.',
  'Disks %1..%2 got numbers one higher.': 'Номера дисков %1..%2 увеличились на 1.',
  'a file name on the card takes Latin letters, digits, “.”, “-” and “_”':
    'имя файла на карте — латиница, цифры, «.», «-» и «_»',
  'the board sees the disks in another order than planned — check the folder /fdd':
    'плата видит диски не в том порядке, что задуман, — проверьте папку /fdd',
  'not a disk image: %1 bytes': 'не образ диска: %1 байт',
};

export const NC_FORMS = {
  'image': ['образ', 'образа', 'образов'],
  'selected file': ['выделенном файле', 'выделенных файлах', 'выделенных файлах'],
  'match': ['находка', 'находки', 'находок'],
  'damaged entry': ['повреждённая запись', 'повреждённые записи', 'повреждённых записей'],
};

/* Справка F1: [заголовок, [[клавиша, что делает]]] на двух языках. */
export const NC_HELP = {
  en: [
    ['Panels', [
      ['Tab', 'the other panel'], ['Enter', 'open a disk, area or folder; view a file'],
      ['BS', 'up a level'], ['Ins, Space, Ctrl-T', 'select a file; also the right mouse button'], ['+ - *', 'select by mask, unselect, invert'],
      ['Alt-F1, Alt-F2', 'drive of the left or right panel: HDD, ZIP, PC, SD; also Ctrl-1, Ctrl-2 or a click on the panel title'],
      ['Ctrl-L', 'information in the other panel'], ['Ctrl-U', 'swap the panels'],
      ['Ctrl-R', 'reread'], ['Ctrl-O', 'the screen of the Vector'], ['Ctrl-F3..F7', 'sort by name, type, -, size, unsorted']]],
    ['Keys', [
      ['F1', 'this help'], ['F2', 'the computer: ВВОД+БЛК, СБР+БЛК, loader, screen'], ['F3', 'view a file; on a disk — check it'],
      ['F4', 'file attributes R/O and SYS'], ['F5', 'copy to the other panel'],
      ['F6', 'rename or move; on a disk — label and swap'], ['F7', 'user area on a disk, folder in ZIP and SD, files in PC'],
      ['F8', 'delete; on a disk — erase it'], ['F9', 'menu'], ['F10', 'leave NC: to Tiles or Windows'],
      ['Alt-F7', 'find a file on all disks'], ['Esc 1..0, Alt-1..0', 'F1..F10 where the F keys are taken']]],
    ['Drives', [
      ['HDD:', 'the HDD: disks as folders, user areas as USER1..USER31'],
      ['ZIP:', 'an archive in this tab; <save .zip> downloads it'],
      ['PC:', 'files you chose or dropped on the page; copying here downloads'],
      ['SD:', 'the card of a rev5 board; over WebDAV in full, without it the images only']]],
    ['Copying', [
      ['disk → PC:, ZIP:', 'an .fdd image of the disk'], ['.fdd → HDD:\\N\\', 'the image onto disk N, instead of its files'],
      ['disk → HDD:\\N\\', 'the whole disk onto disk N'], ['', 'Every action is written at once, after the dialog: there is no undo.']]],
    ['Folder hard disk', [
      ['', 'Each disk is an image file /fdd/NNNN_Label.fdd on the card; the number is its place by name'],
      ['F7 on HDD:\\', 'a new empty disk at the chosen place'], ['F8 on a disk', 'delete the image and its label, or only erase'],
      ['F6 on a disk', 'label, move to another place, swap'], ['disk, .fdd → HDD:\\', 'new disks: a copy, an image from PC:'],
      ['Disk → Renumber', 'names by the scheme; the order stays'], ['', 'After a change restart the Vector: it reads the set of disks at start.']]],
    ['Command line', [
      ['CD path', 'go to, e.g. CD HDD:\\001F\\USER3'], ['HDD: ZIP: PC: SD:', 'change the drive'],
      ['VVOD, SBR', 'press a key of the computer'], ['LABEL text', 'label of the open disk'],
      ['SCREEN', 'the screen of the Vector'], ['EXIT', 'to Tiles']]],
  ],
  ru: [
    ['Панели', [
      ['Tab', 'другая панель'], ['Enter', 'открыть диск, область, каталог; прочитать файл'],
      ['BS', 'на уровень выше'], ['Ins, пробел, Ctrl-T', 'выделить файл; и правая кнопка мыши'], ['+ - *', 'выделить по маске, снять, обратить'],
      ['Alt-F1, Alt-F2', 'диск левой или правой панели: HDD, ZIP, PC, SD; ещё Ctrl-1, Ctrl-2 или щелчок по заголовку панели'],
      ['Ctrl-L', 'сведения в другой панели'], ['Ctrl-U', 'панели местами'],
      ['Ctrl-R', 'перечитать'], ['Ctrl-O', 'экран «Вектора»'], ['Ctrl-F3..F7', 'порядок: имя, тип, -, размер, без порядка']]],
    ['Клавиши', [
      ['F1', 'эта справка'], ['F2', 'ПЭВМ: ВВОД+БЛК, СБР+БЛК, загрузчик, экран'], ['F3', 'прочитать файл; на диске — проверка'],
      ['F4', 'атрибуты файла R/O и SYS'], ['F5', 'копия в другую панель'],
      ['F6', 'переименовать, перенести; на диске — метка и обмен'], ['F7', 'область на диске, каталог в ZIP и SD, файлы в PC'],
      ['F8', 'удалить; на диске — очистить его'], ['F9', 'меню'], ['F10', 'выход из NC: в «Плитки» или Windows'],
      ['Alt-F7', 'поиск файла по всем дискам'], ['Esc 1..0, Alt-1..0', 'F1..F10, если F-клавиши заняты']]],
    ['Диски', [
      ['HDD:', 'НЖМД: диски как каталоги, области пользователя как USER1..USER31'],
      ['ZIP:', 'архив в этой вкладке; <сохранить .zip> скачивает его'],
      ['PC:', 'файлы, выбранные или брошенные на страницу; копия сюда — скачивание'],
      ['SD:', 'карта платы rev5; по WebDAV целиком, без него — только образы']]],
    ['Копирование', [
      ['диск → PC:, ZIP:', 'образ диска .fdd'], ['.fdd → HDD:\\N\\', 'образ на диск N вместо его файлов'],
      ['диск → HDD:\\N\\', 'диск целиком на диск N'], ['', 'Каждое действие пишется сразу после диалога: отмены нет.']]],
    ['НЖМД-папка', [
      ['', 'Каждый диск — файл образа /fdd/NNNN_Метка.fdd на карте; номер — его место по имени'],
      ['F7 на HDD:\\', 'новый пустой диск на выбранное место'], ['F8 на диске', 'удалить образ с меткой или только очистить'],
      ['F6 на диске', 'метка, перенос на другое место, обмен'], ['диск, .fdd → HDD:\\', 'новые диски: копия, образ с PC:'],
      ['Диск → Перенумеровать', 'имена по схеме; порядок прежний'], ['', 'После правки перезапустите «Вектор»: набор дисков он читает при старте.']]],
    ['Командная строка', [
      ['CD путь', 'перейти, например CD HDD:\\001F\\USER3'], ['HDD: ZIP: PC: SD:', 'сменить диск'],
      ['VVOD, SBR', 'нажать клавишу ПЭВМ'], ['LABEL текст', 'метка открытого диска'],
      ['SCREEN', 'экран «Вектора»'], ['EXIT', 'в «Плитки»']]],
  ],
};
