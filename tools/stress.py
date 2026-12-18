#!/usr/bin/env python3
"""Ночной стресс-тест платы rev5 со стороны сети: SD, WebDAV, API, наблюдение.

    COMBO_SECRET=... COMBO_HOST=192.168.1.2 python3 tools/stress.py --hours 9 --log ~/work/combo/stress.log

Что делает (параллельно, каждая задача в своём потоке и со своим соединением):
  sd    - пишет на карту файлы 64 КБ - 1,5 МБ случайного содержимого в /stress,
          читает обратно, сверяет хеш, удаляет;
  dav   - по WebDAV: MKCOL, PUT, GET с проверкой, PROPFIND, MOVE, DELETE
          (на время прогона включает WebDAV с одноразовым паролем, в конце
          возвращает прежнее dav_on; имя пользователя - stress);
  api   - снимок экрана, список винта, каталоги карты, /api/info;
  watch - раз в 30 с читает счётчики платы и поднимает тревогу, если плата
          перезагрузилась (uptime уменьшился), выросли crashes или recoveries,
          появился hang_info, или внутренняя куча просела ниже порога.

PCM и машина не входят: музыку по кругу пускает программа на самой машине
(sw/pcmloop, см. комментарий там), её готовят отдельно.

Итог печатается в конце и каждые 10 минут. Выход: 0 - тревог и ошибок нет,
1 - были сбои операций, 2 - плата перезагрузилась или сказала о зависании.
"""
import argparse
import base64
import hashlib
import http.client
import json
import os
import random
import signal
import sys
import threading
import time
from urllib.parse import quote

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import combo  # noqa: E402

HOST = os.environ.get('COMBO_HOST', '192.168.1.2')
SECRET = os.environ.get('COMBO_SECRET', '')
stop = threading.Event()
lock = threading.Lock()
stat = {}          # имя -> [ок, сбоев]
alerts = []        # тревоги по плате (перезагрузка, зависание)
logf = None


def log(msg):
    line = '%s %s' % (time.strftime('%d.%m %H:%M:%S'), msg)
    with lock:
        print(line, flush=True)
        if logf:
            logf.write(line + '\n')
            logf.flush()


def count(name, ok, why=''):
    with lock:
        s = stat.setdefault(name, [0, 0])
        s[0 if ok else 1] += 1
    if not ok:
        log('СБОЙ %s: %s' % (name, why))


def new_board():
    while not stop.is_set():
        try:
            return combo.Board(SECRET)
        except (OSError, http.client.HTTPException, SystemExit) as e:
            log('нет соединения с платой: %s' % e)
            stop.wait(10)
    return None


def call(b, method, path, body=b''):
    """(код, тело) или None, если соединение оборвано. Простаивающее соединение плата
    закрывает сама: один раз переоткрываем его на месте и повторяем запрос; None -
    только если оборвалось и после этого."""
    for attempt in (0, 1):
        try:
            return b.go(method, path, body)
        except (OSError, http.client.HTTPException):
            if attempt:
                return None
            try:
                b.c.close()
                b.c = http.client.HTTPConnection(HOST, combo.PORT, timeout=180)
                b.login()
            except (OSError, http.client.HTTPException, SystemExit):
                return None
    return None


def sleep(sec):
    stop.wait(sec)


# ----------------------------------------------------------------- карта
def sd_worker():
    b = new_board()
    if not b:
        return
    call(b, 'POST', '/api/sd/mkdir?path=/stress')
    n = 0
    part = 16384
    while not stop.is_set():
        n += 1
        size = random.randint(64 << 10, 1536 << 10)
        data = os.urandom(size)
        want = hashlib.sha256(data).hexdigest()
        path = '/stress/s%d.bin' % (n % 4)
        t = time.time()
        ok, why = True, ''
        off = 0
        while off < size and ok and not stop.is_set():
            q = '/api/sd/put?path=%s&off=%d%s%s' % (
                quote(path), off, '&overwrite=1' if off == 0 else '',
                '&last=1' if off + part >= size else '')
            r = call(b, 'POST', q, data[off:off + part])
            if r is None:
                ok, why = False, 'обрыв соединения на смещении %d' % off
                b = new_board()
                break
            if r[0] in (413, 503) and part > 2048:
                part //= 2
                continue
            if r[0] != 200:
                ok, why = False, 'put %d на %d: %s' % (r[0], off, r[1][:60])
                break
            off += part
        if ok and not stop.is_set():
            h = hashlib.sha256()
            got = 0
            while got < size:
                r = call(b, 'GET', '/api/sd/get?path=%s&off=%d&len=%d' % (quote(path), got, 65536))
                if r is None or r[0] != 200 or not r[1]:
                    ok, why = False, 'get %s на %d' % (r and r[0], got)
                    if r is None:
                        b = new_board()
                    break
                h.update(r[1])
                got += len(r[1])
            if ok and h.hexdigest() != want:
                ok, why = False, 'содержимое %s не совпало (%d байт)' % (path, size)
        if not stop.is_set():
            count('sd', ok, why)
            if ok and n % 20 == 0:
                log('sd: %d файлов, последний %d КБ за %.1f с' % (n, size >> 10, time.time() - t))
        call(b, 'POST', '/api/sd/rm?path=' + quote(path))
        if not b:
            return
        sleep(random.uniform(0.5, 3))


