/* Работа с платой для второй морды, NC (www/nc.html): подпись, сектора,
 * каталоги, метки, образы, запись. Своего интерфейса тут нет.
 *
 * ЗАЧЕМ ОТДЕЛЬНО ОТ index.html. Две морды независимы (решение владельца
 * 30.10.2026): проводник копит правки и пишет их по кнопке, NC пишет каждое
 * действие сразу после подтверждения, как настоящий Norton Commander. Общая у
 * них только плата, поэтому общее здесь — ровно разговор с ней. Подпись
 * считается так же, как в index.html, fw/auth.c и tools/combo_client.py;
 * расхождение ловит tools/test_nc.mjs сверкой с index.html.
 *
 * ЗАПИСЬ. Каждое действие — отдельный заход: окно записи берётся перед первым
 * сектором и отдаётся после сброса (/api/flush). Перед записью каталог дискеты
 * перечитывается и сверяется с тем, по которому строилась правка: «Вектор» мог
 * писать на ту же дискету, пока человек думал над диалогом.
 */
import {
  FLOPPY, DIR_SECS, BLK_SECS, LAB_OFF, LAB_SIGN, LAB_LEN, base,
  parseDir, decodeLabel, label_sector, Layout, FitError,
} from './disk.mjs';
import { FDD_SYS, FDD_SECS, FDD_BIG_SECS, from_fdd, looks_like_dir, FddError } from './fdd.mjs';
import * as ord from './order.mjs';
import * as hf from './hdd_fold.mjs';

/* ---------------------------------------------------------------- подпись
 * SHA-256 и HMAC своими руками: crypto.subtle браузер даёт только по https или
 * на localhost, а плата отвечает по голому HTTP. Довод подробно — в index.html. */
const K256 = new Uint32Array([
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2]);

export function sha256(bytes) {
  const h = new Uint32Array([0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                             0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19]);
  const bits = bytes.length * 8;
  const total = ((bytes.length + 9 + 63) >> 6) << 6;
  const m = new Uint8Array(total);
  m.set(bytes);
  m[bytes.length] = 0x80;
  new DataView(m.buffer).setUint32(total - 4, bits >>> 0);
  new DataView(m.buffer).setUint32(total - 8, Math.floor(bits / 4294967296));
  const w = new Uint32Array(64);
  const rr = (x, n) => (x >>> n) | (x << (32 - n));
  for (let o = 0; o < total; o += 64) {
    for (let i = 0; i < 16; i++)
      w[i] = (m[o+i*4] << 24) | (m[o+i*4+1] << 16) | (m[o+i*4+2] << 8) | m[o+i*4+3];
    for (let i = 16; i < 64; i++) {
      const s0 = rr(w[i-15],7) ^ rr(w[i-15],18) ^ (w[i-15] >>> 3);
      const s1 = rr(w[i-2],17) ^ rr(w[i-2],19) ^ (w[i-2] >>> 10);
      w[i] = (w[i-16] + s0 + w[i-7] + s1) >>> 0;
    }
    let [a,b,c,d,e,f,g,hh] = h;
    for (let i = 0; i < 64; i++) {
      const S1 = rr(e,6) ^ rr(e,11) ^ rr(e,25);
      const ch = (e & f) ^ (~e & g);
      const t1 = (hh + S1 + ch + K256[i] + w[i]) >>> 0;
      const S0 = rr(a,2) ^ rr(a,13) ^ rr(a,22);
      const mj = (a & b) ^ (a & c) ^ (b & c);
      const t2 = (S0 + mj) >>> 0;
      hh = g; g = f; f = e; e = (d + t1) >>> 0;
      d = c; c = b; b = a; a = (t1 + t2) >>> 0;
    }
    h[0]=(h[0]+a)>>>0; h[1]=(h[1]+b)>>>0; h[2]=(h[2]+c)>>>0; h[3]=(h[3]+d)>>>0;
    h[4]=(h[4]+e)>>>0; h[5]=(h[5]+f)>>>0; h[6]=(h[6]+g)>>>0; h[7]=(h[7]+hh)>>>0;
  }
  const out = new Uint8Array(32);
  for (let i = 0; i < 8; i++) {
    out[i*4] = h[i] >>> 24; out[i*4+1] = (h[i] >>> 16) & 255;
    out[i*4+2] = (h[i] >>> 8) & 255; out[i*4+3] = h[i] & 255;
  }
  return out;
}

