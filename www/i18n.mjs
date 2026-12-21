/* Язык морды.
 *
 * Ключ перевода — сама английская строка. Так в коде остаётся читаемый текст,
 * а не выдуманные имена вроде `panel.erase.confirm`: по строке видно, что
 * будет на экране, и не приходится держать в голове второй словарь — из имён
 * в смыслы. Цена — правка английского текста ломает перевод; ловится это
 * проверкой на полноту, tools/test_i18n.mjs.
 *
 * Подстановки нумерованные, %1 и %2, а не по порядку: в русском порядок слов
 * другой, и переводчик обязан иметь право их переставить.
 *
 * Английский словаря не имеет вовсе: он и есть ключи.
 */

export const LANGS = { en: 'English', ru: 'Русский' };

/* Число по-русски: 1 файл, 2 файла, 5 файлов. Три формы вместо двух — это не
 * прихоть, «5 файл» читается как ошибка, а не как перевод. */
export function ru_plural(n, forms) {
  const a = Math.abs(n) % 100, b = a % 10;
  if (a > 10 && a < 20) return forms[2];
  if (b === 1)          return forms[0];
  if (b >= 2 && b <= 4) return forms[1];
  return forms[2];
}

/* Ключ — английское единственное число, ровно то, что стоит в вызове plural. */
export const RU_FORMS = {
  'file':           ['файл', 'файла', 'файлов'],
  'entry':          ['запись', 'записи', 'записей'],
  'disk':           ['диск', 'диска', 'дисков'],
  'block':          ['блок', 'блока', 'блоков'],
  'directory entry': ['запись каталога', 'записи каталога', 'записей каталога'],
  'slot':           ['слот', 'слота', 'слотов'],
  'item':           ['позиция', 'позиции', 'позиций'],
  'change':         ['изменение', 'изменения', 'изменений'],
  'pending change': ['неприменённое изменение', 'неприменённых изменения',
                     'неприменённых изменений'],
  'damaged entry':  ['повреждённая запись', 'повреждённые записи', 'повреждённых записей'],
  'empty disk':   ['пустой диск', 'пустых диска', 'пустых дисков'],
};

/* Состояния привода — их присылает плата (drive_word в fw/http.c) — и роды
 * файлов приходят в t() ПЕРЕМЕННОЙ, а не строкой. Извлекатель ключей таких не
 * видит, поэтому они живут здесь: и морда берёт их отсюда, и проверка полноты
 * знает, что их тоже надо перевести. */
export const DRIVE_WORDS = ['unknown', 'resetting', 'ready', 'dead'];

export const KIND_NAME = {
  exec: 'program', music: 'music', code: 'source code', batch: 'batch file',
  config: 'settings', image: 'picture', font: 'font', text: 'text', data: 'file',
};

/* Справка: что морда умеет, парами «что нажать — что будет».
 *
 * Живёт ЗДЕСЬ, а не в морде, по той же причине, что и роды файлов: строки
 * приходят в t() переменной, и извлекатель ключей их не видит. Отсюда их
 * берёт и морда, и проверка полноты — иначе непереведённой справку заметил бы
 * только человек, открывший её на русском.
 */
