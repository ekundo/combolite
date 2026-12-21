#!/usr/bin/env python3
"""Скачивания файлов релизов ekundo/combolite-firmware (счётчик GitHub).

Независимая нижняя оценка числа плат: один скачанный файл не равен одной плате,
но счётчик не зависит от телеметрии платы. Только чтение через `gh api`,
никуда ничего не пишется.

Запуск: python3 tools/release_stats.py
"""
import json
import shutil
import subprocess
import sys

REPO = 'ekundo/combolite-firmware'
# Файлы ПЛИС rev5 по кристаллу: по ним считается итог по ревизии.
REV5 = {'rev5-he.cjed': 'HE', 'rev5-hc.cjed': 'HC'}


def fetch():
    if shutil.which('gh') is None:
        sys.exit('Не найден gh (GitHub CLI). Установите его (brew install gh) и войдите: gh auth login')
    p = subprocess.run(['gh', 'api', f'repos/{REPO}/releases', '--paginate'],
                       capture_output=True, text=True)
    if p.returncode:
        sys.exit('gh api не отработал (нужен вход: gh auth login):\n' + p.stderr.strip())
    # --paginate склеивает страницы массивов в `[...][...]`; разбираем по одному.
    dec, s, i, out = json.JSONDecoder(), p.stdout, 0, []
    while i < len(s):
        while i < len(s) and s[i].isspace():
            i += 1
        if i >= len(s):
            break
        obj, i = dec.raw_decode(s, i)
        out.extend(obj if isinstance(obj, list) else [obj])
    return out


def main():
    rows, rev5 = [], {k: 0 for k in REV5.values()}
    for rel in fetch():
        for a in rel.get('assets', []):
            n = a.get('download_count', 0)
            rows.append((rel.get('tag_name', '?'), a['name'], n))
            if a['name'] in REV5:
                rev5[REV5[a['name']]] += n
    if not rows:
        print('Релизов с файлами нет.')
        return
    w1 = max(len(r[0]) for r in rows + [('тег', '', 0)])
    w2 = max(len(r[1]) for r in rows + [('', 'файл', 0)])
    print(f'{"тег":<{w1}}  {"файл":<{w2}}  скачиваний')
    for tag, name, n in rows:
        print(f'{tag:<{w1}}  {name:<{w2}}  {n:>10}')
    print()
    print('rev5 по файлам ПЛИС: ' + ', '.join(f'{k} {v}' for k, v in rev5.items())
          + f', всего {sum(rev5.values())}')


if __name__ == '__main__':
    main()