export function hmac256(key, msg) {
  let k = key;
  if (k.length > 64) k = sha256(k);
  const pad = new Uint8Array(64);
  pad.set(k);
  const ip = new Uint8Array(64 + msg.length), op = new Uint8Array(64 + 32);
  for (let i = 0; i < 64; i++) { ip[i] = pad[i] ^ 0x36; op[i] = pad[i] ^ 0x5c; }
  ip.set(msg, 64);
  op.set(sha256(ip), 64);
  return sha256(op);
}

export const utf8  = s => new TextEncoder().encode(s);
export const tohex = u => Array.from(u, b => b.toString(16).padStart(2, '0')).join('');
const unhex = s => new Uint8Array(s.match(/../g).map(b => parseInt(b, 16)));
const EMPTY_HASH = tohex(sha256(new Uint8Array(0)));

/* Те же ключи sessionStorage, что у index.html: вошёл в одной морде — и
 * переход по ссылке на другую в той же вкладке входа не просит. */
const sess = {
  get key()   { const v = sessionStorage.getItem('combo.key'); return v ? unhex(v) : null },
  get nonce() { return sessionStorage.getItem('combo.nonce') },
  get seq()   { return +(sessionStorage.getItem('combo.seq') || 0) },
  set seq(v)  { sessionStorage.setItem('combo.seq', String(v)) },
  save(nonce, key) {
    sessionStorage.setItem('combo.nonce', nonce);
    sessionStorage.setItem('combo.key', tohex(key));
    sessionStorage.setItem('combo.seq', '0');
  },
  drop() { ['key', 'nonce', 'seq'].forEach(k => sessionStorage.removeItem('combo.' + k)) }
};

export async function login(secret) {
  const r = await fetch('/api/challenge');
  if (r.status === 404) return false;              /* проверка выключена */
  if (!r.ok) throw new Error('challenge failed: ' + r.status);
  const nonce = (await r.json()).nonce;
  sess.save(nonce, hmac256(utf8(secret), unhex(nonce)));
  return true;
}

function signed(method, path, body) {
  const key = sess.key;
  if (!key) return null;
  const seq = sess.seq + 1;
  sess.seq = seq;
  const bh = body && body.length ? tohex(sha256(body)) : EMPTY_HASH;
  const msg = [sess.nonce, seq, method, path, bh].join('\n');
  return { 'X-Combo-Nonce': sess.nonce, 'X-Combo-Seq': String(seq),
           'X-Combo-Mac': tohex(hmac256(key, utf8(msg))) };
}

/* Сбрасывать вход только по отказу ПРО НЫНЕШНЮЮ сессию: запоздавшие ответы
 * от платы, перезагрузившейся после обновления, приходят с 401 уже после
 * нового входа (подробно — в index.html, drop_login). */
export const drop_login = (status, was, now) =>
  (status === 401 || status === 429) && was === now;

/* Что делать, когда вход пропал: ставит морда. */
export const hooks = { on_login_lost: () => {} };

export class ApiError extends Error {
  constructor(status, why) { super(status + ': ' + why); this.status = status; this.why = why }
}

export async function api(path, opts) {
  const o = opts || {};
  const method = o.method || 'GET';
  const h = signed(method, path, o.body) || {};
  const was = sess.nonce;
  const r = await fetch(path, { method, body: o.body, headers: h });
  if (!r.ok) {
    let why = r.statusText;
    try { why = (await r.json()).error || why } catch (e) {}
    if (drop_login(r.status, was, sess.nonce)) { sess.drop(); hooks.on_login_lost() }
    throw new ApiError(r.status, why);
  }
  return r;
}
export const bytes = async path => new Uint8Array(await (await api(path)).arrayBuffer());
bytes.stream = path => api(path);          // поток кадров экрана (vscreen.mjs, Mirror.stream_loop)
export const json  = async (path, method) => (await api(path, { method })).json();
const put  = (path, body) => api(path, { method: 'PUT', body });
const post = async path => {
  try { return (await api(path, { method: 'POST' })).status }
  catch (e) { return e.status || 0 }
};

