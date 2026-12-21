/* NC: вторая морда платы, текстовая, в духе Norton Commander.
 *
 * Умеет всё, что Windows-морда (www/win.html), но по-тогдашнему: две панели,
 * F-клавиши, меню по F9, диалоги настроек с [x] и ( ). Действие пишется на диск
 * сразу после подтверждения в диалоге, как в настоящем NC; отложенных правок и
 * отката здесь нет.
 *
 * «Диски» панели:
 *   HDD:  винт ComboLite — дискеты как каталоги, области пользователя внутри
 *         как USER1..USER31
 *   ZIP:  архив в памяти вкладки, сохраняется одним .zip
 *   PC:   файлы с компьютера (выбранные или брошенные на страницу); копия
 *         сюда — скачивание
 *   SD:   карта rev5: по WebDAV, если он включён, иначе только имена образов
 */
import { Screen, A, attr_css, key_name, pad, rpad, center, wrap, hot, hot_eq,
         Dialog, Picker, Progress } from '/nc_tui.mjs';
import * as core from '/nc_core.mjs';
import { Layout, FitError, USER_MAX, LAB_LEN, koi8, dir_stats, split_name } from '/disk.mjs';
import { safe_label, FddError } from '/fdd.mjs';
import { zip } from '/zip.mjs';
import { Mirror, toggle_full } from '/vscreen.mjs';
import { LANGS, RU as RU_UI, RU_FORMS, ru_plural } from '/i18n.mjs';
import { NC_RU, NC_FORMS, NC_HELP } from '/nc_i18n.mjs';

const { disk } = core;

/* ------------------------------------------------------------ привычки */
const PREF = 'combolite.';
const pref_get = (k, d) => { try { const v = localStorage.getItem(PREF + k); return v === null ? d : v } catch { return d } };
const pref_set = (k, v) => { try { localStorage.setItem(PREF + k, String(v)) } catch {} };

const lang_default = () => /^ru\b/i.test(navigator.language || '') ? 'ru' : 'en';
const opt = {
  lang: LANGS[pref_get('lang', '')] ? pref_get('lang', '') : lang_default(),
  colors: pref_get('nc.colors', 'color'),
  /* Пустые диски видны по умолчанию: на пустой кладут образ, и спрятанный
   * пустой не выбрать курсором. */
  hide: pref_get('nc.hide', '0') === '1',
  clock: pref_get('nc.clock', '1') !== '0',
  keybar: pref_get('nc.keybar', '1') !== '0',
};

/* ------------------------------------------------------------- перевод */
function t(en, ...a) {
  let out = en;
  if (opt.lang === 'ru') {
    if (NC_RU[en] !== undefined) out = NC_RU[en];
    else if (RU_UI[en] !== undefined) out = RU_UI[en];
  }
  return a.length ? out.replace(/%(\d)/g, (_, i) => a[i - 1]) : out;
}
const plural = (k, one, many) => {
  const forms = NC_FORMS[one] || RU_FORMS[one];
  return opt.lang === 'ru' && forms ? `${k} ${ru_plural(k, forms)}` : `${k} ${k === 1 ? one : many}`;
};
const why = e => e && e.key
  ? t(e.key, ...e.args.map(a => a && a.one !== undefined ? plural(a.n, a.one, a.many) : a))
  : e && e.status === 409 ? t('the Vector is working with the disk — try again in a moment')
  : String(e && e.message || e);

/* Номер дискеты — четыре шестнадцатеричных знака, как у самого «Вектора» и
 * в именах образов винта-папки (0001 CO.fdd). */
const num = n => n.toString(16).toUpperCase().padStart(4, '0');
const kb = n => n >= 10 * 1024 * 1024 ? Math.round(n / 1048576) + 'M' : Math.round(n / 1024) + 'K';
const grp = n => n.toLocaleString('en').replace(/,/g, opt.lang === 'ru' ? ' ' : ',');

/* ---------------------------------------------------------------- цвета */
const THEMES = {
  color: {
    file: A(11, 1), dir: A(15, 1), cur: A(0, 3), mark: A(14, 1), cur_mark: A(14, 3),
    frame: A(11, 1), title: A(11, 1), title_on: A(0, 3), head: A(14, 1), status: A(11, 1),
    bad: A(12, 1), menu: A(0, 3), menu_sel: A(15, 0), menu_hot: A(14, 3), menu_hot_sel: A(14, 0),
    menu_off: A(8, 3), key_n: A(7, 0), key_t: A(0, 3), cmd: A(7, 0), clock: A(0, 3),
    view: A(11, 1), view_bar: A(0, 3), back: A(7, 0),
    dlg: { body: A(0, 7), frame: A(15, 7), title: A(15, 7), hi: A(1, 7), focus: A(15, 3),
           input: A(0, 3), input_f: A(15, 3), btn: A(0, 7), btn_f: A(15, 3), btn_hot: A(4, 7) },
    err: { body: A(15, 4), frame: A(15, 4), title: A(14, 4), hi: A(14, 4), focus: A(0, 7),
           input: A(0, 7), input_f: A(0, 7), btn: A(15, 4), btn_f: A(0, 7), btn_hot: A(14, 4) },
  },
  bw: {
    file: A(7, 0), dir: A(15, 0), cur: A(0, 7), mark: A(15, 0), cur_mark: A(15, 7),
    frame: A(7, 0), title: A(7, 0), title_on: A(0, 7), head: A(15, 0), status: A(7, 0),
    bad: A(15, 0), menu: A(0, 7), menu_sel: A(15, 0), menu_hot: A(15, 7), menu_hot_sel: A(15, 0),
    menu_off: A(8, 7), key_n: A(7, 0), key_t: A(0, 7), cmd: A(7, 0), clock: A(0, 7),
    view: A(7, 0), view_bar: A(0, 7), back: A(7, 0),
    dlg: { body: A(0, 7), frame: A(0, 7), title: A(0, 7), hi: A(15, 7), focus: A(15, 0),
           input: A(15, 0), input_f: A(15, 0), btn: A(0, 7), btn_f: A(15, 0), btn_hot: A(15, 7) },
    err: { body: A(15, 0), frame: A(15, 0), title: A(15, 0), hi: A(15, 0), focus: A(0, 7),
           input: A(0, 7), input_f: A(0, 7), btn: A(7, 0), btn_f: A(0, 7), btn_hot: A(15, 0) },
  },
  laptop: {
    file: A(0, 7), dir: A(0, 7), cur: A(15, 0), mark: A(15, 7), cur_mark: A(15, 8),
    frame: A(0, 7), title: A(0, 7), title_on: A(15, 0), head: A(0, 7), status: A(0, 7),
    bad: A(0, 7), menu: A(15, 0), menu_sel: A(0, 7), menu_hot: A(15, 0), menu_hot_sel: A(0, 7),
    menu_off: A(8, 0), key_n: A(15, 0), key_t: A(0, 7), cmd: A(0, 7), clock: A(15, 0),
    view: A(0, 7), view_bar: A(15, 0), back: A(0, 7),
    dlg: { body: A(15, 0), frame: A(15, 0), title: A(15, 0), hi: A(15, 0), focus: A(0, 7),
           input: A(0, 7), input_f: A(0, 7), btn: A(15, 0), btn_f: A(0, 7), btn_hot: A(15, 0) },
    err: { body: A(0, 7), frame: A(0, 7), title: A(0, 7), hi: A(0, 7), focus: A(15, 0),
           input: A(15, 0), input_f: A(15, 0), btn: A(0, 7), btn_f: A(15, 0), btn_hot: A(0, 7) },
  },
};
const th = () => THEMES[opt.colors] || THEMES.color;

/* ---------------------------------------------------------------- экран */
const host = document.getElementById('scr');
const login_form = document.getElementById('login');   /* вход: настоящее поле пароля (login_place) */
const pw = document.getElementById('pw');
let login_dlg = null;
const scr = new Screen(host);
const style = document.createElement('style');
style.textContent = attr_css();
document.head.appendChild(style);

/* Знакоместо 8x16 точек. Целый масштаб, пока он влезает: шрифт растровый, и
 * дробный размывает его. Узкий экран (телефон стоя) — 40 колонок и одна
 * панель, как в режиме BIOS 1. */
let K = 1;
function fit() {
  /* Скрытая вкладка бывает нулевой высоты: тогда считаем как 640x400. */
  const vw = window.innerWidth || 640, vh = window.innerHeight || 400;
  let cols = 80, k = Math.min(vw / 640, vh / 400);
  if (vw / 640 < 0.9) { cols = 40; k = Math.min(vw / 320, vh / 400) }
  if (k >= 1) k = Math.floor(k);
  K = k;
  const rows = Math.max(20, Math.min(80, Math.floor(vh / (16 * k))));
  document.documentElement.style.setProperty('--k', k);
  scr.resize(cols, rows);
  host.style.width = cols * 8 * k + 'px';
}

/* -------------------------------------------------------------- окна */
const stack = [];                       /* модальные окна поверх панелей */
let menu = null;                        /* открытое меню F9 */

function modal(win) { stack.push(win); draw(); }
function unmodal(win) { const i = stack.indexOf(win); if (i >= 0) stack.splice(i, 1); draw(); }

function dialog(spec) {
  return new Promise(res => {
    const d = new Dialog(th(), { pick, ...spec }, r => { unmodal(d); res(r) });
    modal(d);
  });
}
function pick(title, options, value, at) {
  return new Promise(res => {
    const p = new Picker(th(), title, options, value, v => { unmodal(p); res(v) }, at);
    modal(p);
  });
}
async function msg(title, text, buttons, kind) {
  const bs = (buttons || [t('~O~K')]).map((b, i) => ({ label: b, value: i, def: i === 0 }));
  const r = await dialog({ title, kind, w: Math.max(36, Math.min(64, String(text).length + 6)),
                           items: [{ t: 'text', text, center: true }, { t: 'text', text: '' }, { t: 'buttons', buttons: bs }] });
  return r.button;
}
const error = (text, title) => msg(title || t('Error'), text, null, 'error');
const ask = async (title, text, yes, kind) =>
  (await msg(title, text, [yes || t('~Y~es'), t('~N~o')], kind)) === 0;

/* Долгая работа под окном хода. */
async function busy(title, fn) {
  const p = new Progress(th(), title);
  modal(p);
  const set = (text, frac) => { p.set(text, frac); draw() };
  try { return await fn(set) }
  finally { unmodal(p) }
}

/* ------------------------------------------------------------- панели */
const DRIVES = ['HDD', 'ZIP', 'PC', 'SD'];

class Panel {
  constructor(i) {
    this.i = i;
    this.drive = pref_get(`nc.p${i}.drive`, i ? 'ZIP' : 'HDD');
    if (!DRIVES.includes(this.drive)) this.drive = 'HDD';
    this.path = [];
    this.cur = 0; this.top = 0;
    this.sel = new Set();
    this.mode = pref_get(`nc.p${i}.mode`, 'full');
    this.sort = pref_get(`nc.p${i}.sort`, 'name');
    this.on = true;
    this.items = [];
  }
  save() {
    pref_set(`nc.p${this.i}.drive`, this.drive);
    pref_set(`nc.p${this.i}.mode`, this.mode);
    pref_set(`nc.p${this.i}.sort`, this.sort);
  }
  refresh(keep_key) {
    const was = keep_key !== undefined ? keep_key : (this.items[this.cur] || {}).key;
    let list;
    try { list = drv(this.drive).list(this.path, this) }
    catch (e) { list = [{ key: '!', name: '?', note: why(e), bad: true }] }
    const fixed = list.filter(x => x.up || x.special);
    const rest = list.filter(x => !x.up && !x.special);
    const dirs = rest.filter(x => x.dir), files = rest.filter(x => !x.dir);
    const by = SORTS[this.sort];
    if (by) { dirs.sort(by); files.sort(by) }
    this.items = [...fixed, ...dirs, ...files];
    const live = new Set(this.items.map(x => x.key));
    for (const k of [...this.sel]) if (!live.has(k)) this.sel.delete(k);
    const j = this.items.findIndex(x => x.key === was);
    this.cur = j >= 0 ? j : Math.min(this.cur, Math.max(0, this.items.length - 1));
  }
  item() { return this.items[this.cur] }
  /* Что брать для действия: выделенное, иначе то, на чём курсор. */
  targets() {
    if (this.sel.size) return this.items.filter(x => this.sel.has(x.key));
    const it = this.item();
    return it && !it.up && !it.special && !it.bad ? [it] : [];
  }
  title() { return this.drive + ':\\' + this.path.map(seg_name(this.drive)).join('\\') + (this.path.length ? '\\' : '') }
}

const seg_name = d => s => d === 'HDD' ? (typeof s === 'number' && s > 0x100 ? 'USER' + (s - 0x100) : num(s)) : s;

const ext_of = n => { const i = n.lastIndexOf('.'); return i > 0 ? n.slice(i + 1) : '' };
const SORTS = {
  name: (a, b) => (a.sortkey ?? a.name).localeCompare(b.sortkey ?? b.name, 'en', { numeric: true }),
  ext:  (a, b) => ext_of(a.name).localeCompare(ext_of(b.name)) || a.name.localeCompare(b.name),
  size: (a, b) => (b.size || 0) - (a.size || 0) || a.name.localeCompare(b.name),
  none: null,
};

const P = [new Panel(0), new Panel(1)];
let act = 0;
const ap = () => P[act], op = () => P[1 - act];
let single = false;                     /* 40 колонок: видна одна панель */
let cmdline = '';
let esc_at = 0;                         /* Esc, за которым ждём цифру: Esc 5 = F5 */
let touched_said = false;

/* ---------------------------------------------------------------- диски */
const zipbox = new Map();               /* путь в архиве -> байты */
const zipdirs = new Set();              /* пустые папки архива, заведённые F7 */
const pcfiles = [];                     /* { id, name, file } */
let pc_seq = 0;
let rev5 = null;                        /* /api/rev5, если плата rev5 */
let board = null;                       /* /api/board */
let upd = null;                         /* /api/update */
let soft = [];                          /* /api/soft: программы в прошивке */
let no_hdd = '';                        /* винта-папки нет: почему (hdd_why) */
let scanning = '';

const drv = d => ({ HDD: HDD, ZIP: ZIP, PC: PC, SD: SD })[d];

/* Область пользователя в пути — число 0x100 + номер: дискеты и области в
 * одном массиве пути, и числа не должны путаться. */
const AREA = 0x100;
const area_of = path => path.length > 1 ? path[1] - AREA : 0;

const HDD = {
  name: () => t('ComboLite HD'),
  list(path, panel) {
    if (no_hdd) return [{ key: '!', name: t('<no hard disk>'), special: 'nohdd', note: hdd_why_short() }];
    if (!disk.geom) return [{ key: '!', name: t('<reading…>'), special: 'wait' }];
    if (!path.length) {
      const out = [];
      const here = panel && panel.item() && panel.item().n;
      for (let n = 1; n <= disk.geom.floppies; n++) {
        const raw = disk.dirRaw.get(n), lab = disk.labels.get(n) || '';
        const files = disk.dirs.get(n);
        if (opt.hide && files && !files.length && !lab && raw && n !== here) continue;
        const ds = raw ? dir_stats(raw) : null;
        const file = fname(n);
        out.push({ key: 'f:' + n, n, kind: 'floppy', dir: true, name: num(n), sortkey: String(n).padStart(6, '0'),
                   size: ds ? ds.used_blocks * 2048 : undefined, info: lab || file, file,
                   note: disk.bad.has(n) ? '! ' + disk.bad.get(n) : '',
                   files: files ? files.length : undefined, free: ds ? ds.free_blocks * 2048 : undefined });
      }
      return out;
    }
    const n = path[0], u = area_of(path);
    const cat = disk.dirs.get(n);
    if (!cat) throw new Error(disk.bad.get(n) || t('directory not read yet'));
    const out = [{ key: '..', name: '..', up: true, dir: true }];
    if (path.length === 1) {
      const areas = new Set(cat.filter(f => f.user).map(f => f.user));
      for (const a of (virt_areas.get(n) || [])) areas.add(a);
      for (const a of areas)
        out.push({ key: 'a:' + a, kind: 'area', dir: true, name: 'USER' + a, user: a, n,
                   sortkey: 'USER' + String(a).padStart(2, '0'),
                   size: cat.filter(f => f.user === a).reduce((s, f) => s + f.size, 0),
                   info: plural(cat.filter(f => f.user === a).length, 'file', 'files') });
    }
    for (const f of cat.filter(f => f.user === u))
      out.push({ key: 'u:' + f.raw, kind: 'file', name: f.name, size: f.size, f, n, user: u,
                 info: [f.ro && 'R/O', f.sys && 'SYS'].filter(Boolean).join(' ') });
    return out;
  },
};
const virt_areas = new Map();           /* дискета -> области, заведённые F7 */

/* Содержимое архива как дерево по «/» в именах. */
const ZIP = {
  name: () => t('Archive in this browser tab'),
  list(path) {
    const pre = path.length ? path.join('/') + '/' : '';
    const out = path.length ? [{ key: '..', name: '..', up: true, dir: true }]
                            : [{ key: '*save', name: t('<save>'), special: 'zipsave', note: t('download .zip') }];
    const dirs = new Map();
    for (const [p, data] of zipbox) {
      if (!p.startsWith(pre)) continue;
      const rest = p.slice(pre.length);
      const i = rest.indexOf('/');
      if (i >= 0) {
        const d = rest.slice(0, i);
        dirs.set(d, (dirs.get(d) || 0) + data.length);
      } else out.push({ key: 'z:' + p, kind: 'zfile', name: rest, size: data.length, path: p });
    }
    for (const d of zipdirs) {
      if (!d.startsWith(pre)) continue;
      const rest = d.slice(pre.length);
      if (rest && !rest.includes('/') && !dirs.has(rest)) dirs.set(rest, 0);
    }
    for (const [d, size] of dirs)
      out.push({ key: 'zd:' + pre + d, kind: 'zdir', dir: true, name: d, size, path: pre + d });
    return out;
  },
};

