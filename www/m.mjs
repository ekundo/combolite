/* Мобильная морда платы (www/m.html, адрес /m).
 *
 * То же, что умеют настольные: винт (дискеты, области, файлы), карта SD,
 * экран и звук «Вектора», настройки платы, сеть, обновление. Раскладка —
 * под палец: шапка, список, вкладки внизу; меню и диалоги — листы снизу.
 * Касание открывает, долгое касание — выбор нескольких, «⋮» в строке —
 * действия с ней.
 *
 * Одна и та же на rev4 (main) и rev5: что умеет плата, морда узнает у нее
 * самой. rev5 — отвечает /api/rev5 (квазидиски из образов, виртуальный
 * дисковод, WebDAV); rev4 — /api/rev5 нет, в /api/info есть uis;
 * проигрыватель, строка состояния и прочее — по board.features.
 *
 * Пишет сразу, как NC и Windows (nc_core.mjs): подтверждение — там, где
 * теряется содержимое. Карта — через /api/sd/* (есть на обеих платах),
 * WebDAV не нужен.
 */
import { h, render } from 'preact';
import { useState, useEffect, useRef } from 'preact/hooks';
import htm from 'htm';
import * as core from '/nc_core.mjs';
import { Layout, USER_MAX, LAB_LEN, koi8, dir_stats, split_name } from '/disk.mjs';
import { zip } from '/zip.mjs';
import { Mirror, toggle_full } from '/vscreen.mjs';
import { M_RU, M_FORMS, ru_plural, LANGS } from '/m_i18n.mjs';

const html = htm.bind(h);
const { disk } = core;
const hf = core.hf;

/* ------------------------------------------------------------ привычки */
const PREF = 'combolite.';
const pref_get = (k, d) => { try { const v = localStorage.getItem(PREF + k); return v === null ? d : v } catch { return d } };
const pref_set = (k, v) => { try { v === null ? localStorage.removeItem(PREF + k) : localStorage.setItem(PREF + k, String(v)) } catch {} };

const st = {
  lang: LANGS[pref_get('lang', '')] ? pref_get('lang', '') : (/^ru\b/i.test(navigator.language || '') ? 'ru' : 'en'),
  theme: pref_get('m.theme', 'system'),
  tab: 'files', page: null,                       /* page — раздел настроек */
  loc: { d: 'pc', p: [] },
  sel: new Set(), selmode: false, q: null,
  sort: { k: 'name', up: true },
  clip: null, dlg: null, prog: null, toasts: [],
  login: false, setup: null, ready: false,
};
let bump = () => {};

export function t(en, ...a) {
  let out = en;
  if (st.lang === 'ru' && M_RU[en] !== undefined) out = M_RU[en];
  return a.length ? out.replace(/%(\d)/g, (_, i) => a[i - 1]) : out;
}
const plural = (k, one, many) => {
  const forms = M_FORMS[one];
  return st.lang === 'ru' && forms ? `${k} ${ru_plural(k, forms)}` : `${k} ${k === 1 ? one : many}`;
};
const why = e => e && e.key
  ? t(e.key, ...e.args.map(a => a && a.one !== undefined ? plural(a.n, a.one, a.many) : a))
  : e && e.status === 409 ? t('the Vector is working with the disk — try again in a moment')
  : String(e && e.message || e);
const num = n => n.toString(16).toUpperCase().padStart(4, '0');
const kb = n => n === undefined ? '' : n < 1024 ? t('%1 bytes', n) : n < 1048576 ? t('%1 KB', Math.ceil(n / 1024))
                                       : t('%1 MB', (n / 1048576).toFixed(1));

function wear_theme() {
  const dark = st.theme === 'dark' || (st.theme === 'system' && matchMedia('(prefers-color-scheme: dark)').matches);
  document.documentElement.dataset.theme = dark ? 'dark' : 'light';
}

/* ---------------------------------------------------------------- значки */
const S = (d, sz = 24) => html`<svg width=${sz} height=${sz} viewBox="0 0 24 24" fill="none" stroke="currentColor"
  stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">${d}</svg>`;