/* ---------------------------------------------------------------- сведения */
export const disk = {
  info: null,                 /* /api/info */
  geom: null,                 /* заголовок винта */
  dirRaw: new Map(),          /* номер дискеты -> сырые 4 КБ каталога */
  dirs: new Map(),            /* номер дискеты -> разобранный каталог */
  labels: new Map(),          /* номер дискеты -> метка */
  bad: new Map(),             /* номер дискеты -> почему не прочиталась */
  fold: null,                 /* винт-папка rev4: { names, labels, files } */
};

export async function load_info() {
  disk.info = await json('/api/info');
  return disk.info;
}

export async function load_geom() {
  const s = await bytes('/api/sectors/0');
  const w = o => s[o] | (s[o + 1] << 8);
  disk.geom = { spt: s[0x80], heads: s[0x81], cyls: w(0x82) + 1, floppies: w(0x84) };
  if (!disk.geom.floppies || base(disk.geom.floppies) >= disk.info.sectors)
    throw new Error('header has no floppy layout');
  return disk.geom;
}

export async function read_dir(n) {
  const raw = await bytes(`/api/sectors/${base(n)}?count=${DIR_SECS}`);
  disk.dirRaw.set(n, raw);
  disk.dirs.set(n, parseDir(raw));
  disk.bad.delete(n);
  return disk.dirs.get(n);
}

export async function load_labels(on_step) {
  const N = disk.geom.floppies, len = LAB_SIGN.length + LAB_LEN;
  const per = Math.max(1, Math.floor((disk.info.scan_bytes || 32768) / len));
  for (let first = 1; first <= N; first += per) {
    const cnt = Math.min(per, N - first + 1);
    const buf = await bytes(`/api/scan?start=${base(first) + LAB_OFF}` +
                            `&stride=${FLOPPY}&count=${cnt}&len=${len}`);
    for (let i = 0; i < cnt; i++)
      disk.labels.set(first + i, decodeLabel(buf.subarray(i * len, (i + 1) * len)));
    if (on_step) on_step(Math.min(first + cnt - 1, N), N);
  }
}

/* Все каталоги, тремя запросами внахлёст: сервер однопоточный, но пока он
 * читает один, следующий уже ждёт в очереди. */
export async function scan_all(on_step) {
  const todo = [];
  for (let n = 1; n <= disk.geom.floppies; n++)
    if (!disk.dirs.has(n) && !disk.bad.has(n)) todo.push(n);
  let i = 0, done = 0;
  const worker = async () => {
    while (i < todo.length) {
      const n = todo[i++];
      try { await read_dir(n) } catch (e) { disk.bad.set(n, e.message) }
      if (++done % 8 === 0 || i >= todo.length) if (on_step) on_step(done, todo.length);
    }
  };
  await Promise.all([worker(), worker(), worker()]);
}

export function forget_cache() {
  disk.dirRaw.clear(); disk.dirs.clear(); disk.labels.clear(); disk.bad.clear();
}

/* Блоки файла: смежные сливаются в один запрос, пока влезают в предел. */
export async function read_blocks(n, blocks, on_step) {
  const b0 = base(n), lim = disk.info.max_count || 64;
  const parts = [];
  let got = 0;
  for (let i = 0; i < blocks.length; ) {
    let j = i + 1;
    while (j < blocks.length && blocks[j] === blocks[j - 1] + 1 &&
           (j - i + 1) * BLK_SECS <= lim) j++;
    parts.push(await bytes(`/api/sectors/${b0 + blocks[i] * BLK_SECS}?count=${(j - i) * BLK_SECS}`));
    got += j - i;
    i = j;
    if (on_step) on_step(got, blocks.length);
  }
  const all = new Uint8Array(parts.reduce((s, p) => s + p.length, 0));
  let o = 0;
  for (const p of parts) { all.set(p, o); o += p.length; }
  return all;
}

