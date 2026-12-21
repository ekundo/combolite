/* Русский для морды Windows (www/win.mjs). Чего нет здесь, она ищет в словаре
 * NC (nc_i18n.mjs) и проводника (i18n.mjs): настройки платы, отказы
 * раскладчика и состояние привода общие. Полноту сверяет tools/test_nc.mjs.
 * Слова — как у русской Windows 11: «Вырезать», «Свойства», «Параметры». */
export const WIN_RU = {
  'Board ROM: at power-on and after ВВОД, without replacing the computer’s ROM': 'ПЗУ платы: при включении и после ВВОД, без замены ПЗУ машины',
  'mode': 'режим',
  'WebDAV (card over network)': 'WebDAV (карта по сети)',
  '%1 KB': '%1 КБ', 'User area': 'Область пользователя', 'Folder': 'Папка', 'Program': 'Программа',
  'Text document': 'Текстовый документ', 'BASIC program': 'Программа на Бейсике', 'Assembler source': 'Текст на ассемблере',
  'Quasi-disk image': 'Образ квазидиска', '%1 file': 'Файл «%1»', 'File': 'Файл', 'This board': 'Эта плата',
  'virtual drive %1': 'виртуальный %1', 'OK': 'ОК', 'Cancel': 'Отмена',
  'Reading disk %1': 'Чтение диска %1', 'Reading %1': 'Чтение %1',
  'the card can be read only over WebDAV: Settings → WebDAV': 'карту можно читать только по WebDAV: Параметры → WebDAV',
  'the card can be written only over WebDAV: Settings → WebDAV': 'на карту можно писать только по WebDAV: Параметры → WebDAV',
  'open a disk or folder first': 'сначала откройте диск или папку',
  'Copying': 'Копирование', 'Writing %1': 'Запись %1',
  'select the disk to write the image onto': 'выделите диск, на который записать образ',
  'the HDD holds disks, not files: open a disk first': 'на НЖМД хранятся диски, а не файлы: сначала откройте диск',
  'Replace the disk contents?': 'Заменить содержимое диска?', 'Replace': 'Заменить',
  'Writing the image': 'Запись образа', 'Writing disk %1': 'Запись диска %1',
  'Replace or skip files': 'Замена или пропуск файлов', 'The destination already has %1:': 'В папке назначения уже есть %1:',
  'Replace the files': 'Заменить файлы', 'Skip these files': 'Пропустить эти файлы', 'Copying %1': 'Копирование: %1',
  'Formatting': 'Форматирование', 'Erasing disk %1': 'Очистка диска %1', 'Deleting': 'Удаление',
  '%1 cut': 'Вырезано: %1', '%1 copied': 'Скопировано: %1', 'Moving': 'Перемещение',
  'Format the disk?': 'Форматировать диск?', 'Format': 'Форматировать',
  'All files on %1 and the label are lost. There is no Recycle Bin here.': 'Все файлы на %1 и метка пропадут. Корзины здесь нет.',
  'Delete permanently?': 'Удалить безвозвратно?',
  'Delete %1 permanently? There is no Recycle Bin here.': 'Удалить %1 безвозвратно? Корзины здесь нет.',
  'Renaming': 'Переименование', 'New user area': 'Новая область пользователя', 'Number, 1..%1': 'Номер, 1..%1',
  'It appears in the directory with its first file.': 'В каталоге диска она появится с первым файлом.',
  'New folder': 'Новая папка', 'Uploading': 'Загрузка', 'Downloading': 'Скачивание', 'Opening': 'Открытие',
  'Download': 'Скачать', 'Disk %1 properties': 'Свойства: диск %1', 'Tools': 'Сервис', 'Check': 'Проверить',
  'Swap with…': 'Поменять местами…', 'Download image': 'Скачать образ', 'Format…': 'Форматировать…',
  'No errors found.': 'Ошибок не найдено.', 'Repair': 'Исправить', '%1 can be freed safely.': 'Можно безопасно освободить: %1.',
  'Swap with': 'Поменять с',
  'Sound': 'Звук',
  'Swap': 'Поменять', 'Type': 'Тип', 'Location': 'Расположение', 'On disk': 'На диске', 'Directory entries': 'Записей в каталоге',
  'Attributes': 'Атрибуты', 'Read-only': 'Только для чтения', 'Hidden (SYS)': 'Скрытый (SYS)', 'Write': 'Записать', 'Done': 'Готово',
  'Open': 'Открыть', 'Download image .fdd': 'Скачать образ .fdd', 'Write image…': 'Записать образ…', 'Paste': 'Вставить',
  'Rename': 'Переименовать', 'Properties': 'Свойства', 'Add the board programs': 'Скопировать программы платы',
  'Use the image…': 'Использовать образ…', 'Compress to ZIP file': 'Сжать в ZIP-файл', 'Cut': 'Вырезать',
  'Large icons': 'Крупные значки', 'Details': 'Таблица', 'Refresh': 'Обновить', 'Upload files…': 'Загрузить файлы…',
  'Select all': 'Выделить все', 'Put': 'Скопировать', 'Reading the labels…': 'Чтение меток…',
  'Reading disks: %1 of %2': 'Чтение дисков: %1 из %2', 'Personalization': 'Персонализация', 'Back': 'Назад',
  'Settings': 'Параметры', 'SD card': 'SD-карта', 'Full screen': 'На весь экран', 'double click: full screen': 'двойной щелчок: на весь экран', 'Devices': 'Устройства', 'Mouse': 'Мышь',
  'status line on the screen': 'строка состояния на экране',  'Format quasi-disks C: and D: at power-on': 'Форматировать квазидиски C: и D: при включении',
  'the boot loader reads them at start; takes effect at the next boot': 'их читает загрузчик при старте; действует со следующего запуска',
  'rescan the folder': 'перестроить папку',
  'picks up added and removed .fdd files; the Vector sees the new count after a restart':
    'учитывает добавленные и удалённые .fdd; новое число «Вектор» увидит после перезапуска',
  'Rescan': 'Перестроить',  'ВВОД+БЛК reloads the quasi-disk from its image; БЛК+СБР leaves it': 'ВВОД+БЛК заливает квазидиск из образа заново; БЛК+СБР его не трогает',
  'what the Vector writes goes back to the image: after 2 s of quiet, at least once a minute':
    'записанное «Вектором» уходит в образ: через 2 с после последней записи, не реже раза в минуту',
  'save changes now': 'сохранить изменения сейчас', 'writes what the Vector changed to the image right away': 'Сразу пишет в образ то, что изменил «Вектор»', 'Save': 'Сохранить', 'save as': 'сохранить как',
  'the board answers for this drive with an image from the card instead of a real one':
    'плата эмулирует этот привод образом с карты вместо настоящего',
  'image': 'образ', 'Floppy ↔ image': 'Дискета ↔ образ',
  'floppy → image': 'дискета → образ', 'image → floppy': 'образ → дискета',
  'the card as a network folder: Finder, Explorer, davfs2; only with its own name and password':
    'карта как сетевая папка: Finder, Проводник, davfs2; только со своим именем и паролем',
  'user': 'пользователь', 'Forget': 'Забыть', 'Install and restart': 'Установить и перезапустить',
  'Interface': 'Интерфейс', 'Go': 'Перейти', 'Default UI': 'UI по умолчанию',
  'Theme': 'Тема', 'As in the system': 'Как в системе', 'Light': 'Светлая', 'Dark': 'Тёмная', 'Language': 'Язык',
  'two text panels, F keys': 'две текстовые панели, F-клавиши', 'like its File Explorer': 'как его Проводник',
  'Navigation': 'Навигация', 'New area': 'Новая область', 'New': 'Создать', 'Sort': 'Сортировать', 'Upload': 'Загрузить',
  'See more': 'Подробнее', 'Select none': 'Снять выделение', 'Invert selection': 'Обратить выделение', 'Use': 'Назначение',
  'No items match your search.': 'Нет элементов, удовлетворяющих условиям поиска.', 'Reading…': 'Чтение…',
  'This folder is empty.': 'Эта папка пуста.', 'The card over WebDAV': 'Карта по WebDAV',
  'Sign in with the WebDAV name and password to see and change the files on the card.':
    'Войдите с именем и паролем WebDAV, чтобы видеть и менять файлы на карте.',
  'Turn WebDAV on in Settings to see and change the files. Without it only the images are listed.':
    'Включите WebDAV в параметрах, чтобы видеть и менять файлы. Без него видны только образы.',
  'Devices and drives': 'Устройства и диски', '%1 free of %2, %3': '%1 свободно из %2, %3',
  '%1 images': 'образов: %1', '%1 selected': 'Выбрано: %1',
  'The Vector wrote to the disk — refresh': '«Вектор» писал на диск — обновить',
  'The Vector wrote to the disk itself — what you see may be stale.': '«Вектор» сам писал на диск — показанное могло устареть.',
  'Copy': 'Копировать', 'Delete': 'Удалить', 'Show as': 'Просмотреть', 'View': 'Просмотр', 'ComboLite HD': 'ComboLite HD',
  'Forward': 'Вперёд', 'Up': 'Вверх', 'Search': 'Поиск',
  /* НЖМД-папка: дискеты — файлы /fdd/NNNN_Метка.fdd */
  'Move to…': 'Перенести…', 'New disk after it…': 'Новый диск за ним…', 'Duplicate': 'Дублировать',
  'New disk…': 'Новый диск…', 'Renumber disks…': 'Перенумеровать диски…',
  'Finish': 'Доделать', 'Drop': 'Бросить', 'Restart now': 'Перезапустить', 'Create': 'Создать',
  'Swapping moves the whole disk, label included, to the other number and that one here. An interruption spoils both.':
    'Обмен переносит диск целиком, с меткой, на другой номер, а тот сюда. Прерывание операции повредит оба диска.',
  /* НЖМД-папки нет; прочие строки — в i18n.mjs, общие с «Плитками» */
  'The board does not keep the hard disk as the folder /fdd of disk images. Update the board firmware: Settings → Update.':
    'Плата не ведёт НЖМД папкой образов дискет /fdd. Обновите прошивку платы: Параметры → Обновление.',
};

export const WIN_FORMS = {
  'item': ['элемент', 'элемента', 'элементов'],
};