const PC = {
  name: () => t('Files from this computer'),
  list() {
    return [{ key: '*pick', name: t('<choose>'), special: 'pick', note: t('from computer') },
            ...pcfiles.map(f => ({ key: 'p:' + f.id, kind: 'pcfile', name: f.name, size: f.file.size, pc: f }))];
  },
};

/* SD-карта rev5. По WebDAV — настоящий обзор; без него — только имена
 * образов из /api/rev5. */
const sd_cache = new Map();             /* путь -> [{name, dir, size}] */
const sd_loading = new Set();
const SD = {
  name: () => rev5 && rev5.label ? rev5.label : t('SD card of the board'),
  list(path) {
    if (!rev5) return [{ key: '!', name: t('<no card>'), special: 'none', note: t('needs rev5') }];
    const out = path.length ? [{ key: '..', name: '..', up: true, dir: true }] : [];
    const key = path.join('/');
    if (dav_ok() && sd_cache.has(key)) {
      for (const e of sd_cache.get(key))
        out.push({ key: 's:' + e.name, kind: e.dir ? 'sddir' : 'sdfile', dir: e.dir, name: e.name,
                   size: e.size, path: (key ? key + '/' : '') + e.name, info: sd_info(path, e.name) });
      return out;
    }
    if (dav_ok()) {
      if (!sd_loading.has(key)) { sd_loading.add(key); sd_load(path).finally(() => sd_loading.delete(key)) }
      return [...out, { key: '!', name: t('<reading…>'), special: 'wait' }];
    }
    if (!path.length) {
      out.push({ key: '*dav', name: t('<WebDAV>'), special: 'dav', note: t('sign in') });
      out.push({ key: 's:fdd', kind: 'sddir', dir: true, name: 'fdd', path: 'fdd' });
      for (const n of rev5.edd) out.push({ key: 's:' + n, kind: 'sdfile', name: n, path: n, info: sd_info(path, n) });
    } else if (path[0] === 'fdd' && path.length === 1)
      for (const n of rev5.fdd) out.push({ key: 's:' + n, kind: 'sdfile', name: n, path: 'fdd/' + n, info: sd_info(path, n) });
    return out;
  },
};

function sd_info(path, name) {
  if (!rev5) return '';
  const tags = [];
  if (!path.length) {
    if (name === rev5.kd1) tags.push(t('QD 10h'));
    if (name === rev5.kd2) tags.push(t('QD 11h'));
  } else if (path[0] === 'fdd' && path.length === 1) {
    if (name === rev5.sys) tags.push(t('system'));
    if (rev5.vfd_letter && name === rev5.vfd) tags.push(rev5.vfd_letter === 1 ? 'A:' : 'B:');
  }
  return tags.join(' ');
}

/* --------------------------------------------------------------- WebDAV
 * Своя пара имя-пароль, отдельная от секрета платы: держится в
 * sessionStorage вкладки, как ключ сессии. */
const dav_auth = () => { try { return sessionStorage.getItem('nc.dav') || '' } catch { return '' } };
const dav_ok = () => !!(rev5 && rev5.dav_on && rev5.dav_ready && dav_auth());

async function dav(method, path, body, extra) {
  const r = await fetch('/dav/' + path.split('/').map(encodeURIComponent).join('/'),
                        { method, body, headers: { Authorization: 'Basic ' + dav_auth(), ...(extra || {}) } });
  if (r.status === 401) {
    try { sessionStorage.removeItem('nc.dav') } catch {}
    throw new Error(t('WebDAV refused the name or password'));
  }
  if (!r.ok && r.status !== 207) throw new core.ApiError(r.status, r.statusText);
  return r;
}

async function sd_load(path) {
  const key = path.join('/');
  try {
    const r = await dav('PROPFIND', key + (key ? '/' : ''), null, { Depth: '1' });
    const doc = new DOMParser().parseFromString(await r.text(), 'application/xml');
    const out = [];
    const me = '/dav/' + (key ? key + '/' : '');
    for (const resp of doc.getElementsByTagNameNS('DAV:', 'response')) {
      const href = decodeURIComponent(resp.getElementsByTagNameNS('DAV:', 'href')[0].textContent);
      if (href.replace(/\/$/, '') === me.replace(/\/$/, '')) continue;
      const name = href.replace(/\/$/, '').split('/').pop();
      const dir = resp.getElementsByTagNameNS('DAV:', 'collection').length > 0;
      const len = resp.getElementsByTagNameNS('DAV:', 'getcontentlength')[0];
      if (name.startsWith('.')) continue;
      out.push({ name, dir, size: len ? +len.textContent : undefined });
    }
    sd_cache.set(key, out);
  } catch (e) {
    sd_cache.set(key, []);
    error(why(e));
  }
  for (const p of P) if (p.drive === 'SD') p.refresh();
  draw();
}

async function sd_reread() {
  sd_cache.clear();
  try { rev5 = await core.json('/api/rev5') } catch { /* не rev5 */ }
  for (const p of P) if (p.drive === 'SD') p.refresh();
  draw();
}