export async function file_bytes(n, f, on_step) {
  return (await read_blocks(n, f.blocks, on_step)).subarray(0, f.size);
}

export async function read_run(lba, count, on_step) {
  const lim = disk.info.max_count || 64;
  const out = new Uint8Array(count * 512);
  for (let off = 0; off < count; off += lim) {
    const k = Math.min(lim, count - off);
    out.set(await bytes(`/api/sectors/${lba + off}?count=${k}`), off * 512);
    if (on_step) on_step(off + k, count);
  }
  return out;
}

const FDD_BYTES = new Set([1600, FDD_SECS, 1648, FDD_BIG_SECS].map(s => s * 512));

/* Похоже ли на образ дискеты: по имени или по размеру и каталогу внутри. */
export function is_image(name, data) {
  if (/\.fdd$/i.test(name)) return true;
  if (!FDD_BYTES.has(data.length)) return false;
  return looks_like_dir(data.subarray(FDD_SYS * 512, (FDD_SYS + DIR_SECS) * 512));
}

/* ------------------------------------------------------------------ запись */
let win_at = 0;
const can_write = () => !!disk.info && !disk.info.read_only;

async function take_window() {
  if (!disk.info.write_window) return;
  const code = await post('/api/unlock');
  if (code !== 202) throw new Error('unlock failed: ' + code);
  win_at = Date.now();
}
const window_soon = () =>
  !!disk.info.write_window && Date.now() - win_at > (disk.info.write_window - 30) * 1000;

async function keep_window() { if (window_soon()) await take_window() }

/* Записи идут по одной: два действия внахлёст делили бы одно окно и один
 * сброс, и первое закрыло бы окно посреди второго. */
let chain = Promise.resolve();

/* Один заход записи: окно, работа, сброс, окно прочь. fn получает io. */
export function writing(fn) {
  const run = async () => {
    try { disk.info = await json('/api/info') } catch (e) { /* ниже проверим */ }
    if (!can_write()) throw new Error('the board is read-only');
    await take_window();
    try {
      await fn();
      const fc = await post('/api/flush');
      if (fc !== 200)
        throw new Error(`written, but the drive did not confirm the flush (${fc}) — do not power off`);
    } finally {
      await post('/api/lock');
    }
  };
  const p = chain.then(run, run);
  chain = p.catch(() => {});
  return p;
}

async function write_runs(n, writes, on_step) {
  const lim = (disk.info.max_count || 64) * 512;
  const total = writes.reduce((s, [, d]) => s + d.length, 0) / 512;
  let sent = 0;
  for (let i = 0; i < writes.length; ) {
    await keep_window();
    if (writes[i][1].length > lim) {
      const [at, data] = writes[i];
      for (let o = 0; o < data.length; o += lim) {
        const part = data.subarray(o, Math.min(o + lim, data.length));
        await put(`/api/sectors/${base(n) + at + o / 512}`, part);
        sent += part.length / 512;
        if (on_step) on_step(sent, total);
      }
      i++;
      continue;
    }
    let j = i + 1, len = writes[i][1].length;
    while (j < writes.length &&
           writes[j][0] === writes[j - 1][0] + writes[j - 1][1].length / 512 &&
           len + writes[j][1].length <= lim) { len += writes[j][1].length; j++ }
    const buf = new Uint8Array(len);
    let o = 0;
    for (let k = i; k < j; k++) { buf.set(writes[k][1], o); o += writes[k][1].length }
    await put(`/api/sectors/${base(n) + writes[i][0]}`, buf);
    sent += len / 512;
    if (on_step) on_step(sent, total);
    i = j;
  }
}

export class StaleError extends FitError {}

