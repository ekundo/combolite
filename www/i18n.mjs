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
  'Undo':                         'Шаг назад',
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
  'undo the last step: %1':       'отменить последнее: %1',
  'undone: %1':                   'отменено: %1',
  'nothing to undo':              'отменять нечего',
  '%1 to disk %2':                '%1 на диск %2',
  'move to user area %1':         'перенос в область %1',
  'image on disk %1':             'образ на диске %1',
  'swap disks %1 and %2':         'обмен дисков %1 и %2',
  'undo swap on disk %1':         'отмена обмена на диске %1',
  'erase disk %1':                'очистка диска %1',
  'delete %1':                    'удаление: %1',
  'discard all changes':          'отмену всех правок',

  'the Vector touched the drive': '«Вектор» изменял диск',
  'the Vector wrote to the disk itself — what you see may be stale':
    '«Вектор» сам писал на диск — показанное могло устареть. Нажмите, чтобы перечитать',
  'apply or discard your changes first': 'сперва примените или отмените правки',
  'the Vector is working with the disk — try again in a moment':
    '«Вектор» сейчас работает с диском — попробуйте через минуту',

  /* --- обход диска и поиск */
  'scanned %1 of %2…':            'прочитано %1 из %2…',
  'read %1 in %2 s':           'прочитано %1 за %2 с',
  '%1, %2 with files':            '%1, из них с файлами %2',
  ', %1 failed':                  ', не прочитано %1',
  'find file: *.COM or NAME':     'найти файл: *.COM или ИМЯ',
  'show empty':                   'показывать пустые',
  'searching the %1 disks read so far — the rest are not read yet':
    'ищем по прочитанным дискам (%1) — остальные ещё не прочитаны',
  'disks with this file: %1':  'дисков с таким файлом: %1',
  '%1 of %2 match':               'совпало %1 из %2',
  '%1 hidden here — hover to show': 'скрыто: %1 — наведите указатель, чтобы показать',

  /* --- шапка */
  'connecting…':                  'подключение…',
  'source':                       'источник',
  'serial':                       'серийный номер',
  'capacity':                     'объём',
  'sector':                       'сектор',
  'writes':                       'запись',
  'signal strength, and what the board sees around':
                                  'сила сигнала и что плата видит вокруг',
  'in the release: %1':           'на сервере обновлений: %1',
  'the published firmware differs from the one running':
                                  'на сервере обновлений другая версия',
  'slot':                         'раздел',
  'firmware version; the board booted from %1':
                                  'версия прошивки; плата загрузилась из %1',
  'published':                    'выпущена',
  'running now':                  'сейчас работает',
  'The board downloads it itself and checks the signature. The old firmware stays in the spare slot: if the new one does not start, the board comes back to it by itself.':
    'Плата скачает её сама и проверит подпись. Прежняя останется в запасном разделе: если новая не запустится, плата вернётся к ней сама.',
  'install and restart':          'установить и перезапустить',
  'downloading… this takes a minute': 'загрузка… около минуты',
  'downloading and flashing the FPGA… this takes a few minutes':
                                  'загрузка и прошивка ПЛИС… это займёт несколько минут',
  'installed':                    'установлено',
  'FPGA':                         'ПЛИС',
  'will be reflashed':            'будет обновлена',
  'Flashing the FPGA restarts the computer: save what you are working on.':
    'Прошивка ПЛИС перезагрузит «Вектор»: сохраните данные.',
  'installed — restarting the board': 'установлено, плата перезапускается',
  'network':                      'сеть',
  'Set up the board':             'Настройка платы',
  'Tiles, this page':             'Плитки, эта страница',
  'Norton Commander: two text panels': 'Norton Commander: две текстовые панели',
  'Windows: like its file explorer': 'Windows: как его Проводник',
  'default UI: %1': 'UI по умолчанию: %1',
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
  'joining…':                     'подключение…',
  'Saved':                        'Готово',
  'The board is restarting and joining “%1”. It will get its address from your router — look for it there, or plug the board in and read the log. This page is served by the board itself and will stop answering.':
    'Плата перезагружается и подключается к «%1». IP-адрес ей назначит роутер: его можно узнать в настройках роутера или в журнале платы через кабель USB. Эта страница перестанет отвечать.',
  'the air':                      'сканировать',
  'the log':                      'лог',
  'asking the board…':            'запрос к плате…',
  'the scan takes a couple of seconds and holds the board':
                                  'поиск длится несколько секунд, в это время плата занята',
  '%1 sectors':                   '%1 секторов',
  '%1 MB':                        '%1 МБ',
  '%1 bytes':                     '%1 байт',
  '%1 dBm':                       '%1 дБм',
  'refused — the board is read-only': 'запрещена — плата только на чтение',
  'allowed':                      'разрешена',
  'allowed — no lock at all':     'разрешена (защиты нет)',
  'what the board says about the drive': 'что плата говорит о приводе',
  'drive %1':                     'привод %1',
  'the board refuses writes — it was flashed read-only':
    'плата не пишет — она прошита только на чтение',
  'this board is flashed read-only': 'плата прошита только на чтение',
  'read-only':                    'только чтение',
  'unknown':                      'не опрошен',
  'resetting':                    'сбрасывается',
  'ready':                        'готов',
  'dead':                         'не отвечает',

  /* --- корзина архива */
  'archive':                      'архив',
  '%1 · %2 — click to see and save': '%1 · %2 — щёлкните, чтобы посмотреть и скачать',
  'drag disks and files here, then save them as one .zip':
    'перетащите сюда диски и файлы, затем скачайте их одним .zip',
  ['Nothing here yet. Drag disks or files onto the archive icon — they are read ' +
  'right away, so whatever happens to them later, you get what you saw here.']:
    'Архив пуст. Перетащите на значок архива диски или файлы: они читаются ' +
    'сразу, и в архиве останется именно это состояние.',
  'remove':                       'убрать',
  'remove from the archive':      'убрать из архива',
  'Clear all':                    'Очистить',
  'Save .zip':                    'Скачать .zip',
  'packing…':                     'упаковка…',
  'disk %1 is already in the archive': 'диск %1 уже в архиве',
  'disk %1 added to the archive':      'диск %1 добавлен в архив',
  '%1 added to the archive':      '%1 добавлено в архив',
  'already in the archive':       'уже в архиве',
  ['the archive would grow past %1 — save what is there and start over']:
    'размер архива превысит %1: скачайте собранное и начните заново',

  /* --- вход */
  'Sign in':                      'Вход',

  /* --- справка */
  'What this can do':             'Справка',
  'Close':                        'Закрыть',
  /* --- справка */
  'what this can do':             'справка',
  'help':                         'справка',
  'dark theme':                   'тёмная тема',
  'light theme':                  'светлая тема',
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
  ['The board secret — printed to its console on first start. Needed once: the ' +
  'session key is derived from it and the board\'s challenge, and lives until this ' +
  'tab is closed. The secret itself is not stored here.']:
    'Ключ доступа платы — она выводит его в консоль при первом запуске. Нужен один ' +
    'раз: из него и вызова платы выводится сеансовый ключ, и живёт он, пока открыта ' +
    'эта вкладка. Сам ключ доступа здесь не хранится.',
  ['Neither the secret nor the key travels over the network — the board derives the ' +
  'same key on its side. Only request signatures go on the wire, and they cannot ' +
  'be replayed.']:
    'Ни ключ доступа, ни сеансовый ключ по сети не передаются — плата выводит тот же ключ у себя. ' +
    'По сети передаются только подписи запросов, и повторить их нельзя.',
  'unlock failed: %1':            'не удалось снять блокировку: %1',

  /* --- плитка диска */
  'Disk %1':                    'Диск %1',
  'failed':                       'не прочитана',
  'empty':                        'пусто',
  'save as .fdd':                 'сохранить как .fdd',
  'save this disk as a .fdd image': 'сохранить этот диск образом .fdd',
  'erase disk':                 'очистить диск',
  'no label':                     'без метки',
  'disk label':                   'метка диска',
  'click again to erase the directory': 'щёлкните ещё раз, чтобы очистить каталог',
  'erase the whole directory; data blocks are left as they are':
    'очистить весь каталог; блоки данных остаются как есть',
  'disk %1: erased %2':         'диск %1: очищено %2',
  'shows disk %1 — swap not applied yet':
    'показан диск %1 — перестановка ещё не применена',

  /* --- панель */
  '%1 (%2 KB) and %3 free':       'свободно %1 (%2 КБ) и %3',
  ', %1 damaged':                 ', повреждено %1',
  '%1 selected — drag to another disk to copy':
    'выделено %1 — перетащите на другой диск, чтобы скопировать',
  'Delete %1':                    'Удалить %1',
  'remove the selected files from this disk': 'убрать выделенные файлы с этого диска',
  '%1 deleted — not written yet': '%1 удалено — ещё не записано',
  'show an empty user area so files can be dropped into it':
    'показать пустую область пользователя, чтобы в неё можно было добавить файлы',
  '+ area':                       '+ область',
  'user %1':                      'область %1',
  'Add files…':                   'Добавить файлы…',
  ['lost directory entries: neither free nor a file. Rewriting them to E5h gives ' +
  'them back']:
    'потерянные записи каталога: ни свободные, ни файл. Переписав их в E5h, ' +
    'их освобождают',
  'repaired %1':                  'исправлено %1',
  'Repair %1':                    'Исправить %1',
  'Undo changes':                 'Отменить правки',
  'Undo swap':                    'Отменить перестановку',
  'sort by:':                     'порядок:',
  'how files are ordered in a disk': 'в каком порядке показывать файлы',
  'name':                         'по имени',
  'type':                         'по типу',
  'size':                         'по размеру',
  'reading directory…':           'чтение каталога…',
  'disk is empty':              'диск пуст',
  'empty — drop files here':      'пусто — перетащите файлы сюда',
  ['%1 left alone: they point at real blocks and may be a file whose first byte got ' +
  'clobbered. Freeing them would hand those blocks out for reuse.']:
    '%1 не изменены: они ссылаются на занятые блоки и могут быть файлом, ' +
    'у которого повреждён первый байт. Если их освободить, эти блоки будут перезаписаны.',
  'this character has no place in KOI-8': 'такого знака нет в КОИ-8',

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
  '%1: %2 of %3 blocks…':         '%1: %2 из %3 блоков…',
  '%1: %2 bytes':                 '%1: %2 байт',
  '(not written yet)':            '(ещё не записано)',
  'not written yet':              'ещё не записано',
  'R — read-only, the system refuses to change it':
    'R — только чтение, система не даст его изменить',
  'S — system, DIR does not list it':
    'S — системный, DIR его не показывает',
  'download this file':           'скачать этот файл',
  'delete this file':             'удалить этот файл',
  'download':                     'скачать',
  'delete':                       'удалить',
  'already in user area %1':      'уже в области %1',
  '%1 moved to user area %2 — not written yet':
    '%1 перенесено в область %2 — ещё не записано',
  '%1 is gone from disk %2':    '%1 больше нет на диске %2',
  'copied, but disk %1 left as it was: %2':
    'скопировано, но диск %1 остался как был: %2',
  'disk %1':                    'диск %1',
  'user area %1':                 'область %1',
  'disk %1, user area %2':      'диск %1, область %2',
  '%1 moved to %2 — not written yet':  '%1 перенесено на %2 — ещё не записано',
  '%1 copied to %2 — not written yet': '%1 скопировано на %2 — ещё не записано',
  'nothing changed':              'ничего не изменилось',
  ', %1 of %2 refused':           ', отказано %1 из %2',
  '%1 and %2 more: %3':           '%1 и ещё %2: %3',
  'added %1':                     'добавлено %1',
  'to disk %1 — not written yet': 'на диск %1 — ещё не записано',

  /* --- применение */
  '%1 (%2 of %3)…':               '%1 (%2 из %3)…',
  'disk %1 ← %2':                 'диск %1 ← %2',
  'disk %1: %2 of %3 sectors…': 'диск %1: %2 из %3 секторов…',
  'disk %1 changed since it was read':
    'диск %1 успели изменить после того, как его прочитали',
  'label on disk %1':           'метка диска %1',
  'swapping disks %1 and %2':  'обмен дисков %1 и %2',
  'swapping %1':               'перестановка %1',
  'swapping %1: %2 of %3 sectors…': 'перестановка %1: %2 из %3 секторов…',
  'apply stopped: %1':            'применение остановлено: %1',
  'stopped after %1 of %2: %3':   'остановлено после %1 из %2: %3',
  ['written, but the drive did not confirm the flush (%1) — do not power off until ' +
  'it does']:
    'записано, но привод не подтвердил сброс кэша (%1) — не выключайте питание, ' +
    'пока не подтвердит',
  'applied %1':                   'применено %1',
  'Apply':                        'Применить',
  'Discard':                      'Отменить',
  '%1 recovered':                 'возвращено %1',
  'disks %1 ⇄ %2':             'диски %1 ⇄ %2',
  'disks %1 → %2':             'диски %1 → %2',
  'label on disk %1 → “%2”':    'метка диска %1 → «%2»',
  'clear label on disk %1':     'снять метку с диска %1',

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
  'reading…':                     'чтение…',
  '%1 of %2 sectors…':            '%1 из %2 секторов…',
  'with the system tracks':       'с системными дорожками',
  'with empty system tracks':     'с пустыми системными дорожками',
  'larger than usual: it uses blocks past 389':
    'крупнее обычного: заняты блоки за 389-м',
  'disk %1 is not empty — erase it first':
    'диск %1 не пуст — сначала очистите его',
  'disk %1 ← %2: %3':             'диск %1 ← %2: %3',
  ', %1 tail sectors dropped':    ', отброшено %1 хвостовых секторов',
  'the directory of disk %1 points at block %2, past %3 — it looks damaged':
    'каталог диска %1 ссылается на блок %2, дальше %3 — вероятно, он повреждён',
  /* Плата: узлы ПЛИС (Board и Screen в index.html). Имена клавиш — как на
     клавиатуре «Вектора», по-английски тоже: так их и ищут глазами. */
  'board':                        'плата',
  'the FPGA: devices on the bus, the computer keys, the screen':
                                  'ПЛИС: устройства на шине, клавиши ПЭВМ, экран',
  'devices on the bus':           'устройства на шине',
  'floppy controller':            'контроллер НГМД',
  'quasi-disk 10h':               'квазидиск 10h',
  'quasi-disk 11h':               'квазидиск 11h',
  'HDD':                   'НЖМД',
  'HDD controller':        'контроллер НЖМД',
  'Sound co-processor':           'музыкальный сопроцессор',
  'screen mirror':                'зеркало экрана',
  'blitter (port 3Fh)':           'блиттер (порт 3Fh)',
  'floppy ready':                 'готовность НГМД',
  'pin 34':                       'контакт 34',
  'by index':                     'по индексу',
  'always':                       'всегда',
  'floppy cable':                 'шлейф НГМД',
  'straight, Shugart':            'прямой, по Шугарту',
  'PC, with a twist':             'от ПК, с перекруткой',
  'straight, A:/B: swapped':      'прямой, A:/B: переставлены',
  'PC, with a twist, A:/B: swapped': 'от ПК, с перекруткой, A:/B: переставлены',
  'PC cable with a twist: Gotek on the middle connector (S1) is A:, the 3.5" drive after the twist (DS0) is B:':
    'шлейф от ПК с перекруткой: Gotek на среднем разъёме (S1) — A:, 3,5" за перекруткой (DS0) — B:',
  'write precompensation':        'предкомпенсация записи',
  '%1 ns':                        '%1 нс',
  'none':                         'нет',
  'only from track 44':           'только с 44-й дорожки',
  'VGA output':                   'выход VGA',
  '50 Hz (576p)': '50 Гц (576p)',
  '60 Hz':                        '60 Гц',
  'W60: 1440×900, 16:10, 60 Hz':                 'W60: 1440×900, 16:10, 60 Гц',
  'Q60: 1280×1024, 5:4, 60 Hz':                   'Q60: 1280×1024, 5:4, 60 Гц',
  'Q50: 1280×1024, 5:4, 50 Hz, patched monitor':  'Q50: 1280×1024, 5:4, 50 Гц, перешитый монитор',
  'the computer':                  'ПЭВМ',
  'ВВОД+БЛК':                         'ВВОД+БЛК',
  'СБР+БЛК':                          'СБР+БЛК',
  'restarts the computer from ROM': 'перезапускает ПЭВМ из ПЗУ',
  'restarts the computer from RAM':
                                  'перезапускает ПЭВМ из ОЗУ',
  'once more — it reboots':       'нажмите ещё раз для перезапуска',
  /* НЖМД-папки нет (NoHdd) */
  'No hard disk':                 'НЖМД нет',
  'The board does not keep the hard disk as the folder /fdd of disk images. Update the board firmware.':
    'Плата не ведёт НЖМД папкой образов дискет /fdd. Обновите прошивку платы.',
  'The hard disk on the card is the image vector.hdd. Only the folder /fdd is supported: put the disks there as .fdd files and remove vector.hdd.':
    'НЖМД на карте — образ vector.hdd. Поддерживается только папка /fdd: положите дискеты туда файлами .fdd и уберите vector.hdd.',
  'No hard disk: no SD card in the board or no .fdd images in the folder /fdd on it.':
    'НЖМД нет: в плате нет SD-карты или в её папке /fdd нет образов .fdd.',
  'the board leaves this network and raises its own for setup':
                                  'плата отключится от этой сети и создаст собственную точку доступа для настройки',
  'once more — the board leaves the network': 'нажмите ещё раз, чтобы отключить плату от сети',
  'forget the network':           'сброс',
  'The board will raise its own network combolite-XXXX; it can be set up again only from a phone nearby or over the USB cable.':
    'Плата создаст собственную точку доступа combolite-XXXX; настроить её снова можно будет только с устройства поблизости или через кабель USB.',
  'The board forgot the network and restarts into setup: connect to its own network combolite-XXXX and open http://192.168.4.1/':
    'Плата забыла сеть и перезагружается в настройку: подключитесь к её сети combolite-XXXX и откройте http://192.168.4.1/',
  'loader':                       'загрузчик',
  'the computer’s ROM':            'ПЗУ «Вектора»',
  'BOOT26 from the board':        'BOOT26 платы',
  'BOOT26, only at power-on':     'BOOT26, только при включении',
  'BOOT26 from the board: at power-on and after ВВОД, without replacing the ROM':
                                  'BOOT26 с платы: при включении и после ВВОД, без замены ПЗУ',
  'start the loaded program':     'автостарт',
  'left-handed mouse':            'мышь для левши',
  'left and right buttons swapped': 'левая и правая кнопки переставлены',
  'when the loader blinks РУС/ЛАТ at the end, the board presses СБР itself':
                                  'когда загрузчик в конце мигает РУС/ЛАТ, плата сама нажмёт СБР',
  'boot loader':                  'загрузчик платы',
  'window open':                  'окно открыто',
  'armed':                        'включён',
  'not armed':                    'не включён',
  'arm':                          'включить',
  'arm and boot':                 'включить и СБР',
  'disarm':                       'отключить',
  'the screen':                   'экран',
  'The screen of the computer':    'Экран ПЭВМ',
  'refresh':                      'обновить',
  'live':                         'непрерывно',
  '%1 frames a second':           '%1 кадра в секунду',
  'the colors are arbitrary: the board does not know the palette':
                                  'цвета приблизительные: плата не получает палитру',
  'the palette is the one of the frame: colour changes under the beam are not shown':
                                  'палитра одна на кадр: смена цветов в пределах кадра не отображается',
  'text mode 80x25: standard EGA colours, the palette set by the program is not shown':
                                  'текстовый режим 80x25: стандартные цвета EGA, палитра программы не отображается',

  /* rev5: карта, квазидиск, живая дискета, программы платы */
  'this firmware carries no programs': 'в этой прошивке программ нет',
  'board programs added to disk %1 — not written yet': 'программы платы добавлены на диск %1 — ещё не записаны',
  'add the board programs': 'программы платы',
  'put the Vector programs from the board firmware on this disk (SETUP, TERM, IRC, GOPHER)': 'скопировать на этот диск программы «Вектора» из прошивки платы (SETUP, TERM, IRC, GOPHER)',
  'reading the floppy: cylinder %1 of %2': 'чтение дискеты: цилиндр %1 из %2',
  'writing the floppy: cylinder %1 of %2': 'запись дискеты: цилиндр %1 из %2',
  '%1: done, %2 tracks': '%1: готово, дорожек %2',
  '%1: the Vector touched the drive, stopped — try again': '%1: «Вектор» обратился к НГМД, остановлено — повторите',
  '%1: the Vector was using the drive, not started': '%1: НГМД занят «Вектором», не начато',
  '%1: failed at cylinder %2, side %3, sector %4 (status %5)': '%1: сбой на цилиндре %2, сторона %3, сектор %4 (состояние %5)',
  'the SD card: quasi-disk images and the floppy in the drive': 'SD-карта: образы квазидиска и дискета в НГМД',
  'card': 'карта',
  'no SD card in the board': 'в плате нет SD-карты',
  'quasi-disk': 'квазидиск',
  'port 10h image': 'образ для 10h',
  'port 11h image': 'образ для 11h',
  'ВВОД+БЛК reloads the quasi-disk from its image; БЛК+СБР leaves it': 'ВВОД+БЛК заливает квазидиск из образа заново; БЛК+СБР его не трогает',
  'quasi-disk 10h: reset from the image on ВВОД+БЛК': 'квазидиск 10h: сброс из образа по ВВОД+БЛК',
  'quasi-disk 10h: save to the image': 'квазидиск 10h: сохранять в образ',
  'quasi-disk 11h: reset from the image on ВВОД+БЛК': 'квазидиск 11h: сброс из образа по ВВОД+БЛК',
  'quasi-disk 11h: save to the image': 'квазидиск 11h: сохранять в образ',
  'what the Vector writes goes back to the image: after 2 s of quiet, at least once a minute': 'записанное «Вектором» уходит в образ: через 2 с после последней записи, не реже раза в минуту',
  'save changes now': 'сохранить изменения сейчас',
  'save as': 'сохранить как',
  'save': 'сохранить',
  'floppy in the drive': 'дискета в НГМД',
  'drive': 'НГМД',
  'image': 'образ',
  'reads the whole floppy into this image on the card': 'снимает всю дискету в этот образ на карте',
  'floppy → image': 'дискета → образ',
  'writes this image onto a floppy formatted for the Vector': 'пишет образ на дискету, размеченную под «Вектор»',
  'image → floppy': 'образ → дискета',
  'folder fdd, %1 disks': 'папка fdd, дискет %1',
  'system tracks from': 'системные дорожки из',
  'the boot loader reads them at start; takes effect at the next boot': 'их читает загрузчик при старте: действует со следующей загрузки',
  'picks up added and removed .fdd files; the Vector sees the new count after a restart': 'учитывает добавленные и удалённые .fdd; новое число дискет «Вектор» увидит после перезапуска',
  'rescan the folder': 'пересобрать папку',
  'virtual floppy drive': 'виртуальный НГМД',
  'stands in for': 'вместо',
  'the board answers for this drive with an image from the card instead of a real one': 'плата эмулирует этот НГМД образом с карты вместо настоящего',
  'off': 'нет',
  'sound': 'звук',
  'the card as a network folder: Finder, Explorer, davfs2; only with its own name and password': 'карта как сетевая папка: Finder, Проводник, davfs2; только со своим именем и паролем',
  'open the card over WebDAV': 'открыть карту по WebDAV',
  'user': 'имя',
  'address: %1': 'адрес: %1',
  'Basic over plain HTTP: the password travels in the clear, keep the board on your own network': 'Basic по HTTP: пароль идёт открытым текстом, используйте плату только в доверенной сети',
  /* НЖМД-папка: дискеты — файлы /fdd/NNNN_Метка.fdd (плашка «карта») */
  'working…': 'работаю…',
  'A change of the disk set was interrupted: %1 of %2 renames done. Finish it?':
    'Правка набора дисков прервалась: сделано %1 переименований из %2. Доделать?',
  'The folder /fdd was changed past NC: the board rebuilt the list of disks. Look at it and try again.':
    'Папку /fdd меняли мимо морды: плата пересобрала список дисков. Проверьте его и повторите.',
  'Disk names in /fdd do not follow the scheme “NNNN_Label.fdd”. A new disk, a move or a delete renames disks by number, so first all of them get names by the scheme:':
    'Имена дисков в /fdd не по схеме «NNNN_Метка.fdd». Новый диск, перенос и удаление переименовывают диски по номерам, поэтому сначала все получат имена по схеме:',
  '%1 renamed.': 'Переименовано: %1.', 'no disk %1': 'нет диска %1',
  'the label holds a character KOI-8 does not have': 'в метке есть знак, которого нет в КОИ-8',
  'Disk %1 made.': 'Диск %1 создан.', 'Disk %1 is now %2.': 'Диск %1 теперь %2.',
  'Delete disk %1 — the image file and its label? The disks after it get lower numbers. Erase only clears its files and keeps the number.':
    'Удалить диск %1 — файл образа и метку? Номера дисков за ним уменьшатся. Очистка («Очистить» на плитке) стирает только файлы и оставляет номер.',
  'Deleted: %1.': 'Удалено: %1.',
  'The Vector reads the set of disks at start: restart it when it is not working with the disk.':
    '«Вектор» читает набор дисков при старте: перезапустите его, когда он не работает с НЖМД.',
  'disks of the folder': 'диски папки', 'disk (hex)': 'диск (16-ричный)', 'label of a new one': 'метка нового',
  'an empty disk after the given one, at the end if none is given': 'пустой диск за указанным, без номера — в конец',
  'new disk': 'новый диск', 'an .fdd from the computer as a new disk after the given one': '.fdd с компьютера — новым диском за указанным',
  'new from .fdd…': 'новый из .fdd…', 'a copy of the given disk right after it': 'копия указанного диска сразу за ним',
  'duplicate': 'дублировать', 'the image file and its label; the disks after it get lower numbers': 'файл образа и метку; номера дисков за ним уменьшатся',
  'move after (hex, 0 — to the start)': 'перенести за (16-ричный, 0 — в начало)', 'move': 'перенести',
  'names by the scheme NNNN_Label.fdd; the order stays': 'имена по схеме NNNN_Метка.fdd; порядок прежний', 'renumber': 'перенумеровать',
};