# --------------------------------------------------------------- WebDAV
class Dav:
    def __init__(self, user, pw):
        self.auth = 'Basic ' + base64.b64encode(('%s:%s' % (user, pw)).encode()).decode()
        self.c = http.client.HTTPConnection(HOST, 80, timeout=60)

    def req(self, method, path, body=None, extra=None):
        h = {'Authorization': self.auth}
        h.update(extra or {})
        for attempt in range(2):
            try:
                self.c.request(method, path, body=body, headers=h)
                r = self.c.getresponse()
                return r.status, r.read()
            except (OSError, http.client.HTTPException):
                self.c.close()
                self.c = http.client.HTTPConnection(HOST, 80, timeout=60)
        return None


def dav_worker(user, pw):
    d = Dav(user, pw)
    base = '/dav/stress-dav'
    d.req('MKCOL', base)
    n = 0
    while not stop.is_set():
        n += 1
        size = random.randint(20 << 10, 600 << 10)
        data = os.urandom(size)
        a, b2 = '%s/a%d.bin' % (base, n % 3), '%s/b%d.bin' % (base, n % 3)
        ok, why = True, ''
        r = d.req('PUT', a, data)
        if not r or r[0] not in (200, 201, 204):
            ok, why = False, 'PUT %s' % (r and r[0])
        if ok:
            r = d.req('GET', a)
            if not r or r[0] != 200 or r[1] != data:
                ok, why = False, 'GET %s, совпало: %s' % (r and r[0], bool(r and r[1] == data))
        if ok:
            r = d.req('PROPFIND', base, None, {'Depth': '1'})
            if not r or r[0] != 207:
                ok, why = False, 'PROPFIND %s' % (r and r[0])
        if ok:
            r = d.req('MOVE', a, None, {'Destination': 'http://%s%s' % (HOST, b2), 'Overwrite': 'T'})
            if not r or r[0] not in (200, 201, 204):
                ok, why = False, 'MOVE %s' % (r and r[0])
        if ok:
            r = d.req('GET', b2)
            if not r or r[0] != 200 or r[1] != data:
                ok, why = False, 'GET после MOVE %s' % (r and r[0])
        d.req('DELETE', b2)
        d.req('DELETE', a)
        if not stop.is_set():
            count('dav', ok, why)
        sleep(random.uniform(0.5, 3))
    d.req('DELETE', base)


# ------------------------------------------------------------------ API
def api_worker():
    b = new_board()
    if not b:
        return
    n = 0
    while not stop.is_set():
        n += 1
        for path in ('/api/screen', '/api/hdd/list', '/api/sd/ls?path=/music', '/api/info', '/api/rev5'):
            if stop.is_set():
                return
            r = call(b, 'GET', path)
            if r is None:
                count('api', False, 'обрыв на %s' % path)
                b = new_board()
                if not b:
                    return
            elif r[0] != 200:
                count('api', False, '%s -> %d' % (path, r[0]))
            else:
                count('api', True)
            sleep(random.uniform(0.2, 1.5))