/* Каталог дискеты n с диска против того, по которому строилась правка. */
async function same_dir(n) {
  const now = await bytes(`/api/sectors/${base(n)}?count=${DIR_SECS}`);
  const was = disk.dirRaw.get(n);
  if (!was || now.length !== was.length || now.some((b, i) => b !== was[i])) {
    disk.dirRaw.set(n, now);
    disk.dirs.set(n, parseDir(now));
    throw new StaleError('disk %1 changed since it was read', n.toString(16).toUpperCase());
  }
}

/* Правка дискеты n: edit(lay) меняет раскладку, и она уходит на диск. Всё
 * или ничего: FitError из edit не пишет ни сектора. */
export async function edit_floppy(n, edit, on_step) {
  if (!disk.dirRaw.has(n)) await read_dir(n);
  const lay = new Layout(disk.dirRaw.get(n));
  const out = edit(lay);
  await writing(async () => {
    await same_dir(n);
    await write_runs(n, lay.writes(), on_step);
  });
  disk.dirRaw.set(n, new Uint8Array(lay.dir_image()));
  disk.dirs.set(n, parseDir(disk.dirRaw.get(n)));
  return out;
}

/* Переименовать файл: одиннадцать знаков имени во всех его записях. Старшие
 * разряды знаков — признаки файла (R/O, SYS, архив), они остаются. */
export function rename_raw(lay, raw, user, to_raw) {
  const slots = lay.find_raw(raw, user);
  if (!slots.length) throw new FitError('no file "%1" in user area %2', Layout.show(raw), user);
  if (to_raw !== raw && lay.find_raw(to_raw, user).length)
    throw new FitError('%1 already exists in user area %2', Layout.show(to_raw), user);
  for (const k of slots)
    for (let i = 0; i < 11; i++) {
      const o = k * 32 + 1 + i;
      lay.dir[o] = (lay.dir[o] & 0x80) | (to_raw.charCodeAt(i) & 0x7F);
    }
}

/* Признаки файла: R/O — старший разряд девятого байта, SYS — десятого. */
export function set_attrs(lay, raw, user, ro, sys) {
  const slots = lay.find_raw(raw, user);
  if (!slots.length) throw new FitError('no file "%1" in user area %2', Layout.show(raw), user);
  for (const k of slots) {
    const o = k * 32;
    lay.dir[o + 9]  = (lay.dir[o + 9] & 0x7F)  | (ro ? 0x80 : 0);
    lay.dir[o + 10] = (lay.dir[o + 10] & 0x7F) | (sys ? 0x80 : 0);
  }
}

export async function write_label(n, text) {
  await writing(async () => {
    await put(`/api/sectors/${base(n) + LAB_OFF}`, label_sector(text));
  });
  disk.labels.set(n, text.trim());
}

/* Образ на дискету n целиком: каталог и блоки. Дискета должна быть пустой —
 * проверяет зовущий, он же спрашивает человека. */
export async function write_image(n, img, on_step) {
  const { cpm, dropped } = from_fdd(img);
  await writing(async () => {
    await write_runs(n, [[0, cpm]], on_step);
  });
  disk.dirRaw.set(n, cpm.slice(0, DIR_SECS * 512));
  disk.dirs.set(n, parseDir(disk.dirRaw.get(n)));
  return { dropped };
}

/* Перестановка: на месте a окажется дискета b и наоборот (order.mjs). */
export async function swap_floppies(a, b, on_step) {
  await writing(async () => {
    await ord.rotate([a, b], FLOPPY, disk.info.max_count || 64,
      { base,
        read:  async (lba, cnt) => { await keep_window(); return bytes(`/api/sectors/${lba}?count=${cnt}`) },
        write: (lba, buf) => put(`/api/sectors/${lba}`, buf) },
      on_step);
  });
  for (const m of [disk.dirRaw, disk.dirs, disk.labels, disk.bad]) {
    const va = m.get(a), vb = m.get(b), ha = m.has(a), hb = m.has(b);
    hb ? m.set(a, vb) : m.delete(a);
    ha ? m.set(b, va) : m.delete(b);
  }
}

