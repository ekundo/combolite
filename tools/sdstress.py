#!/usr/bin/env python3
"""Стресс-тест SD-карты платы rev5 со всех сторон сразу, с уликами при отказе.

    COMBO_SECRET=... COMBO_HOST=192.168.1.2 python3 tools/sdstress.py --minutes 60

Бьёт по карте одновременно (каждый поток со своим соединением):
  put     - несколько потоков пишут через /api/sd/put (--put, по умолчанию 2), файлы
            16 КБ - 1 МБ, чтение обратно и сверка хеша;
  dav     - потоки WebDAV (--dav, по умолчанию 2): PUT, GET, MOVE, DELETE;
  read    - читают контрольные файлы (записаны при старте, хеши известны) кусками со
            случайных смещений; несовпадение - порча данных;
  meta    - mkdir, ls, mv, rm, rmdir мелких файлов (метаданные FAT);
  bench   - /api/sd/bench: карта изнутри платы, без сети (1 МБ, раз в несколько секунд);
  watch   - счётчики платы: перезагрузка, crashes, recoveries, hang_info.
С машины карту нагружают программы в КД (PCMLOOP.COM и т. п.); этот скрипт их не запускает.

ПРИ КАЖДОМ ОТКАЗЕ рядом с журналом пишется файл sdstress-fail-N.txt: хвост /api/log
платы, /api/info и список операций, которые шли в этот момент у остальных потоков, с
возрастом в секундах. По нему видно, кто с кем столкнулся. Не чаще раза в 15 секунд.
Медленные операции (дольше --slow секунд) считаются отдельно: стоянки карты в busy.

Выход: 0 - всё чисто, 1 - были отказы, 2 - плата перезагрузилась или сказала о зависании.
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
import stress as base  # noqa: E402
from stress import call, new_board, log, count, stop, sleep, Dav, HOST  # noqa: E402

DIR = '/sdstress'
inflight = {}                    # поток -> (описание, когда началось)
slow = []                        # (секунд, описание)
cap_lock = threading.Lock()
cap_n = [0]
cap_last = [0.0]
logdir = ['.']
SLOW_S = [8.0]


def op(name, what):
    inflight[name] = (what, time.time())


def done(name):
    inflight.pop(name, None)


def timed(name, what, t0):
    dt = time.time() - t0
    if dt > SLOW_S[0]:
        slow.append((dt, '%s: %s' % (name, what)))
        log('медленно %.1f с: %s: %s' % (dt, name, what))


def capture(name, why):
    """Улики: хвост журнала платы, info и операции остальных потоков."""
    with cap_lock:
        now = time.time()
        if now - cap_last[0] < 15:
            return
        cap_last[0] = now
        cap_n[0] += 1
        path = os.path.join(logdir[0], 'sdstress-fail-%d.txt' % cap_n[0])
    lines = ['%s отказ в потоке %s: %s' % (time.strftime('%d.%m %H:%M:%S'), name, why), '',
             'операции других потоков в этот момент:']
    for k, (w, t) in sorted(inflight.items()):
        lines.append('  %-8s %5.1f с  %s' % (k, now - t, w))
    try:
        b = combo_board()
        r = call(b, 'GET', '/api/info')
        lines += ['', '/api/info:', (r[1].decode('utf-8', 'replace') if r else 'нет ответа')]
        r = call(b, 'GET', '/api/log')
        text = r[1].decode('utf-8', 'replace').splitlines() if r and r[0] == 200 else ['нет журнала']
        lines += ['', '/api/log (последние 200 строк):'] + text[-200:]
    except Exception as e:  # улики не должны ронять тест
        lines += ['', 'снять журнал не вышло: %s' % e]
    with open(path, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    log('улики: %s' % path)


def canary_data(k, size):
    """Содержимое контрольного файла k - из фиксированного зерна: если прогон оборвался,
    файлы на карте можно сверить позже (--verify), не помня данных."""
    out = bytearray()
    ctr = 0
    while len(out) < size:
        out += hashlib.sha256(b'sdstress-canary-%d-%d' % (k, ctr)).digest()
        ctr += 1
    return bytes(out[:size])


def combo_board():
    import combo
    return combo.Board(base.SECRET)


def fail(name, why):
    count(name, False, why)
    capture(name, why)


# ------------------------------------------------------------- потоки
def put_file(b, path, data, name, part_ref):
    """Загрузить файл через /api/sd/put. (ok, причина, b)."""
    size = len(data)
    off = 0
    while off < size and not stop.is_set():
        part = part_ref[0]
        q = '/api/sd/put?path=%s&off=%d%s%s' % (
            quote(path), off, '&overwrite=1' if off == 0 else '',
            '&last=1' if off + part >= size else '')
        op(name, 'put %s off=%d из %d' % (path, off, size))
        r = call(b, 'POST', q, data[off:off + part])
        if r is None:
            return False, 'обрыв соединения на смещении %d' % off, new_board()
        if r[0] in (413, 503) and part > 2048:
            part_ref[0] = part // 2
            continue
        if r[0] != 200:
            return False, 'put %d на %d: %s' % (r[0], off, r[1][:70]), b
        off += part
    return True, '', b


def get_check(b, path, data, name):
    h = hashlib.sha256()
    got = 0
    while got < len(data):
        op(name, 'get %s off=%d' % (path, got))
        r = call(b, 'GET', '/api/sd/get?path=%s&off=%d&len=%d' % (quote(path), got, 65536))
        if r is None or r[0] != 200 or not r[1]:
            return False, 'get %s на %d' % (r and r[0], got), (new_board() if r is None else b)
        h.update(r[1])
        got += len(r[1])
    if h.hexdigest() != hashlib.sha256(data).hexdigest():
        return False, 'содержимое %s не совпало (%d байт)' % (path, len(data)), b
    return True, '', b


def put_worker(i):
    name = 'put%d' % i
    b = new_board()
    if not b:
        return
    part = [16384]
    n = 0
    while not stop.is_set():
        n += 1
        size = random.randint(16 << 10, 1 << 20)
        data = os.urandom(size)
        path = '%s/p%d_%d.bin' % (DIR, i, n % 3)
        t0 = time.time()
        ok, why, b = put_file(b, path, data, name, part)
        if ok:
            ok, why, b = get_check(b, path, data, name)
        timed(name, 'файл %d КБ' % (size >> 10), t0)
        done(name)
        if not b:
            return
        if not stop.is_set():
            count('put', ok, why) if ok else fail('put', '%s: %s' % (path, why))
        op(name, 'rm %s' % path)
        call(b, 'POST', '/api/sd/rm?path=' + quote(path))
        done(name)
        sleep(random.uniform(0.0, 1.0))


def dav_worker(i, user, pw):
    name = 'dav%d' % i
    d = Dav(user, pw)
    root = '/dav/sdstress-dav%d' % i
    d.req('MKCOL', root)
    n = 0
    while not stop.is_set():
        n += 1
        size = random.randint(8 << 10, 512 << 10)
        data = os.urandom(size)
        a, b2 = '%s/a%d.bin' % (root, n % 3), '%s/b%d.bin' % (root, n % 3)
        ok, why = True, ''
        t0 = time.time()
        for step, m, p, body, extra in (
                ('PUT', 'PUT', a, data, None), ('GET', 'GET', a, None, None),
                ('MOVE', 'MOVE', a, None, {'Destination': 'http://%s%s' % (HOST, b2), 'Overwrite': 'T'}),
                ('GET2', 'GET', b2, None, None)):
            op(name, '%s %s' % (m, p))
            r = d.req(m, p, body, extra)
            want = (200, 201, 204)
            if step in ('GET', 'GET2'):
                if not r or r[0] != 200 or r[1] != data:
                    ok, why = False, '%s %s%s' % (m, r and r[0], '' if not r or r[0] != 200 else ', тело не совпало')
            elif not r or r[0] not in want:
                ok, why = False, '%s %s' % (m, r and r[0])
            if not ok:
                break
        timed(name, 'файл %d КБ' % (size >> 10), t0)
        op(name, 'DELETE')
        d.req('DELETE', b2)
        d.req('DELETE', a)
        done(name)
        if not stop.is_set():
            count('dav', ok, why) if ok else fail('dav', why)
        sleep(random.uniform(0.0, 1.0))
    d.req('DELETE', root)


def read_worker(canary):
    name = 'read'
    b = new_board()
    if not b:
        return
    paths = list(canary)
    while not stop.is_set():
        path = random.choice(paths)
        data = canary[path]
        off = random.randrange(0, len(data) - 1)
        ln = min(random.choice((4096, 65536, 200000)), len(data) - off)
        op(name, 'get %s off=%d len=%d' % (path, off, ln))
        t0 = time.time()
        r = call(b, 'GET', '/api/sd/get?path=%s&off=%d&len=%d' % (quote(path), off, ln))
        timed(name, 'чтение %d' % ln, t0)
        done(name)
        if r is None:
            fail('read', 'обрыв на %s' % path)
            b = new_board()
            if not b:
                return
        elif r[0] != 200:
            fail('read', '%s off=%d -> %d' % (path, off, r[0]))
        elif r[1] != data[off:off + len(r[1])] or not r[1]:
            fail('read', 'ПОРЧА: %s off=%d len=%d, получено %d байт, не совпало' % (path, off, ln, len(r[1])))
        else:
            count('read', True)
        sleep(random.uniform(0.0, 0.5))


def meta_worker(i):
    name = 'meta%d' % i
    b = new_board()
    if not b:
        return
    root = '%s/m%d' % (DIR, i)
    part = [16384]
    n = 0
    # Хвост убитого прогона: переименование на существующий файл плата
    # отвергает (500 «rename failed»), и первый круг падал на нём.
    for k in range(4):
        call(b, 'POST', '/api/sd/rm?path=' + quote('%s/f%d.bin' % (root, k)))
        call(b, 'POST', '/api/sd/rm?path=' + quote('%s/f%d.bin.x' % (root, k)))
    call(b, 'POST', '/api/sd/rmdir?path=' + quote(root))
    while not stop.is_set():
        n += 1
        ok, why = True, ''
        files = ['%s/f%d.bin' % (root, k) for k in range(4)]
        steps = [('mkdir', 'POST', '/api/sd/mkdir?path=' + quote(root))]
        for f in files:
            steps.append(('put', None, f))
        steps.append(('ls', 'GET', '/api/sd/ls?path=' + quote(root)))
        for f in files[:2]:
            steps.append(('mv', 'GET', '/api/sd/mv?from=%s&to=%s' % (quote(f), quote(f + '.x'))))
        for f in files[2:]:
            steps.append(('rm', 'POST', '/api/sd/rm?path=' + quote(f)))
        for f in files[:2]:
            steps.append(('rm', 'POST', '/api/sd/rm?path=' + quote(f + '.x')))
        steps.append(('rmdir', 'POST', '/api/sd/rmdir?path=' + quote(root)))
        t0 = time.time()
        for st in steps:
            if stop.is_set():
                break
            if st[0] == 'put':
                data = os.urandom(random.randint(512, 8192))
                ok, why, b = put_file(b, st[2], data, name, part)
                if not b:
                    return
            else:
                op(name, '%s %s' % (st[0], st[2]))
                r = call(b, st[1], st[2])
                if r is None:
                    ok, why = False, 'обрыв на %s' % st[0]
                    b = new_board()
                elif r[0] != 200 or (st[0] == 'ls' and not all(os.path.basename(f).encode() in r[1] for f in files)):
                    ok, why = False, '%s -> %d %s' % (st[0], r[0], r[1][:60])
            if not ok:
                break
        timed(name, 'круг %d' % n, t0)
        done(name)
        if not ok:
            fail('meta', why)
            # прибрать за собой, чтобы следующий круг не споткнулся о хвост
            for f in files:
                call(b, 'POST', '/api/sd/rm?path=' + quote(f))
                call(b, 'POST', '/api/sd/rm?path=' + quote(f + '.x'))
            call(b, 'POST', '/api/sd/rmdir?path=' + quote(root))
        elif not stop.is_set():
            count('meta', True)
        sleep(random.uniform(0.0, 0.5))


def bench_worker(period):
    name = 'bench'
    b = new_board()
    if not b:
        return
    while not stop.is_set():
        op(name, 'sd/bench mb=1')
        t0 = time.time()
        r = call(b, 'GET', '/api/sd/bench?mb=1&blk=16384')
        timed(name, 'замер карты', t0)
        done(name)
        if r is None:
            fail('bench', 'обрыв')
            b = new_board()
            if not b:
                return
        elif r[0] != 200:
            fail('bench', '-> %d %s' % (r[0], r[1][:80]))
        else:
            count('bench', True)
        sleep(period)


# --------------------------------------------------------------- главная
def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--minutes', type=float, default=60)
    ap.add_argument('--put', type=int, default=2)
    ap.add_argument('--dav', type=int, default=2)
    ap.add_argument('--meta', type=int, default=1)
    ap.add_argument('--readers', type=int, default=2)
    ap.add_argument('--bench-period', type=float, default=20)
    ap.add_argument('--slow', type=float, default=8.0, help='дольше стольких секунд - медленная операция')
    ap.add_argument('--log', default=os.path.expanduser('~/work/combo/sdstress.log'))
    ap.add_argument('--no-dav', action='store_true')
    ap.add_argument('--verify', action='store_true',
                    help='только сверить контрольные файлы, оставшиеся от прошлого прогона, и убрать их')
    a = ap.parse_args()
    if not base.SECRET:
        print('нет COMBO_SECRET в окружении', file=sys.stderr)
        return 2
    base.logf = open(a.log, 'a')
    logdir[0] = os.path.dirname(os.path.abspath(a.log))
    SLOW_S[0] = a.slow
    signal.signal(signal.SIGINT, lambda *_: stop.set())
    signal.signal(signal.SIGTERM, lambda *_: stop.set())

    b = new_board()
    if a.verify:
        bad = 0
        for k, size in enumerate((256 << 10, 1 << 20, 3 << 20)):
            path = '%s/canary%d.bin' % (DIR, k)
            ok, why, b = get_check(b, path, canary_data(k, size), 'verify')
            log('%s: %s' % (path, 'цел' if ok else 'ПОВРЕЖДЁН: ' + why))
            bad += 0 if ok else 1
        return 1 if bad else 0
    call(b, 'POST', '/api/sd/mkdir?path=' + DIR)
    # контрольные файлы: хеши известны, читаются весь прогон
    canary = {}
    part = [16384]
    for k, size in enumerate((256 << 10, 1 << 20, 3 << 20)):
        data = canary_data(k, size)
        path = '%s/canary%d.bin' % (DIR, k)
        ok, why, b = put_file(b, path, data, 'init', part)
        if ok:
            ok, why, b = get_check(b, path, data, 'init')
        if not ok:
            log('контрольный файл %s не записался: %s' % (path, why))
            return 2
        canary[path] = data
    done('init')

    dav_prev, dav_pw = None, None
    if not a.no_dav and a.dav:
        r = call(b, 'GET', '/api/rev5')
        dav_prev = json.loads(r[1]).get('dav_on', 0) if r and r[0] == 200 else 0
        dav_pw = os.urandom(8).hex()
        r = call(b, 'POST', '/api/rev5?dav_on=1&dav_user=sdstress&dav_pass=' + dav_pw)
        if not r or r[0] != 200:
            log('WebDAV не включился (%s): без него' % (r and r[0]))
            a.no_dav = True
    log('SD-стресс на %.0f мин: put %d, dav %d, meta %d, read %d, bench раз в %.0f с'
        % (a.minutes, a.put, 0 if a.no_dav else a.dav, a.meta, a.readers, a.bench_period))

    jobs = [threading.Thread(target=base.watch_worker, args=(30, 800), daemon=True)]
    jobs += [threading.Thread(target=put_worker, args=(i,), daemon=True) for i in range(a.put)]
    jobs += [threading.Thread(target=meta_worker, args=(i,), daemon=True) for i in range(a.meta)]
    jobs += [threading.Thread(target=read_worker, args=(canary,), daemon=True) for _ in range(a.readers)]
    if a.bench_period > 0:
        jobs.append(threading.Thread(target=bench_worker, args=(a.bench_period,), daemon=True))
    if not a.no_dav:
        jobs += [threading.Thread(target=dav_worker, args=(i, 'sdstress', dav_pw), daemon=True)
                 for i in range(a.dav)]
    for j in jobs:
        j.start()
    end = time.time() + a.minutes * 60
    nxt = time.time() + 300
    while not stop.is_set() and time.time() < end:
        stop.wait(5)
        if time.time() >= nxt:
            base.summary('промежуточно')
            nxt += 300
    stop.set()
    for j in jobs:
        j.join(timeout=90)

    # итоговая сверка контрольных файлов целиком
    stop.clear()
    b = new_board()
    bad = 0
    for path, data in canary.items():
        ok, why, b = get_check(b, path, data, 'final')
        if not ok:
            bad += 1
            log('СБОЙ итоговой сверки: %s' % why)
    for path in list(canary):
        call(b, 'POST', '/api/sd/rm?path=' + quote(path))
    call(b, 'POST', '/api/sd/rmdir?path=' + DIR)
    if dav_pw is not None:
        call(b, 'POST', '/api/rev5?dav_on=%d' % dav_prev)
        log('WebDAV возвращён: dav_on=%d' % dav_prev)
    base.summary('ИТОГ')
    if slow:
        slow.sort(reverse=True)
        log('медленных операций: %d, худшие: %s' % (
            len(slow), '; '.join('%.1f с %s' % s for s in slow[:5])))
    for al in base.alerts:
        log('тревога: ' + al)
    fails = sum(v[1] for v in base.stat.values()) + bad
    return 2 if base.alerts else (1 if fails else 0)


if __name__ == '__main__':
    sys.exit(main())