# ------------------------------------------------------------ наблюдение
def watch_worker(period, heap_floor):
    b = new_board()
    if not b:
        return
    base = None
    last_up = None
    low_i = 1 << 30
    while not stop.is_set():
        r = call(b, 'GET', '/api/info')
        if r is None or r[0] != 200:
            count('watch', False, 'нет ответа на /api/info (%s)' % (r and r[0]))
            if r is None:
                b = new_board()
                if not b:
                    return
            sleep(10)
            continue
        d = json.loads(r[1])
        up = d.get('uptime', 0)
        cur = (d.get('crashes', 0), d.get('recoveries', 0))
        if base is None:
            base = cur
            log('старт: версия %s, uptime %s, crashes %s, recoveries %s, heap_min %s, iheap_min %s'
                % (d.get('version'), up, cur[0], cur[1], d.get('heap_min'), d.get('iheap_min')))
        if last_up is not None and up < last_up:
            alerts.append('перезагрузка: uptime %s -> %s' % (last_up, up))
            log('ТРЕВОГА перезагрузка платы: uptime %s -> %s, crash_more=%r hang_info=%r'
                % (last_up, up, d.get('crash_more'), d.get('hang_info')))
        if cur != base:
            alerts.append('счётчики %s -> %s' % (base, cur))
            log('ТРЕВОГА счётчики crashes/recoveries %s -> %s, hang_info=%r' % (base, cur, d.get('hang_info')))
            base = cur
        if d.get('hang_info'):
            alerts.append('hang_info: %s' % d.get('hang_info'))
            log('ТРЕВОГА hang_info: %s' % d.get('hang_info'))
        im = d.get('iheap_min', 1 << 30)
        if im < heap_floor and im < low_i:
            low_i = im
            log('внимание: iheap_min %d (порог %d)' % (im, heap_floor))
        last_up = up
        count('watch', True)
        sleep(period)


def summary(tag):
    with lock:
        parts = ['%s ок %d, сбоев %d' % (k, v[0], v[1]) for k, v in sorted(stat.items())]
    log('%s: %s; тревог: %d' % (tag, '; '.join(parts) or 'пока нет', len(alerts)))


def main():
    global logf
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--hours', type=float, default=9)
    ap.add_argument('--log', default=os.path.expanduser('~/work/combo/stress.log'))
    ap.add_argument('--no-dav', action='store_true')
    ap.add_argument('--no-sd', action='store_true')
    ap.add_argument('--watch-period', type=float, default=30)
    ap.add_argument('--heap-floor', type=int, default=800, help='тревога, если iheap_min ниже, байт')
    a = ap.parse_args()
    if not SECRET:
        print('нет COMBO_SECRET в окружении', file=sys.stderr)
        return 2
    logf = open(a.log, 'a')
    signal.signal(signal.SIGINT, lambda *_: stop.set())
    signal.signal(signal.SIGTERM, lambda *_: stop.set())

    b = new_board()
    dav_prev, dav_pw = None, None
    if not a.no_dav:
        r = call(b, 'GET', '/api/rev5')
        dav_prev = json.loads(r[1]).get('dav_on', 0) if r and r[0] == 200 else 0
        dav_pw = os.urandom(8).hex()
        r = call(b, 'POST', '/api/rev5?dav_on=1&dav_user=stress&dav_pass=' + dav_pw)
        if not r or r[0] != 200:
            log('WebDAV не включился (%s): без него' % (r and r[0]))
            a.no_dav = True
    log('прогон на %.1f ч, плата %s, WebDAV %s' % (a.hours, HOST, 'вкл' if not a.no_dav else 'выкл'))

    jobs = [threading.Thread(target=watch_worker, args=(a.watch_period, a.heap_floor), daemon=True),
            threading.Thread(target=api_worker, daemon=True)]
    if not a.no_sd:
        jobs.append(threading.Thread(target=sd_worker, daemon=True))
    if not a.no_dav:
        jobs.append(threading.Thread(target=dav_worker, args=('stress', dav_pw), daemon=True))
    for j in jobs:
        j.start()
    end = time.time() + a.hours * 3600
    nxt = time.time() + 600
    while not stop.is_set() and time.time() < end:
        stop.wait(5)
        if time.time() >= nxt:
            summary('промежуточно')
            nxt += 600
    stop.set()
    for j in jobs:
        j.join(timeout=60)
    if not a.no_dav and b:
        call(b, 'POST', '/api/rev5?dav_on=%d' % dav_prev)
        log('WebDAV возвращён: dav_on=%d (пользователь теперь stress с одноразовым паролем)' % dav_prev)
    summary('ИТОГ')
    fails = sum(v[1] for v in stat.values())
    for al in alerts:
        log('тревога: ' + al)
    return 2 if alerts else (1 if fails else 0)


if __name__ == '__main__':
    sys.exit(main())