/* Сбросить кэш платы и признак «Вектор трогал диск». */
export const board_forget = () => post('/api/forget');
export const board_post = post;

/* Имя файла с компьютера в восемь и три знака каталога (как suggest_name в
 * index.html). */
export function host_name(fname) {
  const b = String(fname).replace(/^.*[\\/]/, '');
  const dot = b.lastIndexOf('.');
  const nm_ = dot < 0 ? b : b.slice(0, dot);
  const ex_ = dot < 0 ? '' : b.slice(dot + 1);
  const clean = t => [...t].map(c =>
    (c.charCodeAt(0) < 0x20 || c.charCodeAt(0) > 0x7E) ? '_'
      : (c >= 'a' && c <= 'z') ? c.toUpperCase() : c).join('');
  const nm = clean(nm_).slice(0, 8).replace(/[ .]+$/, '') || 'FILE';
  const ex = clean(ex_).slice(0, 3).replace(/ +$/, '');
  return nm.padEnd(8) + ex.padEnd(3);
}

/* ------------------------------------------------------- винт-папка rev4
 * Винт из папки /fdd на SD-карте (fw/hdd_fold.c, hdd4.c): дискета — файл
 * образа, номер — место имени по алфавиту без учёта регистра. Набор правится
 * файлами: новая дискета — новый образ, перенос и удаление — переименования
 * по схеме «NNNN_Метка.fdd» (www/hdd_fold.mjs). Содержимое дискет по-прежнему
 * читается и пишется секторами винта. */
export const is_fold = () => !!(disk.info && disk.info.hdd === 'fold');

/* Почему винта-папки нет. '' — есть; 'image' — rev5 с образом vector.hdd на
 * карте (он главнее папки); 'firmware' — плата не знает /api/hdd/list: старая
 * прошивка или старая плата (винт-образ на приводе); 'none' — нет карты или
 * дискет в /fdd. Винт-образ морды больше не ведут (решение владельца 18.11.2026). */
export async function hdd_why() {
  if (is_fold()) return '';
  try { if ((await json('/api/rev5')).hdd === 'file') return 'image' } catch (e) { if (e.status === 401) throw e }
  try { await api('/api/hdd/list'); return 'none' }
  catch (e) { if (e.status === 401) throw e; return e.status === 404 ? 'firmware' : 'none' }
}

/* Имя в запрос: знаки до FFh — байтами (%XX), как их отдала плата (имена
 * FatFs в CP437, прошивка экранирует их \u00XX); шире байта — имя не с
 * карты, его не создать. */
const enc_name = name => [...name].map(c => {
  const k = c.charCodeAt(0);
  if (k > 0xFF) throw new FddError('a file name on the card takes Latin letters, digits, “.”, “-” and “_”');
  return /[A-Za-z0-9._~-]/.test(c) ? c : '%' + k.toString(16).toUpperCase().padStart(2, '0');
}).join('');
export const fold_path = rel => '/fdd/' + rel.split('/').map(enc_name).join('/');

async function ls(path) {
  const j = await json('/api/sd/ls?path=' + path);
  return j.ok ? j.items : [];
}

/* Список дискет (как его видит «Вектор») и файлы папки: размеры, метки. */
export async function fold_load(rescan) {
  const j = rescan ? await json('/api/hdd/rescan', 'POST') : await json('/api/hdd/list');
  const files = await ls('/fdd'), lbl = await ls('/fdd/.lbl');
  disk.fold = {
    names: j.disks,
    files: new Map(files.filter(e => !e.dir).map(e => [e.name.toLowerCase(), e])),
    labels: new Set(lbl.filter(e => !e.dir).map(e => e.name)),
  };
  return disk.fold;
}

/* Список платы разошёлся с папкой: образы клали мимо морды, а пересборки не
 * было (прошивка до 18.11.2026). */
export const fold_stale = () => {
  const f = disk.fold;
  if (!f) return false;
  const want = hf.fold_order([...f.files.values()].map(e => e.name));
  return want.length !== f.names.length || want.some((n, i) => !hf.same_name(n, f.names[i]));
};