const I = {
  back: S(html`<path d="M15 5l-7 7 7 7"/>`),
  close: S(html`<path d="M6 6l12 12M18 6L6 18"/>`),
  search: S(html`<circle cx="11" cy="11" r="6"/><path d="m16 16 4 4"/>`),
  more: S(html`<circle cx="12" cy="5.5" r="1.3"/><circle cx="12" cy="12" r="1.3"/><circle cx="12" cy="18.5" r="1.3"/>`),
  plus: S(html`<path d="M12 5v14M5 12h14"/>`, 26),
  chev: S(html`<path d="m9 6 6 6-6 6"/>`, 18),
  copy: S(html`<rect x="8" y="8" width="11" height="12" rx="2"/><path d="M5 15V6c0-1.1.9-2 2-2h8"/>`),
  cut: S(html`<circle cx="6.5" cy="17.5" r="2.5"/><circle cx="17.5" cy="17.5" r="2.5"/><path d="M8.5 15.5 18 4M15.5 15.5 6 4"/>`),
  paste: S(html`<rect x="5" y="4" width="14" height="17" rx="2"/><path d="M9 4V3h6v1"/>`),
  del: S(html`<path d="M4 7h16M9.5 7V4.5h5V7M6.5 7l.9 13h9.2l.9-13"/>`),
  rename: S(html`<path d="M4 20h16M15 5l3 3-9 9H6v-3z"/>`),
  down: S(html`<path d="M12 3v12M7 10.5 12 15l5-4.5M4 20h16"/>`),
  upl: S(html`<path d="M12 15V3M7 7.5 12 3l5 4.5M4 20h16"/>`),
  props: S(html`<circle cx="12" cy="12" r="8"/><path d="M12 11v5M12 8h.01"/>`),
  view: S(html`<path d="M2.5 12S6 5.5 12 5.5 21.5 12 21.5 12 18 18.5 12 18.5 2.5 12 2.5 12z"/><circle cx="12" cy="12" r="2.5"/>`),
  newf: S(html`<path d="M3 7c0-1.1.9-2 2-2h4l2 2h8c1.1 0 2 .9 2 2v8c0 1.1-.9 2-2 2H5c-1.1 0-2-.9-2-2zM12 10v6M9 13h6"/>`),
  check: S(html`<path d="M4 12.5l5 5L20 6.5"/>`),
  sort: S(html`<path d="M7 4v16M4 17l3 3 3-3M13 6h7M13 11h5M13 16h3"/>`),
  reload: S(html`<path d="M20 12a8 8 0 1 1-2.3-5.7M20 4v4.5h-4.5"/>`),
  swap: S(html`<path d="M7 4 3 8l4 4M3 8h14M17 20l4-4-4-4M21 16H7"/>`),
  move: S(html`<path d="M12 3v18M8 7l4-4 4 4M8 17l4 4 4-4"/>`),
  zip: S(html`<path d="M6 3h8l4 4v14H6zM11 5v1.5M11 8v1.5M11 11v1.5M10 14h2v3h-2z"/>`),
  fmt: S(html`<path d="M4 20h16M6 16 16 6l3 3-10 10H6z"/>`),
  disk: S(html`<path d="M5 3h12l3 3v13c0 1.1-.9 2-2 2H6c-1.1 0-2-.9-2-2V4c0-.6.4-1 1-1zM8 3v5h7V3M7 14h10v7H7z"/>`),
  sel: S(html`<rect x="4" y="4" width="16" height="16" rx="3"/><path d="M8 12l3 3 5-6"/>`),
  /* вкладки */
  files: S(html`<path d="M3 7c0-1.1.9-2 2-2h4l2 2h8c1.1 0 2 .9 2 2v8c0 1.1-.9 2-2 2H5c-1.1 0-2-.9-2-2z"/>`, 26),
  screen: S(html`<rect x="2.5" y="4" width="19" height="13" rx="2"/><path d="M8 21h8M12 17v4"/>`, 26),
  gear: S(html`<circle cx="12" cy="12" r="3"/><path d="M12 2.5v3M12 18.5v3M2.5 12h3M18.5 12h3M5.3 5.3l2.1 2.1M16.6 16.6l2.1 2.1M5.3 18.7l2.1-2.1M16.6 7.4l2.1-2.1"/>`, 26),
};
/* Крупные значки строк: папка, дискета, накопитель, файл по роду. */
const big = (kind, s = 32) => {
  if (kind === 'folder') return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><path d="M1.5 5.5c0-.8.6-1.5 1.5-1.5h4.4l1.8 1.8H17c.8 0 1.5.7 1.5 1.5V15c0 .8-.7 1.5-1.5 1.5H3c-.9 0-1.5-.7-1.5-1.5z" fill="var(--folder)"/><path d="M1.5 8h17v7c0 .8-.7 1.5-1.5 1.5H3c-.9 0-1.5-.7-1.5-1.5z" fill="var(--folder2)"/></svg>`;
  if (kind === 'floppy') return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><path d="M3 2.5h11.5l2.5 2.5v11.5c0 .6-.4 1-1 1H3c-.6 0-1-.4-1-1v-13c0-.6.4-1 1-1z" fill="var(--floppy)"/><rect x="5.5" y="2.5" width="8" height="5" rx=".5" fill="#dfe8f5"/><rect x="10.8" y="3.3" width="1.6" height="3.4" fill="var(--floppy)"/><rect x="4.5" y="10.5" width="11" height="6" rx=".6" fill="#ffffff"/></svg>`;
  if (kind === 'drive') return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><rect x="1.5" y="6" width="17" height="8" rx="1.5" fill="#8a96a5"/><rect x="1.5" y="10" width="17" height="4" rx="1.5" fill="#6e7a89"/><circle cx="15" cy="12" r="1" fill="#7ee07e"/></svg>`;
  if (kind === 'sd') return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><path d="M5 2h8l3 3v12c0 .6-.4 1-1 1H5c-.6 0-1-.4-1-1V3c0-.6.4-1 1-1z" fill="#3b4652"/><path d="M7 2v3M9 2v3M11 2v3M13 2v3" stroke="#d9b44a" stroke-width="1"/></svg>`;
  const tint = { exe: '#2f7d32', text: '#3a6fb0', basic: '#8a4fbf', asm: '#b06a1f', image: '#c0392b', arch: '#7a6a3a', music: '#c2185b' }[kind] || 'var(--file)';
  return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><path d="M4 1.5h8l4 4v12c0 .6-.4 1-1 1H4c-.6 0-1-.4-1-1v-15c0-.6.4-1 1-1z" fill="var(--card2)" stroke="var(--line2)"/><path d="M12 1.5v4h4" fill="none" stroke="var(--line2)"/><rect x="5" y="11" width="10" height="4.5" rx="1" fill=${tint}/></svg>`;
};

const ext_of = n => { const i = n.lastIndexOf('.'); return i > 0 ? n.slice(i + 1).toUpperCase() : '' };
const KINDS = { COM: 'exe', EXE: 'exe', TXT: 'text', DOC: 'text', HLP: 'text', ME: 'text', BAS: 'basic', ASM: 'asm',
                MAC: 'asm', FDD: 'image', EDD: 'image', ZIP: 'arch', ARC: 'arch', LZH: 'arch', PCK: 'arch',
                MP3: 'music', WAV: 'music', MOD: 'music' };
const file_kind = n => KINDS[ext_of(n)] || 'file';
const type_of = it => {
  if (it.kind === 'floppy') return t('Disk');
  if (it.kind === 'area') return t('User area');
  if (it.dir) return t('Folder');
  const e = ext_of(it.name);
  return ({ COM: t('Program'), EXE: t('Program'), TXT: t('Text document'), DOC: t('Text document'),
            BAS: t('BASIC program'), ASM: t('Assembler source'), FDD: t('Disk image'), EDD: t('Quasi-disk image') })[e]
    || (e ? t('%1 file', e) : t('File'));
};
const icon_of = it => it.kind === 'floppy' ? 'floppy' : it.kind === 'drive' ? (it.d === 'sd' ? 'sd' : 'drive')
                    : it.dir ? 'folder' : file_kind(it.name);

/* ----------------------------------------------------------- плата и карта */
let rev5 = null, board = null, upd = null, soft = [];
let card = false;                      /* у платы есть /api/sd и карта в ней */
let no_hdd = '', scanning = '';
const is_rev4 = () => !!(disk.info && disk.info.uis !== undefined);
const sd_name = () => rev5 && rev5.label ? rev5.label : t('SD card');

/* Имя в запрос к /api/sd: знаки до FFh — байтами (%XX), как их отдала
 * плата (FatFs в CP437); шире байта — такого имени на карте не бывает. */
const enc_name = name => [...name].map(c => {
  const k = c.charCodeAt(0);
  if (k > 0xFF) throw new Error(t('a file name on the card takes Latin letters, digits, “.”, “-” and “_”'));
  return /[A-Za-z0-9._~-]/.test(c) ? c : '%' + k.toString(16).toUpperCase().padStart(2, '0');
}).join('');
const sd_path = rel => '/' + String(rel).split('/').filter(Boolean).map(enc_name).join('/');
let SD_PATH_MAX = 95;

/* Имя для карты: кириллица — латиницей (как хвосты имен дискет), прочее —
 * «_», расширение цело. FatFs платы держит имена в CP437. */
function card_name(name, max) {
  const i = name.lastIndexOf('.');
  const ext = i > 0 ? '.' + name.slice(i + 1).replace(/[^A-Za-z0-9]/g, '') : '';
  const stem0 = i > 0 ? name.slice(0, i) : name;
  let stem = /^[A-Za-z0-9._-]+$/.test(stem0) ? stem0 : hf.tail_of(stem0);
  stem = stem.replace(/^[_.]+|[_.]+$/g, '') || 'file';
  return stem.slice(0, (max || 80) - ext.length) + ext;
}

const sd_cache = new Map(), sd_loading = new Set();
async function sd_ls(rel) {
  const j = await core.json('/api/sd/ls?path=' + sd_path(rel));
  if (j.max > 0) SD_PATH_MAX = j.max;
  return j.ok ? j.items : null;
}
async function sd_load(p) {
  const key = p.join('/');
  if (sd_loading.has(key)) return;
  sd_loading.add(key);
  try { sd_cache.set(key, ((await sd_ls(key)) || []).filter(e => !e.name.startsWith('.'))) }
  catch (e) { sd_cache.set(key, []); toast(why(e), 'err') }
  finally { sd_loading.delete(key); bump() }
}
async function sd_reread() {
  sd_cache.clear();
  try { rev5 = await core.json('/api/rev5') } catch {}
  bump();
}
/* Что за образ на карте: системные дорожки, виртуальный дисковод, квазидиск. */
function sd_tag(p, name) {
  if (!rev5) return '';
  const tags = [];
  if (!p.length) { if (name === rev5.kd1) tags.push(t('QD 10h')); if (name === rev5.kd2) tags.push(t('QD 11h')) }
  else if (p[0] === 'fdd' && p.length === 1) {
    if (name === rev5.sys) tags.push(t('system'));
    if (rev5.vfd_letter && name === rev5.vfd) tags.push(t('virtual drive %1', rev5.vfd_letter === 1 ? 'A:' : 'B:'));
  }
  return tags.join(', ');
}

/* ---------------------------------------------------------------- места
 * loc: { d: 'pc' | 'hdd' | 'sd', p: [...] }. На винте p = [дискета] или
 * [дискета, AREA + область]. */
const AREA = 0x100;
const same_loc = (a, b) => a.d === b.d && a.p.length === b.p.length && a.p.every((x, i) => x === b.p[i]);
const disk_name = n => { const lab = disk.labels.get(n); return lab ? `${lab} (${num(n)})` : t('Disk %1', num(n)) };
const loc_name = (d, p) => {
  if (d === 'pc') return t('This board');
  if (d === 'hdd' && !p.length) return t('ComboLite HD');
  if (d === 'sd' && !p.length) return sd_name();
  const last = p[p.length - 1];
  if (d === 'hdd') return p.length === 2 ? 'USER' + (last - AREA) : disk_name(last);
  return last;
};
const virt_areas = new Map();

function list(loc) {
  const { d, p } = loc;
  if (d === 'pc') {
    const out = [{ key: 'd:hdd', kind: 'drive', d: 'hdd', dir: true, name: t('ComboLite HD') }];
    if (card) out.push({ key: 'd:sd', kind: 'drive', d: 'sd', dir: true, name: sd_name() });
    return out;
  }
  if (d === 'hdd') {
    if (!disk.geom) return [];
    if (!p.length) {
      const out = [];
      for (let n = 1; n <= disk.geom.floppies; n++) {
        const raw = disk.dirRaw.get(n);
        const ds = raw ? dir_stats(raw) : null;
        out.push({ key: 'f:' + n, kind: 'floppy', n, dir: true, name: disk_name(n),
                   sortn: n, size: ds ? ds.used_blocks * 2048 : undefined, free: ds ? ds.free_blocks * 2048 : undefined,
                   files: (disk.dirs.get(n) || []).length, bad: disk.bad.get(n) });
      }
      return out;
    }
    const n = p[0], u = p.length > 1 ? p[1] - AREA : 0;
    const cat = disk.dirs.get(n) || [];
    const out = [];
    if (p.length === 1) {
      const areas = new Set(cat.filter(f => f.user).map(f => f.user));
      for (const a of (virt_areas.get(n) || [])) areas.add(a);
      for (const a of areas) {
        const fs = cat.filter(f => f.user === a);
        out.push({ key: 'a:' + a, kind: 'area', n, user: a, dir: true, name: 'USER' + a, sortn: a,
                   size: fs.reduce((s, f) => s + f.size, 0), files: fs.length });
      }
    }
    for (const f of cat.filter(f => f.user === u))
      out.push({ key: 'u:' + f.raw, kind: 'file', n, user: u, f, name: f.name, size: f.size,
                 attrs: [f.ro && 'R/O', f.sys && 'SYS'].filter(Boolean).join(' ') });
    return out;
  }
  if (d === 'sd') {
    const key = p.join('/');
    if (!sd_cache.has(key)) { sd_load(p); return [] }
    return sd_cache.get(key).map(e => ({ key: 's:' + e.name, kind: e.dir ? 'sddir' : 'sdfile', dir: e.dir, name: e.name,
                                        size: e.dir ? undefined : e.size, path: (key ? key + '/' : '') + e.name, attrs: sd_tag(p, e.name) }));
  }
  return [];
}

function mask_rx(m) {
  const s = m.includes('*') || m.includes('?') ? m : '*' + m + '*';
  return new RegExp('^' + s.replace(/[.+^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '.*').replace(/\?/g, '.') + '$', 'i');
}
/* Поиск: в корне винта — по всем дискетам сразу, иначе — в этой папке. */
function shown_items() {
  const q = (st.q || '').trim();
  if (!q) return sorted(list(st.loc));
  const rx = mask_rx(q);
  if (st.loc.d === 'hdd' && !st.loc.p.length && disk.geom) {
    const out = [];
    for (let n = 1; n <= disk.geom.floppies; n++) {
      const lab = disk.labels.get(n) || '';
      if (lab && rx.test(lab)) out.push(...list({ d: 'hdd', p: [] }).filter(x => x.n === n));
      for (const f of (disk.dirs.get(n) || []))
        if (rx.test(f.name)) out.push({ key: `x:${n}:${f.user}:${f.raw}`, kind: 'file', n, user: f.user, f, name: f.name,
                                        size: f.size, where: `${num(n)}${f.user ? '\\USER' + f.user : ''}`,
                                        attrs: [f.ro && 'R/O', f.sys && 'SYS'].filter(Boolean).join(' ') });
    }
    return sorted(out);
  }
  return sorted(list(st.loc).filter(x => rx.test(x.name)));
}
function sorted(items) {
  const { k, up } = st.sort;
  const by = {
    /* Карта — по алфавиту без учета регистра, как список дискет у платы
       (0009 раньше 000A); файлы дискет — с числами по-человечески. */
    name: (a, b) => (a.sortn !== undefined && b.sortn !== undefined ? a.sortn - b.sortn
      : a.path !== undefined ? hf.fold_cmp(a.name, b.name) : a.name.localeCompare(b.name, 'en', { numeric: true })),
    type: (a, b) => type_of(a).localeCompare(type_of(b)) || a.name.localeCompare(b.name),
    size: (a, b) => (a.size || 0) - (b.size || 0),
    free: (a, b) => (a.free || 0) - (b.free || 0),
  }[k] || (() => 0);
  const dirs = items.filter(x => x.dir).sort(by), files = items.filter(x => !x.dir).sort(by);
  if (!up) { dirs.reverse(); files.reverse() }
  return [...dirs, ...files];
}

/* -------------------------------------------------------------- переходы
 * Кнопка «назад» телефона (Android, жест): пока есть что закрыть — лист,
 * выбор, поиск, раздел настроек, папку, — в истории браузера лежит одна
 * запись-сторож. «Назад» снимает ее, морда закрывает верхнее и, если
 * закрывать еще есть что, кладет сторожа снова. Одна запись, а не по записи
 * на шаг: снимать свои записи из кода (history.back) пришлось бы
 * асинхронно, и новый лист, открытый сразу за закрытым, с этим гонялся бы. */
let guard = false;
const backable = () => !!(st.dlg || st.selmode || st.q !== null || (st.tab === 'more' && st.page)
                          || (st.tab === 'files' && st.loc.d !== 'pc'));
function sync_guard() {
  if (guard || !backable()) return;
  try { history.pushState({ m: 1 }, ''); guard = true } catch {}
}
function back_action() {
  if (st.dlg) return st.dlg.close(null);
  if (st.selmode) return end_sel();
  if (st.q !== null) { st.q = null; return bump() }
  if (st.tab === 'more' && st.page) { st.page = null; return bump() }
  if (st.tab === 'files' && st.loc.d !== 'pc') return go_up();
}
addEventListener('popstate', () => { guard = false; back_action(); sync_guard() });
const ui_back = () => back_action();

function go(loc) {
  st.loc = loc; st.sel.clear(); st.selmode = false; st.q = null;
  if (loc.d === 'hdd' && loc.p.length && !disk.dirs.has(loc.p[0]))
    core.read_dir(loc.p[0]).then(bump, e => toast(why(e), 'err'));
  bump();
  const pg = document.querySelector('.page');
  if (pg) pg.scrollTop = 0;
}
function go_up() {
  const { d, p } = st.loc;
  if (d === 'pc') return;
  go(p.length ? { d, p: p.slice(0, -1) } : { d: 'pc', p: [] });
}
const loc_of = it => it.kind === 'drive' ? { d: it.d, p: [] }
  : it.kind === 'floppy' ? { d: 'hdd', p: [it.n] }
  : it.kind === 'area' ? { d: 'hdd', p: [it.n, AREA + it.user] }
  : it.kind === 'sddir' ? { d: 'sd', p: it.path.split('/') } : null;

function open(it) {
  if (!it) return;
  if (it.kind === 'floppy' && it.bad) return toast(it.bad, 'err');
  const l = loc_of(it);
  if (l) return go(l);
  if (it.kind === 'file' && it.where) return go({ d: 'hdd', p: it.user ? [it.n, AREA + it.user] : [it.n] });
  return item_sheet(it);
}

/* ---------------------------------------------------------------- листы */
function dialog(render) {
  return new Promise(res => {
    st.dlg = { render, close: v => { st.dlg = null; bump(); res(v) } };
    bump();
  });
}
const Sheet = ({ title, children, foot }) => html`<div class="grab"></div>
  <div class="sb">${title && html`<h2>${title}</h2>`}${children}</div>${foot && html`<div class="sf">${foot}</div>`}`;
function confirm({ title, text, ok, danger, cancel }) {
  return dialog(close => html`<${Sheet} title=${title} foot=${html`
      <button class="btn" onClick=${() => close(false)}>${cancel || t('Cancel')}</button>
      <button class=${'btn ' + (danger ? 'danger' : 'pri')} onClick=${() => close(true)}>${ok || t('OK')}</button>`}>
    <div>${text}</div></${Sheet}>`);
}
const alert_ = (title, text) => dialog(close => html`<${Sheet} title=${title}
  foot=${html`<button class="btn pri" onClick=${() => close()}>${t('OK')}</button>`}>
  <div style="white-space:pre-wrap">${text}</div></${Sheet}>`);
function prompt({ title, label, value, note, max, password }) {
  let v = value || '';
  return dialog(close => html`<${Sheet} title=${title} foot=${html`
      <button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button>
      <button class="btn pri" onClick=${() => close(v)}>${t('OK')}</button>`}>
    <label class="field"><span>${label}</span>
      <input class="tx" type=${password ? 'password' : 'text'} value=${v} maxlength=${max || 200} autocapitalize="off"
        ref=${el => el && !el.dataset.f && (el.dataset.f = 1, setTimeout(() => { el.focus(); el.select() }))}
        onInput=${e => { v = e.target.value }} onKeyDown=${e => e.key === 'Enter' && close(v)}/></label>
    ${note && html`<p class="note">${note}</p>`}</${Sheet}>`);
}
/* Лист действий: [[подпись, дело, {danger, off, icon}] | null]. */
const A = (label, act, opt) => ({ label, act, ...(opt || {}) });
function actions(title, items, sub) {
  return dialog(close => html`<div class="grab"></div>
    ${title && html`<div class="sb" style="padding-bottom:4px"><h2 style="margin:0">${title}</h2>${sub && html`<div class="note">${sub}</div>`}</div>`}
    <div class="acts" style="overflow:auto">${items.map((m, i) => !m ? html`<div key=${i} class="gap"></div>`
      : html`<div key=${i} class=${'a' + (m.off ? ' off' : '') + (m.danger ? ' danger' : '')}
          onClick=${() => close(m)}>${m.icon || ''}${m.label}</div>`)}</div>
    <div class="sf"><button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button></div>`)
    .then(m => m && Promise.resolve(m.act()).catch(e => toast(why(e), 'err')).finally(bump));
}

let toast_id = 0;
function toast(text, kind, action) {
  const id = ++toast_id;
  st.toasts = [...st.toasts.slice(-2), { id, text, kind: kind || '', action }];
  setTimeout(() => { st.toasts = st.toasts.filter(x => x.id !== id); bump() }, kind === 'err' ? 10000 : 4500);
  bump();
}
async function busy(title, fn) {
  st.prog = { title, text: '', frac: -1 };
  bump();
  const set = (text, frac) => { st.prog = { title, text, frac: frac === undefined ? -1 : frac }; bump() };
  try { return await fn(set) }
  finally { st.prog = null; bump() }
}

/* ------------------------------------------------------- чтение и запись */
async function gather(items, set) {
  const out = [];
  for (const it of items) {
    if (it.kind === 'floppy') {
      const img = await core.fold_image(it.n, a => set(t('Reading disk %1', num(it.n)), a / 839680));
      out.push({ name: img.name, data: img.data, image: true, from_floppy: it.n, label: disk.labels.get(it.n) || '' });
    } else if (it.kind === 'area') {
      for (const f of (disk.dirs.get(it.n) || []).filter(f => f.user === it.user)) {
        set(t('Reading %1', f.name));
        out.push({ name: f.name, raw: f.raw, user: f.user, ro: f.ro, sys: f.sys, dir: 'USER' + it.user,
                   data: await core.file_bytes(it.n, f, (a, b) => set(t('Reading %1', f.name), a / b)) });
      }
    } else if (it.kind === 'file') {
      set(t('Reading %1', it.name));
      out.push({ name: it.name, raw: it.f.raw, user: it.f.user, ro: it.f.ro, sys: it.f.sys,
                 data: await core.file_bytes(it.n, it.f, (a, b) => set(t('Reading %1', it.name), a / b)) });
    } else if (it.kind === 'sdfile') {
      set(t('Reading %1', it.name));
      out.push({ name: it.name, data: await core.sd_get(sd_path(it.path), a => set(t('Reading %1', it.name), it.size ? a / it.size : -1)) });
    } else if (it.kind === 'sddir') throw new Error(t('copy the files inside the folder, not the folder'));
    else if (it.host) out.push({ name: it.name, data: new Uint8Array(await it.host.arrayBuffer()) });
  }
  for (const f of out) if (!f.image && /\.fdd$/i.test(f.name)) f.image = true;
  return out;
}

const fs_safe = name => [...String(name)].map(c => (c === '/' || c === '\\' || c.charCodeAt(0) < 0x20) ? '_' : c).join('');
/* Правка в /fdd мимо плана дискет: список винта собрать заново. */
const touches_fdd = p => p.length && p[0].toLowerCase() === 'fdd';
async function fdd_changed() {
  try { await core.json('/api/hdd/rescan', 'POST') } catch {}
  core.forget_cache();
  load_disk();
}

/* Положить в место. Образ на дискету — целиком; совпавшие имена —
 * заменить или пропустить. false — человек передумал. */
async function put(loc, files, onto) {
  if (loc.d === 'pc') throw new Error(t('open a disk or folder first'));
  if (loc.d === 'sd') {
    const dir = loc.p.join('/');
    const have = new Set(((await sd_ls(dir)) || []).map(e => e.name.toLowerCase()));
    const room = SD_PATH_MAX - sd_path(dir).length - 1;
    const items = files.map(f => ({ ...f, to: card_name(f.name, Math.min(80, room)) }));
    const clash = items.filter(f => have.has(f.to.toLowerCase()));
    let skip_ = new Set();
    if (clash.length) {
      const r = await replace_or_skip(clash.map(f => f.to));
      if (!r) return false;
      if (r === 'skip') skip_ = new Set(clash.map(f => f.to.toLowerCase()));
    }
    await busy(t('Copying'), async set => {
      let i = 0;
      for (const f of items.filter(f => !skip_.has(f.to.toLowerCase()))) {
        const base = i++ / items.length;
        await core.sd_put(sd_path((dir ? dir + '/' : '') + f.to), f.data,
                          { overwrite: have.has(f.to.toLowerCase()), on_step: (a, b) => set(t('Writing %1', f.to), base + a / b / items.length) });
      }
    });
    sd_cache.delete(dir);
    if (touches_fdd(loc.p)) await fdd_changed();
    await sd_reread();
    return true;
  }
  let p = loc.p;
  if (!p.length && files.length && files.every(f => f.image) && !onto) return fold_insert(files);
  if (!p.length) {
    if (onto && onto.kind === 'floppy') p = [onto.n];
    else throw new Error(t('the HDD holds disks, not files: open a disk first'));
  }
  const n = p[0];
  if (!disk.dirs.has(n)) await core.read_dir(n);
  if (files.length === 1 && files[0].image && p.length === 1) {
    const f = files[0], cat = disk.dirs.get(n) || [];
    if (cat.length && !await confirm({ title: t('Replace the disk contents?'), danger: true, ok: t('Replace'),
        text: t('Disk %1 holds %2. Replace them all with the image %3?', num(n), plural(cat.length, 'file', 'files'), f.name) }))
      return false;
    await busy(t('Writing the image'), async set => {
      await core.write_image(n, f.data, (a, b) => set(t('Writing disk %1', num(n)), a / b));
      if (!(disk.labels.get(n) || '').trim()) {
        const lab = f.name.replace(/\.fdd\b.*$/i, '').trim().slice(0, LAB_LEN);
        if (label_ok(lab)) await core.write_label(n, lab);
      }
    });
    return true;
  }
  const u = p.length > 1 ? p[1] - AREA : null;
  const lay0 = new Layout(disk.dirRaw.get(n));
  const items = files.map(f => ({ ...f, raw: f.raw || core.host_name(f.name), user: u !== null ? u : (f.user || 0) }));
  const clash = items.filter(f => lay0.find_raw(f.raw, f.user).length);
  let skip_ = new Set();
  if (clash.length) {
    const r = await replace_or_skip(clash.map(f => Layout.show(f.raw)));
    if (!r) return false;
    if (r === 'skip') skip_ = new Set(clash.map(f => f.user + ':' + f.raw));
  }
  const todo = items.filter(f => !skip_.has(f.user + ':' + f.raw));
  if (!todo.length) return true;
  await busy(t('Copying %1', plural(todo.length, 'item', 'items')), async set => {
    set(t('Writing disk %1', num(n)), 0);
    await core.edit_floppy(n, lay => {
      for (const f of todo) {
        if (lay.find_raw(f.raw, f.user).length) lay.remove_raw(f.raw, f.user);
        lay.add(Layout.show(f.raw), f.data, { user: f.user, raw: f.raw, ro: !!f.ro, sysf: !!f.sys });
      }
    }, (a, b) => set(t('Writing disk %1', num(n)), a / b));
  });
  return true;
}
const replace_or_skip = names => dialog(close => html`<${Sheet} title=${t('Replace or skip files')} foot=${html`
    <button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button>
    <button class="btn" onClick=${() => close('skip')}>${t('Skip')}</button>
    <button class="btn pri" onClick=${() => close('over')}>${t('Replace')}</button>`}>
  <p>${t('The destination already has %1:', plural(names.length, 'file', 'files'))}
    ${' ' + names.slice(0, 4).join(', ')}${names.length > 4 ? '…' : ''}</p></${Sheet}>`);

async function remove(loc, items) {
  if (loc.d === 'hdd') {
    const by = new Map();
    for (const it of items) { if (!by.has(it.n)) by.set(it.n, []); by.get(it.n).push(it) }
    await busy(t('Deleting'), async set => {
      for (const [n, its] of by) {
        set(t('Writing disk %1', num(n)));
        await core.edit_floppy(n, lay => {
          for (const it of its) {
            if (it.kind === 'area') {
              for (const f of (disk.dirs.get(n) || []).filter(f => f.user === it.user)) lay.remove_raw(f.raw, f.user);
              const v = virt_areas.get(n); if (v) v.delete(it.user);
            } else lay.remove_raw(it.f.raw, it.user);
          }
        });
      }
    });
    return;
  }
  if (loc.d === 'sd') {
    await busy(t('Deleting'), async set => {
      for (const it of items) {
        if (it.dir) await sd_rmtree(it.path, n => set(t('deleting %1…', n)));
        else { set(t('deleting %1…', it.name)); await core.api('/api/sd/rm?path=' + sd_path(it.path), { method: 'POST' }) }
      }
    });
    sd_cache.clear();
    if (touches_fdd(loc.p)) await fdd_changed();
    await sd_reread();
  }
}
async function sd_rmtree(rel, on_item) {
  for (const e of (await sd_ls(rel)) || []) {
    const p = rel + '/' + e.name;
    if (e.dir) { await sd_rmtree(p, on_item); continue }
    on_item(e.name);
    await core.api('/api/sd/rm?path=' + sd_path(p), { method: 'POST' });
  }
  on_item(rel.split('/').pop());
  await core.api('/api/sd/rmdir?path=' + sd_path(rel), { method: 'POST' });
}

/* ---------------------------------------------------------------- команды */
const sel_items = () => shown_items().filter(x => st.sel.has(x.key));
const end_sel = () => { st.selmode = false; st.sel.clear(); bump() };

function cut_copy(cut, items) {
  items = (items || sel_items()).filter(x => x.kind !== 'drive');
  if (!items.length) return;
  st.clip = { cut, loc: { ...st.loc, p: [...st.loc.p] }, items };
  if (st.selmode) end_sel();
  toast(cut ? t('%1 cut', plural(items.length, 'item', 'items')) : t('%1 copied', plural(items.length, 'item', 'items')));
}

async function paste(onto) {
  const c = st.clip;
  if (!c) return;
  const target = onto && onto.kind !== 'floppy' ? loc_of(onto) : st.loc;
  try {
    /* Перенос внутри одной дискеты — правка каталога, без чтения данных. */
    if (c.cut && c.loc.d === 'hdd' && target.d === 'hdd' && c.loc.p.length && target.p[0] === c.loc.p[0] &&
        c.items.every(x => x.kind === 'file')) {
      const n = target.p[0], to = target.p.length > 1 ? target.p[1] - AREA : 0;
      await busy(t('Moving'), async () => core.edit_floppy(n, lay => {
        for (const it of c.items) if (it.user !== to) lay.chuser_raw(it.f.raw, it.user, to);
      }));
      st.clip = null;
      return;
    }
    /* Перенос на карте — переименование. */
    if (c.cut && c.loc.d === 'sd' && target.d === 'sd') {
      for (const it of c.items) {
        const to = [...target.p, it.name].join('/');
        if (to !== it.path) await core.api(`/api/sd/mv?from=${sd_path(it.path)}&to=${sd_path(to)}`);
      }
      st.clip = null; sd_cache.clear();
      if (touches_fdd(c.loc.p) || touches_fdd(target.p)) await fdd_changed();
      return sd_reread();
    }
    const files = await busy(t('Copying'), set => gather(c.items, set));
    if (!await put(target, files, onto && onto.kind === 'floppy' ? onto : null)) return;
    if (c.cut) { await remove(c.loc, c.items); st.clip = null }
  } catch (e) { toast(why(e), 'err') }
}

async function del(items) {
  items = (items || sel_items()).filter(x => x.kind !== 'drive');
  if (!items.length) return;
  const fl = items.filter(x => x.kind === 'floppy');
  if (fl.length) { if (st.selmode) end_sel(); return fold_delete(fl.map(x => x.n)) }
  const what = items.length === 1 ? `«${items[0].name}»` : plural(items.length, 'item', 'items');
  if (!await confirm({ title: t('Delete permanently?'), danger: true, ok: t('Delete'),
                       text: t('Delete %1 permanently? There is no Recycle Bin here.', what) })) return;
  if (st.selmode) end_sel();
  try { await remove(st.loc, items) } catch (e) { toast(why(e), 'err') }
}

async function rename(it) {
  const to0 = await prompt({ title: t('Rename'), label: it.kind === 'floppy' ? t('Label') : t('Name'),
    value: it.kind === 'floppy' ? (disk.labels.get(it.n) || '') : it.name, max: it.kind === 'floppy' ? LAB_LEN : 80 });
  if (to0 === null) return;
  const to = to0.trim();
  if (it.kind !== 'floppy' && (!to || to === it.name)) return;
  try {
    if (it.kind === 'floppy') {
      if (hf.in_scheme(disk.fold.names)) return await fold_label(it.n, to);
      return await busy(t('Label'), () => set_label(it.n, to));
    }
    if (it.kind === 'file') {
      const [n8, e3] = split_name(to);
      await busy(t('Renaming'), () => core.edit_floppy(it.n, lay => core.rename_raw(lay, it.f.raw, it.user, n8 + e3)));
      return;
    }
    if (it.kind === 'area') {
      const u = parseInt(to.replace(/^user/i, ''), 10);
      if (!(u >= 0 && u <= USER_MAX)) throw new Error(t('user area %1 is outside 0..%2', to, USER_MAX));
      await busy(t('Renaming'), () => core.edit_floppy(it.n, lay => {
        for (const f of (disk.dirs.get(it.n) || []).filter(f => f.user === it.user)) lay.chuser_raw(f.raw, f.user, u);
      }));
      return;
    }
    if (it.kind === 'sdfile' || it.kind === 'sddir') {
      const nm = it.kind === 'sddir' ? card_name(to.replace(/\./g, '_') + '.x').slice(0, -2) : card_name(to);
      await core.api(`/api/sd/mv?from=${sd_path(it.path)}&to=${sd_path([...st.loc.p, nm].join('/'))}`);
      sd_cache.clear();
      if (touches_fdd(st.loc.p)) await fdd_changed();
      await sd_reread();
    }
  } catch (e) { toast(why(e), 'err') }
}
const label_ok = lab => [...lab].every(c => koi8(c) !== 0x3F || c === '?');
async function set_label(n, lab) {
  lab = lab.trim().slice(0, LAB_LEN);
  if (!label_ok(lab)) throw new Error(t('the label holds a character KOI-8 does not have'));
  await core.write_label(n, lab);
}

async function new_folder() {
  const { d, p } = st.loc;
  if (d === 'hdd' && p.length === 1) {
    const v = await prompt({ title: t('New user area'), label: t('Number, 1..%1', USER_MAX), value: '1',
                             note: t('It appears in the directory with its first file.') });
    if (v === null) return;
    const u = parseInt(v, 10);
    if (!(u >= 1 && u <= USER_MAX)) return toast(t('user area %1 is outside 0..%2', v, USER_MAX), 'err');
    if (!virt_areas.has(p[0])) virt_areas.set(p[0], new Set());
    virt_areas.get(p[0]).add(u);
    return bump();
  }
  if (d === 'sd') {
    const v = await prompt({ title: t('New folder'), label: t('Name'), value: '' });
    if (!v) return;
    const nm = card_name(v.replace(/\./g, '_') + '.x').slice(0, -2).slice(0, 32) || 'folder';
    try { await core.api('/api/sd/mkdir?path=' + sd_path([...p, nm].join('/')), { method: 'POST' }); sd_cache.clear(); bump() }
    catch (e) { toast(why(e), 'err') }
  }
}

/* С телефона: выбор файлов системным листом. */
function upload(onto) {
  const inp = document.createElement('input');
  inp.type = 'file'; inp.multiple = true;
  inp.onchange = () => upload_files([...inp.files], onto);
  inp.click();
}
async function upload_files(list_, onto) {
  if (!list_.length) return;
  try {
    const files = await busy(t('Uploading'), set => gather(list_.map(f => ({ host: f, name: f.name })), set));
    await put(onto && onto.kind !== 'floppy' ? loc_of(onto) : st.loc, files, onto && onto.kind === 'floppy' ? onto : null);
  } catch (e) { toast(why(e), 'err') }
  bump();
}

function save_blob(data, name) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([data], { type: 'application/octet-stream' }));
  a.download = name;
  document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 30000);
}
/* Скачать: файл — как есть, дискету — образом .fdd, несколько — .zip. */
async function download(items, as_zip) {
  items = (items || sel_items()).filter(x => x.kind !== 'drive');
  if (!items.length) return;
  if (st.selmode) end_sel();
  try {
    const files = await busy(t('Downloading'), set => gather(items, set));
    if (files.length === 1 && !as_zip) return save_blob(files[0].data, fs_safe(files[0].name));
    const data = await zip(files.map(f => ({ name: (f.dir ? f.dir + '/' : '') + fs_safe(f.name), data: f.data })));
    save_blob(data, (items.length === 1 ? fs_safe(items[0].name) : 'combolite') + '.zip');
  } catch (e) { toast(why(e), 'err') }
}

/* ------------------------------------------------------------- просмотр */
const KOI7 = 'ЮАБЦДЕФГХИЙКЛМНОПЯРСТУЖВЬЫЗШЭЩЧ';
const CODES = { koi8: b => new TextDecoder('koi8-r').decode(b),
  koi7: b => Array.from(b, c => { c &= 0x7F; return c >= 0x60 && c < 0x7F ? KOI7[c - 0x60] : String.fromCharCode(c) }).join(''),
  cp866: b => new TextDecoder('ibm866').decode(b) };
async function view(it) {
  let data;
  try { data = (await busy(t('Opening'), set => gather([it], set)))[0].data } catch (e) { return toast(why(e), 'err') }
  dialog(close => html`<${Viewer} name=${it.name} data=${data} close=${close}/>`);
}
function Viewer({ name, data, close }) {
  const [code, setCode] = useState(pref_get('m.code', 'koi8'));
  const [hex, setHex] = useState(false);
  let text;
  if (hex) {
    const rows = [];
    for (let o = 0; o < Math.min(data.length, 32768); o += 8) {
      const r = data.subarray(o, o + 8);
      rows.push(o.toString(16).padStart(5, '0') + ' ' + Array.from(r, b => b.toString(16).padStart(2, '0')).join(' ').padEnd(24) +
                ' ' + CODES[code](r.map(b => (b & 0x7F) < 32 ? 0x2E : b)));
    }
    text = rows.join('\n');
  } else {
    let end = data.indexOf(0x1A);
    if (end < 0) end = data.length;
    text = CODES[code](data.subarray(0, end)).replace(/\r\n?/g, '\n').replace(/[\u0000-\u0008\u000b-\u001f]/g, '·');
  }
  return html`<${Sheet} title=${name} foot=${html`
      <button class="btn" onClick=${() => save_blob(data, fs_safe(name))}>${t('Download')}</button>
      <button class="btn pri" onClick=${() => close()}>${t('Close')}</button>`}>
    <div style="display:flex;gap:8px;align-items:center;flex-wrap:wrap">
      <select class="tx" value=${code} onChange=${e => { setCode(e.target.value); pref_set('m.code', e.target.value) }}>
        <option value="koi8">KOI-8</option><option value="koi7">KOI-7</option><option value="cp866">CP866</option></select>
      <label class="chk" style="margin:0"><input type="checkbox" checked=${hex} onChange=${() => setHex(!hex)}/>${t('Hex')}</label>
      <span class="note">${kb(data.length)}</span></div>
    <pre class="out" style="margin:10px 0 0;background:var(--card2)">${text}</pre></${Sheet}>`;
}

/* -------------------------------------------------------------- свойства */
function Pie({ used, free }) {
  const tot = used + free || 1, a = used / tot * 2 * Math.PI;
  const x = 40 + 36 * Math.sin(a), y = 40 - 36 * Math.cos(a);
  return html`<svg width="80" height="80" viewBox="0 0 80 80"><circle cx="40" cy="40" r="36" fill="var(--bar)"/>
    ${used > 0 && (used >= tot ? html`<circle cx="40" cy="40" r="36" fill="var(--acc2)"/>`
      : html`<path d=${`M40 40 L40 4 A36 36 0 ${a > Math.PI ? 1 : 0} 1 ${x} ${y} Z`} fill="var(--acc2)"/>`)}</svg>`;
}
async function floppy_props(n) {
  if (!disk.dirRaw.has(n)) await core.read_dir(n);
  const raw = disk.dirRaw.get(n), ds = dir_stats(raw), bad = new Layout(raw).bad_slots();
  return alert_(t('Disk %1 properties', num(n)), html`<div class="pie" style="display:flex;gap:18px;align-items:center">
    <${Pie} used=${ds.used_blocks} free=${ds.free_blocks}/>
    <div class="kv"><span>${t('Label')}</span><b>${disk.labels.get(n) || '—'}</b>
      <span>${t('Used')}</span><b>${kb(ds.used_blocks * 2048)}</b>
      <span>${t('Free')}</span><b>${kb(ds.free_blocks * 2048)}</b>
      <span>${t('Files')}</span><b>${(disk.dirs.get(n) || []).length}</b>
      <span>${t('Free entries')}</span><b>${ds.free_slots}</b>
      ${(bad.safe.length + bad.risky.length) > 0 && html`<span>${t('Damaged')}</span><b class="danger-t">${bad.safe.length + bad.risky.length}</b>`}</div></div>
    <p class="note">${t('File:')} ${fname(n)}</p>`);
}
async function file_props(it) {
  const f = it.f;
  let ro = f.ro, sys = f.sys;
  const r = await dialog(close => html`<${Sheet} title=${it.name} foot=${html`
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button>
      <button class="btn pri" onClick=${() => close(true)}>${t('OK')}</button>`}>
    <div class="kv"><span>${t('Type')}</span><b>${type_of(it)}</b>
      <span>${t('Location')}</span><b>HDD:\\${num(it.n)}${it.user ? '\\USER' + it.user : ''}</b>
      <span>${t('Size')}</span><b>${kb(f.size)}</b>
      <span>${t('On disk')}</span><b>${kb(f.blocks.length * 2048)}, ${plural(f.blocks.length, 'block', 'blocks')}</b></div>
    <label class="chk"><input type="checkbox" checked=${ro} onChange=${e => { ro = e.target.checked }}/>${t('Read-only')}</label>
    <label class="chk"><input type="checkbox" checked=${sys} onChange=${e => { sys = e.target.checked }}/>${t('Hidden (SYS)')}</label></${Sheet}>`);
  if (!r || (ro === f.ro && sys === f.sys)) return;
  try { await busy(t('Attributes'), () => core.edit_floppy(it.n, lay => core.set_attrs(lay, f.raw, it.user, ro, sys))) }
  catch (e) { toast(why(e), 'err') }
}
async function format_one(n) {
  if (!await confirm({ title: t('Format the disk?'), danger: true, ok: t('Format'),
                       text: t('All files on %1 and the label are lost. There is no Recycle Bin here.', num(n)) })) return;
  await busy(t('Formatting'), async set => {
    set(t('Erasing disk %1', num(n)));
    await core.edit_floppy(n, lay => lay.erase());
    if (disk.labels.get(n)) await core.write_label(n, '');
  });
}
async function check_disk(n) {
  if (!disk.dirRaw.has(n)) await core.read_dir(n);
  const bad = new Layout(disk.dirRaw.get(n)).bad_slots();
  if (!bad.safe.length) return alert_(t('Check disk %1', num(n)),
    bad.risky.length ? t('Risky entries point at blocks of a file and are left alone.') + ` (${bad.risky.length})` : t('No errors found.'));
  if (!await confirm({ title: t('Check disk %1', num(n)), ok: t('Repair'),
                       text: t('%1 can be freed safely.', plural(bad.safe.length, 'damaged entry', 'damaged entries')) })) return;
  const got = await busy(t('Check disk %1', num(n)), () => core.edit_floppy(n, lay => lay.repair()));
  toast(t('%1 freed', plural(got, 'damaged entry', 'damaged entries')), 'ok');
}
/* Выбор дискеты списком: на телефоне выпадающий список длиной в тысячу
 * неудобен, но системный выбор с прокруткой — самый привычный. */
const disk_select = (val, skip_, set, first) => html`<select class="tx" style="width:100%" onChange=${e => set(+e.target.value)}>
  ${first && html`<option value="0" selected=${val === 0}>${first}</option>`}
  ${Array.from({ length: disk.geom.floppies }, (_, i) => i + 1).filter(k => k !== skip_)
    .map(k => html`<option key=${k} value=${k} selected=${k === val}>${disk_name(k)}</option>`)}</select>`;
async function swap_disk(n) {
  let m = n < disk.geom.floppies ? n + 1 : 1;
  const ok = await dialog(close => html`<${Sheet} title=${t('Swap disks')} foot=${html`
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button>
      <button class="btn danger" onClick=${() => close(true)}>${t('Swap')}</button>`}>
    <label class="field"><span>${t('Disk')}</span><b>${disk_name(n)}</b></label>
    <label class="field"><span>${t('Swap with')}</span>${disk_select(m, n, v => { m = v })}</label>
    <p class="note">${t('Swapping moves the whole disk, label included, to the other number and that one here. An interruption spoils both.')}</p></${Sheet}>`);
  if (!ok || !m || m === n) return;
  if (hf.in_scheme(disk.fold.names)) {
    if (!await fold_ready()) return;
    const items = hf.keep_items(disk.fold.names);
    [items[n - 1], items[m - 1]] = [items[m - 1], items[n - 1]];
    items[n - 1].moved = items[m - 1].moved = true;
    return fold_go(t('Swap disks'), items, t('Disks %1 and %2 swapped.', num(n), num(m)));
  }
  await busy(t('Swap disks'), set => core.swap_floppies(n, m, d => set(t('swapping %1 and %2…', num(n), num(m)), d / 1570)));
}

/* Образ на карте: что с ним сделать (rev5). */
function image_acts(it) {
  if (!rev5) return [];
  const fdd = /\.fdd$/i.test(it.name), inroot = !st.loc.p.length;
  const enc = encodeURIComponent;
  const set = async q => { rev5 = await core.json('/api/rev5?' + q, 'POST'); sd_cache.clear(); toast(t('Done'), 'ok') };
  const acts = [];
  if (fdd && !inroot) {
    if (rev5.hdd === 'folder') acts.push(A(t('System tracks of the HDD from it'), () => set('sys=' + enc(it.name)), { icon: I.disk }));
    acts.push(A(t('Into the virtual drive as A:'), () => set('vfd_letter=1&vfd=' + enc(it.name)), { icon: I.disk }),
              A(t('Into the virtual drive as B:'), () => set('vfd_letter=2&vfd=' + enc(it.name)), { icon: I.disk }),
              A(t('Write it onto the floppy in A:'), () => floppy_write(0, it.name), { icon: I.fmt }),
              A(t('Write it onto the floppy in B:'), () => floppy_write(1, it.name), { icon: I.fmt }));
  }
  if (!fdd && inroot && /\.edd$/i.test(it.name))
    acts.push(A(t('Quasi-disk 10h from it'), () => set('kd1=' + enc(it.name)), { icon: I.disk }),
              A(t('Quasi-disk 11h from it'), () => set('kd2=' + enc(it.name)), { icon: I.disk }));
  return acts;
}
async function floppy_write(drive, name) {
  const L = drive ? 'B:' : 'A:';
  if (!await confirm({ title: t('Floppy drive'), danger: true, ok: t('Write'),
      text: t('Write %1 onto the floppy in %2? It must be formatted for the Vector; what is on it is lost.', name, L) })) return;
  rev5 = await core.json(`/api/rev5/fdd/write?drive=${drive}&name=${encodeURIComponent(name)}`, 'POST');
  return job_watch();
}
function job_line(j) {
  if (j.state === 'run') return j.kind === 'snap' ? t('reading the floppy: cylinder %1 of %2', j.cyl, j.of || 80)
                                                  : t('writing the floppy: cylinder %1 of %2', j.cyl, j.of || 80);
  if (j.state === 'ok') return t('%1: done, %2 tracks', j.name, j.tracks);
  if (j.state === 'knocked') return t('%1: the Vector touched the drive, stopped — try again', j.name);
  if (j.state === 'busy') return t('%1: the Vector was using the drive, not started', j.name);
  if (j.state === 'error') return t('%1: failed at cylinder %2, side %3, sector %4 (status %5)', j.name,
                                    j.at[0], j.at[1], j.at[2], j.status.toString(16).padStart(2, '0'));
  return '';
}
async function job_watch() {
  await busy(t('Floppy drive'), async set => {
    while (rev5.job.state === 'run') {
      set(job_line(rev5.job), rev5.job.of ? rev5.job.cyl / rev5.job.of : -1);
      await new Promise(r => setTimeout(r, 1000));
      rev5 = await core.json('/api/rev5');
    }
  });
  toast(job_line(rev5.job), rev5.job.state === 'ok' ? 'ok' : 'err');
  sd_cache.clear();
}

/* ------------------------------------------------------ действия со строкой */
function item_sheet(it) {
  const acts = [];
  const sub = it.kind === 'floppy' ? [plural(it.files || 0, 'file', 'files'), it.size !== undefined && t('%1 free', kb(it.free))].filter(Boolean).join(' · ')
            : [type_of(it), it.size !== undefined && kb(it.size), it.attrs].filter(Boolean).join(' · ');
  if (it.dir) acts.push(A(t('Open'), () => open(it), { icon: I.chev }));
  if (it.kind === 'drive') return actions(it.name, [...acts, ...(it.d === 'hdd' || rev5 ? [A(t('Properties'), () => drive_props(it), { icon: I.props })] : [])]);
  if (it.kind === 'floppy') {
    acts.push(A(t('Download image .fdd'), () => download([it]), { icon: I.down }),
              A(t('Write image…'), () => upload(it), { icon: I.upl }));
    if (soft.length) acts.push(A(t('Add the board programs'), () => board_soft(it.n), { icon: I.plus }));
    acts.push(null, A(t('Copy'), () => cut_copy(false, [it]), { icon: I.copy }),
              A(t('Paste'), () => paste(it), { icon: I.paste, off: !st.clip }),
              A(t('Rename'), () => rename(it), { icon: I.rename }),
              A(t('Swap with…'), () => swap_disk(it.n), { icon: I.swap }),
              A(t('Move to…'), () => fold_move(it.n), { icon: I.move }),
              A(t('New disk after it…'), () => fold_new(it.n), { icon: I.newf }),
              A(t('Duplicate'), () => fold_dup(it.n), { icon: I.copy }),
              A(t('Check'), () => check_disk(it.n), { icon: I.check }),
              A(t('Properties'), () => floppy_props(it.n), { icon: I.props }), null,
              A(t('Format…'), () => format_one(it.n), { icon: I.fmt, danger: 1 }),
              A(t('Delete disk'), () => del([it]), { icon: I.del, danger: 1 }));
    return actions(it.name, acts, sub);
  }
  if (it.kind === 'sdfile') acts.push(...image_acts(it));
  if (it.kind === 'file' || it.kind === 'sdfile') acts.push(A(t('View'), () => view(it), { icon: I.view }));
  if (it.kind !== 'sddir') acts.push(A(t('Download'), () => download([it]), { icon: I.down }));
  if (it.kind === 'area') acts.push(A(t('Download as ZIP'), () => download([it], true), { icon: I.zip }));
  acts.push(null, A(t('Cut'), () => cut_copy(true, [it]), { icon: I.cut }));
  if (it.kind !== 'sddir') acts.push(A(t('Copy'), () => cut_copy(false, [it]), { icon: I.copy }));
  if (it.dir) acts.push(A(t('Paste'), () => paste(it), { icon: I.paste, off: !st.clip }));
  acts.push(A(t('Rename'), () => rename(it), { icon: I.rename }));
  if (it.kind === 'file') acts.push(A(t('Properties'), () => file_props(it), { icon: I.props }));
  acts.push(null, A(t('Delete'), () => del([it]), { icon: I.del, danger: 1 }));
  return actions(it.name, acts, sub);
}
function drive_props(it) {
  if (it.d === 'sd') { st.tab = 'more'; st.page = 'dev'; return bump() }
  const i = disk.info || {};
  return alert_(t('ComboLite HD'), [
    `${t('Source')}: ${i.model || '—'}`, `${t('Capacity')}: ${t('%1 MB', ((i.sectors || 0) * 512 / 1048576).toFixed(1))}`,
    `${t('Disks')}: ${disk.geom ? disk.geom.floppies : '—'}`, `${t('State')}: ${t(i.drive || '?')}`,
    `${t('Writes')}: ${i.read_only ? t('refused — the board is read-only') : t('allowed')}`].join('\n'));
}
/* «+» внизу: что можно завести здесь. */
function add_sheet() {
  const { d, p } = st.loc;
  const acts = [];
  if (d === 'hdd' && !p.length) {
    if (fold()) acts.push(A(t('New disk…'), () => fold_new(), { icon: I.newf }));
    acts.push(A(t('Upload disk images…'), () => upload(), { icon: I.upl }));
    if (fold()) acts.push(A(t('Renumber disks…'), () => fold_renumber(), { icon: I.sort }));
  } else if (d === 'hdd') {
    acts.push(A(t('Upload files…'), () => upload(), { icon: I.upl }));
    if (p.length === 1) acts.push(A(t('New user area'), new_folder, { icon: I.newf }));
  } else if (d === 'sd') {
    acts.push(A(t('Upload files…'), () => upload(), { icon: I.upl }), A(t('New folder'), new_folder, { icon: I.newf }));
  }
  if (st.clip) acts.push(null, A(t('Paste'), () => paste(), { icon: I.paste }));
  return actions(t('Add'), acts);
}
/* «⋮» в шапке: порядок, обновить, выбрать. */
function top_sheet() {
  const { d, p } = st.loc;
  const sk = [['name', t('Name')], ['type', t('Type')], ['size', t('Size')], ...(d === 'hdd' && !p.length ? [['free', t('Free')]] : [])];
  return actions(loc_name(d, p), [
    ...(d !== 'pc' ? [A(t('Select'), () => { st.selmode = true; bump() }, { icon: I.sel })] : []),
    A(t('Refresh'), refresh, { icon: I.reload }), null,
    ...sk.map(([k, l]) => A(t('Sort by: %1', l) + (st.sort.k === k ? (st.sort.up ? ' ↑' : ' ↓') : ''),
      () => { st.sort = { k, up: st.sort.k === k ? !st.sort.up : true }; bump() }, { icon: I.sort })),
    ...(d === 'hdd' && p.length ? [null, A(t('Properties'), () => floppy_props(p[0]), { icon: I.props })] : []),
  ]);
}
/* «⋮» в режиме выбора. */
function sel_sheet() {
  const items = sel_items(), one = items.length === 1 ? items[0] : null;
  return actions(t('%1 selected', plural(items.length, 'item', 'items')), [
    A(t('Download'), () => download(items), { icon: I.down, off: !items.length || items.some(x => x.kind === 'sddir') }),
    A(t('Download as ZIP'), () => download(items, true), { icon: I.zip, off: !items.length || items.some(x => x.kind === 'sddir') }),
    A(t('Rename'), () => rename(one), { icon: I.rename, off: !one }),
    A(t('Select all'), () => { st.sel = new Set(shown_items().map(x => x.key)); bump() }, { icon: I.sel }),
  ]);
}

/* ------------------------------------------------ винт-папка
 * Дискета — файл /fdd/NNNN_Метка.fdd на карте, номер — место имени по
 * алфавиту. Новая, перенос, удаление — переименования по плану
 * (www/hdd_fold.mjs, nc_core.fold_run). «Вектор» видит набор при старте. */
const fold = () => core.is_fold() && disk.fold;
const hdd_why = () => ({
  firmware: t('The board does not keep the hard disk as the folder /fdd of disk images. Update the board firmware: Settings → Update.'),
  image: t('The hard disk on the card is the image vector.hdd. Only the folder /fdd is supported: put the disks there as .fdd files and remove vector.hdd.'),
})[no_hdd] || t('No hard disk: no SD card in the board or no .fdd images in the folder /fdd on it.');
const fname = n => (disk.fold && disk.fold.names[n - 1]) || '';
const place_sel = (val, skip_, set) => html`<label class="field"><span>${t('Place after:')}</span>
  ${disk_select(val, skip_, set, t('at the start'))}</label>`;

async function fold_ready() {
  const j = core.job_saved();
  if (j) {
    const r = await dialog(close => html`<${Sheet} title=${t('Unfinished change')} foot=${html`
        <button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button>
        <button class="btn" onClick=${() => close('drop')}>${t('Drop')}</button>
        <button class="btn pri" onClick=${() => close('go')}>${t('Finish')}</button>`}>
      <div>${t('A change of the disk set was interrupted: %1 of %2 renames done. Finish it?', j.done || 0, j.steps.length)}</div></${Sheet}>`);
    if (!r) return false;
    if (r === 'drop') core.job_drop();
    else {
      await busy(t('Unfinished change'), set => core.fold_run(j, (a, n) => set(t('renaming: %1 of %2', a, n), a / n)));
      core.forget_cache();
      await load_disk();
    }
  }
  await core.fold_load(false);
  if (core.fold_stale()) {
    core.forget_cache();
    await load_disk(true);
    toast(t('The folder /fdd was changed past this page: the board rebuilt the list of disks. Look at it and try again.'), 'err');
    return false;
  }
  return hf.in_scheme(disk.fold.names) || fold_renumber(true);
}
async function fold_renumber(before_op) {
  if (!before_op) { if (core.job_saved() && !await fold_ready()) return false; await core.fold_load(false) }
  const cur = disk.fold.names;
  const items = hf.renumber_items(cur, nm => disk.labels.get(cur.indexOf(nm) + 1) || '');
  const to = items.map((it, i) => hf.scheme_name(i + 1, it.tail));
  const diff = cur.map((nm, i) => [nm, to[i]]).filter(([a, b]) => a !== b);
  if (!diff.length) { if (!before_op) toast(t('All disk names already follow the scheme.'), 'ok'); return true }
  const ok = await dialog(close => html`<${Sheet} title=${t('Renumber disks')} foot=${html`
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button>
      <button class="btn pri" onClick=${() => close(true)}>${t('Rename')}</button>`}>
    <div>${before_op ? t('Disk names in /fdd do not follow the scheme “NNNN_Label.fdd”. A new disk, a move or a delete renames disks by number, so first all of them get names by the scheme:')
                     : t('Names by the scheme “NNNN_Label.fdd”: the number of the disk and its label. The order and the numbers stay.')}</div>
    <pre class="out" style="margin:10px 0;max-height:36vh;background:var(--card2)">${diff.map(([a, b]) => a + ' → ' + b).join('\n')}</pre>
    <p class="note">${t('%1 to rename. Without it only the label and swapping are at hand.', plural(diff.length, 'file', 'files'))}</p></${Sheet}>`);
  if (!ok) return false;
  await busy(t('Renumber disks'), set => core.fold_apply(items, (a, n) => set(t('renaming: %1 of %2', a, n), a / n)));
  await sd_reread();
  bump();
  return true;
}
async function fold_go(title, items, text) {
  try {
    await busy(title, set => core.fold_apply(items, (a, n) => set(t('renaming: %1 of %2', a, n), a / n)));
    await sd_reread();
    await core.scan_all();
    const keys = board && board.features && board.features.keys;
    toast(text + ' ' + t('The Vector reads the set of disks at start: restart it when it is not working with the disk.'), 'ok',
          keys ? [t('Restart now'), async () => { board = await core.json('/api/board/keys?k=vvod', 'POST') }] : undefined);
  } catch (e) { toast(why(e), 'err') }
  bump();
}
async function fold_new(after) {
  try {
    if (!await fold_ready()) return;
    const N = disk.fold.names.length;
    if (N >= hf.FOLD_MAX) return toast(t('the hard disk holds at most %1 disks', num(hf.FOLD_MAX)), 'err');
    let lab = '', at = after === undefined ? N : after;
    const ok = await dialog(close => html`<${Sheet} title=${t('New disk')} foot=${html`
        <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button>
        <button class="btn pri" onClick=${() => close(true)}>${t('Create')}</button>`}>
      <label class="field"><span>${t('Label')}</span><input class="tx" maxlength=${LAB_LEN}
        onInput=${e => { lab = e.target.value }} onKeyDown=${e => e.key === 'Enter' && close(true)}/></label>
      ${place_sel(at, 0, v => { at = v })}
      <p class="note">${t('An empty disk with the system tracks of the hard disk. The disks after it get numbers one higher.')}</p></${Sheet}>`);
    if (!ok) return;
    lab = lab.trim();
    if (!label_ok(lab)) return toast(t('the label holds a character KOI-8 does not have'), 'err');
    const tmp = await busy(t('New disk'), async set => {
      const { data, pad } = await core.blank_image();
      return core.fold_upload(data, (a, b) => set(t('writing the image…'), a / b), pad);
    });
    const items = hf.keep_items(disk.fold.names);
    items.splice(at, 0, { from: null, tmp, tail: hf.tail_of(lab), label: lab });
    await fold_go(t('New disk'), items, t('Disk %1 made.', num(at + 1)));
  } catch (e) { toast(why(e), 'err') }
}
async function fold_insert(files, after) {
  if (!fold()) throw new Error(hdd_why());
  if (!await fold_ready()) return false;
  const N = disk.fold.names.length;
  if (N + files.length > hf.FOLD_MAX) throw new Error(t('the hard disk holds at most %1 disks', num(hf.FOLD_MAX)));
  let at = after !== undefined ? after : files.length === 1 && files[0].from_floppy ? files[0].from_floppy : N;
  const what = files.length === 1 ? files[0].name : plural(files.length, 'image', 'images');
  const ok = await dialog(close => html`<${Sheet} title=${t('New disk')} foot=${html`
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button>
      <button class="btn pri" onClick=${() => close(true)}>${t('Copy')}</button>`}>
    <div>${t('%1 as new disks of HDD:', what)}</div>
    ${place_sel(at, 0, v => { at = v })}
    <p class="note">${t('The disks after them get new numbers.')}</p></${Sheet}>`);
  if (!ok) return false;
  const add = await busy(t('New disk'), async set => {
    const out = [];
    for (const f of files) {
      const data = await core.fold_image_ok(f.data);
      const tmp = await core.fold_upload(data, (a, b) => set(t('Writing %1', f.name), a / b));
      let lab = f.from_floppy ? f.label || ''
              : String(f.name).replace(/\.fdd$/i, '').replace(/^[0-9A-Fa-f]{4}(?:_|$)/, '').replace(/_/g, ' ').trim().slice(0, LAB_LEN);
      if (!label_ok(lab)) lab = '';
      out.push({ from: null, tmp, tail: hf.tail_of(lab), label: lab });
    }
    return out;
  });
  const items = hf.keep_items(disk.fold.names);
  items.splice(at, 0, ...add);
  await fold_go(t('New disk'), items, add.length === 1 ? t('Disk %1 made.', num(at + 1))
                                                     : t('Disks %1..%2 made.', num(at + 1), num(at + add.length)));
  return true;
}
async function fold_dup(n) {
  try { await fold_insert(await busy(t('Copying'), set => gather([{ kind: 'floppy', n }], set)), n) }
  catch (e) { toast(why(e), 'err') }
}
async function fold_delete(ns) {
  ns = [...ns].sort((a, b) => a - b);
  if (!await confirm({ title: t('Delete disk'), danger: true, ok: t('Delete'),
      text: t('Delete disk %1 — the image file and its label? The disks after it get lower numbers. Erase only clears its files and keeps the number.', ns.map(num).join(', ')) })) return;
  try {
    if (!await fold_ready()) return;
    const drop = new Set(ns.map(n => disk.fold.names[n - 1].toLowerCase()));
    await fold_go(t('Delete disk'), hf.keep_items(disk.fold.names).filter(it => !drop.has(it.from.toLowerCase())),
                  t('Deleted: %1.', ns.map(num).join(', ')));
  } catch (e) { toast(why(e), 'err') }
}
async function fold_move(n) {
  try {
    let at = n - 1;
    const ok = await dialog(close => html`<${Sheet} title=${t('Disk %1', num(n))} foot=${html`
        <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button>
        <button class="btn pri" onClick=${() => close(true)}>${t('Move')}</button>`}>
      ${place_sel(at, n, v => { at = v })}
      <p class="note">${t('A move or a swap renames the image files by their new numbers, labels go along.')}</p></${Sheet}>`);
    if (!ok || !await fold_ready()) return;
    const items = hf.keep_items(disk.fold.names);
    const it = items.splice(n - 1, 1)[0];
    it.moved = true;
    const pos = at < n ? at : at - 1;
    if (pos === n - 1) return;
    items.splice(pos, 0, it);
    await fold_go(t('Disk %1', num(n)), items, t('Disk %1 is now %2.', num(n), num(pos + 1)));
  } catch (e) { toast(why(e), 'err') }
}
async function fold_label(n, lab) {
  lab = lab.trim().slice(0, LAB_LEN);
  if (!label_ok(lab)) throw new Error(t('the label holds a character KOI-8 does not have'));
  if (!await fold_ready()) return;
  const items = hf.keep_items(disk.fold.names);
  Object.assign(items[n - 1], { tail: hf.tail_of(lab), label: lab });
  await fold_go(t('Label'), items, t('Label of disk %1 written.', num(n)));
}
async function board_soft(n) {
  if (!await confirm({ title: t('Board programs'), ok: t('Put'), text: t('Put %1 on disk %2?', soft.map(s => s.name).join(', '), num(n)) })) return;
  try {
    const files = await busy(t('Board programs'), async set => {
      const out = [];
      for (const s of soft) { set(s.name); out.push({ name: s.name, data: await core.bytes('/api/soft/' + encodeURIComponent(s.name)) }) }
      return out;
    });
    await put({ d: 'hdd', p: [n] }, files);
  } catch (e) { toast(why(e), 'err') }
}

/* ------------------------------------------------------------- перечитать */
async function refresh() {
  if (st.loc.d === 'sd') { sd_cache.clear(); return sd_reread() }
  if (st.loc.d === 'hdd' && st.loc.p.length) {
    try { await core.read_dir(st.loc.p[0]) } catch (e) { toast(why(e), 'err') }
    return bump();
  }
  await core.board_forget();
  core.forget_cache();
  load_disk(true);
}
async function load_disk(rescan) {
  disk.fold = null;
  try {
    await core.load_info();
    no_hdd = await core.hdd_why();
    if (no_hdd) { disk.geom = null; return bump() }
    await core.fold_load(!!rescan);
    await core.load_geom();
  } catch (e) { return toast(why(e), 'err') }
  scanning = t('Reading the labels…'); bump();
  try {
    await core.load_labels(); bump();
    await core.scan_all((dn, of) => { scanning = t('Reading disks: %1 of %2', dn, of); bump() });
  } catch (e) { toast(why(e), 'err') }
  scanning = ''; bump();
}

/* ================================================================ вид */

/* Долгое касание — выбор; касание — открыть (или отметить в выборе).
 * Состояние касания — одно на страницу, а не в строке: долгое касание
 * перерисовывает строку, и признак «долгое», живи он в ее обработчиках,
 * пропал бы к click, а click снял бы только что сделанный выбор. */
const touch = { tm: null, long: false, moved: false, y0: 0 };
function press(it) {
  return {
    onTouchStart: e => {
      Object.assign(touch, { long: false, moved: false, y0: e.touches[0].clientY });
      clearTimeout(touch.tm);
      touch.tm = setTimeout(() => {
        touch.long = true;
        if (navigator.vibrate) try { navigator.vibrate(10) } catch {}
        if (it.kind !== 'drive') { st.selmode = true; st.sel.add(it.key); bump() }
      }, 450);
    },
    onTouchMove: e => { if (Math.abs(e.touches[0].clientY - touch.y0) > 8) { touch.moved = true; clearTimeout(touch.tm) } },
    onTouchEnd: e => { clearTimeout(touch.tm); if (touch.long) e.preventDefault() },
    onContextMenu: e => { e.preventDefault(); if (!('ontouchstart' in window) && it.kind !== 'drive') item_sheet(it) },
    onClick: () => {
      if (touch.long || touch.moved) { touch.long = touch.moved = false; return }
      if (st.selmode) {
        if (it.kind === 'drive') return;
        st.sel.has(it.key) ? st.sel.delete(it.key) : st.sel.add(it.key);
        return bump();
      }
      open(it);
    },
  };
}

function Row({ it, cut }) {
  const sub = it.kind === 'floppy'
    ? (it.bad ? '! ' + it.bad : `${plural(it.files || 0, 'file', 'files')}${it.free !== undefined ? ' · ' + t('%1 free', kb(it.free)) : ''}`)
    : it.kind === 'area' ? `${plural(it.files, 'file', 'files')} · ${kb(it.size)}`
    : it.where ? 'HDD:\\' + it.where
    : [it.dir ? '' : kb(it.size), it.attrs].filter(Boolean).join(' · ');
  return html`<div class=${'row' + (st.sel.has(it.key) ? ' sel' : '') + (cut ? ' cut' : '')} ...${press(it)}>
    ${st.selmode && it.kind !== 'drive' && html`<span class="ck"></span>`}
    ${big(icon_of(it))}
    <div class="t"><div>${it.name}</div>${sub && html`<small>${sub}</small>`}</div>
    ${!st.selmode && html`<button class="ib plain" aria-label=${t('Actions')}
      onClick=${e => { e.stopPropagation(); item_sheet(it) }}>${I.more}</button>`}</div>`;
}

function Drives() {
  const i = disk.info || {};
  let used = 0, cap = 0;
  if (disk.geom) for (let n = 1; n <= disk.geom.floppies; n++) {
    const raw = disk.dirRaw.get(n);
    if (raw) { const ds = dir_stats(raw); used += ds.used_blocks; cap += ds.used_blocks + ds.free_blocks }
  }
  const frac = cap ? used / cap : 0;
  return html`<div class="sect">${t('Devices and drives')}</div><div class="group">
    ${list({ d: 'pc', p: [] }).map(it => html`<div key=${it.key} class="row" ...${press(it)}>
      ${big(it.d === 'sd' ? 'sd' : 'drive', 40)}<div class="t"><div>${it.name}</div>
      ${it.d === 'hdd' ? html`<div class=${'meter' + (frac > 0.9 ? ' full' : '')}><i style=${`width:${(frac * 100).toFixed(1)}%`}></i></div>
        <small>${no_hdd ? t('No hard disk') : disk.geom ? t('%1 free of %2, %3', kb((cap - used) * 2048), kb(cap * 2048), plural(disk.geom.floppies, 'disk', 'disks'))
                         : scanning || i.model || t('Reading…')}</small>`
      : html`<small>${rev5 ? (rev5.sd ? t('%1 images', rev5.fdd.length + rev5.edd.length) : t('no SD card in the board')) : t('files on the card')}</small>`}
      </div><span class="chev">${I.chev}</span></div>`)}</div>
    ${rev5 && board && board.features && board.features.fdc && html`<div class="sect">${t('The Vector')}</div>
      <div class="group"><div class="row" onClick=${floppy_tool}>${I.props}
        <div class="t"><div>${t('Floppy ↔ image')}</div></div><span class="chev">${I.chev}</span></div></div>`}
    ${i.vector_touched && html`<div class="banner"><div class="t warn-t">${t('The Vector wrote to the disk — refresh')}</div>
      <button class="btn" onClick=${refresh}>${t('Refresh')}</button></div>`}`;
}

function FilesPage() {
  const items = shown_items();
  const { d, p } = st.loc;
  if (d === 'pc') return html`<${Drives}/>`;
  if (d === 'hdd' && no_hdd) return html`<div class="banner">${big('drive', 40)}<div class="t">
      <b>${t('No hard disk')}</b><div class="note">${hdd_why()}</div></div>
      <button class="btn" onClick=${refresh}>${t('Refresh')}</button></div>`;
  const cut = st.clip && st.clip.cut && same_loc(st.clip.loc, st.loc) ? new Set(st.clip.items.map(x => x.key)) : null;
  if (!items.length) return html`<div class="empty">${st.q ? t('No items match your search.')
    : d === 'hdd' && !disk.geom ? scanning || t('Reading…')
    : d === 'sd' && !sd_cache.has(p.join('/')) ? t('Reading…') : t('This folder is empty.')}</div>`;
  return html`${d === 'hdd' && !p.length && scanning && html`<div class="sect">${scanning}</div>`}
    <div class="group" style="margin-top:12px">${items.map(it => html`<${Row} key=${it.key} it=${it} cut=${cut && cut.has(it.key)}/>`)}</div>
    <p class="note" style="text-align:center">${plural(items.length, 'item', 'items')}</p>`;
}

function TopFiles() {
  const { d, p } = st.loc;
  if (st.selmode) {
    const n = st.sel.size;
    return html`<div class="top selmode">
      <button class="ib" onClick=${ui_back} aria-label=${t('Cancel')}>${I.close}</button>
      <div class="tt"><b>${t('%1 selected', plural(n, 'item', 'items'))}</b></div>
      <button class="ib" disabled=${!n} onClick=${() => cut_copy(false)} aria-label=${t('Copy')}>${I.copy}</button>
      <button class="ib" disabled=${!n} onClick=${() => cut_copy(true)} aria-label=${t('Cut')}>${I.cut}</button>
      <button class="ib" disabled=${!n} onClick=${() => del()} aria-label=${t('Delete')}>${I.del}</button>
      <button class="ib" onClick=${sel_sheet} aria-label=${t('More')}>${I.more}</button></div>`;
  }
  if (st.q !== null) return html`<div class="top">
    <button class="ib" onClick=${ui_back} aria-label=${t('Back')}>${I.back}</button>
    <label class="search">${I.search}<input placeholder=${t('Search')} value=${st.q} autocapitalize="off" type="search"
      ref=${el => el && !el.dataset.f && (el.dataset.f = 1, setTimeout(() => el.focus()))}
      onInput=${e => { st.q = e.target.value; bump() }}/></label></div>`;
  const sub = d === 'hdd' && p.length === 1 ? fname(p[0]) : d === 'hdd' && !p.length && disk.geom ? plural(disk.geom.floppies, 'disk', 'disks') : '';
  return html`<div class="top">
    ${d !== 'pc' ? html`<button class="ib" onClick=${ui_back} aria-label=${t('Back')}>${I.back}</button>` : html`<span style="width:10px"></span>`}
    <div class="tt"><b>${loc_name(d, p)}</b>${sub && html`<small>${sub}</small>`}</div>
    ${d !== 'pc' && html`<button class="ib" onClick=${() => { st.q = ''; bump() }} aria-label=${t('Search')}>${I.search}</button>`}
    <button class="ib" onClick=${top_sheet} aria-label=${t('More')}>${I.more}</button></div>`;
}

/* ------------------------------------------------------- экран «Вектора» */
function ScreenPage() {
  const cv = useRef(null);
  const m = useRef(null);
  const [fps, setFps] = useState(0);
  const [err, setErr] = useState('');
  const [snd, setSnd] = useState(pref_get('m.sound', '0') === '1');
  const f = board && board.features || {};
  /* Звук браузер дает только после касания: включает его человек. */
  useEffect(() => {
    if (!f.video) return;
    m.current = new Mirror(cv.current, core.bytes, setFps, e => setErr(why(e)));
    m.current.start(snd);
    const vis = () => { if (document.hidden) m.current.stop(); else m.current.start(snd) };
    document.addEventListener('visibilitychange', vis);
    return () => { document.removeEventListener('visibilitychange', vis); m.current.stop() };
  }, [f.video]);
  const sound = on => { setSnd(on); pref_set('m.sound', on ? 1 : 0); if (m.current) m.current.set_sound(on) };
  if (!board) return html`<div class="empty">${t('Reading…')}</div>`;
  if (!board.present) return html`<div class="empty">${t('the board has no FPGA answering')}</div>`;
  return html`
    ${f.video ? html`<div class="scr"><canvas class="vscr" ref=${cv} onDblClick=${() => toggle_full(cv.current)}></canvas>
        <button class="btn" style="margin-top:8px;width:100%" onClick=${() => toggle_full(cv.current)}>${t('Full screen')}</button>
        <p class="note" style="margin:6px 2px 0">${err || t('%1 frames a second', fps.toFixed(1))} · ${t('the palette is the one of the frame: colour changes under the beam are not shown')}</p></div>
      <div class="group"><div class="opt"><div class="ot">${t('Sound')}</div>
        <${Toggle} on=${snd} set=${sound}/></div></div>`
      : html`<div class="empty">${t('This board shows no screen of the Vector.')}</div>`}`;
}

/* ------------------------------------------------------------ настройки */
function Toggle({ on, set, off }) {
  return html`<button class=${'toggle' + (on ? ' on' : '')} disabled=${off} role="switch" aria-checked=${!!on}
    onClick=${() => set(!on)}></button>`;
}
const Opt = ({ title, sub, children, nest }) => html`<div class=${'opt' + (nest ? ' nest' : '')}><div class="ot">${title}${sub && html`<small>${sub}</small>`}</div>
  <div class="oc">${children}</div></div>`;
const Sel = ({ value, opts, set }) => html`<select class="tx" value=${value} onChange=${e => set(e.target.value)}>
  ${opts.map(([v, l]) => html`<option key=${v} value=${v}>${l}</option>`)}</select>`;
const Group = ({ title, children }) => html`${title && html`<div class="sect">${title}</div>`}<div class="group">${children}</div>`;

/* Первые четыре раздела — как страницы SETUP.COM (sw/setup.asm), в том же порядке; дальше то, чего в нём нет. */
const SECTIONS = () => [
  ['boot', t('Loader'), () => board && board.present && !!(board.features.loader || board.features.kbd_reset)],
  ['dev', t('Devices'), () => board && board.present],
  ['net', t('Network')],
  ['sound', t('Sound'), () => board && board.present && !!(board.features.ay || board.features.pcm || board.mix)],
  ['drive', t('Drive')], ['update', t('Update')], ['look', t('Appearance')],
];
function MorePage() {
  const [, force] = useState(0);
  const [err, setErr] = useState('');
  const redo = () => force(x => x + 1);
  const sec = st.page;
  const call = async (path, method, assign) => {
    try { const r = await core.json(path, method); assign(r); setErr('') } catch (e) { setErr(why(e)) }
    redo(); bump();
  };
  useEffect(() => {
    if (sec === 'boot' || sec === 'dev' || sec === 'sound') call('/api/board', 'GET', r => { board = r });
    if ((sec === 'dev' || sec === 'net') && rev5) call('/api/rev5', 'GET', r => { rev5 = r });
    if (sec === 'update') call('/api/update', 'GET', r => { upd = r });
  }, [sec]);
  useEffect(() => {
    if (sec !== 'dev' || !rev5 || rev5.job.state !== 'run') return;
    const id = setTimeout(() => call('/api/rev5', 'GET', r => { rev5 = r }), 1000);
    return () => clearTimeout(id);
  });
  if (!sec) {
    const i = disk.info || {};
    return html`<${Group}>${SECTIONS().filter(s => !s[2] || s[2]()).map(([k, l]) => html`<div key=${k} class="opt click"
        onClick=${() => { st.page = k; bump() }}><div class="ot">${l}</div>
        <span class="note">${k === 'update' && upd && upd.available ? html`<b class="danger-t">${upd.version}</b>`
          : k === 'net' && i.rssi ? t('%1 dBm', i.rssi) : k === 'drive' ? t(i.drive || '?') : ''}</span>
        <span class="chev" style="color:var(--faint)">${I.chev}</span></div>`)}</${Group}>
      <p class="note" style="text-align:center;margin:18px">ComboLite ${is_rev4() ? 'rev4' : rev5 ? 'rev5' : ''} · ${i.version || ''}</p>`;
  }
  return html`${err && html`<div class="banner"><div class="t danger-t">${err}</div></div>`}
    ${sec === 'boot' && html`<${BootSec} call=${call}/>`}
    ${sec === 'dev' && html`<${DevSec} call=${call}/>`}
    ${sec === 'net' && html`<${NetSec}/><${DavSec} call=${call}/>`}
    ${sec === 'sound' && html`<${SoundSec} call=${call}/>`}
    ${sec === 'drive' && html`<${DriveSec}/>`}
    ${sec === 'update' && html`<${UpdateSec} call=${call}/>`}
    ${sec === 'look' && html`<${LookSec} redo=${redo}/>`}`;
}

/* Разделы настроек идут так же, как страницы SETUP.COM (sw/setup.asm): Загрузчик, Устройства, Сеть, Звук.
 * Включение устройства стоит первой строкой в его группе, а не отдельным списком. */
const DEVN = { fdc: 1, kd1: 2, kd2: 4, ide: 8, ay: 16, mirror: 32, blit: 64 };
function DevToggle({ bit, name, s, set }) {
  return html`<${Opt} title=${name}><${Toggle} on=${!(s.dev_off & bit)} set=${() => set('dev_off=' + (s.dev_off ^ bit))}/></${Opt}>`;
}

function BootSec({ call }) {
  if (!board || !board.present) return html`<div class="empty">${t('the board has no FPGA answering')}</div>`;
  const f = board.features, s = board.settings;
  const set = q => call('/api/board/settings?' + q, 'POST', r => { board = r });
  return html`<${Group}>
      ${f.loader && html`<${Opt} title=${t('Source')} sub=${t('Board ROM: at power-on and after ВВОД, without replacing the computer’s ROM')}>
        <${Sel} value=${s.boot || 0} set=${v => set('boot=' + v)}
          opts=${[[0, t('Built-in ROM')], ...(s.boot === 1 ? [[1, t('Board ROM')]] : []), [f.kbd_reset ? 2 : 1, t('Board ROM')]]}/></${Opt}>`}
      ${f.kbd_reset && html`<${Opt} title=${t('Autostart after loading')} sub=${t('when the loader blinks РУС/ЛАТ at the end, the board presses СБР itself')}>
        <${Toggle} on=${s.autostart !== 0} set=${() => set('autostart=' + (s.autostart !== 0 ? 0 : 1))}/></${Opt}>`}</${Group}>`;
}

function DevSec({ call }) {
  if (!board || !board.present) return html`<div class="empty">${t('the board has no FPGA answering')}</div>`;
  const f = board.features, s = board.settings;
  const set = q => call('/api/board/settings?' + q, 'POST', r => { board = r });
  const dt = (bit, name) => html`<${DevToggle} bit=${bit} name=${name} s=${s} set=${set}/>`;
  const cab = s.fdd_cable || 0;
  const steps = Array.from({ length: 16 }, (_, i) => [i, String(i)]);
  return html`
    ${rev5 && !rev5.sd && html`<div class="banner"><div class="t danger-t">${t('no SD card in the board')}</div></div>`}
    ${f.fdc && html`<${Group}>
      ${dt(DEVN.fdc, t('Floppy (ВГ93)'))}
      <${Opt} nest title=${t('floppy cable')}><${Sel} value=${cab & 1} set=${v => set('fdd_cable=' + ((cab & 2) | +v))}
        opts=${[[0, t('Shugart')], [1, t('PC, twisted')]]}/></${Opt}>
      <${Opt} nest title=${t('drive order')}><${Sel} value=${(cab >> 1) & 1} set=${v => set('fdd_cable=' + ((cab & 1) | (+v << 1)))}
        opts=${[[0, t('Normal')], [1, t('Swapped')]]}/></${Opt}>
      <${Opt} nest title=${t('floppy ready')}><${Sel} value=${s.fdc_rdy} set=${v => set('fdc_rdy=' + v)}
        opts=${[[0, t('Pin 34')], [1, t('Index')], [2, t('Always')]]}/></${Opt}>
      <${Opt} nest title=${t('write precompensation (steps)')}><${Sel} value=${s.fdc_pc & 15} set=${v => set('fdc_pc=' + ((s.fdc_pc & 16) | +v))} opts=${steps}/></${Opt}>
      <${Opt} nest title=${t('precompensation from track 44')}>
        <${Toggle} on=${!!(s.fdc_pc & 16)} set=${() => set('fdc_pc=' + (s.fdc_pc ^ 16))}/></${Opt}>
      ${rev5 && html`<${CardSec} call=${call} part="vfd"/>`}
</${Group}>`}
    <${Group}>${dt(DEVN.kd1, t('Quasi-disk 10h'))}${rev5 && html`<${CardSec} call=${call} part="kd1"/>`}</${Group}>
    ${(f.kvaz2 || rev5) && html`<${Group}>${f.kvaz2 && dt(DEVN.kd2, t('Quasi-disk 11h'))}${rev5 && html`<${CardSec} call=${call} part="kd2"/>`}</${Group}>`}
    ${f.kdfmt && html`<${Group}><${Opt} title=${t('Format quasi-disks C: and D: at power-on')}>
        <${Toggle} on=${!!s.kdfmt} set=${() => set('kdfmt=' + (s.kdfmt ? 0 : 1))}/></${Opt}></${Group}>`}
    <${Group}>${dt(DEVN.ide, t('Hard disk (IDE)'))}${rev5 && html`<${CardSec} call=${call} part="hdd"/>`}</${Group}>
    ${(f.video || f.mirror || f.osd) && html`<${Group}>
      ${f.mirror && dt(DEVN.mirror, t('VGA output (RAM mirror)'))}
      ${f.video && html`<${Opt} nest title=${t('mode')}><${Sel} value=${s.vga60} set=${v => set('vga60=' + v)}
        opts=${f.vga54 ? [[0, t('Q50: 1280x1024, 5:4, 50 Hz')], [1, t('W60: 1440x900, 16:10, 60 Hz')], [2, t('Q60: 1280x1024, 5:4, 60 Hz')]]
                       : [[1, t('60 Hz')], [0, t('50 Hz (576p)')]]}/></${Opt}>`}
      ${f.video && html`<${Opt} nest title=${t('blitter')}><${Toggle} on=${!(s.dev_off & DEVN.blit)} set=${() => set('dev_off=' + (s.dev_off ^ DEVN.blit))}/></${Opt}>`}
      ${f.osd && html`<${Opt} nest title=${t('status line on the screen')}><${Toggle} on=${s.osd !== 0} set=${() => set('osd=' + (s.osd !== 0 ? 0 : 1))}/></${Opt}>`}</${Group}>`}
    ${f.copier && html`<${Group}><${Opt} title=${t('Copier (port 3Eh)')}>
        <${Toggle} on=${s.copier !== 0} off=${f.pcm && s.pcm === 0} set=${() => set('copier=' + (s.copier !== 0 ? 0 : 1))}/></${Opt}></${Group}>`}
    ${f.mouse && html`<${Group}><${Opt} title=${t('Mouse')}><span></span></${Opt}>
      <${Opt} nest title=${t('left-handed')} sub=${t('left and right buttons swapped')}>
        <${Toggle} on=${!!s.mouse_left} set=${() => set('mouse_left=' + (s.mouse_left ? 0 : 1))}/></${Opt}></${Group}>`}`;
}

/* Звук: порядок строк как на странице «Звук» SETUP.COM. Громкость (hdl/mixer.v): слой пользователя, 15 — полная,
 * ступень 3 дБ. */
function SoundSec({ call }) {
  if (!board || !board.present) return html`<div class="empty">${t('the board has no FPGA answering')}</div>`;
  const f = board.features, s = board.settings, m = board.mix;
  const set = q => call('/api/board/settings?' + q, 'POST', r => { board = r });
  const lv = Array.from({ length: 16 }, (_, i) => [15 - i, String(15 - i)]);
  const vol = (i, name, nest) => m && html`<${Opt} nest=${nest} key=${i} title=${name}><${Sel} value=${m[i]} opts=${lv} set=${v => set(`v${i}=${v}`)}/></${Opt}>`;
  return html`<${Group}>
    ${f.ay && html`<${DevToggle} bit=${DEVN.ay} name=${t('AY')} s=${s} set=${set}/>`}
    ${vol(0, t('channel A'), 1)}${vol(1, t('channel B'), 1)}${vol(2, t('channel C'), 1)}
    ${f.vi53 && html`<${Opt} title=${t('Timer')}><${Toggle} on=${s.vi53 !== false && s.vi53 !== 0} set=${() => set('vi53=' + (s.vi53 === false || s.vi53 === 0 ? 1 : 0))}/></${Opt}>`}
    ${vol(3, t('volume'), 1)}
    ${vol(4, t('Speaker (PC0)'), 0)}
    ${f.pcm && html`<${Opt} title=${t('PCM')}><${Toggle} on=${s.pcm !== 0} set=${() => set('pcm=' + (s.pcm !== 0 ? 0 : 1))}/></${Opt}>`}
    ${vol(5, t('left'), 1)}${vol(6, t('right'), 1)}</${Group}>`;
}

/* Дискета ↔ образ: инструмент, а не параметр, как и экран. */
function FloppyTool({ close }) {
  const [, force] = useState(0);
  const call = async (path, method, assign) => {
    try { assign(await core.json(path, method)) } catch (e) { toast(why(e), 'err') }
    force(x => x + 1); bump();
  };
  useEffect(() => {
    if (!rev5 || rev5.job.state !== 'run') return;
    const id = setTimeout(() => call('/api/rev5', 'GET', r => { rev5 = r }), 1000);
    return () => clearTimeout(id);
  });
  return html`<${Sheet} title=${t('Floppy ↔ image')} foot=${html`<button class="btn pri" onClick=${() => close()}>${t('Close')}</button>`}>
    <div class="group"><${CardSec} call=${call} part="job"/></div></${Sheet}>`;
}
const floppy_tool = () => dialog(close => html`<${FloppyTool} close=${close}/>`);

function CardSec({ call, part }) {
  const [drive, setDrive] = useState(0);
  const [fname_, setFname] = useState('');
  const [kdname, setKdname] = useState({ 1: '', 2: '' });
  if (!rev5) return null;
  const r = rev5, enc = encodeURIComponent;
  const set = q => call('/api/rev5?' + q, 'POST', x => { rev5 = x; sd_cache.clear() });
  const fdd = [['', t('none')], ...r.fdd.map(n => [n, n])];
  const edd = v => [['', t('none')], ...[...new Set([...(v ? [v] : []), ...r.edd])].map(n => [n, n])];
  const fn = fname_.toLowerCase().endsWith('.fdd') ? fname_ : fname_ + '.fdd';
  const kdrows = n => { const b = n, o = n === 1 ? '10h' : '11h', cur = n === 1 ? r.kd1 : r.kd2; return html`
      <${Opt} nest title=${t('image')}><${Sel} value=${cur} opts=${edd(cur)} set=${v => set('kd' + n + '=' + enc(v))}/></${Opt}>
      <${Opt} nest title=${t('reset from image on ВВОД+БЛК')} sub=${t('ВВОД+БЛК reloads the quasi-disk from its image; БЛК+СБР leaves it')}>
        <${Toggle} on=${!!(r.kd_vvod & b)} set=${() => set('kd_vvod=' + (r.kd_vvod ^ b))}/></${Opt}>
      <${Opt} nest title=${t('save to image')} sub=${t('what the Vector writes goes back to the image: after 2 s of quiet, at least once a minute')}>
        <${Toggle} on=${!!(r.kd_save & b)} set=${() => set('kd_save=' + (r.kd_save ^ b))}/></${Opt}>
      <${Opt} nest title=${t('save changes now')} sub=${t('writes what the Vector changed to the image right away')}>
        <button class="btn" onClick=${() => call('/api/rev5/kd/save?n=' + b, 'POST', x => { rev5 = x })}>${t('Save')}</button></${Opt}>
      <${Opt} nest title=${t('save as')}>
        <input class="tx" value=${kdname[b]} size="12" placeholder="name.edd" onInput=${e => setKdname({ ...kdname, [b]: e.target.value })}/>
        <button class="btn" disabled=${!kdname[b]} onClick=${() => call('/api/rev5/kd/saveas?n=' + b + '&name=' +
          enc(kdname[b].toLowerCase().endsWith('.edd') ? kdname[b] : kdname[b] + '.edd'), 'POST', x => { rev5 = x })}>${t('Save')}</button></${Opt}>`; };
  if (part === 'kd1') return kdrows(1);
  if (part === 'kd2') return kdrows(2);
  if (part === 'hdd') return html`
      ${r.hdd === 'folder' && html`<${Opt} nest title=${t('system area (.fdd image)')} sub=${t('the boot loader reads them at start; takes effect at the next boot')}>
          <${Sel} value=${r.sys} opts=${fdd} set=${v => set('sys=' + enc(v))}/></${Opt}>`}
      <${Opt} nest title=${t('source')}><span class="note">${r.hdd === 'file' ? 'vector.hdd' : r.hdd === 'folder' ? t('folder fdd, %1 disks', r.disks) : t('none')}</span></${Opt}>
      ${r.hdd === 'folder' && html`<${Opt} nest title=${t('rescan the folder')} sub=${t('picks up added and removed .fdd files; the Vector sees the new count after a restart')}>
          <button class="btn" onClick=${() => call('/api/rev5/hdd/rescan', 'POST', x => { rev5 = x })}>${t('Rescan')}</button></${Opt}>`}`;
  if (part === 'vfd') return html`
      <${Opt} nest title=${t('virtual')} sub=${t('the board answers for this drive with an image from the card instead of a real one')}>
        <${Sel} value=${r.vfd_letter} opts=${[[0, t('None')], [1, 'A:'], [2, 'B:']]} set=${v => set('vfd_letter=' + v)}/></${Opt}>
      ${r.vfd_letter > 0 && html`<${Opt} nest title=${t('image')}><${Sel} value=${r.vfd} opts=${fdd} set=${v => set('vfd=' + enc(v))}/></${Opt}>`}`;
  return html`
      <${Opt} title=${t('Floppy ↔ image')} sub=${job_line(r.job) || t('Reading makes this image on the card; writing puts it on a floppy formatted for the Vector.')}>
        <${Sel} value=${drive} opts=${[[0, 'A:'], [1, 'B:']]} set=${v => setDrive(+v)}/>
        <input class="tx" list="fdd-names" value=${fname_} size="12" placeholder="name.fdd" autocapitalize="off" onInput=${e => setFname(e.target.value)}/>
        <datalist id="fdd-names">${r.fdd.map(n => html`<option key=${n} value=${n}/>`)}</datalist></${Opt}>
      <div class="opt"><div class="oc" style="width:100%">
        <button class="btn" style="flex:1" disabled=${!fname_ || r.job.state === 'run'}
          onClick=${() => call(`/api/rev5/fdd/snap?drive=${drive}&name=${enc(fn)}`, 'POST', x => { rev5 = x })}>${t('floppy → image')}</button>
        <button class="btn" style="flex:1" disabled=${!fname_ || r.job.state === 'run' || !r.fdd.includes(fn)}
          onClick=${() => floppy_write(drive, fn).then(bump, e => toast(why(e), 'err'))}>${t('image → floppy')}</button></div></div>`;
}

function DavSec({ call }) {
  const [u, setU] = useState(null);
  const [p, setP] = useState('');
  if (!rev5) return null;
  const enc = encodeURIComponent;
  return html`<${Group}>
    <${Opt} title=${t('WebDAV (card over network)')} sub=${t('the card as a network folder: Finder, Explorer, davfs2; only with its own name and password')}>
      <${Toggle} on=${!!rev5.dav_on} off=${!rev5.dav_ready && !rev5.dav_on}
        set=${() => call('/api/rev5?dav_on=' + (rev5.dav_on ? 0 : 1), 'POST', x => { rev5 = x })}/></${Opt}>
    <${Opt} nest title=${t('user')}><input class="tx" value=${u ?? rev5.dav_user} autocapitalize="off" onInput=${e => setU(e.target.value)}/></${Opt}>
    <${Opt} nest title=${t('password')} sub=${t('Basic over plain HTTP: the password travels in the clear, keep the board on your own network')}>
      <input class="tx" type="password" value=${p} onInput=${e => setP(e.target.value)}/>
      <button class="btn pri" disabled=${!p || !(u ?? rev5.dav_user)} onClick=${() => {
        call(`/api/rev5?dav_user=${enc(u ?? rev5.dav_user)}&dav_pass=${enc(p)}`, 'POST', x => { rev5 = x });
        setP('');
      }}>${t('Save')}</button></${Opt}></${Group}>
    ${(rev5.dav_ready || rev5.dav_on) && html`<p class="note" style="margin:12px 16px">${t('address: %1', location.origin + '/dav/')}</p>`}`;
}

function NetSec() {
  const [said, setSaid] = useState(null);
  const i = disk.info || {};
  const ask = async path => { setSaid(t('asking the board…')); try { setSaid(await (await core.api(path)).text()) } catch (e) { setSaid(why(e)) } };
  const forget = async () => {
    if (!await confirm({ title: t('forget the network'), danger: true, ok: t('Forget'),
        text: t('The board will raise its own network combolite-XXXX; it can be set up again only from a phone nearby or over the USB cable.') })) return;
    try { await core.api('/api/wifi/forget', { method: 'POST' });
          setSaid(t('The board forgot the network and restarts into setup: connect to its own network combolite-XXXX and open http://192.168.4.1/')) }
    catch (e) { setSaid(why(e)) }
  };
  return html`<${Group}>
      <${Opt} title=${t('Wi-Fi')} sub=${i.rssi ? t('%1 dBm', i.rssi) : '—'}>
        <button class="btn" onClick=${() => ask('/api/wifi')}>${t('the air')}</button>
        <button class="btn" onClick=${() => ask('/api/log')}>${t('the log')}</button></${Opt}>
      <${Opt} nest title=${t('forget the network')} sub=${t('the board leaves this network and raises its own for setup')}>
        <button class="btn" style="color:var(--danger)" onClick=${forget}>${t('Forget')}</button></${Opt}></${Group}>
    ${said && html`<pre class="out">${said}</pre>`}`;
}

function DriveSec() {
  const i = disk.info || {};
  return html`<${Group}>
    <${Opt} title=${t('State')}><span class="note">${t(i.drive || '?')}</span></${Opt}>
    <${Opt} title=${t('Source')}><span class="note">${i.model || '—'}</span></${Opt}>
    <${Opt} title=${t('Serial number')}><span class="note">${i.serial || '—'}</span></${Opt}>
    <${Opt} title=${t('Capacity')}><span class="note">${t('%1 sectors', (i.sectors || 0).toLocaleString('en'))}</span></${Opt}>
    <${Opt} title=${t('Writes')}><span class="note">${i.read_only ? t('refused — the board is read-only') : i.write_window ? t('allowed') : t('allowed — no lock at all')}</span></${Opt}></${Group}>`;
}

function UpdateSec({ call }) {
  const [say, setSay] = useState('');
  const i = disk.info || {};
  const install = async () => {
    if (!await confirm({ title: t('Update'), ok: t('Install and restart'),
        text: t('The board downloads it itself and checks the signature. The old firmware stays in the spare slot: if the new one does not start, the board comes back to it by itself.') })) return;
    setSay(upd.fpga ? t('downloading and flashing the FPGA… this takes a few minutes') : t('downloading… this takes a minute'));
    try {
      const r = await (await core.api('/api/update/apply', { method: 'POST' })).json();
      upd = null;
      if (r.reboot === 'required') { setSay(t('installed — restarting the board')); await core.board_post('/api/reboot') }
      else setSay(t('installed'));
    } catch (e) { setSay(why(e)) }
  };
  return html`<${Group}>
    <${Opt} title=${t('Running now')} sub=${t('slot') + ': ' + (i.firmware || '—')}><span class="note">${i.version || '—'}</span></${Opt}>
    ${upd && upd.available ? html`<${Opt} title=${t('Published')} sub=${upd.fpga ? t('Flashing the FPGA restarts the computer: save what you are working on.') : ''}>
        <span class="note">${upd.version}</span><button class="btn pri" onClick=${install}>${t('Install and restart')}</button></${Opt}>`
      : html`<${Opt} title=${t('Nothing new in the release')}>
        <button class="btn" onClick=${() => call('/api/update/check', 'POST', r => { upd = r })}>${t('Check')}</button></${Opt}>`}</${Group}>
    ${say && html`<p class="note" style="margin:12px 16px">${say}</p>`}`;
}

const UI_PAGE = ['/win.html', '/nc.html', '/win.html'];
const UIS = () => [[1, 'Norton Commander'], [2, 'Windows']];
function LookSec({ redo }) {
  const i = disk.info || {};
  const full = () => { try { sessionStorage.setItem('combolite.full', '1') } catch {} location.href = is_rev4() ? '/nc.html' : UI_PAGE[i.ui || 0] };
  const nc = () => { try { sessionStorage.setItem('combolite.full', '1') } catch {} location.href = '/nc.html' };
  const pick_ui = async n => {
    try { await core.json('/api/ui?n=' + n, 'POST'); disk.info = { ...disk.info, ui: n } } catch (e) { return toast(why(e), 'err') }
    redo();
  };
  const remembered = !!pref_get('m.secret', '');
  return html`<${Group}>
      <${Opt} title=${t('Theme')}><${Sel} value=${st.theme} opts=${[['system', t('As in the system')], ['light', t('Light')], ['dark', t('Dark')]]}
        set=${v => { st.theme = v; pref_set('m.theme', v); wear_theme(); redo() }}/></${Opt}>
      <${Opt} title=${t('Language')}><${Sel} value=${st.lang} opts=${Object.entries(LANGS)}
        set=${v => { st.lang = v; pref_set('lang', v); bump(); redo() }}/></${Opt}></${Group}>
    ${!is_rev4() && i.ui !== undefined && html`<${Group} title=${t('Default UI on a computer')}>
      <${Opt} title=${t('The board opens it at “/”')}><${Sel} value=${i.ui} opts=${UIS()} set=${v => pick_ui(+v)}/></${Opt}></${Group}>`}
    <${Group}>
      <div class="opt click" onClick=${nc}><div class="ot">${t('Norton Commander')}<small>${t('opens NC at once, in this tab')}</small></div>
        <span class="chev" style="color:var(--faint)">${I.chev}</span></div>
      <div class="opt click" onClick=${full}><div class="ot">${t('Full version')}<small>${t('the page for a computer, in this tab')}</small></div>
        <span class="chev" style="color:var(--faint)">${I.chev}</span></div>
      ${remembered && html`<${Opt} title=${t('The secret is remembered on this phone')}>
        <button class="btn" onClick=${() => { pref_set('m.secret', null); redo() }}>${t('Forget')}</button></${Opt}>`}</${Group}>
    <p class="note" style="margin:12px 16px">${t('On iPhone: Share → Add to Home Screen opens this page full screen, like an app.')}</p>`;
}

/* ---------------------------------------------------------- всплывашки */
function Overlays() {
  return html`
    ${st.dlg && html`<div class="veil" onClick=${e => { if (e.target === e.currentTarget) st.dlg.close(null) }}>
      <div class="sheet">${st.dlg.render(st.dlg.close)}</div></div>`}
    ${st.prog && html`<div class="prog"><b>${st.prog.title}</b><div class="note">${st.prog.text}</div>
      <div class=${'meter' + (st.prog.frac < 0 ? ' ind' : '')}><i style=${st.prog.frac < 0 ? '' : `width:${(st.prog.frac * 100).toFixed(1)}%`}></i></div></div>`}
    ${!st.prog && st.toasts.length > 0 && html`<div class="toasts">${st.toasts.map(x => html`<div key=${x.id} class=${'toast ' + x.kind}>
      <div>${x.text}</div>${x.action && html`<button class="btn" onClick=${() => { st.toasts = st.toasts.filter(y => y.id !== x.id); bump(); Promise.resolve(x.action[1]()).catch(e => toast(why(e), 'err')) }}>${x.action[0]}</button>`}
      <button class="ib plain" onClick=${() => { st.toasts = st.toasts.filter(y => y.id !== x.id); bump() }}>${I.close}</button></div>`)}</div>`}`;
}

/* ------------------------------------------------------------- вход
 * Ключ сеанса живет до закрытия вкладки (sessionStorage), а значок на
 * домашнем экране — это новая вкладка при каждом запуске. Поэтому секрет
 * можно запомнить на телефоне (localStorage), только по желанию: кто держит
 * телефон, тот входит в плату. */
function Login() {
  const [msg, setMsg] = useState('');
  const [keep, setKeep] = useState(false);
  const box = useRef();
  const go_ = async () => {
    const s = box.current.value.trim();
    try { await core.login(s); if (keep) pref_set('m.secret', s); box.current.value = ''; st.login = false; boot() }
    catch (e) { setMsg(e.message) }
  };
  return html`<div class="login"><div class="box">
    <img class="logo" src="/m-192.png" alt=""/>
    <h2>${t('Sign in')}</h2>
    <p class="note">${t('The board secret — printed to its console on first start. Needed once: the session key is derived from it and lives until this tab is closed.')}</p>
    <label class="field"><span>${t('secret')}</span><input class="tx" type="password" ref=${box} autocomplete="current-password"
      autocapitalize="off" placeholder=${t('128-bit hex')} onKeyDown=${e => e.key === 'Enter' && go_()}/></label>
    <label class="chk"><input type="checkbox" checked=${keep} onChange=${e => setKeep(e.target.checked)}/>${t('Remember on this phone')}</label>
    ${msg && html`<p class="danger-t">${msg}</p>`}
    <button class="btn pri wide" onClick=${go_}>${t('Sign in')}</button></div></div>`;
}

function Setup() {
  const [nets, setNets] = useState(null);
  const [pick, setPick] = useState('');
  const [pass, setPass] = useState('');
  const [done, setDone] = useState('');
  const look = async () => {
    setNets(null);
    try { const r = await (await fetch('/api/setup/nets')).json(); setNets(r); if (r.length && !pick) setPick(r[0].ssid) } catch { setNets([]) }
  };
  useEffect(() => { look() }, []);
  const join = async () => {
    try { await fetch('/api/setup/join', { method: 'POST', body: JSON.stringify({ ssid: pick, pass, ...(st.setup.ui !== undefined ? { ui: String(st.setup.ui) } : {}) }) }) } catch {}
    setDone(pick);
  };
  const secret = st.setup.secret;
  if (done) return html`<div class="login"><div class="box"><h2>${t('Saved')}</h2>
    <p>${t('The board is restarting and joining “%1”. It will get its address from your router — look for it there, or plug the board in and read the log. This page is served by the board itself and will stop answering.', done)}</p>
    ${secret && html`<p><b>${t('the secret')}: ${secret}</b></p>`}</div></div>`;
  return html`<div class="login"><div class="box"><h2>${t('Set up the board')}</h2>
    <p class="note">${t('The board could not join a network, so it put up its own. Pick yours and give the password — it is stored on the board, not here.')}</p>
    ${secret && html`<p class="danger-t">${t('Write down the board secret — you will need it to sign in, and it is shown only now: %1', secret)}</p>`}
    <div class="pick">${nets === null ? html`<div class="li note">${t('looking around…')}</div>`
      : !nets.length ? html`<div class="li note">${t('nothing in the air')}</div>`
      : nets.map(n => html`<div key=${n.ssid} class=${'li' + (pick === n.ssid ? ' on' : '')} onClick=${() => setPick(n.ssid)}>
          <span style="flex:1">${n.ssid}</span><span class="note">${t('%1 dBm', n.rssi)}${n.secure ? '' : ' · ' + t('open')}</span></div>`)}</div>
    <label class="field"><span>${t('password')}</span><input class="tx" type="password" value=${pass}
      onInput=${e => setPass(e.target.value)} onKeyDown=${e => e.key === 'Enter' && join()}/></label>
    <div style="display:flex;gap:8px"><button class="btn" style="flex:1" onClick=${look}>${t('look again')}</button>
      <button class="btn pri" style="flex:1" disabled=${!pick} onClick=${join}>${t('Join')}</button></div></div></div>`;
}

/* ---------------------------------------------------------- опрос, запуск */
async function watch() {
  if (!disk.info || document.hidden) return;
  const was = disk.info.vector_touched;
  try { disk.info = await core.json('/api/info') } catch { return }
  if (disk.info.vector_touched && !was) toast(t('The Vector wrote to the disk itself — what you see may be stale.'), '');
  bump();
}

/* Вход пропал (перезагрузка платы, истек сеанс, а при запуске со значка
 * домашнего экрана сеанса нет вовсе): запомненным секретом — заново молча.
 *
 * Отказ 401 видят двое: перехватчик nc_core (on_login_lost) и сам boot. Вход
 * у них ОДИН общий (обещание), а не «кто первый»: иначе перехватчик входил,
 * boot видел «уже входят», показывал лист входа, и лист оставался поверх
 * вошедшей морды (28.11.2026, iPhone со значка). Итог держится 5 с: неверный
 * секрет не крутит вход по кругу. */
let relogin = null, booting = false;
function auto_login() {
  const s = pref_get('m.secret', '');
  if (!s) return Promise.resolve(false);
  if (!relogin) {
    relogin = core.login(s).then(() => true, () => false);
    relogin.then(() => setTimeout(() => { relogin = null }, 5000));
  }
  return relogin;
}
core.hooks.on_login_lost = async () => {
  if (booting) return;                        /* boot разберется сам */
  if (await auto_login()) return boot();
  st.login = true; bump();
};

async function boot() {
  booting = true;
  try { await boot_() } finally { booting = false }
}
async function boot_() {
  try {
    const r = await fetch('/api/setup');
    if (r.ok) { const d = await r.json(); if (d.setup) { st.setup = d; return bump() } }
  } catch {}
  for (let tries = 0; ; tries++) {
    try { await core.load_info(); break }
    catch (e) {
      if (e.status === 401 && !tries && await auto_login()) continue;
      if (e.status === 401 || st.login) { st.login = true; return bump() }
      toast(why(e), 'err'); return;
    }
  }
  st.login = false;
  st.ready = true;
  bump();
  if (!boot.once) {
    boot.once = true;
    setInterval(watch, 5000);
    document.addEventListener('visibilitychange', () => { if (!document.hidden) watch() });
  }
  core.json('/api/board').then(b => { board = b; bump() }).catch(() => {});
  core.json('/api/update').then(u => { upd = u; bump() }).catch(() => {});
  core.json('/api/soft').then(l => { soft = Array.isArray(l) ? l : []; bump() }).catch(() => {});
  try { rev5 = await core.json('/api/rev5') } catch { rev5 = null }
  try { card = rev5 ? !!rev5.sd : (await sd_ls('')) !== null } catch { card = false }
  bump();
  await core.board_forget();
  load_disk();
}

const TABS = () => [['files', t('Files'), I.files], ['screen', t('Screen'), I.screen], ['more', t('Settings'), I.gear]];
function App() {
  const [, force] = useState(0);
  useEffect(() => {
    bump = () => { force(x => x + 1); sync_guard() };
    matchMedia('(prefers-color-scheme: dark)').addEventListener('change', () => { wear_theme() });
    boot();
  }, []);
  if (st.setup) return html`<${Setup}/>`;
  if (st.login) return html`<${Login}/><${Overlays}/>`;
  const { d } = st.loc;
  const sec = st.page && SECTIONS().find(s => s[0] === st.page);
  const top = st.tab === 'files' ? html`<${TopFiles}/>`
    : html`<div class="top">${st.tab === 'more' && st.page ? html`<button class="ib" onClick=${ui_back} aria-label=${t('Back')}>${I.back}</button>` : html`<span style="width:10px"></span>`}
        <div class="tt"><b>${st.tab === 'screen' ? t('The screen of the Vector') : sec ? sec[1] : t('Settings')}</b></div></div>`;
  return html`<div class="app">
    ${top}
    <main class="page">
      ${st.tab === 'files' && html`<${FilesPage}/>`}
      ${st.tab === 'screen' && html`<${ScreenPage}/>`}
      ${st.tab === 'more' && html`<${MorePage}/>`}
    </main>
    <nav class="tabs">${TABS().map(([k, l, ic]) => html`<button key=${k} class=${'tab' + (st.tab === k ? ' on' : '')}
      onClick=${() => { if (st.tab === k && k === 'files' && d !== 'pc') go({ d: 'pc', p: [] }); st.tab = k; if (st.selmode) end_sel(); bump() }}>${ic}${l}</button>`)}</nav>
    ${st.tab === 'files' && !st.selmode && st.clip && html`<div class="clipbar">
      <span>${st.clip.cut ? t('%1 cut', plural(st.clip.items.length, 'item', 'items')) : t('%1 copied', plural(st.clip.items.length, 'item', 'items'))}</span>
      <button class="btn pri" disabled=${d === 'pc'} onClick=${() => paste()}>${t('Paste')}</button>
      <button class="ib plain" onClick=${() => { st.clip = null; bump() }}>${I.close}</button></div>`}
    ${st.tab === 'files' && !st.selmode && d !== 'pc' && !(d === 'hdd' && no_hdd) && html`<button class="fab" aria-label=${t('Add')} onClick=${add_sheet}>${I.plus}</button>`}
    <${Overlays}/>
  </div>`;
}

wear_theme();
render(html`<${App}/>`, document.getElementById('app'));
window.mui = { st, disk, core, t };