export const HELP = [
  ['Disks', [
    ['click a disk', 'opens it and shows what is on it'],
    ['drag a disk onto another', 'swaps them: contents and label move, ' +
                                 'the numbers stay with their places'],
    ['the icons on a disk', 'save it as a .fdd image, or erase its directory ' +
                            '— erasing asks twice'],
    ['show empty', 'reveals disks with nothing on them; while dragging, ' +
                   'hidden ones appear in the gaps so you can drop into them'],
    ['numbers are hexadecimal', 'as the Vector itself calls them — 1, 2 … 9, ' +
                                'A, B … F, 10'],
  ]],
  ['Files', [
    ['click a file', 'selects it'],
    ['Ctrl or Cmd + click', 'adds one to the selection'],
    ['Shift + click', 'selects everything from the last one clicked'],
    ['drag onto another disk', 'copies — the source keeps its files'],
    ['drag into another user area', 'moves, if it is the same disk: ' +
                                    'an area is one byte in the directory entry'],
    ['the "Delete N files" button', 'removes the selected ones; all or nothing'],
    ['the icons on a file', 'download it, or delete just that one'],
  ]],
  ['Bringing files in', [
    ['drop files onto a disk', 'adds them; names become 8.3 in upper case'],
    ['drop a .fdd onto an empty disk', 'lays the whole image on it; ' +
                                       'the label comes from the file name'],
    ['a full disk refuses', 'the whole batch is rejected, not half of it'],
  ]],
  ['The archive', [
    ['drag disks or files onto the archive icon', 'puts them in; they are read ' +
      'right away, so later changes do not affect what you saved'],
    ['click the archive icon', 'shows what is inside and saves it as one .zip'],
    ['the archive holds up to 128 MB', 'it lives in this tab\'s memory; ' +
      'for more, save in parts'],
  ]],
  ['Finding', [
    ['*.COM or NAME', 'a pattern, as the Vector writes it: * for any run, ' +
                      '? for one character'],
    ['it matches whole names', 'ZORK does not find ZORK.COM — write ZORK.* ' +
                               'or ZORK.COM'],
    ['sort by', 'orders files inside a disk: by name, by kind, by size'],
  ]],
  ['Writing', [
    ['nothing is written until Apply', 'everything you do is kept aside; ' +
      'Discard throws it all away, Undo changes throws away one disk\'s'],
    ['the “Undo” button', 'takes back one step at a time — the button says ' +
      'which one. Handy when a drag lands on the wrong disk'],
    ['permission to write', 'the board takes it by itself, only for the seconds ' +
      'it writes, and gives it back at once'],
    ['read-only', 'a badge in the header, and only if the board was flashed that ' +
      'way: then nothing can be written at all'],
    ['drive ready', 'click it for the model, size and what the board says ' +
                    'about writing'],
  ]],
  ['The network', [
    ['the dBm badge', 'signal strength, right in the header. Its colour says ' +
      'what the board will do: green — it stays put; yellow — it moves if the ' +
      'network offers to; red — it moves on its own, breaking connections'],
    ['the air', 'every access point with your network name, and which one the ' +
      'board uses. The scan takes a couple of seconds and holds the board'],
    ['the log', 'what the board has written down — why it did not connect, ' +
      'which point it chose, why the drive did not wake up'],
  ]],
  ['Keys', [
    ['Ctrl+Z, ⌘Z on a Mac', 'one step back, same as the Undo button'],
    ['Enter in the label field', 'saves the label'],
    ['Escape in the label field', 'puts the old one back'],
    ['Escape', 'closes this help and the pop-ups'],
    ['that is all of them', 'the rest is done with the mouse'],
  ]],
];
export const RU = {
  /* Названия шагов отката. Каждое отвечает на вопрос «что сейчас отменится»,
     поэтому это существительные и обороты, а не команды. */
  'the “Undo” button':            'кнопка «Шаг назад»',
  'The network':                  'Сеть',
  'the dBm badge':                'индикатор дБм',
  'signal strength, right in the header. Its colour says what the board will do: green — it stays put; yellow — it moves if the network offers to; red — it moves on its own, breaking connections':
    'уровень сигнала в заголовке. Цвет показывает, что сделает плата: зелёный — останется на точке доступа; жёлтый — перейдёт, если это предложит сеть; красный — перейдёт сама, с разрывом соединений',
  'every access point with your network name, and which one the board uses. The scan takes a couple of seconds and holds the board':
    'все точки доступа с именем вашей сети и та, к которой подключена плата. Поиск длится несколько секунд, в это время плата занята',
  'what the board has written down — why it did not connect, which point it chose, why the drive did not wake up':
    'журнал платы: почему не удалось подключиться, какая точка доступа выбрана, почему привод не готов',
  'takes back one step at a time — the button says which one. Handy when a drag lands on the wrong disk':
    'отменяет по одному действию за раз, и на кнопке написано, по какому. '
    + 'Полезно, если файлы перетащены не на тот диск',
  'Ctrl+Z, ⌘Z on a Mac':          'Ctrl+Z, на Mac ⌘Z',
  'one step back, same as the Undo button':
                                  'шаг назад, то же самое, что кнопка',

  'the Vector is working with the disk — try again in a moment':
    '«Вектор» сейчас работает с диском — попробуйте через минуту',

  /* --- обход диска и поиск */
  'show empty':                   'показывать пустые',

  /* --- шапка */
  'source':                       'источник',
  'Serial number':                'Серийный номер',
  'Capacity':                     'Объём',
  'Source':                       'Источник',
  'slot':                         'раздел',
  'Published':                    'Выпущена',
  'Running now':                  'Сейчас работает',
  'The board downloads it itself and checks the signature. The old firmware stays in the spare slot: if the new one does not start, the board comes back to it by itself.':
    'Плата скачает её сама и проверит подпись. Прежняя останется в запасном разделе: если новая не запустится, плата вернётся к ней сама.',
  'downloading… this takes a minute': 'загрузка… около минуты',
  'downloading and flashing the FPGA… this takes a few minutes':
                                  'загрузка и прошивка ПЛИС… это займёт несколько минут',
  'installed':                    'установлено',
  'FPGA':                         'ПЛИС',
  'will be reflashed':            'будет обновлена',
  'Flashing the FPGA restarts the computer: save what you are working on.':
    'Прошивка ПЛИС перезагрузит «Вектор»: сохраните данные.',
  'installed — restarting the board': 'установлено, плата перезапускается',
  'Set up the board':             'Настройка платы',
  'Default UI:': 'UI по умолчанию:',
  'The board could not join a network, so it put up its own. Pick yours and give the password — it is stored on the board, not here.':
    'Плата не смогла подключиться к сети и создала собственную точку доступа. Выберите вашу сеть и введите пароль: он сохраняется на плате, а не в браузере.',
  'Write down the board secret — you will need it to sign in, and it is shown only now: %1':
    'Запишите ключ доступа платы: он нужен для входа и показывается только сейчас — %1',
  'the secret':                   'ключ доступа',
  'look again':                   'посмотреть ещё раз',
  'looking around…':              'поиск сетей…',
  'nothing in the air':           'сети не найдены',
  'open':                         'без пароля',
  'password':                     'пароль',
  'Join':                         'Подключиться',
  'Saved':                        'Готово',
  'The board is restarting and joining “%1”. It will get its address from your router — look for it there, or plug the board in and read the log. This page is served by the board itself and will stop answering.':
    'Плата перезагружается и подключается к «%1». IP-адрес ей назначит роутер: его можно узнать в настройках роутера или в журнале платы через кабель USB. Эта страница перестанет отвечать.',
  'the air':                      'сканировать',
  'the log':                      'лог',
  'asking the board…':            'запрос к плате…',
  '%1 sectors':                   '%1 секторов',
  '%1 MB':                        '%1 МБ',
  '%1 bytes':                     '%1 байт',
  '%1 dBm':                       '%1 дБм',
  'refused — the board is read-only': 'запрещена — плата только на чтение',
  'allowed':                      'разрешена',
  'allowed — no lock at all':     'разрешена (защиты нет)',
  'drive %1':                     'привод %1',
  'read-only':                    'только чтение',
  'unknown':                      'не опрошен',
  'resetting':                    'сбрасывается',
  'ready':                        'готов',
  'dead':                         'не отвечает',

  /* --- корзина архива */
  'packing…':                     'упаковка…',
  /* --- вход */
  'Sign in':                      'Вход',

  /* --- справка */
  'Close':                        'Закрыть',
  /* --- справка */
  'Disks':                        'Диски',
  'click a disk':                 'щелчок по диску',
  'opens it and shows what is on it': 'раскрывает его и показывает, что на нём',
  'drag a disk onto another':     'перетащить диск на диск',
  ['swaps them: contents and label move, the numbers stay with their places']:
    'меняет их местами: переносятся содержимое и метка, номера дисков остаются на месте',
  'the icons on a disk':          'значки на плитке диска',
  ['save it as a .fdd image, or erase its directory — erasing asks twice']:
    'сохранить образом .fdd или очистить каталог — очистка переспрашивает',
  ['reveals disks with nothing on them; while dragging, hidden ones appear ' +
   'in the gaps so you can drop into them']:
    'показывает диски, на которых ничего нет; во время перетаскивания скрытые ' +
    'появляются в промежутках, чтобы на них можно было перетащить',
  'numbers are hexadecimal':      'номера шестнадцатеричные',
  ['as the Vector itself calls them — 1, 2 … 9, A, B … F, 10']:
    'так их зовёт сам «Вектор» — 1, 2 … 9, A, B … F, 10',

  'Files':                        'Файлы',
  'click a file':                 'щелчок по файлу',
  'selects it':                   'выделяет его',
  'Ctrl or Cmd + click':          'Ctrl или Cmd + щелчок',
  'adds one to the selection':    'добавляет один к выделенному',
  'Shift + click':                'Shift + щелчок',
  'selects everything from the last one clicked':
    'выделяет всё от последнего нажатого',
  'drag onto another disk':       'перетащить на другой диск',
  'copies — the source keeps its files': 'копирует — на источнике файлы остаются',
  'drag into another user area':  'перетащить в другую область',
  ['moves, if it is the same disk: an area is one byte in the directory entry']:
    'переносит, если диск тот же: область — это один байт в записи каталога',
  'the "Delete N files" button':  'кнопка «Удалить N файлов»',
  'removes the selected ones; all or nothing':
    'убирает выделенные; всё или ничего',
  'the icons on a file':          'значки на плитке файла',
  'download it, or delete just that one': 'скачать его или удалить только его',

  'Bringing files in':            'Как добавить файлы',
  'drop files onto a disk':       'перетащить файлы на диск',
  'adds them; names become 8.3 in upper case':
    'добавляет их; имена приводятся к формату 8.3 заглавными',
  'drop a .fdd onto an empty disk': 'перетащить .fdd на пустой диск',
  ['lays the whole image on it; the label comes from the file name']:
    'записывает образ целиком; метка берётся из имени файла',
  'a full disk refuses':          'на заполненный диск не поместится',
  'the whole batch is rejected, not half of it':
    'отклоняются все файлы, а не часть',

  'The archive':                  'Архив',
  'drag disks or files onto the archive icon':
    'перетащить диски или файлы на значок архива',
  ['puts them in; they are read right away, so later changes do not affect ' +
   'what you saved']:
    'добавляет их; они читаются сразу, и в архиве останется ' +
    'именно это состояние',
  'click the archive icon':       'щелчок по значку архива',
  'shows what is inside and saves it as one .zip':
    'показывает содержимое и отдаёт его одним .zip',
  'the archive holds up to 128 MB': 'архив вмещает до 128 МБ',
  ["it lives in this tab's memory; for more, save in parts"]:
    'он хранится в памяти этой вкладки; больше — скачивайте частями',

  'Finding':                      'Поиск',
  '*.COM or NAME':                '*.COM или ИМЯ',
  ['a pattern, as the Vector writes it: * for any run, ? for one character']:
    'образец, как их пишет сам «Вектор»: * — сколько угодно знаков, ? — один',
  'it matches whole names':       'совпадает имя целиком',
  'ZORK does not find ZORK.COM — write ZORK.* or ZORK.COM':
    'ZORK не найдёт ZORK.COM — пишите ZORK.* или ZORK.COM',
  'sort by':                      'порядок',
  'orders files inside a disk: by name, by kind, by size':
    'как показывать файлы внутри диска: по имени, по типу, по размеру',

  'Writing':                      'Запись',
  'nothing is written until Apply': 'до «Применить» ничего не пишется',
  ["everything you do is kept aside; Discard throws it all away, " +
   "Undo changes throws away one disk's"]:
    'всё сделанное копится в стороне; «Отменить» выбрасывает всё, «Отменить ' +
    'правки» — только по одному диску',
  'permission to write':          'разрешение на запись',
  ['the board takes it by itself, only for the seconds it writes, and gives it back at once']:
    'плата получает его сама только на время записи и сразу освобождает',
  ['a badge in the header, and only if the board was flashed that way: then nothing ' +
   'can be written at all']:
    'индикатор в заголовке; появляется, только если прошивка платы запрещает запись',
  'drive ready':                  'привод готов',
  'click it for the model, size and what the board says about writing':
    'щёлкните, чтобы увидеть модель, объём и состояние записи',

  'Keys':                         'Клавиши',
  'Enter in the label field':     'Enter в поле метки',
  'saves the label':              'сохраняет метку',
  'Escape in the label field':    'Escape в поле метки',
  'puts the old one back':        'возвращает прежнюю',
  'Escape':                       'Escape',
  'closes this help and the pop-ups': 'закрывает эту справку и всплывающие окна',
  'that is all of them':          'это все',
  'the rest is done with the mouse': 'остальное делается мышью',
  'secret':                       'ключ доступа',
  '128-bit hex':                  '128 бит шестнадцатеричными',
  
  /* --- плитка диска */
  'Disk %1':                    'Диск %1',

  /* --- панель */
  
  /* --- роды файлов */
  'program':                      'программа',
  'music':                        'музыка',
  /* «source» уже занято строкой в балуне привода — там это источник данных.
     Род файла назван полнее: и по-английски точнее, и столкновения нет. */
  'source code':                  'исходный текст',
  'batch file':                   'пакетный файл',
  'settings':                     'настройки',
  'picture':                      'изображение',
  'font':                         'шрифт',
  'text':                         'текст',
  'file':                         'файл',

  /* --- файлы: перенос, скачивание, отказы */

  /* --- применение */
  'disk %1 changed since it was read':
    'диск %1 успели изменить после того, как его прочитали',
  /* --- образы .fdd */
  'directory not read yet':       'каталог ещё не прочитан',

  /* --- отказы раскладчика и разбора образа (www/disk.mjs, www/fdd.mjs) */
  'more than one dot in "%1"':    'больше одной точки в «%1»',
  'empty name':                   'пустое имя',
  'name "%1" is longer than 8 characters': 'имя «%1» длиннее восьми знаков',
  'extension "%1" is longer than 3 characters':
    'расширение «%1» длиннее трёх знаков',
  'character "%1" has no place in a CP/M name':
    'знак «%1» недопустим в имени CP/M',
  'no file "%1" in user area %2': 'файла «%1» в области %2 нет',
  'user area %1 is outside 0..%2': 'области %1 не бывает, они от 0 до %2',
  '%1 already exists in user area %2': '%1 уже есть в области %2',
  'needs %1, %2 free':            'нужно %1, свободно %2',
  'the CP/M area must be %1 or %2 sectors':
    'файловая область должна быть %1 или %2 секторов',
  'the system tracks must be %1 sectors':
    'системных дорожек должно быть %1 секторов',
  'the image length is not a multiple of 512':
    'длина образа не кратна 512',
  'the image is too short: %1 sectors': 'образ слишком короток: %1 секторов',
  'no CP/M directory at sector 80 — not a disk image?':
    'на секторе 80 нет каталога CP/M — это точно образ диска?',
  'the directory points past the end of the image (block %1)':
    'каталог ссылается дальше конца образа (блок %1)',
  'the image uses block %1, past %2 — more than a disk here holds':
    'образ занимает блок %1, дальше %2 — больше, чем держит здешний диск',
  /* Плата: узлы ПЛИС (Board и Screen в index.html). Имена клавиш — как на
     клавиатуре «Вектора», по-английски тоже: так их и ищут глазами. */
  'HDD':                   'НЖМД',
  'none':                         'нет',
  'VGA output':                   'выход VGA',
  '50 Hz (576p)': '50 Гц (576p)',
  '60 Hz':                        '60 Гц',
  /* НЖМД-папки нет (NoHdd) */
  'No hard disk':                 'НЖМД нет',
  'The hard disk on the card is the image vector.hdd. Only the folder /fdd is supported: put the disks there as .fdd files and remove vector.hdd.':
    'НЖМД на карте — образ vector.hdd. Поддерживается только папка /fdd: положите дискеты туда файлами .fdd и уберите vector.hdd.',
  'No hard disk: no SD card in the board or no .fdd images in the folder /fdd on it.':
    'НЖМД нет: в плате нет SD-карты или в её папке /fdd нет образов .fdd.',
  'the board leaves this network and raises its own for setup':
                                  'плата отключится от этой сети и создаст собственную точку доступа для настройки',
  'forget the network':           'сброс',
  'The board will raise its own network combolite-XXXX; it can be set up again only from a phone nearby or over the USB cable.':
    'Плата создаст собственную точку доступа combolite-XXXX; настроить её снова можно будет только с устройства поблизости или через кабель USB.',
  'The board forgot the network and restarts into setup: connect to its own network combolite-XXXX and open http://192.168.4.1/':
    'Плата забыла сеть и перезагружается в настройку: подключитесь к её сети combolite-XXXX и откройте http://192.168.4.1/',
  'left and right buttons swapped': 'левая и правая кнопки переставлены',
  'when the loader blinks РУС/ЛАТ at the end, the board presses СБР itself':
                                  'когда загрузчик в конце мигает РУС/ЛАТ, плата сама нажмёт СБР',
  '%1 frames a second':           '%1 кадра в секунду',

  /* rev5: карта, квазидиск, живая дискета, программы платы */
  'reading the floppy: cylinder %1 of %2': 'чтение дискеты: цилиндр %1 из %2',
  'writing the floppy: cylinder %1 of %2': 'запись дискеты: цилиндр %1 из %2',
  '%1: done, %2 tracks': '%1: готово, дорожек %2',
  '%1: the Vector touched the drive, stopped — try again': '%1: «Вектор» обратился к НГМД, остановлено — повторите',
  '%1: the Vector was using the drive, not started': '%1: НГМД занят «Вектором», не начато',
  '%1: failed at cylinder %2, side %3, sector %4 (status %5)': '%1: сбой на цилиндре %2, сторона %3, сектор %4 (состояние %5)',
  'no SD card in the board': 'в плате нет SD-карты',
  'ВВОД+БЛК reloads the quasi-disk from its image; БЛК+СБР leaves it': 'ВВОД+БЛК заливает квазидиск из образа заново; БЛК+СБР его не трогает',
  'what the Vector writes goes back to the image: after 2 s of quiet, at least once a minute': 'записанное «Вектором» уходит в образ: через 2 с после последней записи, не реже раза в минуту',
  'save changes now': 'сохранить изменения сейчас',
  'writes what the Vector changed to the image right away': 'сразу пишет в образ то, что изменил «Вектор»',
  'save as': 'сохранить как',
  'image': 'образ',
  'floppy → image': 'дискета → образ',
  'image → floppy': 'образ → дискета',
  'folder fdd, %1 disks': 'папка fdd, дискет %1',
  'the boot loader reads them at start; takes effect at the next boot': 'их читает загрузчик при старте: действует со следующей загрузки',
  'picks up added and removed .fdd files; the Vector sees the new count after a restart': 'учитывает добавленные и удалённые .fdd; новое число дискет «Вектор» увидит после перезапуска',
  'rescan the folder': 'пересобрать папку',
  'the board answers for this drive with an image from the card instead of a real one': 'плата эмулирует этот НГМД образом с карты вместо настоящего',
  'the card as a network folder: Finder, Explorer, davfs2; only with its own name and password': 'карта как сетевая папка: Finder, Проводник, davfs2; только со своим именем и паролем',
  'open the card over WebDAV': 'открыть карту по WebDAV',
  'user': 'пользователь',
  'address: %1': 'адрес: %1',
  'Basic over plain HTTP: the password travels in the clear, keep the board on your own network': 'Basic по HTTP: пароль идёт открытым текстом, используйте плату только в доверенной сети',
  /* НЖМД-папка: дискеты — файлы /fdd/NNNN_Метка.fdd (плашка «карта») */
  'A change of the disk set was interrupted: %1 of %2 renames done. Finish it?':
    'Правка набора дисков прервалась: сделано %1 переименований из %2. Доделать?',
  'The folder /fdd was changed past NC: the board rebuilt the list of disks. Look at it and try again.':
    'Папку /fdd меняли мимо морды: плата пересобрала список дисков. Проверьте его и повторите.',
  'Disk names in /fdd do not follow the scheme “NNNN_Label.fdd”. A new disk, a move or a delete renames disks by number, so first all of them get names by the scheme:':
    'Имена дисков в /fdd не по схеме «NNNN_Метка.fdd». Новый диск, перенос и удаление переименовывают диски по номерам, поэтому сначала все получат имена по схеме:',
  'no disk %1': 'нет диска %1',
  'the label holds a character KOI-8 does not have': 'в метке есть знак, которого нет в КОИ-8',
  'Disk %1 made.': 'Диск %1 создан.', 'Disk %1 is now %2.': 'Диск %1 теперь %2.',
  'Delete disk %1 — the image file and its label? The disks after it get lower numbers. Erase only clears its files and keeps the number.':
    'Удалить диск %1 — файл образа и метку? Номера дисков за ним уменьшатся. Очистка («Очистить» на плитке) стирает только файлы и оставляет номер.',
  'Deleted: %1.': 'Удалено: %1.',
  'The Vector reads the set of disks at start: restart it when it is not working with the disk.':
    '«Вектор» читает набор дисков при старте: перезапустите его, когда он не работает с НЖМД.',
  
};