/* Файл на карту частями: по 16 КБ, при отказе в памяти (413, 503) — по 4 и
 * по 2 КБ, как combo.py. pad — дописать E5h до этой длины (плата сама).
 * last=1 на последнем куске: плата держит файл открытым между кусками и
 * закрывает его сразу, а не через 3 с (прошивка до 18.11.2026 его не знает). */
export async function sd_put(path, data, opts) {
  const o = opts || {};
  let part = 16384, off = 0;
  do {
    const last = off + part >= data.length;
    const q = `/api/sd/put?path=${path}&off=${off}&norescan=1` + (off === 0 && o.overwrite ? '&overwrite=1' : '') +
              (o.pad && last ? `&pad=${o.pad}` : '') + (last ? '&last=1' : '');
    try { await api(q, { method: 'POST', body: data.subarray(off, off + part) }) }
    catch (e) {
      if ((e.status === 413 || e.status === 503) && part > 2048) { part = part > 4096 ? part / 4 : part / 2; continue }
      throw e;
    }
    off += part;
    if (o.on_step) o.on_step(Math.min(off, data.length), data.length);
  } while (off < data.length);
}

/* Файл с карты целиком, кусками по 256 КБ (предел /api/sd/get). */
export async function sd_get(path, on_step) {
  const K = 256 * 1024, parts = [];
  for (let off = 0; ; off += K) {
    const b = await bytes(`/api/sd/get?path=${path}&off=${off}&len=${K}`);
    parts.push(b);
    if (on_step) on_step(off + b.length);
    if (b.length < K) break;
  }
  const out = new Uint8Array(parts.reduce((s, p) => s + p.length, 0));
  let o = 0;
  for (const p of parts) { out.set(p, o); o += p.length }
  return out;
}

/* Образ дискеты n как он лежит на карте — с её собственными системными
 * дорожками и длиной. */
export async function fold_image(n, on_step) {
  const name = disk.fold.names[n - 1];
  return { data: await sd_get(fold_path(name), on_step), name };
}

/* Недоделанный план правки набора: хранится во вкладке до конца, чтобы
 * прерванную правку можно было доделать (nc.mjs спрашивает). */
const JOB = 'combolite.nc.fold_job';
export const job_saved = () => { try { return JSON.parse(localStorage.getItem(JOB) || 'null') } catch { return null } };
const job_store = j => { try { j ? localStorage.setItem(JOB, JSON.stringify(j)) : localStorage.removeItem(JOB) } catch {} };
export const job_drop = () => job_store(null);

/* Что есть в папке и в .lbl — для доделки: шаг, уже сделанный до обрыва,
 * пропускается. */
async function present() {
  const out = new Set();
  for (const e of await ls('/fdd')) if (!e.dir) out.add(e.name.toLowerCase());
  for (const e of await ls('/fdd/.lbl')) if (!e.dir) out.add('.lbl/' + e.name.toLowerCase());
  return out;
}

/* «Вектор» прямо сейчас обращается к винту: переименования сдвинули бы номера
 * под ним. */
async function quiet() {
  disk.info = await json('/api/info');
  if (disk.info.vector_quiet === false)
    throw new FddError('the Vector is working with the disk — try again in a moment');
}

export async function fold_run(job, on_step) {
  await quiet();
  job_store(job);
  const have = job.done ? await present() : null;
  const has = p => have.has(p.toLowerCase());
  for (let i = job.done || 0; i < job.steps.length; i++) {
    const s = job.steps[i];
    if (s.op === 'mv') {
      const skip = have && !has(s.from) && (has(s.to) || s.from.startsWith('.lbl/'));
      if (!skip) await api(`/api/sd/mv?from=${fold_path(s.from)}&to=${fold_path(s.to)}&norescan=1`);
      if (have) { have.delete(s.from.toLowerCase()); have.add(s.to.toLowerCase()) }
    } else if (s.op === 'rm') {
      if (!have || has(s.path)) await api(`/api/sd/rm?path=${fold_path(s.path)}&norescan=1`, { method: 'POST' });
      if (have) have.delete(s.path.toLowerCase());
    } else if (s.op === 'label')
      await sd_put(fold_path('.lbl/' + s.name), label_sector(s.text), { overwrite: true });
    job.done = i + 1;
    job_store(job);
    if (on_step) on_step(i + 1, job.steps.length);
  }
  const was = disk.fold ? disk.fold.names : [];
  await fold_load(true);
  job_store(null);
  remap(job, was);
  const got = disk.fold.names;
  if (got.length !== job.names.length || got.some((n, i) => !hf.same_name(n, job.names[i])))
    throw new FddError('the board sees the disks in another order than planned — check the folder /fdd');
}