async function dav_login() {
  const r = await dialog({ title: t('WebDAV'), w: 50, vals: { u: (rev5 && rev5.dav_user) || '', p: '' }, focus: 'p',
    items: [{ t: 'text', text: t('Name and password of WebDAV on the board (Options → SD card → WebDAV). Kept in this tab only.') },
            { t: 'input', key: 'u', label: t('User:    '), width: 30 },
            { t: 'input', key: 'p', label: t('Password:'), width: 30, password: true },
            { t: 'buttons', buttons: [{ label: t('~O~K'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'ok') return false;
  const raw = r.vals.u + ':' + r.vals.p;
  try { sessionStorage.setItem('nc.dav', btoa(String.fromCharCode(...core.utf8(raw)))) } catch {}
  sd_cache.clear();
  return true;
}

/* ------------------------------------------------------------- рисовать */
/* Подписи F-клавиш — отдельным списком, а не через t(): «Delete» здесь
 * «Удал-е», а в заголовке диалога — «Удаление». */
const KEYS = () => opt.lang === 'ru'
  ? ['Помощь', 'ПЭВМ', 'Чтение', 'Атриб', 'Копия', 'НовИмя', 'НовКат', 'Удал-е', 'Меню', 'Выход']
  : ['Help', 'Vector', 'View', 'Attr', 'Copy', 'RenMov', 'Mkdir', 'Delete', 'PullDn', 'Quit'];

const MENUS = () => [
  { title: t('~L~eft'), panel: 0 },
  { title: t('~F~iles'), items: [
    [t('~H~elp'), 'F1', help], [t('Co~m~puter menu'), 'F2', machine_menu],
    [t('~V~iew'), 'F3', view], [t('~A~ttributes'), 'F4', attrs],
    [t('~C~opy'), 'F5', () => copy(false)], [t('~R~ename or move'), 'F6', () => copy(true)],
    [t('Ma~k~e directory'), 'F7', mkdir], [t('~D~elete'), 'F8', del], null,
    [t('~S~elect group'), 'Gray +', () => select_mask(true)], [t('~U~nselect group'), 'Gray -', () => select_mask(false)],
    [t('~I~nvert selection'), 'Gray *', invert], null, [t('~Q~uit'), 'F10', quit]] },
  { title: t('~D~isk'), items: [
    [t('~L~abel or swap disk'), 'F6', () => floppy_rename()], [t('~E~rase disk'), 'F8', () => del()],
    [t('~N~ew disk'), 'F7', () => fold_new(), () => !!fold()],
    [t('Ren~u~mber disks'), '', () => fold_renumber(), () => !!fold()],
    [t('~C~heck disk'), '', check_disk], [t('~D~isk to image'), '', () => copy(false)], null,
    [t('~B~oard programs to disk'), '', board_soft, () => soft.length > 0],
    [t('~R~eread all'), 'Ctrl-R', reread]] },
  { title: t('~C~ommands'), items: [
    [t('~F~ind file'), 'Alt-F7', find_file], [t('~S~wap panels'), 'Ctrl-U', swap_panels],
    [t('~V~ector screen'), 'Ctrl-O', screen, () => board && board.features && board.features.video], null,
    [t('Co~m~puter…'), 'F2', machine_menu, () => board && board.present],
    [t('Fl~o~ppy drive…'), '', floppy_job, () => !!rev5], null,
    [t('Save ~a~rchive .zip'), '', zip_save], [t('~W~indows'), '', go_windows]] },
  { title: t('~O~ptions'), items: [
    [t('~C~onfiguration…'), '', config], null,
    [t('Lo~a~der…'), '', loader_dialog, () => board && board.present && !!(board.features.loader || board.features.kbd_reset)],
    [t('~D~evices…'), '', devices_menu, () => board && board.present],
    [t('~N~etwork…'), '', net_dialog],
    [t('S~o~und…'), '', sound_dialog, () => board && board.present && !!(board.features.ay || board.features.pcm || board.mix)],
    [t('D~r~ive…'), '', drive_dialog],
    [t('~U~pdate…'), '', update_dialog, () => upd && upd.available], null,
    [t('~L~anguage: %1', LANGS[opt.lang === 'ru' ? 'en' : 'ru']), '', () => { set_opt('lang', opt.lang === 'ru' ? 'en' : 'ru') }]] },
  { title: t('~R~ight'), panel: 1 },
];

const panel_menu = i => [
  [t('~B~rief'), '', () => { P[i].mode = 'brief'; P[i].save() }],
  [t('~F~ull'), '', () => { P[i].mode = 'full'; P[i].save() }],
  [t('~I~nfo'), 'Ctrl-L', () => { P[i].mode = P[i].mode === 'info' ? 'full' : 'info'; P[i].save() }],
  null,
  [t('~N~ame'), 'Ctrl-F3', () => resort(P[i], 'name')], [t('~E~xtension'), 'Ctrl-F4', () => resort(P[i], 'ext')],
  [t('~S~ize'), 'Ctrl-F6', () => resort(P[i], 'size')], [t('~U~nsorted'), 'Ctrl-F7', () => resort(P[i], 'none')], null,
  [t('~R~e-read'), 'Ctrl-R', () => reread_panel(P[i])], [t('~D~rive…'), i ? 'Alt-F2' : 'Alt-F1', () => choose_drive(i)],
];

function resort(p, s) { p.sort = s; p.save(); p.refresh() }

function draw() {
  const T = th();
  scr.cursor = null;
  scr.fill(0, 0, scr.cols, scr.rows, ' ', T.back);
  const ph = scr.rows - 1 - (opt.keybar ? 1 : 0);
  if (single) {
    if (P[act].on) draw_panel(P[act], 0, 0, scr.cols, ph);
  } else {
    const w = scr.cols >> 1;
    if (P[0].on) draw_panel(P[0], 0, 0, w, ph);
    if (P[1].on) draw_panel(P[1], w, 0, scr.cols - w, ph);
  }
  /* Командная строка. */
  const prompt = ap().title().replace(/\\$/, '') + '>';
  scr.put(0, ph, pad(prompt + cmdline, scr.cols), T.cmd);
  if (!stack.length && !menu) scr.cursor = { x: Math.min(scr.cols - 1, prompt.length + cmdline.length), y: ph };
  if (opt.keybar) draw_keys(scr.rows - 1);
  if (opt.clock && !menu) {
    const d = new Date();
    const s = String(d.getHours()).padStart(2, ' ') + ':' + String(d.getMinutes()).padStart(2, '0');
    scr.put(scr.cols - s.length, 0, s, T.clock);
  }
  if (disk.info && disk.info.vector_touched)
    scr.put(1, 0, ' ' + t('Vector touched the disk: Ctrl-R') + ' ', th().mark);
  else if (fold_changed)
    scr.put(1, 0, ' ' + t('Disk set changed: restart the Vector') + ' ', th().mark);
  else if (core.fold_stale())
    scr.put(1, 0, ' ' + t('Folder /fdd changed: Ctrl-R') + ' ', th().mark);
  if (menu) draw_menu();
  for (const w of stack) w.draw(scr);
  scr.flush();
  login_place();
}

function draw_keys(y) {
  const T = th();
  const ks = KEYS();
  const n = scr.cols === 40 ? 10 : 10;
  const cw = Math.floor(scr.cols / n);
  scr.fill(0, y, scr.cols, 1, ' ', T.key_t);
  for (let i = 0; i < n; i++) {
    const x = i * cw;
    const lab = String(i + 1);
    scr.put(x, y, lab, T.key_n);
    scr.put(x + lab.length, y, pad(ks[i], cw - lab.length), T.key_t);
  }
}

function draw_panel(p, x, y, w, h) {
  const T = th();
  const on = p === ap();
  scr.fill(x, y, w, h, ' ', T.file);
  scr.box(x, y, w, h, T.frame, 'd');
  const title = ' ' + p.title() + ' ';
  p.tgeo = { x: x + Math.max(1, (w - title.length) >> 1), y, w: Math.min(title.length, w - 2) };
  scr.put(p.tgeo.x, y, title.slice(0, w - 2), on ? T.title_on : T.title);
  if (p.mode === 'info') return draw_info(p, x, y, w, h);
  const iw = w - 2;
  const rows = h - 5;
  const brief = p.mode === 'brief';
  const ncol = brief ? 3 : 1;
  const colw = brief ? Math.floor((iw - 2) / 3) : iw;
  /* Колонки полного вида: имя 12, размер 9, остальное — метка и признаки. */
  const nw = Math.min(12, iw - 12), sw = 9, rw = Math.max(0, iw - nw - sw - 2);
  if (brief) {
    for (let c = 0; c < 3; c++) {
      const cx = x + 1 + c * (colw + 1);
      scr.put(cx, y + 1, center(t('Name'), colw), T.head);
      if (c < 2) for (let r = 1; r < h - 3; r++) scr.put(cx + colw, y + r, '│', T.frame);
    }
  } else {
    scr.put(x + 1, y + 1, center(t('Name'), nw), T.head);
    scr.put(x + 2 + nw, y + 1, center(t('Size'), sw), T.head);
    scr.put(x + 3 + nw + sw, y + 1, center(p.drive === 'HDD' && !p.path.length ? t('Label') : t('Info'), rw), T.head);
    for (let r = 1; r < h - 3; r++) { scr.put(x + 1 + nw, y + r, '│', T.frame); scr.put(x + 2 + nw + sw, y + r, '│', T.frame) }
  }
  const per = rows * ncol;
  if (p.cur < p.top) p.top = brief ? p.cur - p.cur % rows : p.cur;
  if (p.cur >= p.top + per) p.top = brief ? p.cur - p.cur % rows - rows * (ncol - 1) : p.cur - per + 1;
  if (p.top < 0) p.top = 0;
  p.geo = { x, y, w, h, rows, ncol, colw, brief };
  for (let k = 0; k < per; k++) {
    const i = p.top + k;
    const it = p.items[i];
    if (!it) break;
    const col = Math.floor(k / rows), row = k % rows;
    const cx = x + 1 + col * (colw + 1), cy = y + 2 + row;
    const marked = p.sel.has(it.key);
    const isc = on && i === p.cur && !menu;
    let a = it.bad ? T.bad : it.dir || it.up ? T.dir : T.file;
    if (marked) a = T.mark;
    if (isc) a = marked ? T.cur_mark : T.cur;
    const nm = name_cell(it, brief ? colw : nw);
    if (brief) scr.put(cx, cy, pad(nm, colw), a);
    else {
      scr.put(x + 1, cy, pad(nm, nw), a);
      scr.put(x + 2 + nw, cy, rpad(size_cell(it), sw), a);
      scr.put(x + 3 + nw + sw, cy, pad(it.note || it.info || '', rw), a);
      if (isc) { scr.put(x + 1 + nw, cy, '│', a); scr.put(x + 2 + nw + sw, cy, '│', a) }
    }
  }
  /* Нижняя строка: что под курсором или сколько выделено. */
  scr.put(x, y + h - 3, '╟' + '─'.repeat(w - 2) + '╢', T.frame);
  let st = '';
  if (p.sel.size) {
    const tot = p.items.filter(x => p.sel.has(x.key)).reduce((s, x) => s + (x.size || 0), 0);
    st = t('%1 bytes in %2', grp(tot), plural(p.sel.size, 'selected file', 'selected files'));
    scr.put(x + 1, y + h - 2, center(st, iw), T.mark);
  } else {
    const it = p.item();
    if (it) {
      st = it.kind === 'floppy'
        ? `${num(it.n)}  ${disk.labels.get(it.n) || ''}` + (it.files !== undefined ? '  ' + plural(it.files, 'file', 'files') : '') +
          (it.file ? '  ' + it.file : '')
        : `${it.name}  ${it.size !== undefined ? grp(it.size) : ''}  ${it.note || it.info || ''}`;
      scr.put(x + 1, y + h - 2, pad(st, iw), T.status);
    }
  }
  /* Свободное место дискеты — на нижней рамке. */
  if (p.drive === 'HDD' && p.path.length) {
    const raw = disk.dirRaw.get(p.path[0]);
    if (raw) {
      const ds = dir_stats(raw);
      const s = ' ' + t('%1 free', kb(ds.free_blocks * 2048)) + ' ';
      scr.put(x + ((w - s.length) >> 1), y + h - 1, s, T.frame);
    }
  } else if (p.drive === 'HDD' && scanning) {
    const s = ' ' + scanning + ' ';
    scr.put(x + ((w - s.length) >> 1), y + h - 1, s, T.frame);
  }
}

function name_cell(it, w) {
  if (it.up || it.special) return it.name;
  if (it.kind === 'floppy' && w <= 12) return it.name;
  const n = it.name;
  if (it.kind === 'file' && n.length <= 12) {
    const [a, b] = n.includes('.') ? [n.slice(0, n.lastIndexOf('.')), ext_of(n)] : [n, ''];
    if (a.length <= 8 && b.length <= 3) return pad(a, 9) + b;
  }
  return n.length > w ? n.slice(0, w - 1) + '»' : n;
}

function size_cell(it) {
  if (it.up) return t('►UP--DIR◄');
  if (it.special) return '';
  if (it.kind === 'floppy') return it.size === undefined ? '?' : kb(it.size);
  if (it.dir) return it.size ? kb(it.size) : t('►SUB-DIR◄');
  if (it.size === undefined) return '';
  return it.size >= 1e7 ? kb(it.size) : String(it.size);
}

function draw_info(p, x, y, w, h) {
  const T = th();
  const rows = [];
  const o = P[1 - p.i];
  const i = disk.info || {};
  rows.push([t('ComboLite'), i.version || '']);
  rows.push([t('Drive'), t(i.drive || '?')]);
  rows.push([t('Source'), i.model || '—']);
  if (i.sectors) rows.push([t('Capacity'), t('%1 MB', (i.sectors * (i.sector_size || 512) / 1048576).toFixed(1))]);
  if (disk.geom) rows.push([t('Disks'), String(disk.geom.floppies)]);
  if (i.rssi) rows.push([t('Wi-Fi'), t('%1 dBm', i.rssi)]);
  rows.push(['', '']);
  if (o.drive === 'HDD' && o.path.length) {
    const n = o.path[0], raw = disk.dirRaw.get(n);
    rows.push([t('Disk'), num(n)]);
    rows.push([t('Label'), disk.labels.get(n) || '']);
    if (fname(n)) rows.push([t('File'), fname(n)]);
    if (raw) {
      const ds = dir_stats(raw);
      const lay = new Layout(raw);
      const bad = lay.bad_slots();
      rows.push([t('Files'), String((disk.dirs.get(n) || []).length)]);
      rows.push([t('Used'), kb(ds.used_blocks * 2048)]);
      rows.push([t('Free'), kb(ds.free_blocks * 2048)]);
      rows.push([t('Free entries'), String(ds.free_slots)]);
      if (bad.safe.length + bad.risky.length) rows.push([t('Damaged'), String(bad.safe.length + bad.risky.length)]);
    }
  } else if (o.drive === 'ZIP') {
    rows.push([t('Archive'), plural(zipbox.size, 'file', 'files')]);
    rows.push([t('Size'), kb([...zipbox.values()].reduce((s, d) => s + d.length, 0))]);
  }
  rows.forEach(([k, v], r) => {
    if (r >= h - 2) return;
    scr.put(x + 2, y + 1 + r, pad(k, 18), T.file);
    scr.put(x + 20, y + 1 + r, pad(v, w - 22), T.head);
  });
}

/* ------------------------------------------------------------------ меню */
function draw_menu() {
  const T = th();
  const ms = MENUS();
  scr.fill(0, 0, scr.cols, 1, ' ', T.menu);
  let x = 2;
  menu.xs = [];
  ms.forEach((m, i) => {
    const h = hot(m.title);
    const s = ' ' + h.text + ' ';
    const sel = i === menu.i;
    scr.put(x, 0, s, sel ? T.menu_sel : T.menu);
    if (h.at >= 0) scr.put(x + 1 + h.at, 0, h.text[h.at], sel ? T.menu_hot_sel : T.menu_hot);
    menu.xs.push([x, s.length]);
    x += s.length + (scr.cols === 40 ? 0 : 2);
  });
  if (!menu.open) return;
  const items = menu_items(menu.i);
  const w = Math.max(...items.map(it => it ? hot(it[0]).text.length + it[1].length + 6 : 0));
  const bx = Math.min(menu.xs[menu.i][0], scr.cols - w - 2);
  const h = items.length + 2;
  scr.fill(bx, 1, w, h, ' ', T.menu);
  scr.box(bx, 1, w, h, T.menu, 'd');
  scr.shadow(bx, 1, w, h);
  menu.box = { x: bx, y: 2, w };
  items.forEach((it, r) => {
    const yy = 2 + r;
    if (!it) { scr.put(bx, yy, '╟' + '─'.repeat(w - 2) + '╢', T.menu); return }
    const enabled = !it[3] || it[3]();
    const sel = r === menu.j;
    const h_ = hot(it[0]);
    const a = !enabled ? T.menu_off : sel ? T.menu_sel : T.menu;
    scr.put(bx + 1, yy, pad(' ' + h_.text, w - 2 - it[1].length - 1) + it[1] + ' ', a);
    if (enabled && h_.at >= 0) scr.put(bx + 2 + h_.at, yy, h_.text[h_.at], sel ? T.menu_hot_sel : T.menu_hot);
  });
}

function menu_items(i) {
  const m = MENUS()[i];
  return m.panel !== undefined ? panel_menu(m.panel) : m.items;
}

function menu_key(k) {
  const ms = MENUS();
  const items = menu.open ? menu_items(menu.i) : [];
  const usable = it => it && (!it[3] || it[3]());
  const move = d => {
    for (let n = 0; n < items.length; n++) {
      menu.j = (menu.j + d + items.length) % items.length;
      if (usable(items[menu.j])) return;
    }
  };
  const run = it => {
    if (!it || (it[3] && !it[3]())) return;
    menu = null;
    Promise.resolve(it[2]()).catch(e => error(why(e))).finally(() => { refresh_all(); draw() });
  };
  if (k === 'Esc' || k === 'F10' || k === 'F9') { menu = null; return }
  if (k === 'Left') { menu.i = (menu.i + ms.length - 1) % ms.length; menu.j = 0; return }
  if (k === 'Right') { menu.i = (menu.i + 1) % ms.length; menu.j = 0; return }
  if (!menu.open) {
    if (k === 'Enter' || k === 'Down') { menu.open = true; menu.j = 0 }
    else if (k.length === 1) {
      const j = ms.findIndex(m => hot_eq(hot(m.title).ch, k));
      if (j >= 0) { menu.i = j; menu.open = true; menu.j = 0 }
    }
    return;
  }
  if (k === 'Up') move(-1);
  else if (k === 'Down') move(1);
  else if (k === 'Home') { menu.j = items.length - 1; move(1) }
  else if (k === 'End') { menu.j = 0; move(-1) }
  else if (k === 'Enter') run(items[menu.j]);
  else if (k.length === 1) run(items.find(it => it && hot_eq(hot(it[0]).ch, k)));
}

function open_menu() {
  menu = { i: act === 0 ? 0 : 5, j: 0, open: false };
  draw();
}

/* -------------------------------------------------------------- клавиши */
function panel_key(k) {
  const p = ap();
  const n = p.items.length;
  const g = p.geo || { rows: 10, ncol: 1 };
  const go = j => { p.cur = Math.max(0, Math.min(n - 1, j)) };
  switch (k) {
    case 'Up': go(p.cur - 1); return true;
    case 'Down': go(p.cur + 1); return true;
    case 'PgUp': go(p.cur - g.rows * g.ncol + (g.ncol > 1 ? 0 : 1)); return true;
    case 'PgDn': go(p.cur + g.rows * g.ncol - (g.ncol > 1 ? 0 : 1)); return true;
    case 'Home': if (cmdline) return false; go(0); return true;
    case 'End': if (cmdline) return false; go(n - 1); return true;
    case 'Left': if (cmdline || !g.brief) return false; go(p.cur - g.rows); return true;
    case 'Right': if (cmdline || !g.brief) return false; go(p.cur + g.rows); return true;
    /* На маке нет ни Ins, ни серых клавиш: отметка ещё пробелом и Ctrl-T (как в
       mc), маски — обычными + - *, пока командная строка пуста. */
    case ' ': case 'C-t': if (cmdline) return false;
    // fallthrough
    case 'Ins': {
      const it = p.item();
      if (it && !it.up && !it.special) p.sel.has(it.key) ? p.sel.delete(it.key) : p.sel.add(it.key);
      go(p.cur + 1); return true;
    }
    case 'Tab': if (!op().on && !single) return true; act = 1 - act; return true;
    case 'Enter': if (cmdline) { run_cmd(); return true } enter(); return true;
    case 'C-Enter': { const it = p.item(); if (it && !it.special) cmdline += (cmdline && !cmdline.endsWith(' ') ? ' ' : '') + it.name + ' '; return true }
    case 'BS': if (cmdline) { cmdline = cmdline.slice(0, -1); return true } up_dir(); return true;
    case 'Esc':
      if (cmdline) { cmdline = ''; return true }
      esc_at = Date.now(); return true;
    case '+': case '-': case '*': if (cmdline) return false;
      k === '+' ? select_mask(true) : k === '-' ? select_mask(false) : invert(); return true;
    case 'Gray+': select_mask(true); return true;
    case 'Gray-': select_mask(false); return true;
    case 'Gray*': invert(); return true;
  }
  return false;
}

const FKEYS = {
  F1: help, F2: () => machine_menu(), F3: () => view(), F4: () => attrs(), F5: () => copy(false), F6: () => copy(true),
  F7: () => mkdir(), F8: () => del(), F9: open_menu, F10: quit,
  'A-F1': () => choose_drive(0), 'A-F2': () => choose_drive(1), 'A-F7': () => find_file(),
  /* Alt-F1 на маке — это Fn+Option+F1, а Option+цифра уже F-клавиша: выбор
     диска ещё и по Ctrl-1, Ctrl-2 и щелчком по заголовку панели. */
  'C-1': () => choose_drive(0), 'C-2': () => choose_drive(1),
  'C-F3': () => resort(ap(), 'name'), 'C-F4': () => resort(ap(), 'ext'),
  'C-F6': () => resort(ap(), 'size'), 'C-F7': () => resort(ap(), 'none'),
  'C-r': () => reread_panel(ap()), 'C-l': () => { const o = op(); o.mode = o.mode === 'info' ? 'full' : 'info'; o.save() },
  'C-u': () => swap_panels(), 'C-o': () => screen(),
  'S-F4': () => attrs(),
};

function on_key(k, ev) {
  if (!k) return false;
  if (stack.length) { stack[stack.length - 1].key(k); draw(); return true }
  if (menu) { menu_key(k); draw(); return true }
  if (esc_at && Date.now() - esc_at < 1500 && /^\d$/.test(k)) {
    esc_at = 0;
    k = 'F' + (k === '0' ? 10 : k);
  }
  if (FKEYS[k]) {
    Promise.resolve(FKEYS[k]()).catch(e => error(why(e))).finally(() => { refresh_all(); draw() });
    return true;
  }
  if (panel_key(k)) { draw(); return true }
  if (k.length === 1) { cmdline += k; draw(); return true }
  return false;
}

/* --------------------------------------------------------------- мышь */
let last_click = { t: 0, x: -1, y: -1 };
function cell(ev) {
  const r = host.getBoundingClientRect();
  return { x: Math.floor((ev.clientX - r.left) / (8 * K)), y: Math.floor((ev.clientY - r.top) / (16 * K)) };
}

function on_mouse(ev, kind) {
  const { x, y } = cell(ev);
  if (stack.length) { const w = stack[stack.length - 1]; if (w.mouse) w.mouse(x, y, kind); draw(); return }
  if (kind === 'down') {
    const now = Date.now();
    const dbl = now - last_click.t < 400 && last_click.x === x && last_click.y === y;
    last_click = { t: now, x, y };
    if (menu) return menu_mouse(x, y);
    if (opt.keybar && y === scr.rows - 1) {
      const i = Math.floor(x / Math.floor(scr.cols / 10));
      on_key('F' + (i + 1));
      return;
    }
    const on_title = P.find(p => p.tgeo && p.on && (!single || p === ap()) && y === p.tgeo.y && x >= p.tgeo.x && x < p.tgeo.x + p.tgeo.w);
    if (on_title) { act = on_title.i; draw(); return choose_drive(on_title.i).finally(draw) }
    if (y === 0 && !single && x > 1) { open_menu(); return menu_mouse(x, y) }
    for (const p of P) {
      const g = p.geo;
      if (!g || !p.on || (single && p !== ap())) continue;
      if (x < g.x || x >= g.x + g.w || y < g.y || y >= g.y + g.h) continue;
      act = p.i;
      const row = y - g.y - 2;
      if (row >= 0 && row < g.rows) {
        const col = g.brief ? Math.min(g.ncol - 1, Math.floor((x - g.x - 1) / (g.colw + 1))) : 0;
        const i = p.top + col * g.rows + row;
        if (i < p.items.length) {
          p.cur = i;
          if (ev.button === 2) { const it = p.item(); if (!it.up && !it.special) p.sel.has(it.key) ? p.sel.delete(it.key) : p.sel.add(it.key) }
          else if (dbl) { draw(); enter(); return }
        }
      }
      draw();
      return;
    }
  }
  if (kind === 'wheel') {
    const p = ap();
    p.cur = Math.max(0, Math.min(p.items.length - 1, p.cur + (ev.deltaY > 0 ? 3 : -3)));
    draw();
  }
}

function menu_mouse(x, y) {
  if (y === 0) {
    const i = menu.xs ? menu.xs.findIndex(([mx, w]) => x >= mx && x < mx + w) : -1;
    if (i >= 0) { menu.i = i; menu.open = true; menu.j = 0 } else menu = null;
    draw(); return;
  }
  if (menu.open && menu.box && x >= menu.box.x && x < menu.box.x + menu.box.w) {
    const j = y - menu.box.y;
    const items = menu_items(menu.i);
    if (j >= 0 && j < items.length && items[j]) { menu.j = j; draw(); menu_key('Enter'); draw(); return }
  }
  menu = null; draw();
}

/* ----------------------------------------------------------- переходы */
function enter() {
  const p = ap(), it = p.item();
  if (!it) return;
  if (it.up) return up_dir();
  if (it.special) return special(it);
  if (it.dir) {
    if (p.drive === 'HDD' && it.kind === 'floppy') {
      if (disk.bad.has(it.n)) return error(disk.bad.get(it.n));
      return open_floppy(p, it.n);
    }
    if (p.drive === 'HDD' && it.kind === 'area') p.path = [p.path[0], AREA + it.user];
    else p.path = [...p.path, it.name];
    p.cur = 0; p.top = 0; p.sel.clear(); p.refresh();
    return;
  }
  if (p.drive === 'SD') return sd_action(it);
  return view();
}

async function open_floppy(p, n) {
  if (!disk.dirs.has(n)) {
    try { await core.read_dir(n) } catch (e) { return error(why(e)) }
  }
  p.path = [n]; p.cur = 0; p.top = 0; p.sel.clear(); p.refresh(); draw();
}

function up_dir() {
  const p = ap();
  if (!p.path.length) return;
  const was = p.path[p.path.length - 1];
  p.path = p.path.slice(0, -1);
  p.sel.clear();
  p.refresh(p.drive === 'HDD' ? (p.path.length ? 'a:' + (was - AREA) : 'f:' + was)
           : p.drive === 'ZIP' ? 'zd:' + [...p.path, was].join('/') : 's:' + was);
}

async function special(it) {
  if (it.special === 'pick') return pick_files();
  if (it.special === 'zipsave') return zip_save();
  if (it.special === 'nohdd') return error(hdd_why());
  if (it.special === 'dav') {
    if (!rev5.dav_on || !rev5.dav_ready) return error(t('WebDAV is off on the board: Options → WebDAV'));
    if (await dav_login()) { ap().refresh(); draw() }
  }
}

async function choose_drive(i) {
  const opts = DRIVES.filter(d => d !== 'SD' || rev5).map(d => [d, `${d}:  ${drv(d).name()}`]);
  const g = P[i].geo;
  const d = await pick(t('Drive'), opts, P[i].drive, g ? { x: g.x + 2, y: 3 } : undefined);
  if (!d) return;
  P[i].drive = d; P[i].path = []; P[i].cur = 0; P[i].top = 0; P[i].sel.clear();
  P[i].save(); P[i].refresh();
  act = i;
  if (d === 'SD') sd_reread();
}

function swap_panels() {
  const a = P[0], b = P[1];
  for (const k of ['drive', 'path', 'cur', 'top', 'sel', 'mode', 'sort']) [a[k], b[k]] = [b[k], a[k]];
  a.refresh(); b.refresh(); a.save(); b.save();
}

function refresh_all() { for (const p of P) p.refresh() }

/* ---------------------------------------------------------- выбор масок */
function mask_rx(m) {
  return new RegExp('^' + m.replace(/[.+^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '.*').replace(/\?/g, '.') + '$', 'i');
}
/* Маска «*.*» в духе DOS: и имя без расширения под неё подходит. */
const mask_ok = (m, name) => mask_rx(m).test(name) || (m.endsWith('.*') && mask_rx(m.slice(0, -2)).test(name));

async function select_mask(on) {
  const r = await dialog({ title: on ? t('Select') : t('Unselect'), w: 36, vals: { m: '*.*' },
    items: [{ t: 'input', key: 'm', width: 30 },
            { t: 'buttons', buttons: [{ label: t('~O~K'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'ok') return;
  const p = ap();
  for (const it of p.items) {
    if (it.up || it.special) continue;
    if (mask_ok(r.vals.m, it.name) || (it.info && mask_ok(r.vals.m, it.info)))
      on ? p.sel.add(it.key) : p.sel.delete(it.key);
  }
}

function invert() {
  const p = ap();
  for (const it of p.items) if (!it.up && !it.special) p.sel.has(it.key) ? p.sel.delete(it.key) : p.sel.add(it.key);
}

/* --------------------------------------------------------------- данные
 * Источник для копии: [{name, data, raw?, user?, ro?, sys?, image?}]. */
async function gather(p, items, set) {
  const out = [];
  for (const it of items) {
    if (p.drive === 'HDD') {
      if (it.kind === 'floppy') {
        set(t('reading disk %1…', num(it.n)), 0);
        /* файл образа как есть, с его системными дорожками */
        const img = await core.fold_image(it.n, a => set(t('reading disk %1…', num(it.n)), a / 839680));
        out.push({ name: img.name, data: img.data, image: true, from_floppy: it.n, label: disk.labels.get(it.n) || '' });
        continue;
      }
      const n = p.path[0];
      const files = it.kind === 'area' ? (disk.dirs.get(n) || []).filter(f => f.user === it.user) : [it.f];
      for (const f of files) {
        set(t('reading %1…', f.name), 0);
        const data = await core.file_bytes(n, f, (a, b) => set(t('reading %1…', f.name), a / b));
        out.push({ name: f.name, data, raw: f.raw, user: f.user, ro: f.ro, sys: f.sys,
                   dir: it.kind === 'area' ? 'USER' + it.user : '' });
      }
    } else if (p.drive === 'ZIP') {
      if (it.kind === 'zdir') {
        for (const [path, data] of zipbox)
          if (path.startsWith(it.path + '/')) out.push({ name: path.split('/').pop(), data, dir: path.slice(it.path.length + 1, path.lastIndexOf('/')) });
      } else out.push({ name: it.name, data: zipbox.get(it.path) });
    } else if (p.drive === 'PC') {
      set(t('reading %1…', it.name), 0);
      out.push({ name: it.name, data: new Uint8Array(await it.pc.file.arrayBuffer()) });
    } else if (p.drive === 'SD') {
      if (!dav_ok()) throw new Error(t('the card can be read only over WebDAV: Options → WebDAV'));
      if (it.dir) throw new Error(t('copy the files inside the folder, not the folder'));
      set(t('reading %1…', it.name), 0);
      const r = await dav('GET', it.path);
      out.push({ name: it.name, data: new Uint8Array(await r.arrayBuffer()) });
    }
  }
  for (const f of out) if (!f.image && /\.fdd$/i.test(f.name)) f.image = true;
  return out;
}

/* Разбор пути назначения: «HDD:\1F\USER3\» -> { drive, path, name? }. */
function parse_dest(s, from) {
  let m = String(s).trim().replace(/\//g, '\\');
  let drive = from.drive;
  const dm = /^([A-Za-z]+):\\?/.exec(m);
  let rel = false;
  if (dm) { drive = dm[1].toUpperCase(); m = m.slice(dm[0].length) }
  else rel = true;
  if (!DRIVES.includes(drive)) throw new Error(t('no drive %1:', drive));
  const segs = m.split('\\').filter(Boolean);
  let path = rel && drive === from.drive ? [...from.path] : [];
  let name = '';
  const ends_dir = /\\$/.test(s.trim()) || !segs.length;
  segs.forEach((seg, i) => {
    const last = i === segs.length - 1;
    if (seg === '..') { path.pop(); return }
    if (drive === 'HDD') {
      if (!path.length) {
        const n = parseInt(seg, 16);
        if (!/^[0-9a-f]+$/i.test(seg) || !n || !disk.geom || n > disk.geom.floppies)
          throw new Error(t('no disk %1', seg));
        path.push(n);
      } else if (path.length === 1 && /^user\d+$/i.test(seg)) {
        const u = +seg.slice(4);
        if (u > USER_MAX) throw new Error(t('user area %1 is outside 0..%2', u, USER_MAX));
        path.push(AREA + u);
      } else if (last && !ends_dir) name = seg;
      else throw new Error(t('no such folder: %1', seg));
    } else {
      if (last && !ends_dir && (drive === 'PC' || /\.[^.]+$/.test(seg))) name = seg;
      else path.push(seg);
    }
  });
  if (drive === 'PC') path = [];
  return { drive, path, name };
}

const dest_title = d => d.drive + ':\\' + d.path.map(seg_name(d.drive)).join('\\') + (d.path.length ? '\\' : '') + (d.name || '');

/* Куда класть на винт: путь с дискетой. На корне винта — дискета под
 * курсором той панели. */
function default_dest(src, dst) {
  /* дискеты и образы на корень — новыми дискетами */
  if (dst.drive === 'HDD' && !dst.path.length &&
      src.targets().every(x => x.kind === 'floppy' || /\.fdd$/i.test(x.name || ''))) return 'HDD:\\';
  if (dst.drive === 'HDD' && !dst.path.length) {
    const it = dst.item();
    if (it && it.kind === 'floppy') return 'HDD:\\' + num(it.n) + '\\';
  }
  return dst.title();
}

/* ------------------------------------------------------- копия, перенос */
async function copy(move) {
  const p = ap();
  const items = p.targets();
  if (!items.length) return;
  if (move && items.length === 1 && p.drive === 'HDD' && items[0].kind === 'floppy') return floppy_rename(items[0].n);
  const what = items.length === 1 ? `"${items[0].name}"` : plural(items.length, 'file', 'files');
  const r = await dialog({ title: move ? t('Rename/Move') : t('Copy'), w: 60,
    vals: { to: default_dest(p, op()) },
    items: [{ t: 'text', text: (move ? t('Rename or move %1 to:', what) : t('Copy %1 to:', what)) },
            { t: 'input', key: 'to', width: 54, max: 200 },
            { t: 'buttons', buttons: [{ label: move ? t('~R~ename/Move') : t('~C~opy'), value: 'go', def: true },
                                      { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'go') return;
  let dest;
  try { dest = parse_dest(r.vals.to, p) } catch (e) { return error(why(e)) }

  /* Внутри одной дискеты перенос — правка каталога, без чтения данных. */
  if (move && p.drive === 'HDD' && dest.drive === 'HDD' && p.path.length && dest.path[0] === p.path[0]) {
    const n = p.path[0];
    const to_u = dest.path.length > 1 ? dest.path[1] - AREA : 0;
    const files = items.filter(x => x.kind === 'file');
    if (files.length !== items.length) return error(t('only files can move between user areas'));
    if (dest.name && files.length > 1) return error(t('a new name fits only one file'));
    try {
      await busy(t('Rename/Move'), async set => {
        set(t('writing disk %1…', num(n)));
        await core.edit_floppy(n, lay => {
          for (const it of files) {
            const raw = it.f.raw;
            if (to_u !== it.user) lay.chuser_raw(raw, it.user, to_u);
            if (dest.name) {
              const [n8, e3] = split_name(dest.name);
              core.rename_raw(lay, raw, to_u, n8 + e3);
            }
          }
        });
      });
    } catch (e) { return error(why(e)) }
    p.sel.clear();
    return;
  }

  /* Переименование в архиве, у файлов компьютера и на карте. */
  if (move && dest.drive === p.drive && p.drive !== 'HDD' && items.length === 1 && dest.name &&
      JSON.stringify(dest.path) === JSON.stringify(p.path)) {
    const it = items[0];
    try {
      if (p.drive === 'ZIP') {
        const np = [...p.path, dest.name].join('/');
        zipbox.set(np, zipbox.get(it.path)); zipbox.delete(it.path);
      } else if (p.drive === 'PC') it.pc.name = dest.name;
      else if (p.drive === 'SD') {
        await dav('MOVE', it.path, null, { Destination: location.origin + '/dav/' + [...p.path, dest.name].map(encodeURIComponent).join('/'), Overwrite: 'F' });
        await sd_after_change();
      }
    } catch (e) { return error(why(e)) }
    return;
  }

  let got;
  try { got = await busy(move ? t('Move') : t('Copy'), set => gather(p, items, set)) }
  catch (e) { return error(why(e)) }
  if (dest.name && got.length === 1) got[0].name = dest.name;
  try {
    const ok = await put_files(dest, got);
    if (!ok) return;
  } catch (e) { return error(why(e)) }
  if (move) {
    try { await remove_items(p, items, true) } catch (e) { return error(t('copied, but the source stayed: %1', why(e))) }
  }
  p.sel.clear();
}

/* Положить собранное в назначение. false — человек отказался. */
async function put_files(dest, files) {
  if (dest.drive === 'HDD') return put_hdd(dest, files);
  if (dest.drive === 'ZIP') {
    const pre = dest.path.length ? dest.path.join('/') + '/' : '';
    for (const f of files) zipbox.set(pre + (f.dir ? f.dir + '/' : '') + fs_safe(f.name), f.data);
    return true;
  }
  if (dest.drive === 'PC') {
    for (const f of files) save_blob(f.data, fs_safe(f.name));
    return true;
  }
  if (dest.drive === 'SD') {
    if (!dav_ok()) throw new Error(t('the card can be written only over WebDAV: Options → WebDAV'));
    await busy(t('Copy'), async set => {
      for (const f of files) {
        set(t('writing %1…', f.name));
        await dav('PUT', [...dest.path, fs_safe(f.name)].join('/'), f.data);
      }
    });
    await sd_after_change();
    return true;
  }
}

const fs_safe = name => [...String(name)].map(c => (c === '/' || c === '\\' || c.charCodeAt(0) < 0x20) ? '_' : c).join('');

async function put_hdd(dest, files) {
  if (!dest.path.length && files.length && files.every(f => f.image)) return fold_insert(files);
  if (!dest.path.length) {
    if (files.length === 1 && files[0].image) throw new Error(t('say which disk: HDD:\\1F\\'));
    throw new Error(t('the root holds disks, not files: open a disk first'));
  }
  const n = dest.path[0];
  if (!disk.dirs.has(n)) await core.read_dir(n);
  /* Образ на дискету: целиком, вместо её содержимого. */
  if (files.length === 1 && files[0].image && dest.path.length === 1) {
    const f = files[0];
    const cat = disk.dirs.get(n) || [];
    if (cat.length && !await ask(t('Disk image'),
        t('Disk %1 holds %2. Replace them all with the image %3?', num(n), plural(cat.length, 'file', 'files'), f.name),
        t('~R~eplace'), 'error')) return false;
    await busy(t('Disk image'), async set => {
      const { dropped } = await core.write_image(n, f.data, (a, b) => set(t('writing disk %1…', num(n)), a / b));
      if (!(disk.labels.get(n) || '').trim()) {
        const lab = f.name.replace(/\.fdd\b.*$/i, '').trim().slice(0, LAB_LEN);
        if ([...lab].every(c => koi8(c) !== 0x3F || c === '?')) await core.write_label(n, lab);
      }
      if (dropped) await msg(t('Disk image'), t('%1 tail sectors dropped', dropped));
    });
    return true;
  }
  const u = dest.path.length > 1 ? dest.path[1] - AREA : null;
  /* Совпадения имён — спросить, как NC: заменить, пропустить. */
  const lay0 = new Layout(disk.dirRaw.get(n));
  const items = files.map(f => {
    const raw = f.raw || core.host_name(f.name);
    const user = u !== null ? u : (f.user || 0);
    return { ...f, raw, user, shown: Layout.show(raw) };
  });
  const clash = items.filter(f => lay0.find_raw(f.raw, f.user).length);
  let skip = new Set();
  if (clash.length) {
    const b = await msg(t('Copy'),
      t('%1 already on disk %2: %3', plural(clash.length, 'file', 'files'), num(n), clash.slice(0, 4).map(f => f.shown).join(', ') + (clash.length > 4 ? '…' : '')),
      [t('~O~verwrite'), t('~S~kip'), t('~C~ancel')]);
    if (b === 2 || b === null) return false;
    if (b === 1) skip = new Set(clash.map(f => f.user + ':' + f.raw));
  }
  const todo = items.filter(f => !skip.has(f.user + ':' + f.raw));
  if (!todo.length) return true;
  await busy(t('Copy'), async set => {
    set(t('writing disk %1…', num(n)), 0);
    await core.edit_floppy(n, lay => {
      for (const f of todo) {
        if (lay.find_raw(f.raw, f.user).length) lay.remove_raw(f.raw, f.user);
        lay.add(Layout.show(f.raw), f.data, { user: f.user, raw: f.raw, ro: !!f.ro, sysf: !!f.sys });
      }
    }, (a, b) => set(t('writing disk %1…', num(n)), a / b));
  });
  return true;
}

/* ---------------------------------------------------------------- удалить */
async function del() {
  const p = ap();
  const items = p.targets();
  if (!items.length) return;
  const floppies = items.filter(x => x.kind === 'floppy');
  if (floppies.length) return fold_delete(floppies);
  const what = items.length === 1 ? `"${items[0].name}"` : plural(items.length, 'file', 'files');
  const yes = p.drive === 'PC' || p.drive === 'ZIP' ? t('~R~emove') : t('~D~elete');
  if (!await ask(t('Delete'), t('Do you wish to delete %1?', what), yes, p.drive === 'HDD' || p.drive === 'SD' ? 'error' : undefined)) return;
  try { await remove_items(p, items) } catch (e) { return error(why(e)) }
  p.sel.clear();
}

async function remove_items(p, items) {
  if (p.drive === 'HDD') {
    const floppies = items.filter(x => x.kind === 'floppy');
    if (floppies.length) {
      await busy(t('Erase disk'), async set => {
        for (const it of floppies) {
          set(t('erasing disk %1…', num(it.n)));
          await core.edit_floppy(it.n, lay => lay.erase());
          if (disk.labels.get(it.n)) await core.write_label(it.n, '');
        }
      });
      return;
    }
    const n = p.path[0];
    await busy(t('Delete'), async set => {
      set(t('writing disk %1…', num(n)));
      await core.edit_floppy(n, lay => {
        for (const it of items) {
          if (it.kind === 'area') {
            for (const f of (disk.dirs.get(n) || []).filter(f => f.user === it.user)) lay.remove_raw(f.raw, f.user);
            const v = virt_areas.get(n); if (v) v.delete(it.user);
          } else lay.remove_raw(it.f.raw, it.user);
        }
      });
    });
    return;
  }
  if (p.drive === 'ZIP') {
    for (const it of items) {
      if (it.kind === 'zdir') {
        for (const k of [...zipbox.keys()]) if (k.startsWith(it.path + '/')) zipbox.delete(k);
        for (const d of [...zipdirs]) if (d === it.path || d.startsWith(it.path + '/')) zipdirs.delete(d);
      } else zipbox.delete(it.path);
    }
    return;
  }
  if (p.drive === 'PC') {
    for (const it of items) { const i = pcfiles.indexOf(it.pc); if (i >= 0) pcfiles.splice(i, 1) }
    return;
  }
  if (p.drive === 'SD') {
    if (!dav_ok()) throw new Error(t('the card can be written only over WebDAV: Options → WebDAV'));
    await busy(t('Delete'), async set => {
      for (const it of items) { set(t('deleting %1…', it.name)); await dav('DELETE', it.path) }
    });
    await sd_after_change();
  }
}

/* Папка fdd на карте поменялась: плата пересобирает винт сама при правке по
 * WebDAV, нам — перечитать список. */
async function sd_after_change() { await sd_reread() }

/* ------------------------------------------------------------- каталог */
async function mkdir() {
  const p = ap();
  if (p.drive === 'HDD') {
    if (!p.path.length) return fold_new();
    if (p.path.length !== 1) return error(t('user areas live in the root of a disk'));
    const r = await dialog({ title: t('Make directory'), w: 46, vals: { u: '1' },
      items: [{ t: 'text', text: t('A user area of disk %1, 1..%2. It stays until it holds a file.', num(p.path[0]), USER_MAX) },
              { t: 'input', key: 'u', label: t('USER'), width: 4 },
              { t: 'buttons', buttons: [{ label: t('~O~K'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
    if (r.button !== 'ok') return;
    const u = parseInt(r.vals.u, 10);
    if (!(u >= 1 && u <= USER_MAX)) return error(t('user area %1 is outside 0..%2', r.vals.u, USER_MAX));
    if (!virt_areas.has(p.path[0])) virt_areas.set(p.path[0], new Set());
    virt_areas.get(p.path[0]).add(u);
    p.refresh('a:' + u);
    return;
  }
  if (p.drive === 'PC') return pick_files();
  const r = await dialog({ title: t('Make directory'), w: 46, vals: { d: '' },
    items: [{ t: 'input', key: 'd', label: t('Name:'), width: 32 },
            { t: 'buttons', buttons: [{ label: t('~O~K'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'ok' || !r.vals.d.trim()) return;
  const name = fs_safe(r.vals.d.trim());
  if (p.drive === 'ZIP') { zipdirs.add([...p.path, name].join('/')); p.refresh('zd:' + [...p.path, name].join('/')); return }
  if (p.drive === 'SD') {
    if (!dav_ok()) return error(t('the card can be written only over WebDAV: Options → WebDAV'));
    try { await dav('MKCOL', [...p.path, name].join('/')) } catch (e) { return error(why(e)) }
    await sd_after_change();
  }
}

/* -------------------------------------------------------------- признаки */
async function attrs() {
  const p = ap();
  const files = p.targets().filter(x => x.kind === 'file');
  if (p.drive !== 'HDD' || !files.length) return;
  const f0 = files[0].f;
  const r = await dialog({ title: t('File attributes'), w: 44, vals: { ro: f0.ro, sys: f0.sys },
    items: [{ t: 'text', text: files.length === 1 ? f0.name : plural(files.length, 'file', 'files'), center: true },
            { t: 'check', key: 'ro', label: t('Read only (R/O)') },
            { t: 'check', key: 'sys', label: t('System (SYS), hidden from DIR') },
            { t: 'buttons', buttons: [{ label: t('~S~et'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'ok') return;
  const n = p.path[0];
  try {
    await busy(t('File attributes'), async set => {
      set(t('writing disk %1…', num(n)));
      await core.edit_floppy(n, lay => { for (const it of files) core.set_attrs(lay, it.f.raw, it.user, r.vals.ro, r.vals.sys) });
    });
  } catch (e) { return error(why(e)) }
}

/* ---------------------------------------------------- метка и перестановка */
async function floppy_rename(n) {
  const p = ap();
  if (n === undefined) {
    if (p.drive !== 'HDD') return;
    n = p.path.length ? p.path[0] : (p.item() && p.item().n);
  }
  if (!n) return;
  return fold_edit(n);
}

/* ------------------------------------------------- винт-папка (rev4)
 * Дискета — файл образа в /fdd на карте, номер — место имени по алфавиту.
 * Имена по схеме «NNNN_Метка.fdd» (www/hdd_fold.mjs); вставка, перенос и
 * удаление — переименования, их план исполняет nc_core.fold_run. «Вектор»
 * видит набор дискет при старте: после правки его надо перезапустить. */
const fold = () => core.is_fold() && disk.fold;
/* Винта нет (load_disk, core.hdd_why): что сказать человеку. */
const hdd_why = () => ({
  firmware: t('The board does not keep the hard disk as the folder /fdd of disk images. Update the board firmware: Options → Update.'),
  image: t('The hard disk on the card is the image vector.hdd. NC works only with the folder /fdd: put the disks there as .fdd files and remove vector.hdd.'),
})[no_hdd] || t('No hard disk: no SD card in the board or no .fdd images in the folder /fdd on it. Ctrl-R rereads.');
const hdd_why_short = () => ({ firmware: t('update the firmware'), image: t('vector.hdd') })[no_hdd] || t('no /fdd');
const fname = n => (disk.fold && disk.fold.names[n - 1]) || '';
let fold_changed = false;
const hf = core.hf;

/* Места для дискеты: «в начало» или «после такой-то». */
function place_opts(skip) {
  const out = [[0, t('at the start')]];
  disk.fold.names.forEach((nm, i) => {
    const k = i + 1;
    if (k !== skip) out.push([k, `${num(k)} ${disk.labels.get(k) || nm}`]);
  });
  return out;
}

/* Метку — в КОИ-8; знака, которого там нет, метка не примет. */
const label_ok = lab => [...lab].every(c => koi8(c) !== 0x3F || c === '?');

/* Прерванная правка набора. 'cancel' — человек не стал решать. */
async function fold_resume() {
  const j = core.job_saved();
  if (!j) return false;
  const b = await msg(t('Unfinished change'),
    t('A change of the disk set was interrupted: %1 of %2 renames done. Finish it?', j.done || 0, j.steps.length),
    [t('~F~inish'), t('~D~rop'), t('~C~ancel')], 'error');
  if (b === 1) { core.job_drop(); return false }
  if (b !== 0) return 'cancel';
  await busy(t('Unfinished change'), set => core.fold_run(j, (a, n) => set(t('renaming: %1 of %2', a, n), a / n)));
  fold_changed = true;
  core.forget_cache();
  await load_disk();
  return true;
}

/* Перед правкой набора: доделать прерванное, сверить список с папкой,
 * привести имена к схеме. false — дальше нельзя. */
async function fold_ready() {
  if (!fold()) { await error(hdd_why()); return false }
  if (core.job_saved() && await fold_resume() === 'cancel') return false;
  await core.fold_load(false);
  if (core.fold_stale()) {
    core.forget_cache();
    await load_disk(true);
    await error(t('The folder /fdd was changed past NC: the board rebuilt the list of disks. Look at it and try again.'));
    return false;
  }
  if (hf.in_scheme(disk.fold.names)) return true;
  return fold_renumber(true);
}

/* Привести имена к схеме: тот же порядок, номер и метка в имени. Показывает
 * «было -> станет» и спрашивает. */
async function fold_renumber(before_op) {
  if (!before_op) {
    if (core.job_saved() && await fold_resume() === 'cancel') return false;
    await core.fold_load(false);
  }
  const cur = disk.fold.names;
  const items = hf.renumber_items(cur, nm => disk.labels.get(cur.indexOf(nm) + 1) || '');
  const to = items.map((it, i) => hf.scheme_name(i + 1, it.tail));
  const diff = cur.map((nm, i) => [i, `${nm} → ${to[i]}`]).filter(([i]) => cur[i] !== to[i]);
  if (!diff.length) { if (!before_op) await msg(t('Renumber disks'), t('All disk names already follow the scheme.')); return true }
  const r = await dialog({ title: t('Renumber disks'), w: 72, vals: { l: diff[0][0] },
    items: [{ t: 'text', text: before_op
                ? t('Disk names in /fdd do not follow the scheme “NNNN_Label.fdd”. A new disk, a move or a delete renames disks by number, so first all of them get names by the scheme:')
                : t('Names by the scheme “NNNN_Label.fdd”: the number of the disk and its label. The order and the numbers stay.') },
            { t: 'list', key: 'l', options: diff, height: Math.min(10, diff.length) },
            { t: 'text', text: t('%1 to rename. Without it only the label and swapping are at hand.', plural(diff.length, 'file', 'files')) },
            { t: 'buttons', buttons: [{ label: t('~R~ename'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'ok') return false;
  await busy(t('Renumber disks'), set => core.fold_apply(items, (a, n) => set(t('renaming: %1 of %2', a, n), a / n)));
  refresh_all();
  return true;
}

/* rev4: сменится первая дискета — сменится и системная область винта
 * (загрузка с винта): предупредить, если у новой первой она другая. */
async function first_ok(items) {
  if (rev5) return true;           /* у rev5 системные дорожки — из образа в настройке sys, он едет за переименованием */
  const cur = disk.fold.names;
  if (!items.length || !items[0].from || hf.same_name(items[0].from, cur[0] || '')) return true;
  const head = await core.bytes(`/api/sd/get?path=${core.fold_path(items[0].from)}&len=40960`);
  const sys = await core.sys_area();
  if (head.length === sys.length && head.every((b, i) => b === sys[i])) return true;
  return ask(t('System tracks'), core.all_e5(head)
    ? t('Disk %1 becomes the first one, and the system area of the hard disk is taken from it. Its system tracks are empty: the Vector will not boot from the hard disk. Go on?', num(cur.findIndex(n => hf.same_name(n, items[0].from)) + 1))
    : t('Disk %1 becomes the first one, and the system area of the hard disk (what the Vector boots) is taken from it. Its system tracks differ from the present ones. Go on?', num(cur.findIndex(n => hf.same_name(n, items[0].from)) + 1)),
    t('~G~o on'), 'error');
}

/* Правка набора по плану и всё, что после: кэш, панели, совет перезапустить. */
async function fold_go(title, items, done_text, cursor) {
  if (!await first_ok(items)) return false;
  await busy(title, set => core.fold_apply(items, (a, n) => set(t('renaming: %1 of %2', a, n), a / n)));
  if (rev5) await sd_reread();      /* sys и дисковод — новые имена, панель SD: — новый список */
  await core.scan_all();
  fold_changed = true;
  for (const p of P) if (p.drive === 'HDD') {
    if (p.path.length && !disk.dirs.has(p.path[0])) p.path = [];
    p.refresh(cursor ? 'f:' + cursor : undefined);
  }
  draw();
  const keys = board && board.features && board.features.keys;
  const b = await msg(title, done_text + ' ' +
    t('The Vector reads the set of disks at start: restart it when it is not working with the disk.'),
    keys ? [t('~O~K'), t('~R~estart now')] : null);
  if (b === 1) { board = await core.json('/api/board/keys?k=vvod', 'POST'); fold_changed = false }
  return true;
}

const after_text = (at, N) => at >= N ? '' :
  t('Disks %1..%2 get numbers one higher.', num(at + 1), num(N));

/* F7 на корне HDD: новая пустая дискета. */
async function fold_new() {
  if (!await fold_ready()) return;
  const N = disk.fold.names.length;
  if (N >= hf.FOLD_MAX) return error(t('the hard disk holds at most %1 disks', num(hf.FOLD_MAX)));
  const r = await dialog({ title: t('New disk'), w: 60, vals: { lab: '', at: N },
    items: [{ t: 'input', key: 'lab', label: t('Label:      '), width: LAB_LEN, max: LAB_LEN },
            { t: 'choice', key: 'at', label: t('Place after:'), lw: 13, options: place_opts() },
            { t: 'text', text: t('An empty disk with the system tracks of the hard disk. The disks after it get numbers one higher.') },
            { t: 'buttons', buttons: [{ label: t('C~r~eate'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'ok') return;
  const lab = r.vals.lab.trim(), at = r.vals.at;
  if (!label_ok(lab)) return error(t('the label holds a character KOI-8 does not have'));
  let tmp;
  await busy(t('New disk'), async set => {
    set(t('writing the image…'));
    const { data, pad } = await core.blank_image();
    tmp = await core.fold_upload(data, (a, b) => set(t('writing the image…'), a / b), pad);
  });
  const items = hf.keep_items(disk.fold.names);
  items.splice(at, 0, { from: null, tmp, tail: hf.tail_of(lab), label: lab });
  await fold_go(t('New disk'), items, t('Disk %1 made.', num(at + 1)) + ' ' + after_text(at + 1, N + 1), at + 1);
}

/* Образы (F5 с другой панели или с этого винта) — новыми дискетами. */
async function fold_insert(files) {
  if (!await fold_ready()) return false;
  const N = disk.fold.names.length;
  if (N + files.length > hf.FOLD_MAX) throw new Error(t('the hard disk holds at most %1 disks', num(hf.FOLD_MAX)));
  const src = files.length === 1 && files[0].from_floppy;
  const what = files.length === 1 ? files[0].name : plural(files.length, 'image', 'images');
  const r = await dialog({ title: t('New disk'), w: 60, vals: { at: src || N },
    items: [{ t: 'text', text: t('%1 as new disks of HDD:', what) },
            { t: 'choice', key: 'at', label: t('Place after:'), lw: 13, options: place_opts() },
            { t: 'text', text: t('The disks after them get new numbers.') },
            { t: 'buttons', buttons: [{ label: t('~C~opy'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'ok') return false;
  const at = r.vals.at, add = [];
  await busy(t('New disk'), async set => {
    for (const f of files) {
      set(t('writing %1…', f.name), 0);
      const data = await core.fold_image_ok(f.data);
      const tmp = await core.fold_upload(data, (a, b) => set(t('writing %1…', f.name), a / b));
      let lab = f.label !== undefined && f.from_floppy ? f.label
              : String(f.name).replace(/\.fdd$/i, '').replace(/^[0-9A-Fa-f]{4}(?:_|$)/, '').replace(/_/g, ' ').trim().slice(0, LAB_LEN);
      if (!label_ok(lab)) lab = '';
      add.push({ from: null, tmp, tail: hf.tail_of(lab), label: lab });
    }
  });
  const items = hf.keep_items(disk.fold.names);
  items.splice(at, 0, ...add);
  await fold_go(t('New disk'), items,
    (add.length === 1 ? t('Disk %1 made.', num(at + 1)) + ' ' + after_text(at + 1, N + 1)
                      : t('Disks %1..%2 made.', num(at + 1), num(at + add.length)) + ' ' +
                        (at < N ? t('Disks after them get numbers %1 higher.', add.length) : '')), at + 1);
  return true;
}

/* F8 на дискетах: удалить образы с метками или только очистить. */
async function fold_delete(floppies) {
  const ns = floppies.map(x => x.n).sort((a, b) => a - b);
  const N = disk.fold.names.length;
  const list = ns.map(num).join(', ');
  const b = await msg(t('Delete disk'),
    t('Delete disk %1 — the image file and its label? The disks after it get lower numbers. Erase only clears its files and keeps the number.', list),
    [t('~D~elete'), t('~E~rase only'), t('~C~ancel')], 'error');
  if (b === 1) {
    await busy(t('Erase disk'), async set => {
      for (const n of ns) {
        set(t('erasing disk %1…', num(n)));
        await core.edit_floppy(n, lay => lay.erase());
        if (disk.labels.get(n)) await core.write_label(n, '');
      }
    });
    return;
  }
  if (b !== 0) return;
  if (!await fold_ready()) return;
  const drop = new Set(ns.map(n => disk.fold.names[n - 1].toLowerCase()));
  const items = hf.keep_items(disk.fold.names).filter(it => !drop.has(it.from.toLowerCase()));
  await fold_go(t('Delete disk'), items,
    t('Deleted: %1.', list) + (ns[0] < N - ns.length + 1 ? ' ' + t('Disks after %1 got lower numbers.', num(ns[0])) : ''), ns[0]);
}

/* F6 на дискете: метка, перенос, обмен. По схеме имён метка переименовывает
 * и файл (хвост имени); не по схеме — метка и обмен по-старому, секторами. */
async function fold_edit(n) {
  const N = disk.fold.names.length;
  const dname = k => { const l = (disk.labels.get(k) || '').trim(); return `${num(k)} ${l || fname(k)}` };
  const others = [[0, t('none')]];
  for (let k = 1; k <= N; k++) if (k !== n) others.push([k, dname(k)]);
  const moves = [[-1, t('stays')], ...place_opts(n)];
  const r = await dialog({ title: t('Disk %1', num(n)), w: 60, vals: { lab: disk.labels.get(n) || '', mv: -1, to: 0 },
    items: [{ t: 'row', label: t('File:'), lw: 13, value: fname(n) },
            { t: 'input', key: 'lab', label: t('Label:      '), width: LAB_LEN, max: LAB_LEN },
            { t: 'choice', key: 'mv', label: t('Move after:'), lw: 13, options: moves },
            { t: 'choice', key: 'to', label: t('Swap with:  '), lw: 13, options: others },
            { t: 'text', text: t('A move or a swap renames the image files by their new numbers, labels go along.') },
            { t: 'buttons', buttons: [{ label: t('~O~K'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'ok') return;
  const lab = r.vals.lab.trim(), mv = r.vals.mv, sw = r.vals.to;
  if (!label_ok(lab)) return error(t('the label holds a character KOI-8 does not have'));
  if (mv >= 0 && sw) return error(t('either move or swap, not both'));
  const relabel = lab !== (disk.labels.get(n) || '').trim();
  const scheme = hf.in_scheme(disk.fold.names);
  if (mv < 0 && !scheme) {                         /* как раньше: секторами */
    if (relabel) await busy(t('Label'), async set => { set(t('writing the label…')); await core.write_label(n, lab) });
    if (sw) {
      if (!await ask(t('Swap disks'), t('Swap disks %1 and %2?', num(n), num(sw)), t('~S~wap'), 'error')) return;
      await busy(t('Swap disks'), set => core.swap_floppies(n, sw, d => set(t('swapping %1 and %2…', num(n), num(sw)), d / 1570)));
    }
    return;
  }
  if (!relabel && mv < 0 && !sw) return;
  if (!await fold_ready()) return;
  const items = hf.keep_items(disk.fold.names);
  if (relabel) Object.assign(items[n - 1], { tail: hf.tail_of(lab), label: lab });
  let to = n, text = relabel ? t('Label of disk %1 written.', num(n)) : '';
  if (sw) {
    [items[n - 1], items[sw - 1]] = [items[sw - 1], items[n - 1]];
    items[n - 1].moved = items[sw - 1].moved = true;
    to = sw;
    text = t('Disks %1 and %2 swapped.', num(n), num(sw));
  } else if (mv >= 0) {
    const it = items.splice(n - 1, 1)[0];
    it.moved = true;
    const at = mv < n ? mv : mv - 1;
    items.splice(at, 0, it);
    to = at + 1;
    if (to === n && !relabel) return;
    text = t('Disk %1 is now %2.', num(n), num(to)) + ' ' +
      (to > n ? t('Disks %1..%2 got numbers one lower.', num(n + 1), num(to)) : to < n ? t('Disks %1..%2 got numbers one higher.', num(to), num(n - 1)) : '');
  }
  await fold_go(t('Disk %1', num(n)), items, text, to);
}

async function check_disk() {
  const p = ap();
  const n = p.drive === 'HDD' ? (p.path.length ? p.path[0] : p.item() && p.item().n) : 0;
  if (!n) return error(t('stand on a disk of HDD:'));
  if (!disk.dirRaw.has(n)) await core.read_dir(n);
  const raw = disk.dirRaw.get(n);
  const ds = dir_stats(raw);
  const bad = new Layout(raw).bad_slots();
  const items = [
    { t: 'row', label: t('Files'), value: String((disk.dirs.get(n) || []).length) },
    { t: 'row', label: t('Used'), value: kb(ds.used_blocks * 2048) },
    { t: 'row', label: t('Free'), value: kb(ds.free_blocks * 2048) },
    { t: 'row', label: t('Free entries'), value: String(ds.free_slots) },
    { t: 'row', label: t('System entries'), value: String(ds.system_slots) },
    { t: 'row', label: t('Damaged, safe'), value: String(bad.safe.length) },
    { t: 'row', label: t('Damaged, risky'), value: String(bad.risky.length) },
  ];
  if (bad.risky.length) items.push({ t: 'text', text: t('Risky entries point at blocks of a file and are left alone.') });
  const buttons = bad.safe.length ? [{ label: t('~R~epair'), value: 'fix', def: true }, { label: t('~C~lose'), value: null }]
                                  : [{ label: t('~C~lose'), value: null, def: true }];
  items.push({ t: 'buttons', buttons });
  const r = await dialog({ title: t('Check disk %1', num(n)), w: 50, items });
  if (r.button !== 'fix') return;
  try {
    const got = await busy(t('Check disk %1', num(n)), async set => {
      set(t('writing disk %1…', num(n)));
      return core.edit_floppy(n, lay => lay.repair());
    });
    await msg(t('Check disk %1', num(n)), t('%1 freed', plural(got, 'damaged entry', 'damaged entries')));
  } catch (e) { return error(why(e)) }
}

async function board_soft() {
  const p = ap();
  if (p.drive !== 'HDD' || !p.path.length) return error(t('open a disk of HDD: first'));
  const n = p.path[0];
  if (!await ask(t('Board programs'), t('Put %1 on disk %2?', soft.map(s => s.name).join(', '), num(n)), t('~P~ut'))) return;
  let files;
  try {
    files = await busy(t('Board programs'), async set => {
      const out = [];
      for (const s of soft) {
        set(t('reading %1…', s.name));
        out.push({ name: s.name, data: await core.bytes('/api/soft/' + encodeURIComponent(s.name)) });
      }
      return out;
    });
    await put_hdd({ drive: 'HDD', path: p.path }, files);
  } catch (e) { return error(why(e)) }
}

/* ------------------------------------------------------------- просмотр */
const KOI7 = 'ЮАБЦДЕФГХИЙКЛМНОПЯРСТУЖВЬЫЗШЭЩЧ';
const CODES = [
  ['koi8', 'KOI-8', b => new TextDecoder('koi8-r').decode(b)],
  ['koi7', 'KOI-7', b => Array.from(b, c => { c &= 0x7F; return c >= 0x60 && c < 0x7F ? KOI7[c - 0x60] : String.fromCharCode(c) }).join('')],
  ['866', 'CP866', b => new TextDecoder('ibm866').decode(b)],
];

class Viewer {
  constructor(name, data) {
    this.name = name; this.data = data; this.top = 0; this.left = 0;
    this.code = +pref_get('nc.code', '0') || 0; this.hex = false; this.wrap = true;
    this.lines = null;
  }
  build(w) {
    if (this.hex) {
      const out = [];
      for (let o = 0; o < this.data.length; o += 16) {
        const row = this.data.subarray(o, o + 16);
        const hx = Array.from(row, b => b.toString(16).padStart(2, '0').toUpperCase()).join(' ');
        const tx = CODES[this.code][2](row.map(b => (b & 0x7F) < 32 ? 0x2E : b)).replace(/[\u0000-\u001f\u007f]/g, '.');
        out.push(o.toString(16).toUpperCase().padStart(6, '0') + '  ' + pad(hx, 48) + ' ' + tx);
      }
      return out;
    }
    let end = this.data.indexOf(0x1A);
    if (end < 0) end = this.data.length;
    const text = CODES[this.code][2](this.data.subarray(0, end)).replace(/\r\n?/g, '\n').replace(/\t/g, '        ')
      .replace(/[\u0000-\u0008\u000b-\u001f\u007f]/g, '·');
    const out = [];
    for (const l of text.split('\n')) {
      if (!this.wrap || l.length <= w) { out.push(l); continue }
      for (let i = 0; i < l.length; i += w) out.push(l.slice(i, i + w));
    }
    return out;
  }
  draw(s) {
    const T = th();
    this.h = s.rows - 2;
    this.lines = this.build(s.cols);
    if (this.top > Math.max(0, this.lines.length - this.h)) this.top = Math.max(0, this.lines.length - this.h);
    s.fill(0, 0, s.cols, s.rows, ' ', T.view);
    const bar = this.data.length ? ` ${this.name}  ${grp(this.data.length)} ` + t('bytes') + `  ${CODES[this.code][1]}${this.hex ? '  HEX' : ''}`
                                 : ` ${this.name}`;
    s.put(0, 0, pad(bar, s.cols - 6) + rpad(this.lines.length ? Math.round(100 * Math.min(1, (this.top + this.h) / this.lines.length)) + '%' : '', 6), T.view_bar);
    for (let r = 0; r < this.h; r++) {
      const l = this.lines[this.top + r];
      if (l !== undefined) s.put(0, 1 + r, l.slice(this.left, this.left + s.cols), T.view);
    }
    const ks = [['1', t('Help')], ['2', this.wrap ? t('Unwrap') : t('Wrap')], ['3', t('Quit')], ['4', this.hex ? t('Text') : t('Hex')],
                ['5', ''], ['6', ''], ['7', ''], ['8', CODES[(this.code + 1) % CODES.length][1]], ['9', ''], ['10', t('Quit')]];
    const cw = Math.floor(s.cols / 10);
    s.fill(0, s.rows - 1, s.cols, 1, ' ', T.key_t);
    ks.forEach(([n, l], i) => { s.put(i * cw, s.rows - 1, n, T.key_n); s.put(i * cw + n.length, s.rows - 1, pad(l, cw - n.length), T.key_t) });
    s.cursor = null;
  }
  key(k) {
    const max = Math.max(0, (this.lines || []).length - (this.h || 20));
    switch (k) {
      case 'Esc': case 'F3': case 'F10': unmodal(this); return true;
      case 'Up': this.top = Math.max(0, this.top - 1); break;
      case 'Down': this.top = Math.min(max, this.top + 1); break;
      case 'PgUp': this.top = Math.max(0, this.top - this.h + 1); break;
      case 'PgDn': case ' ': this.top = Math.min(max, this.top + this.h - 1); break;
      case 'Home': this.top = 0; this.left = 0; break;
      case 'End': this.top = max; break;
      case 'Left': this.left = Math.max(0, this.left - 8); break;
      case 'Right': if (!this.wrap) this.left += 8; break;
      case 'F2': this.wrap = !this.wrap; this.left = 0; break;
      case 'F4': this.hex = !this.hex; this.top = 0; break;
      case 'F8': this.code = (this.code + 1) % CODES.length; pref_set('nc.code', this.code); break;
      case 'F1': help(); break;
    }
    return true;
  }
  mouse(x, y, kind) {
    if (kind === 'wheel') return true;
    if (kind === 'down' && y === scr.rows - 1) {
      const i = Math.floor(x / Math.floor(scr.cols / 10));
      this.key('F' + (i + 1));
    }
    return true;
  }
}

async function view() {
  const p = ap(), it = p.item();
  if (!it || it.up || it.special) return;
  if (p.drive === 'HDD' && it.kind === 'floppy') return check_disk();
  if (it.dir) return;
  let got;
  try { got = await busy(t('View'), set => gather(p, [it], set)) } catch (e) { return error(why(e)) }
  modal(new Viewer(it.name, got[0].data));
}

/* ------------------------------------------------------------- поиск */
async function find_file() {
  if (!disk.geom) return;
  const r = await dialog({ title: t('Find file'), w: 50, vals: { m: '*.COM' },
    items: [{ t: 'text', text: t('Searches all disks of HDD:, by name or label.') },
            { t: 'input', key: 'm', label: t('File(s) to find:'), width: 24 },
            { t: 'buttons', buttons: [{ label: t('~S~tart'), value: 'go', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (r.button !== 'go') return;
  const m = r.vals.m.trim() || '*';
  if (scanning) await msg(t('Find file'), t('Still reading the disks; the result may be short.'));
  const found = [];
  for (let n = 1; n <= disk.geom.floppies; n++) {
    const lab = disk.labels.get(n) || '';
    if (lab && mask_ok(m, lab)) found.push([`f:${n}`, `${pad(num(n), 4)} ${pad('', 14)} [${lab}]`]);
    for (const f of (disk.dirs.get(n) || []))
      if (mask_ok(m, f.name)) found.push([`${n}:${f.user}:${f.raw}`, `${pad(num(n), 4)} ${pad(f.user ? 'USER' + f.user : '', 7)}${pad(f.name, 13)} ${lab}`]);
  }
  if (!found.length) return msg(t('Find file'), t('No files found'));
  const g = await dialog({ title: t('Find file: %1', plural(found.length, 'match', 'matches')), w: 66, vals: { v: found[0][0] },
    items: [{ t: 'list', key: 'v', options: found, height: Math.min(found.length, scr.rows - 10) },
            { t: 'buttons', buttons: [{ label: t('~G~o to'), value: 'go', def: true }, { label: t('~C~ancel'), value: null }] }] });
  if (g.button !== 'go') return;
  const p = ap();
  p.drive = 'HDD'; p.sel.clear();
  if (g.vals.v.startsWith('f:')) { p.path = []; p.refresh(g.vals.v); return }
  const [n, u, raw] = g.vals.v.split(':');
  p.path = +u ? [+n, AREA + +u] : [+n];
  p.refresh('u:' + raw);
}

/* -------------------------------------------------------------- файлы ПК */
function pick_files() {
  const inp = document.createElement('input');
  inp.type = 'file'; inp.multiple = true;
  inp.onchange = () => add_pc_files([...inp.files]);
  inp.click();
}

function add_pc_files(list) {
  for (const f of list) pcfiles.push({ id: ++pc_seq, name: f.name, file: f });
  if (!P.some(p => p.drive === 'PC')) {
    const o = single ? ap() : op();
    o.drive = 'PC'; o.path = []; o.save();
  }
  refresh_all(); draw();
}

function save_blob(data, name) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([data], { type: 'application/octet-stream' }));
  a.download = name;
  document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 10000);
}

async function zip_save() {
  if (!zipbox.size) return msg(t('Archive'), t('The archive is empty: copy disks or files to ZIP: first.'));
  try {
    const data = await busy(t('Archive'), async set => { set(t('packing…')); return zip([...zipbox].map(([name, data]) => ({ name, data }))) });
    save_blob(data, 'combolite.zip');
  } catch (e) { return error(why(e)) }
}

/* ---------------------------------------------------------- машина, F2 */
async function machine_menu() {
  if (!board || !board.present) return error(t('the board has no FPGA answering'));
  const f = board.features;
  const opts = [];
  if (f.keys) opts.push(['vvod', t('ВВОД+БЛК — restart from ROM')], ['sbr', t('СБР+БЛК — restart from RAM')]);
  if (f.video) opts.push(['scr', t('The screen of the Vector')]);
  if (!opts.length) return;
  const k = await pick(t('Computer'), opts, opts[0][0]);
  if (!k) return;
  if (k === 'scr') return screen();
  if (k === 'vvod' || k === 'sbr') {
    if (!await ask(t('Computer'), k === 'vvod' ? t('Restart the Vector from ROM?') : t('Restart the Vector from RAM?'),
                   t('~R~estart'), 'error')) return;
    board = await core.json('/api/board/keys?k=' + k, 'POST');
  }
}

/* Экран «Вектора» — Ctrl-O, как «экран пользователя» в NC. Не в знаках:
 * холст поверх, как графический режим поверх текстового. */
async function screen() {
  if (!board || !board.features || !board.features.video) return error(t('this board does not mirror the screen'));
  const cv = document.getElementById('vscr');
  cv.hidden = false;
  let fps = 0, snd = true;
  /* экран и звук — одним счётом кадров машины (www/vscreen.mjs, Mirror); S —
     звук вкл/выкл, любая другая клавиша — назад */
  const m = new Mirror(cv, core.bytes, v => { fps = v; draw() },
                       e => { done(); error(why(e)) });
  const done = () => { m.stop(); cv.hidden = true; if (document.fullscreenElement) document.exitFullscreen(); unmodal(w) };
  const w = {
    draw(s) { s.fill(0, 0, s.cols, s.rows, ' ', 0); s.put(0, s.rows - 1, pad(' ' + t('The screen of the Vector · %1 frames a second · %2 · F: full screen · any other key returns', fps.toFixed(1), snd ? t('S: sound is on') : t('S: sound is off')), s.cols), th().view_bar); s.cursor = null },
    key(k) {
      if (hot_eq('s', k)) { snd = !snd; m.set_sound(snd); return true }
      if (hot_eq('f', k)) { toggle_full(document.documentElement); return true }
      done(); return true;
    },
    mouse(x, y, kind) { if (kind === 'down') this.key(); return true },
  };
  modal(w);
  m.start(snd);
}

/* ------------------------------------------------------- настройки платы */
/* Страницы настроек идут так же, как в SETUP.COM (sw/setup.asm): Загрузчик, Устройства, Сеть, Звук. «Устройства» —
 * список групп, как на странице: у каждой свой диалог, и включение устройства стоит в нём первой строкой. */
const DEV_BIT = { fdc: 1, kd1: 2, kd2: 4, ide: 8, ay: 16, mirror: 32, blit: 64 };
const SAVE_CANCEL = { t: 'buttons', buttons: [{ label: t('~S~ave'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] };

/* Плату читаем заново перед каждым диалогом: машина и другая морда могли её поменять. */
async function load_state() {
  try { board = await core.json('/api/board'); if (rev5) rev5 = await core.json('/api/rev5') }
  catch (e) { await error(why(e)); return false }
  return true;
}
async function put_board(q) {
  try { board = await core.json('/api/board/settings?' + q.join('&'), 'POST') } catch (e) { return error(why(e)) }
}
async function put_rev5(q) {
  try { rev5 = await core.json('/api/rev5?' + q.join('&'), 'POST'); sd_cache.clear() } catch (e) { return error(why(e)) }
}
/* Переключатели устройств: bits — какие из DEV_BIT выставлены в диалоге (ключ 'd' + бит). */
const dev_vals = (s, bits) => Object.fromEntries(bits.map(b => ['d' + b, !(s.dev_off & b)]));
const dev_off_of = (s, v, bits) => bits.reduce((o, b) => v['d' + b] ? o & ~b : o | b, s.dev_off);

/* ------------------------------------------------------------- Загрузчик */
async function loader_dialog() {
  if (!await load_state()) return;
  const f = board.features, s = board.settings;
  const lo = [[0, t('Built-in ROM')]];
  if (s.boot === 1) lo.push([1, t('Board ROM')]);
  lo.push([f.kbd_reset ? 2 : 1, t('Board ROM')]);
  const items = [];
  if (f.loader) items.push({ t: 'choice', key: 'boot', label: t('Source'), lw: 26, options: lo });
  if (f.kbd_reset) items.push({ t: 'check', key: 'autostart', label: t('Autostart after loading') });
  items.push(SAVE_CANCEL);
  const r = await dialog({ title: t('Loader'), w: 58, vals: { boot: s.boot || 0, autostart: s.autostart !== 0 }, items });
  if (r.button !== 'ok') return;
  const q = [];
  if (f.loader) q.push(`boot=${r.vals.boot}`);
  if (f.kbd_reset) q.push(`autostart=${r.vals.autostart ? 1 : 0}`);
  return put_board(q);
}

/* ------------------------------------------------------------- Устройства */
async function devices_menu() {
  if (!await load_state()) return;
  const f = board.features;
  const opts = [];
  if (f.fdc || rev5) opts.push(['fdd', t('Floppy drive')]);
  opts.push(['kd', t('Quasi-disks')], ['hdd', t('HDD')]);
  if (f.video || f.mirror || f.osd) opts.push(['vga', t('VGA output')]);
  if (f.copier || f.mouse) opts.push(['misc', t('Copier and mouse')]);
  const k = await pick(t('Devices'), opts, opts[0][0]);
  if (k === 'fdd') return fdd_dialog();
  if (k === 'kd') return kd_dialog();
  if (k === 'hdd') return hdd_dialog();
  if (k === 'vga') return vga_dialog();
  if (k === 'misc') return misc_dialog();
}

async function fdd_dialog() {
  if (!await load_state()) return;
  const f = board.features, s = board.settings;
  const fdd = rev5 ? [['', t('none')], ...rev5.fdd.map(n => [n, n])] : [];
  const items = [];
  if (f.fdc) items.push(
    { t: 'check', key: 'd1', label: t('Floppy (ВГ93)') },
    { t: 'choice', key: 'cable', label: t('floppy cable'), lw: 26, options: [[0, t('Shugart')], [1, t('PC, twisted')]] },
    { t: 'choice', key: 'swap', label: t('drive order'), lw: 26, options: [[0, t('Normal')], [1, t('Swapped')]] },
    { t: 'choice', key: 'fdc_rdy', label: t('floppy ready'), lw: 26, options: [[0, t('Pin 34')], [1, t('Index')], [2, t('Always')]] },
    { t: 'choice', key: 'pc', label: t('write precompensation (steps)'), lw: 26,
      options: Array.from({ length: 16 }, (_, i) => [i, String(i)]) },
    { t: 'check', key: 'pc44', label: t('precompensation from track 44') });
  if (rev5) items.push({ t: 'sep' },
    { t: 'choice', key: 'vfd_letter', label: t('virtual'), lw: 26, options: [[0, t('None')], [1, 'A:'], [2, 'B:']] },
    { t: 'choice', key: 'vfd', label: t('image'), lw: 26, options: fdd, hide: v => !v.vfd_letter });
  const buttons = [{ label: t('~S~ave'), value: 'ok', def: true }];
  if (rev5) buttons.push({ label: t('~F~loppy ↔ image'), value: 'job' });
  buttons.push({ label: t('~C~ancel'), value: null });
  items.push({ t: 'buttons', buttons });
  const r = await dialog({ title: t('Floppy drive'), w: 64, items,
    vals: { ...dev_vals(s, [1]), fdc_rdy: s.fdc_rdy, cable: (s.fdd_cable || 0) & 1, swap: ((s.fdd_cable || 0) >> 1) & 1, pc: s.fdc_pc & 15, pc44: !!(s.fdc_pc & 16),
            vfd_letter: rev5 ? rev5.vfd_letter : 0, vfd: rev5 ? rev5.vfd : '' } });
  if (r.button === 'job') return floppy_job();
  if (r.button !== 'ok') return;
  const v = r.vals;
  if (f.fdc) await put_board([`dev_off=${dev_off_of(s, v, [1])}`, `fdc_rdy=${v.fdc_rdy}`, `fdd_cable=${v.cable | (v.swap << 1)}`,
                              `fdc_pc=${v.pc | (v.pc44 ? 16 : 0)}`]);
  if (rev5) await put_rev5([`vfd_letter=${v.vfd_letter}`, `vfd=${encodeURIComponent(v.vfd)}`]);
}

async function kd_dialog() {
  if (!await load_state()) return;
  const f = board.features, s = board.settings;
  const bits = f.kvaz2 ? [2, 4] : [2];
  const edd = n => [['', t('none')], ...[...new Set([...(n ? [n] : []), ...(rev5 ? rev5.edd : [])])].map(x => [x, x])];
  const items = [{ t: 'check', key: 'd2', label: t('Quasi-disk 10h') }];
  if (rev5) items.push({ t: 'choice', key: 'kd1', label: t('image'), lw: 26, options: edd(rev5.kd1) },
                       { t: 'check', key: 'kd_vvod1', label: t('reset from image on ВВОД+БЛК') },
                       { t: 'check', key: 'kd_save1', label: t('save to image') });
  if (f.kvaz2) {
    items.push({ t: 'sep' }, { t: 'check', key: 'd4', label: t('Quasi-disk 11h') });
    if (rev5) items.push({ t: 'choice', key: 'kd2', label: t('image'), lw: 26, options: edd(rev5.kd2) },
                         { t: 'check', key: 'kd_vvod2', label: t('reset from image on ВВОД+БЛК') },
                         { t: 'check', key: 'kd_save2', label: t('save to image') });
  }
  if (f.kdfmt) items.push({ t: 'sep' }, { t: 'check', key: 'kdfmt', label: t('Format quasi-disks C: and D: at power-on') });
  const buttons = [{ label: t('~S~ave'), value: 'ok', def: true }];
  if (rev5) buttons.push({ label: t('QD ~1~0h…'), value: 'kd1' }, ...(f.kvaz2 ? [{ label: t('QD 1~1~h…'), value: 'kd2' }] : []));
  buttons.push({ label: t('~C~ancel'), value: null });
  items.push({ t: 'buttons', buttons });
  const r5 = rev5 || {};
  const r = await dialog({ title: t('Quasi-disks'), w: 64, items,
    vals: { ...dev_vals(s, bits), kdfmt: !!s.kdfmt, kd1: r5.kd1, kd2: r5.kd2,
            kd_vvod1: !!(r5.kd_vvod & 1), kd_save1: !!(r5.kd_save & 1), kd_vvod2: !!(r5.kd_vvod & 2), kd_save2: !!(r5.kd_save & 2) } });
  if (r.button === 'kd1') return kd_save_dialog(1);
  if (r.button === 'kd2') return kd_save_dialog(2);
  if (r.button !== 'ok') return;
  const v = r.vals, q = [`dev_off=${dev_off_of(s, v, bits)}`];
  if (f.kdfmt) q.push(`kdfmt=${v.kdfmt ? 1 : 0}`);
  await put_board(q);
  if (rev5) await put_rev5([`kd1=${encodeURIComponent(v.kd1)}`, ...(f.kvaz2 ? [`kd2=${encodeURIComponent(v.kd2)}`] : []),
                            `kd_vvod=${(v.kd_vvod1 ? 1 : 0) | (v.kd_vvod2 ? 2 : 0)}`, `kd_save=${(v.kd_save1 ? 1 : 0) | (v.kd_save2 ? 2 : 0)}`]);
}

async function hdd_dialog() {
  if (!await load_state()) return;
  const s = board.settings;
  const fdd = rev5 ? [['', t('none')], ...rev5.fdd.map(n => [n, n])] : [];
  const items = [{ t: 'check', key: 'd8', label: t('Hard disk (IDE)') }];
  if (rev5) items.push(
    { t: 'row', label: t('source'), lw: 26, value: rev5.hdd === 'file' ? 'vector.hdd' : rev5.hdd === 'folder' ? t('folder fdd, %1 disks', rev5.disks) : t('none') },
    { t: 'choice', key: 'sys', label: t('system area (.fdd image)'), lw: 26, options: fdd, hide: () => rev5.hdd !== 'folder' });
  if (rev5 && !rev5.sd) items.unshift({ t: 'text', text: t('no SD card in the board'), attr: th().err.body });
  const buttons = [{ label: t('~S~ave'), value: 'ok', def: true }];
  if (rev5) buttons.push({ label: t('Re~s~can fdd'), value: 'rescan' });
  buttons.push({ label: t('~C~ancel'), value: null });
  items.push({ t: 'buttons', buttons });
  const r = await dialog({ title: t('HDD'), w: 64, items, vals: { ...dev_vals(s, [8]), sys: rev5 ? rev5.sys : '' } });
  if (r.button === 'rescan') {
    try {
      rev5 = await core.json('/api/rev5/hdd/rescan', 'POST'); sd_cache.clear();
      await msg(t('HDD'), t('folder fdd, %1 disks', rev5.disks) + '. ' + t('The Vector sees the new count after a restart.'));
    } catch (e) { return error(why(e)) }
    return;
  }
  if (r.button !== 'ok') return;
  await put_board([`dev_off=${dev_off_of(s, r.vals, [8])}`]);
  if (rev5 && rev5.hdd === 'folder') await put_rev5([`sys=${encodeURIComponent(r.vals.sys)}`]);
}

async function vga_dialog() {
  if (!await load_state()) return;
  const f = board.features, s = board.settings;
  const bits = [...(f.mirror ? [32] : []), ...(f.video ? [64] : [])];
  const items = [];
  if (f.mirror) items.push({ t: 'check', key: 'd32', label: t('VGA output (RAM mirror)') });
  if (f.video) items.push({ t: 'radio', key: 'vga60', label: t('mode:'),
    options: f.vga54 ? [[0, t('Q50: 1280x1024, 5:4, 50 Hz')], [1, t('W60: 1440x900, 16:10, 60 Hz')], [2, t('Q60: 1280x1024, 5:4, 60 Hz')]]
                     : [[1, t('60 Hz')], [0, t('50 Hz (576p)')]] },
    { t: 'check', key: 'd64', label: t('blitter') });
  if (f.osd) items.push({ t: 'check', key: 'osd', label: t('status line on the screen') });
  items.push(SAVE_CANCEL);
  const r = await dialog({ title: t('VGA output'), w: 62, items, vals: { ...dev_vals(s, bits), vga60: s.vga60, osd: s.osd !== 0 } });
  if (r.button !== 'ok') return;
  const v = r.vals, q = [`dev_off=${dev_off_of(s, v, bits)}`];
  if (f.video) q.push(`vga60=${v.vga60}`);
  if (f.osd) q.push(`osd=${v.osd ? 1 : 0}`);
  return put_board(q);
}

async function misc_dialog() {
  if (!await load_state()) return;
  const f = board.features, s = board.settings;
  const items = [];
  /* Копировщик (doc/COPY.md): выключенный «Вектору» не виден (разряд 3 порта
   * 3Eh — ноль), и игра льёт ячейки проигрывателя сама. */
  if (f.copier) items.push({ t: 'check', key: 'copier', label: t('Copier (port 3Eh)') });
  if (f.mouse) items.push({ t: 'check', key: 'mouse_left', label: t('left-handed') });
  items.push(SAVE_CANCEL);
  const r = await dialog({ title: t('Copier and mouse'), w: 62, items, vals: { copier: s.copier !== 0, mouse_left: !!s.mouse_left } });
  if (r.button !== 'ok') return;
  const q = [];
  if (f.copier) q.push(`copier=${r.vals.copier ? 1 : 0}`);
  if (f.mouse) q.push(`mouse_left=${r.vals.mouse_left ? 1 : 0}`);
  return put_board(q);
}

/* ------------------------------------------------------------------ Звук */
/* Слой пользователя: 15 — полная, ступень 3 дБ, 0 — тишина. Программа на
 * «Векторе» приглушает поверх него своим слоем (порт 3Dh), до сброса машины.
 * Набор источников у rev5 — как у rev4 (hdl/mixer.v). */
async function sound_dialog() {
  if (!await load_state()) return;
  const f = board.features, s = board.settings, m = board.mix;
  const lv = Array.from({ length: 16 }, (_, i) => [15 - i, String(15 - i)]);
  const vol = (i, label) => m ? [{ t: 'choice', key: 'v' + i, label, lw: 26, options: lv }] : [];
  const items = [];
  if (f.ay) items.push({ t: 'check', key: 'd16', label: t('AY') });
  items.push(...vol(0, t('channel A')), ...vol(1, t('channel B')), ...vol(2, t('channel C')));
  if (f.vi53) items.push({ t: 'check', key: 'vi53', label: t('Timer') });
  items.push(...vol(3, t('volume')), ...vol(4, t('Speaker (PC0)')));
  if (f.pcm) items.push({ t: 'check', key: 'pcm', label: t('PCM') });
  items.push(...vol(5, t('left')), ...vol(6, t('right')), SAVE_CANCEL);
  const vals = { ...dev_vals(s, [16]), pcm: s.pcm !== 0, vi53: s.vi53 !== false && s.vi53 !== 0 };
  if (m) for (let i = 0; i < 7; i++) vals['v' + i] = m[i];
  const r = await dialog({ title: t('Sound'), w: 62, vals, items });
  if (r.button !== 'ok') return;
  const v = r.vals, q = [];
  if (f.ay) q.push(`dev_off=${dev_off_of(s, v, [16])}`);
  if (f.pcm) q.push(`pcm=${v.pcm ? 1 : 0}`);
  if (f.vi53) q.push(`vi53=${v.vi53 ? 1 : 0}`);
  if (m) for (let i = 0; i < 7; i++) q.push(`v${i}=${v['v' + i]}`);
  return put_board(q);
}

async function kd_save_dialog(n) {
  const r = await dialog({ title: t('Save quasi-disk %1', n === 1 ? '10h' : '11h'), w: 52, vals: { name: '' },
    items: [{ t: 'text', text: t('Changes go back to their images by themselves when enabled; here — now, or into a new image.') },
            { t: 'input', key: 'name', label: t('New image:'), width: 24 },
            { t: 'buttons', buttons: [{ label: t('~N~ow'), value: 'now', def: true }, { label: t('Save ~a~s'), value: 'as' }, { label: t('~C~ancel'), value: null }] }] });
  try {
    if (r.button === 'now') { rev5 = await core.json('/api/rev5/kd/save?n=' + n, 'POST'); await msg(t('Save quasi-disk %1', n === 1 ? '10h' : '11h'), t('saved')) }
    if (r.button === 'as') {
      let nm = r.vals.name.trim();
      if (!nm) return;
      if (!/\.edd$/i.test(nm)) nm += '.edd';
      rev5 = await core.json(`/api/rev5/kd/saveas?n=${n}&name=${encodeURIComponent(nm)}`, 'POST');
      await msg(t('Save quasi-disk %1', n === 1 ? '10h' : '11h'), t('saved as %1', nm));
    }
  } catch (e) { return error(why(e)) }
}

/* Образ на карте: что с ним сделать. */
async function sd_action(it) {
  const inroot = !ap().path.length;
  const opts = [];
  if (/\.fdd$/i.test(it.name) && !inroot) {
    if (rev5.hdd === 'folder') opts.push(['sys', t('System tracks of the HDD from it')]);
    opts.push(['vfdA', t('Into the virtual drive as A:')], ['vfdB', t('Into the virtual drive as B:')]);
    opts.push(['wrA', t('Write it onto the floppy in A:')], ['wrB', t('Write it onto the floppy in B:')]);
  }
  if (/\.edd$/i.test(it.name) && inroot) opts.push(['kd1', t('Quasi-disk 10h from it')], ['kd2', t('Quasi-disk 11h from it')]);
  if (dav_ok()) opts.push(['view', t('View')]);
  if (!opts.length) return;
  const k = await pick(it.name, opts, opts[0][0]);
  if (!k) return;
  const enc = encodeURIComponent;
  try {
    if (k === 'view') return view();
    if (k === 'sys') rev5 = await core.json('/api/rev5?sys=' + enc(it.name), 'POST');
    if (k === 'vfdA' || k === 'vfdB') rev5 = await core.json(`/api/rev5?vfd_letter=${k === 'vfdA' ? 1 : 2}&vfd=${enc(it.name)}`, 'POST');
    if (k === 'kd1' || k === 'kd2') rev5 = await core.json(`/api/rev5?${k}=${enc(it.name)}`, 'POST');
    if (k === 'wrA' || k === 'wrB') {
      if (!await ask(t('Floppy drive'), t('Write %1 onto the floppy in %2? It must be formatted for the Vector; what is on it is lost.', it.name, k === 'wrA' ? 'A:' : 'B:'), t('~W~rite'), 'error')) return;
      rev5 = await core.json(`/api/rev5/fdd/write?drive=${k === 'wrA' ? 0 : 1}&name=${enc(it.name)}`, 'POST');
      return job_watch();
    }
  } catch (e) { return error(why(e)) }
  sd_cache.clear();
  ap().refresh();
}

/* Живая дискета: снять образ или записать. */
async function floppy_job() {
  try { rev5 = await core.json('/api/rev5') } catch (e) { return error(why(e)) }
  const r = await dialog({ title: t('Floppy drive'), w: 56, vals: { d: 0, name: '' },
    items: [{ t: 'radio', key: 'd', label: t('Drive:'), options: [[0, 'A:'], [1, 'B:']] },
            { t: 'input', key: 'name', label: t('Image in fdd/:'), width: 28 },
            { t: 'text', text: t('Reading makes this image on the card; writing puts it on a floppy formatted for the Vector.') },
            { t: 'buttons', buttons: [{ label: t('~F~loppy → image'), value: 'snap', def: true },
                                      { label: t('~I~mage → floppy'), value: 'write' }, { label: t('~C~ancel'), value: null }] }] });
  if (!r.button) return;
  let nm = r.vals.name.trim();
  if (!nm) return error(t('name the image'));
  if (!/\.fdd$/i.test(nm)) nm += '.fdd';
  if (r.button === 'write' && !rev5.fdd.includes(nm)) return error(t('no %1 in fdd/', nm));
  if (r.button === 'snap' && rev5.fdd.includes(nm) && !await ask(t('Floppy drive'), t('%1 exists. Replace it?', nm), t('~R~eplace'))) return;
  try { rev5 = await core.json(`/api/rev5/fdd/${r.button}?drive=${r.vals.d}&name=${encodeURIComponent(nm)}`, 'POST') }
  catch (e) { return error(why(e)) }
  return job_watch();
}

async function job_watch() {
  const line = j => {
    if (j.state === 'run') return j.kind === 'snap' ? t('reading the floppy: cylinder %1 of %2', j.cyl, j.of || 80)
                                                    : t('writing the floppy: cylinder %1 of %2', j.cyl, j.of || 80);
    if (j.state === 'ok') return t('%1: done, %2 tracks', j.name, j.tracks);
    if (j.state === 'knocked') return t('%1: the Vector touched the drive, stopped — try again', j.name);
    if (j.state === 'busy') return t('%1: the Vector was using the drive, not started', j.name);
    if (j.state === 'error') return t('%1: failed at cylinder %2, side %3, sector %4 (status %5)', j.name,
                                      j.at[0], j.at[1], j.at[2], j.status.toString(16).padStart(2, '0'));
    return '';
  };
  await busy(t('Floppy drive'), async set => {
    while (rev5.job.state === 'run') {
      set(line(rev5.job), rev5.job.of ? rev5.job.cyl / rev5.job.of : -1);
      await new Promise(r => setTimeout(r, 1000));
      rev5 = await core.json('/api/rev5');
    }
  });
  const j = rev5.job;
  await msg(t('Floppy drive'), line(j), null, j.state === 'ok' ? undefined : 'error');
  sd_cache.clear();
  refresh_all();
}

/* ---------------------------------------------------- сеть, привод, обновление */
async function net_dialog() {
  const i = disk.info || {};
  if (rev5) try { rev5 = await core.json('/api/rev5') } catch (e) { return error(why(e)) }
  const items = [{ t: 'row', label: t('Signal'), value: i.rssi ? t('%1 dBm', i.rssi) : '—' },
                 { t: 'row', label: t('Firmware'), value: `${i.version || '?'} (${i.firmware || '?'})` },
                 { t: 'text', text: t('The scan takes a couple of seconds and holds the board.') }];
  if (rev5) items.push({ t: 'sep' },
    { t: 'text', text: t('The card as a network folder: Finder, Explorer, davfs2; only with its own name and password.') },
    { t: 'check', key: 'on', label: t('open the card over WebDAV'), disabled: !rev5.dav_ready && !rev5.dav_on },
    { t: 'input', key: 'u', label: t('User:    '), width: 24 },
    { t: 'input', key: 'p', label: t('Password:'), width: 24, password: true },
    { t: 'text', text: t('Basic over plain HTTP: the password travels in the clear, keep the board on your own network') },
    { t: 'text', text: rev5.dav_ready || rev5.dav_on ? t('address: %1', location.origin + '/dav/') : t('set a name and password first') });
  items.push({ t: 'buttons', buttons: [...(rev5 ? [{ label: t('~S~ave'), value: 'ok', def: true }] : []),
                                        { label: t('The ~a~ir'), value: 'air', def: !rev5 }, { label: t('The ~l~og'), value: 'log' },
                                        { label: t('~F~orget'), value: 'forget' }, { label: t('~C~lose'), value: null }] });
  const r = await dialog({ title: t('Network'), w: 64, items,
    vals: rev5 ? { on: !!rev5.dav_on, u: rev5.dav_user || '', p: '' } : {} });
  try {
    if (r.button === 'ok') {
      const enc = encodeURIComponent;
      if (r.vals.p) {
        if (!r.vals.u) return error(t('WebDAV needs both a user name and a password'));
        rev5 = await core.json(`/api/rev5?dav_user=${enc(r.vals.u)}&dav_pass=${enc(r.vals.p)}`, 'POST');
        const raw = r.vals.u + ':' + r.vals.p;
        try { sessionStorage.setItem('nc.dav', btoa(String.fromCharCode(...core.utf8(raw)))) } catch {}
      }
      if (!!r.vals.on !== !!rev5.dav_on) rev5 = await core.json(`/api/rev5?dav_on=${r.vals.on ? 1 : 0}`, 'POST');
      sd_cache.clear();
    }
    if (r.button === 'air' || r.button === 'log') {
      const text = await busy(t('Network'), async set => { set(t('asking the board…')); return (await core.api(r.button === 'air' ? '/api/wifi' : '/api/log')).text() });
      modal(new Viewer(r.button === 'air' ? t('The air') : t('The log'), core.utf8(text)));
    }
    if (r.button === 'forget') {
      if (!await ask(t('Network'), t('The board will raise its own network combolite-XXXX; it can be set up again only from a phone nearby or over the USB cable.'), t('~F~orget'), 'error')) return;
      await core.api('/api/wifi/forget', { method: 'POST' });
      await msg(t('Network'), t('The board forgot the network and restarts into setup: connect to its own network combolite-XXXX and open http://192.168.4.1/'));
    }
  } catch (e) { return error(why(e)) }
}

async function drive_dialog() {
  const i = disk.info || {};
  const mb = (i.sectors || 0) * (i.sector_size || 512) / 1048576;
  const r = await dialog({ title: t('Drive'), w: 58,
    items: [{ t: 'row', label: t('State'), value: t(i.drive || '?') },
            { t: 'row', label: t('Source'), value: i.model || '—' },
            { t: 'row', label: t('Serial'), value: i.serial || '—' },
            { t: 'row', label: t('Capacity'), value: t('%1 sectors', grp(i.sectors || 0)) + ` · ${t('%1 MB', mb.toFixed(1))}` },
            { t: 'row', label: t('Sector'), value: t('%1 bytes', i.sector_size || 512) },
            { t: 'row', label: t('Writes'), value: i.read_only ? t('refused — the board is read-only') : i.write_window ? t('allowed') : t('allowed — no lock at all') },
            { t: 'buttons', buttons: [{ label: t('~C~lose'), value: null, def: true }] }] });
}

async function update_dialog() {
  if (!upd || !upd.available) return msg(t('Update'), t('Nothing new in the release'));
  const i = disk.info || {};
  const items = [{ t: 'row', label: t('Published'), value: upd.version },
                 { t: 'row', label: t('Running now'), value: i.version || '—' },
                 { t: 'row', label: t('slot'), value: i.firmware || '—' }];
  if (upd.fpga) items.push({ t: 'row', label: t('FPGA'), value: t('will be reflashed') });
  items.push({ t: 'text', text: t('The board downloads it itself and checks the signature. The old firmware stays in the spare slot: if the new one does not start, the board comes back to it by itself.') });
  if (upd.fpga) items.push({ t: 'text', text: t('Flashing the FPGA restarts the computer: save what you are working on.') });
  items.push({ t: 'buttons', buttons: [{ label: t('~I~nstall and restart'), value: 'go' }, { label: t('~C~ancel'), value: null, def: true }] });
  const r = await dialog({ title: t('Update'), w: 60, items });
  if (r.button !== 'go') return;
  try {
    const res = await busy(t('Update'), async set => {
      set(upd.fpga ? t('downloading and flashing the FPGA… this takes a few minutes') : t('downloading… this takes a minute'));
      return (await core.api('/api/update/apply', { method: 'POST' })).json();
    });
    upd = null;
    if (res.reboot === 'required') { await core.board_post('/api/reboot'); await msg(t('Update'), t('installed — restarting the board')) }
    else await msg(t('Update'), t('installed'));
  } catch (e) { return error(why(e)) }
}

/* ----------------------------------------------------------- настройки NC */
function set_opt(k, v) {
  opt[k] = v;
  pref_set(k === 'lang' ? 'lang' : 'nc.' + k, typeof v === 'boolean' ? (v ? 1 : 0) : v);
  refresh_all();
}

/* Морды платы: какая откроется по её адресу, решает плата (/api/ui). */
const UIS = () => [[1, 'Norton Commander'], [2, 'Windows']];
const UI_PAGE = ['/win.html', '/nc.html', '/win.html'];

async function config() {
  const ui0 = disk.info && disk.info.ui !== undefined ? disk.info.ui : 1;
  const r = await dialog({ title: t('Configuration'), w: 52,
    vals: { colors: opt.colors, lang: opt.lang, hide: opt.hide, clock: opt.clock, keybar: opt.keybar, ui: ui0 },
    items: [{ t: 'radio', key: 'ui', label: t('Default UI:'), vertical: true, options: UIS() },
            { t: 'sep' },
            { t: 'radio', key: 'colors', label: t('Screen colors:'), vertical: true,
              options: [['color', t('Color')], ['bw', t('Black & White')], ['laptop', t('Laptop')]] },
            { t: 'radio', key: 'lang', label: t('Language:'), options: [['ru', 'Русский'], ['en', 'English']] },
            { t: 'sep' },
            { t: 'check', key: 'hide', label: t('Hide empty disks') },
            { t: 'check', key: 'clock', label: t('Clock') },
            { t: 'check', key: 'keybar', label: t('Key bar') },
            { t: 'buttons', buttons: [{ label: t('~O~K'), value: 'ok', def: true }, { label: t('~C~ancel'), value: null }] }],
    onchange: (v, k) => { if (k === 'colors') { opt.colors = v.colors } } });
  if (r.button !== 'ok') { opt.colors = pref_get('nc.colors', 'color'); return }
  for (const k of ['colors', 'lang', 'hide', 'clock', 'keybar']) set_opt(k, r.vals[k]);
  if (r.vals.ui !== ui0) {
    try { await core.json('/api/ui?n=' + r.vals.ui, 'POST'); disk.info.ui = r.vals.ui }
    catch (e) { return error(why(e)) }
    if (r.vals.ui !== 1 && await ask(t('Configuration'), t('The default UI is now %1. Go there now?', UIS().find(u => u[0] === r.vals.ui)[1]), t('~Y~es')))
      location.href = UI_PAGE[r.vals.ui];
  }
}

/* ---------------------------------------------------------------- справка */
function help() {
  const help = NC_HELP[opt.lang] || NC_HELP.en;
  const v = new Viewer(t('Help'), new Uint8Array(0));
  /* Описание переносится под своей колонкой, а не с начала строки. */
  v.build = w => help.flatMap(([title, rows]) => ['', ' ' + title, ' ' + '─'.repeat(title.length),
    ...rows.flatMap(([k, d]) => wrap(d, Math.max(10, w - 23)).map((l, i) => '  ' + pad(i ? '' : k, 21) + l))]);
  modal(v);
}

/* ------------------------------------------------------------- выход */
async function quit() {
  if (await ask(t('Norton Commander'), t('Leave NC for Windows?'), t('~Y~es'))) go_windows();
}
/* Windows — своей страницей: «/» отдаёт морду по умолчанию, а ею может быть сам NC. */
function go_windows() { location.href = '/win.html' }

/* ---------------------------------------------------- командная строка */
async function run_cmd() {
  const line = cmdline.trim();
  cmdline = '';
  if (!line) return;
  const [cmd, ...rest] = line.split(/\s+/);
  const arg = rest.join(' ');
  const c = cmd.toLowerCase();
  try {
    if (/^[a-z]+:$/i.test(line)) { const i = DRIVES.indexOf(line.slice(0, -1).toUpperCase()); if (i < 0) throw new Error(t('no drive %1', line)); ap().drive = DRIVES[i]; ap().path = []; ap().save(); ap().refresh(); if (DRIVES[i] === 'SD') sd_reread(); return }
    if (c === 'cd') {
      const d = parse_dest(arg.endsWith('\\') || !arg ? arg : arg + '\\', ap());
      const p = ap();
      p.drive = d.drive; p.path = d.path; p.cur = 0; p.sel.clear();
      if (p.drive === 'HDD' && p.path.length && !disk.dirs.has(p.path[0])) await core.read_dir(p.path[0]);
      p.refresh(); return;
    }
    if (c === 'vvod' || c === 'sbr') {
      if (!board || !board.features || !board.features.keys) throw new Error(t('the board cannot press the computer keys'));
      if (await ask(t('Computer'), c === 'vvod' ? t('Restart the Vector from ROM?') : t('Restart the Vector from RAM?'), t('~R~estart'), 'error'))
        { board = await core.json('/api/board/keys?k=' + c, 'POST'); if (c === 'vvod') fold_changed = false }
      return;
    }
    if (c === 'screen') return screen();
    if (c === 'label' && ap().drive === 'HDD' && ap().path.length) { await core.write_label(ap().path[0], arg); return }
    if (c === 'rescan' || c === 'reread') return reread();
    if (c === 'help') return help();
    if (c === 'cls') return;
    if (c === 'exit' || c === 'windows') return go_windows();
    if (c === 'ver') return msg('ComboLite', `NC · ${(disk.info && disk.info.version) || '?'}`);
    await msg(t('Error'), t('Bad command or file name'), null, 'error');
  } catch (e) { return error(why(e)) }
}

/* ----------------------------------------------------------- перечитать */
async function reread_panel(p) {
  if (p.drive === 'HDD') return reread();
  if (p.drive === 'SD') return sd_reread();
  p.refresh();
}

async function reread() {
  await core.board_forget();
  core.forget_cache();
  try { await load_disk(true) } catch (e) { return error(why(e)) }
}

async function load_disk(rescan) {
  /* Винт — только папка дискет /fdd на карте (fw/hdd_fold.c). Плата без неё
   * (старая прошивка, нет карты или дискет) — вместо винта объяснение. */
  disk.fold = null;
  await core.load_info();             /* винт мог появиться: карта, папка, прошивка */
  no_hdd = await core.hdd_why();
  if (no_hdd) { disk.geom = null; refresh_all(); draw(); return }
  /* список дискет платы (Ctrl-R — пересобрать его из папки) */
  await core.fold_load(!!rescan);
  await core.load_geom();
  scanning = t('labels…');
  refresh_all(); draw();
  await core.load_labels();
  refresh_all(); draw();
  await core.scan_all((d, of) => { scanning = t('reading %1 of %2', d, of); refresh_all(); draw() });
  scanning = '';
  /* Открытые дискеты — заново. */
  for (const p of P) if (p.drive === 'HDD' && p.path.length && !disk.dirs.has(p.path[0])) p.path = [];
  refresh_all(); draw();
  await watch();
  if (fold() && core.job_saved() && !stack.length) await fold_resume().catch(e => error(why(e)));
}

/* -------------------------------------------------------- опрос платы */
async function watch() {
  if (!disk.info || document.hidden) return;
  try { disk.info = await core.json('/api/info') } catch { return }
  if (disk.info.vector_touched && !touched_said && !stack.length) {
    touched_said = true;
    if (await ask(t('The Vector touched the disk'), t('The Vector wrote to the disk itself — what you see may be stale. Reread?'), t('~R~eread')))
      { touched_said = false; await reread() }
  }
  if (!disk.info.vector_touched) touched_said = false;
  draw();
}

/* ---------------------------------------------------------- вход, настройка */
/* Секрет — в настоящем поле пароля поверх нарисованного (nc.html, #login):
 * его заполняет 1Password и ему подобные, как поле «Плиток». Набор с
 * клавиатуры идёт туда же, NC только рисует звёздочки. */
function login_place() {
  const e = login_dlg && login_dlg.edit.s && login_dlg.edit.s.rect;
  if (!e || stack[stack.length - 1] !== login_dlg) { login_form.hidden = true; return }
  const r = host.getBoundingClientRect();
  Object.assign(login_form.style, { left: r.left + e.x * 8 * K + 'px', top: r.top + e.y * 16 * K + 'px',
                                    width: e.w * 8 * K + 'px', height: 16 * K + 'px' });
  if (login_form.hidden) { login_form.hidden = false; pw.focus({ preventScroll: true }) }
}
function login_sync() {
  if (!login_dlg) return;
  login_dlg.vals.s = pw.value;
  login_dlg.edit.s.pos = pw.value.length;
  login_dlg.focus_it(login_dlg.spec.items.find(i => i.key === 's'));
  draw();
}
pw.addEventListener('input', login_sync);
pw.addEventListener('change', login_sync);
login_form.addEventListener('submit', e => {       /* Enter или 1Password «заполнить и войти» */
  e.preventDefault();
  if (!login_dlg) return;
  login_sync();
  login_dlg.press({ value: 'ok' });
});

async function login_dialog(why_) {
  for (;;) {
    const dlg_spec = { title: t('Sign in'), w: 56, focus: 's', vals: { s: '' },
      items: [{ t: 'text', text: t('The board secret — printed to its console on first start. Needed once: the session key is derived from it and lives until this tab is closed.') },
              ...(why_ ? [{ t: 'text', text: why_, attr: th().err.body }] : []),
              { t: 'input', key: 's', label: t('Secret:'), width: 40, password: true, max: 64 },
              { t: 'buttons', buttons: [{ label: t('~S~ign in'), value: 'ok', def: true }, { label: t('~W~indows'), value: 'win' }] }] };
    const r = await new Promise(res => {
      const d = new Dialog(th(), { pick, ...dlg_spec }, v => { unmodal(d); res(v) });
      login_dlg = d; pw.value = '';
      modal(d);
    });
    login_dlg = null; pw.value = ''; login_form.hidden = true;
    if (r.button === 'win') return go_windows();
    if (r.button !== 'ok') continue;
    try { await core.login(r.vals.s.trim()); return } catch (e) { why_ = e.message }
  }
}

async function setup_screen(d) {
  let nets = [];
  const look = async () => { try { nets = await (await fetch('/api/setup/nets')).json() } catch { nets = [] } };
  await busy(t('Set up the board'), async set => { set(t('looking around…')); await look() });
  for (;;) {
    const opts = nets.map(n => [n.ssid, `${pad(n.ssid, 28)} ${t('%1 dBm', n.rssi)}${n.secure ? '' : ' ' + t('open')}`]);
    const items = [{ t: 'text', text: t('The board could not join a network, so it put up its own. Pick yours and give the password — it is stored on the board, not here.') }];
    if (d.secret) items.push({ t: 'text', text: t('Write down the board secret — you will need it to sign in, and it is shown only now: %1', d.secret), attr: th().err.body });
    items.push(opts.length ? { t: 'list', key: 'n', options: opts, height: Math.min(8, opts.length) } : { t: 'text', text: t('nothing in the air') });
    items.push({ t: 'input', key: 'p', label: t('Password:'), width: 30, password: true });
    items.push({ t: 'buttons', buttons: [{ label: t('~J~oin'), value: 'join', def: true }, { label: t('~L~ook again'), value: 'look' }] });
    items.splice(items.length - 1, 0, { t: 'radio', key: 'ui', label: t('Default UI:'), options: UIS() });
    const r = await dialog({ title: t('Set up the board'), w: 64, vals: { n: opts.length ? opts[0][0] : '', p: '', ui: 1 }, items });
    if (r.button === 'look' || !r.button) { await busy(t('Set up the board'), async set => { set(t('looking around…')); await look() }); continue }
    if (!r.vals.n) continue;
    try { await fetch('/api/setup/join', { method: 'POST', body: JSON.stringify({ ssid: r.vals.n, pass: r.vals.p, ui: String(r.vals.ui) }) }) } catch {}
    await msg(t('Saved'), t('The board is restarting and joining “%1”. It will get its address from your router — look for it there, or plug the board in and read the log. This page is served by the board itself and will stop answering.', r.vals.n)
              + (d.secret ? '\n\n' + t('the secret') + ': ' + d.secret : ''));
    return;
  }
}

/* -------------------------------------------------------------- запуск */
core.hooks.on_login_lost = () => { lost = true };
let lost = false;

async function boot() {
  try {
    const r = await fetch('/api/setup');
    if (r.ok) { const d = await r.json(); if (d.setup) return setup_screen(d) }
  } catch { /* не в настройке */ }
  for (;;) {
    try { await core.load_info(); break }
    catch (e) {
      if (e.status === 401 || lost) { lost = false; await login_dialog(); continue }
      await error(why(e));
      await new Promise(r => setTimeout(r, 3000));
    }
  }
  draw();
  setInterval(watch, 5000);
  setInterval(() => { if (opt.clock) draw() }, 15000);
  document.addEventListener('visibilitychange', () => { if (!document.hidden) watch() });
  core.json('/api/board').then(b => { board = b; draw() }).catch(() => {});
  core.json('/api/update').then(u => { upd = u; draw() }).catch(() => {});
  core.json('/api/rev5').then(r => { rev5 = r; refresh_all(); draw() }).catch(() => {});
  core.json('/api/soft').then(l => { soft = Array.isArray(l) ? l : [] }).catch(() => {});
  await core.board_forget();
  try { await load_disk() } catch (e) { error(why(e)) }
}

/* --------------------------------------------------------------- события */
fit();
single = scr.cols < 80;
addEventListener('resize', () => { fit(); single = scr.cols < 80; draw() });

const kbd = document.getElementById('kbd');
addEventListener('keydown', e => {
  if (e.isComposing) return;
  if (e.target === pw && !/^(Tab|Escape)$/.test(e.key)) return;     /* секрет набирается в настоящем поле */
  const k = key_name(e);
  if (!k || k === 'C-v' || k === 'C-c' || k === 'C-x') return;
  /* Набор с экранной клавиатуры телефона приходит как 'Unidentified' — его
     ловит input ниже; здесь только настоящие клавиши. */
  if (on_key(k, e)) e.preventDefault();
});
kbd.addEventListener('input', e => {
  const s = kbd.value; kbd.value = '';
  if (!s) return;
  const w = stack[stack.length - 1];
  if (w && w.text) { w.text(s); draw() }
  else { cmdline += s; draw() }
});
addEventListener('paste', e => {
  const s = (e.clipboardData && e.clipboardData.getData('text')) || '';
  const w = stack[stack.length - 1];
  if (w && w.text) { w.text(s); draw(); e.preventDefault() }
});
host.addEventListener('mousedown', e => { e.preventDefault(); on_mouse(e, 'down'); kbd_focus() });
host.addEventListener('mouseup', e => { const w = stack[stack.length - 1]; if (w && w.mouse) { const c = cell(e); w.mouse(c.x, c.y, 'up'); draw() } });
host.addEventListener('dblclick', e => { const w = stack[stack.length - 1]; if (w && w.mouse) { const c = cell(e); w.mouse(c.x, c.y, 'dbl'); draw() } });
host.addEventListener('contextmenu', e => e.preventDefault());
host.addEventListener('wheel', e => {
  e.preventDefault();
  const w = stack[stack.length - 1];
  if (w && w.key && w instanceof Viewer) { w.key(e.deltaY > 0 ? 'Down' : 'Up'); w.key(e.deltaY > 0 ? 'Down' : 'Up'); draw(); return }
  on_mouse(e, 'wheel');
}, { passive: false });

/* Файлы, брошенные на страницу, — в PC:. */
addEventListener('dragover', e => e.preventDefault());
addEventListener('drop', e => { e.preventDefault(); if (e.dataTransfer.files.length) add_pc_files([...e.dataTransfer.files]) });

/* Экранная клавиатура телефона появляется только у поля ввода: держим фокус
 * на невидимом поле, пока открыт диалог с вводом. */
function kbd_focus() {
  const w = stack[stack.length - 1];
  if (w && w === login_dlg) { pw.focus({ preventScroll: true }); return }
  const typing = w instanceof Dialog && w.cur() && w.cur().it.t === 'input';
  if (typing || !matchMedia('(pointer: coarse)').matches) kbd.focus({ preventScroll: true });
}

document.fonts.load('16px IBMVGA').catch(() => {}).finally(() => { refresh_all(); draw(); boot() });

window.nc = { P, disk, core, draw, t, zipbox, pcfiles };