/* Сведения о дискетах — по новым номерам. job.from[k] — прежний номер
 * дискеты k+1 (0 — новая), job.labels[k] — её метка, если задана. */
function remap(job, was) {
  if (!job.from) { forget_cache(); return }
  for (const m of [disk.dirRaw, disk.dirs, disk.labels, disk.bad]) {
    const old = new Map(m);
    m.clear();
    job.from.forEach((o, k) => { if (o && old.has(o)) m.set(k + 1, old.get(o)) });
  }
  (job.labels || []).forEach((l, k) => { if (l !== null && l !== undefined) disk.labels.set(k + 1, l.trim()) });
}

/* Правка набора: items — итог по порядку (hdd_fold.mjs, plan). Новые
 * образы уже лежат на карте под временными именами (fold_upload). */
export async function fold_apply(items, on_step) {
  const cur = disk.fold.names;
  const pos = new Map(cur.map((n, i) => [n.toLowerCase(), i + 1]));
  const p = hf.plan(cur, items, disk.fold.labels);
  const job = { steps: p.steps, names: p.names, done: 0,
                from: items.map(it => it.from ? pos.get(it.from.toLowerCase()) : 0),
                labels: items.map(it => it.label !== undefined ? it.label : null) };
  await fold_run(job, on_step);
  disk.info = await json('/api/info');             /* объём винта сменился */
  await load_geom();
  return p.names;
}

/* Новый образ под временным именем (не .fdd — винт его не видит, пока план
 * не переименует). */
let tmp_seq = 0;
export async function fold_upload(data, on_step, pad) {
  const tmp = `.nc-new-${Date.now().toString(36)}-${tmp_seq++}.tmp`;
  await sd_put(fold_path(tmp), data, { overwrite: true, pad, on_step });
  return tmp;
}

/* Системная область винта (секторы 2..81) — её у винта-папки даёт первая
 * дискета. Новой дискете кладём её же: какая бы дискета ни стала первой,
 * винт грузится. */
export const sys_area = () => read_run(2, FDD_SYS);
export const all_e5 = b => b.every(x => x === 0xE5);

/* Пустой образ: системные дорожки и пустой каталог, дальше E5h до 820 КБ —
 * дописывает плата (pad). */
export async function blank_image() {
  const img = new Uint8Array((FDD_SYS + DIR_SECS) * 512).fill(0xE5);
  img.set(await sys_area(), 0);
  return { data: img, pad: FDD_SECS * 512 };
}

/* Годится ли файл в дискету винта: кратен сектору, с каталогом на месте
 * (пустой каталог — тоже каталог). Пустые системные дорожки — из системной
 * области винта. */
export async function fold_image_ok(data) {
  if (data.length % 512 || data.length < (FDD_SYS + DIR_SECS) * 512 || data.length > FDD_BIG_SECS * 512 * 2)
    throw new FddError('not a disk image: %1 bytes', data.length);
  const dir = data.subarray(FDD_SYS * 512, (FDD_SYS + DIR_SECS) * 512);
  if (!all_e5(dir) && !looks_like_dir(dir)) throw new FddError('no CP/M directory at sector 80 — not a disk image?');
  if (all_e5(data.subarray(0, FDD_SYS * 512))) {
    const out = data.slice();
    out.set(await sys_area(), 0);
    return out;
  }
  return data;
}

export { hf };

export { FitError, FddError, Layout };
