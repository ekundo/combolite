/* Третья морда платы: в духе Проводника Windows 11 (www/win.html).
 *
 * Как у самой Windows: слева навигация, сверху адрес и панель команд, в окне
 * таблица или значки, правая кнопка — меню, буфер «Вырезать / Копировать /
 * Вставить», «Свойства», «Параметры». Дискеты винта — папки, области
 * пользователя — папки USER1..USER31 внутри.
 *
 * Пишет сразу, как Windows: подтверждение спрашивается только там, где теряется
 * содержимое. Корзины нет — удаление безвозвратное, о чём и спрашивается.
 * Разговор с платой — общий с NC (nc_core.mjs), остальное своё: три морды
 * независимы, решение владельца 30.10.2026.
 */
import { h, render } from 'preact';
import { useState, useEffect, useRef } from 'preact/hooks';
import htm from 'htm';
import * as core from '/nc_core.mjs';
import { Layout, USER_MAX, LAB_LEN, koi8, dir_stats, split_name } from '/disk.mjs';
import { zip } from '/zip.mjs';
import { Mirror, toggle_full } from '/vscreen.mjs';
import { LANGS, RU as RU_UI, RU_FORMS, ru_plural } from '/i18n.mjs';
import { NC_RU, NC_FORMS } from '/nc_i18n.mjs';
import { WIN_RU, WIN_FORMS } from '/win_i18n.mjs';

const html = htm.bind(h);
const { disk } = core;

/* ------------------------------------------------------------ привычки */
const PREF = 'combolite.';
const pref_get = (k, d) => { try { const v = localStorage.getItem(PREF + k); return v === null ? d : v } catch { return d } };
const pref_set = (k, v) => { try { localStorage.setItem(PREF + k, String(v)) } catch {} };

const st = {
  lang: LANGS[pref_get('lang', '')] ? pref_get('lang', '') : (/^ru\b/i.test(navigator.language || '') ? 'ru' : 'en'),
  theme: pref_get('win.theme', 'system'),
  view: pref_get('win.view', 'details'),
  sort: { k: 'name', up: true },
  loc: { d: 'pc', p: [] }, back: [], fwd: [],
  sel: new Set(), anchor: null, q: '',
  clip: null, menu: null, dlg: null, prog: null, toasts: [],
  settings: null, side: false, rename: null, drop: null,
  login: false, setup: null, ready: false,
};
let bump = () => {};

function t(en, ...a) {
  let out = en;
  if (st.lang === 'ru') {
    if (WIN_RU[en] !== undefined) out = WIN_RU[en];
    else if (NC_RU[en] !== undefined) out = NC_RU[en];
    else if (RU_UI[en] !== undefined) out = RU_UI[en];
  }
  return a.length ? out.replace(/%(\d)/g, (_, i) => a[i - 1]) : out;
}
const plural = (k, one, many) => {
  const forms = WIN_FORMS[one] || NC_FORMS[one] || RU_FORMS[one];
  return st.lang === 'ru' && forms ? `${k} ${ru_plural(k, forms)}` : `${k} ${k === 1 ? one : many}`;
};
const why = e => e && e.key
  ? t(e.key, ...e.args.map(a => a && a.one !== undefined ? plural(a.n, a.one, a.many) : a))
  : e && e.status === 409 ? t('the Vector is working with the disk — try again in a moment')
  : String(e && e.message || e);
/* номер дискеты — четыре 16-ричных знака, как у «Вектора» и в именах образов */
const num = n => n.toString(16).toUpperCase().padStart(4, '0');
const kb = n => n === undefined ? '' : n < 1024 ? t('%1 bytes', n) : n < 1048576 ? t('%1 KB', Math.ceil(n / 1024))
                                       : t('%1 MB', (n / 1048576).toFixed(1));

function wear_theme() {
  const dark = st.theme === 'dark' || (st.theme === 'system' && matchMedia('(prefers-color-scheme: dark)').matches);
  document.documentElement.dataset.theme = dark ? 'dark' : 'light';
}

/* ---------------------------------------------------------------- значки
 * Свои, в духе Fluent: картинок у платы нет, и тащить шрифт значков ради
 * трёх десятков незачем. */
const S = (d, sz = 16) => html`<svg width=${sz} height=${sz} viewBox="0 0 16 16" fill="none" stroke="currentColor"
  stroke-width="1.2" stroke-linecap="round" stroke-linejoin="round">${d}</svg>`;
const I = {
  back: S(html`<path d="M13 8H3M7 4 3 8l4 4"/>`), fwd: S(html`<path d="M3 8h10M9 4l4 4-4 4"/>`),
  up: S(html`<path d="M8 13V3M4 7l4-4 4 4"/>`), reload: S(html`<path d="M13 8a5 5 0 1 1-1.5-3.5M13 3v3h-3"/>`),
  search: S(html`<circle cx="7" cy="7" r="4"/><path d="m10 10 3.5 3.5"/>`),
  cut: S(html`<circle cx="4.5" cy="12" r="2"/><circle cx="11.5" cy="12" r="2"/><path d="M6 10.5 12 2M10 10.5 4 2"/>`),
  copy: S(html`<rect x="5" y="5" width="8" height="9" rx="1.2"/><path d="M3 11V3.2C3 2.5 3.5 2 4.2 2H10"/>`),
  paste: S(html`<rect x="3" y="3" width="10" height="11" rx="1.2"/><path d="M6 3V2h4v1"/>`),
  rename: S(html`<path d="M2 12h12M10.5 3.5l2 2L7 11H5V9z"/>`),
  del: S(html`<path d="M3 4.5h10M6.5 4.5V3h3v1.5M4.5 4.5l.6 9h5.8l.6-9"/>`),
  newf: S(html`<path d="M1.5 4.5v8c0 .6.4 1 1 1h11c.6 0 1-.4 1-1V6c0-.6-.4-1-1-1H8L6.5 3.5h-4c-.6 0-1 .4-1 1zM8 7.5v4M6 9.5h4"/>`),
  sort: S(html`<path d="M4 3v10M2 11l2 2 2-2M9 4h5M9 8h4M9 12h3"/>`),
  view: S(html`<rect x="2" y="2" width="5" height="5" rx="1"/><rect x="9" y="2" width="5" height="5" rx="1"/><rect x="2" y="9" width="5" height="5" rx="1"/><rect x="9" y="9" width="5" height="5" rx="1"/>`),
  more: S(html`<circle cx="3.5" cy="8" r=".6"/><circle cx="8" cy="8" r=".6"/><circle cx="12.5" cy="8" r=".6"/>`),
  down: S(html`<path d="M8 2v9M4.5 7.5 8 11l3.5-3.5M3 14h10"/>`),
  upl: S(html`<path d="M8 11V2M4.5 5.5 8 2l3.5 3.5M3 14h10"/>`),
  props: S(html`<rect x="2.5" y="2.5" width="11" height="11" rx="1.5"/><path d="M5 6h6M5 8.5h6M5 11h3"/>`),
  gear: S(html`<circle cx="8" cy="8" r="2.2"/><path d="M8 1.5v2M8 12.5v2M1.5 8h2M12.5 8h2M3.4 3.4l1.4 1.4M11.2 11.2l1.4 1.4M3.4 12.6l1.4-1.4M11.2 4.8l1.4-1.4"/>`),
  screen: S(html`<rect x="1.5" y="2.5" width="13" height="9" rx="1"/><path d="M5.5 14h5M8 11.5V14"/>`),
  pc: S(html`<rect x="1.5" y="2.5" width="13" height="8.5" rx="1"/><path d="M4.5 14h7"/>`),
  menu: S(html`<path d="M2 4h12M2 8h12M2 12h12"/>`),
  close: S(html`<path d="M4 4l8 8M12 4l-8 8"/>`),
  chev: S(html`<path d="m6 4 4 4-4 4"/>`, 12),
  zip: S(html`<path d="M3.5 1.5h6l3 3v10h-9zM7 3v1M7 5v1M7 7v1M6.5 9h1v2h-1z"/>`),
};
/* Крупные: папка, дискета, накопитель, файл, разные по роду. */
const big = (kind, sz) => {
  const s = sz || 20;
  if (kind === 'folder') return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><path d="M1.5 5.5c0-.8.6-1.5 1.5-1.5h4.4l1.8 1.8H17c.8 0 1.5.7 1.5 1.5V15c0 .8-.7 1.5-1.5 1.5H3c-.9 0-1.5-.7-1.5-1.5z" fill="var(--folder)"/><path d="M1.5 8h17v7c0 .8-.7 1.5-1.5 1.5H3c-.9 0-1.5-.7-1.5-1.5z" fill="var(--folder2)"/></svg>`;
  if (kind === 'floppy') return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><path d="M3 2.5h11.5l2.5 2.5v11.5c0 .6-.4 1-1 1H3c-.6 0-1-.4-1-1v-13c0-.6.4-1 1-1z" fill="var(--floppy)"/><rect x="5.5" y="2.5" width="8" height="5" rx=".5" fill="#dfe8f5"/><rect x="10.8" y="3.3" width="1.6" height="3.4" fill="var(--floppy)"/><rect x="4.5" y="10.5" width="11" height="6" rx=".6" fill="#ffffff"/></svg>`;
  if (kind === 'drive') return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><rect x="1.5" y="6" width="17" height="8" rx="1.5" fill="#8a96a5"/><rect x="1.5" y="10" width="17" height="4" rx="1.5" fill="#6e7a89"/><circle cx="15" cy="12" r="1" fill="#7ee07e"/></svg>`;
  if (kind === 'sd') return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><path d="M5 2h8l3 3v12c0 .6-.4 1-1 1H5c-.6 0-1-.4-1-1V3c0-.6.4-1 1-1z" fill="#3b4652"/><path d="M7 2v3M9 2v3M11 2v3M13 2v3" stroke="#d9b44a" stroke-width="1"/></svg>`;
  const tint = { exe: '#2f7d32', text: '#3a6fb0', basic: '#8a4fbf', asm: '#b06a1f', image: '#c0392b', arch: '#7a6a3a' }[kind] || 'var(--file)';
  return html`<svg width=${s} height=${s} viewBox="0 0 20 20"><path d="M4 1.5h8l4 4v12c0 .6-.4 1-1 1H4c-.6 0-1-.4-1-1v-15c0-.6.4-1 1-1z" fill="var(--card2)" stroke="var(--line2)"/><path d="M12 1.5v4h4" fill="none" stroke="var(--line2)"/><rect x="5" y="11" width="10" height="4.5" rx="1" fill=${tint}/></svg>`;
};

const ext_of = n => { const i = n.lastIndexOf('.'); return i > 0 ? n.slice(i + 1).toUpperCase() : '' };
const KINDS = { COM: 'exe', EXE: 'exe', TXT: 'text', DOC: 'text', HLP: 'text', ME: 'text', BAS: 'basic', ASM: 'asm',
                MAC: 'asm', FDD: 'image', EDD: 'image', ZIP: 'arch', ARC: 'arch', LZH: 'arch', PCK: 'arch' };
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

/* ---------------------------------------------------------------- места
 * loc: { d: 'pc' | 'hdd' | 'sd', p: [...] }. На винте p = [дискета] или
 * [дискета, AREA + область]: числа не путаются с номерами дискет. */
const AREA = 0x100;
const same_loc = (a, b) => a.d === b.d && a.p.length === b.p.length && a.p.every((x, i) => x === b.p[i]);
/* Диск винта так же, как в списке: «метка (номер)» или «Диск номер». */
const disk_name = n => { const lab = disk.labels.get(n); return lab ? `${lab} (${num(n)})` : t('Disk %1', num(n)) };
const loc_name = (d, p) => {
  if (d === 'pc') return t('This board');
  if (d === 'hdd' && !p.length) return t('ComboLite HD');
  if (d === 'sd' && !p.length) return sd_name();
  const last = p[p.length - 1];
  if (d === 'hdd') {
    if (p.length === 2) return 'USER' + (last - AREA);
    return disk_name(last);
  }
  return last;
};

let rev5 = null, board = null, upd = null, soft = [];
/* Карта зовётся своей меткой тома, как «Macintosh HD»; без метки — «SD-карта». */
const sd_name = () => rev5 && rev5.label ? rev5.label : t('SD card');
let no_hdd = '', scanning = '';        /* винта-папки нет: почему (core.hdd_why) */

/* WebDAV: имя и пароль — в sessionStorage вкладки, тот же ящик, что у NC. */
const dav_auth = () => { try { return sessionStorage.getItem('nc.dav') || '' } catch { return '' } };
const dav_ok = () => !!(rev5 && rev5.dav_on && rev5.dav_ready && dav_auth());
async function dav(method, path, body, extra) {
  const r = await fetch('/dav/' + path.split('/').map(encodeURIComponent).join('/'),
                        { method, body, headers: { Authorization: 'Basic ' + dav_auth(), ...(extra || {}) } });
  if (r.status === 401) { try { sessionStorage.removeItem('nc.dav') } catch {} throw new Error(t('WebDAV refused the name or password')) }
  if (!r.ok && r.status !== 207) throw new core.ApiError(r.status, r.statusText);
  return r;
}
const sd_cache = new Map(), sd_loading = new Set();
async function sd_load(p) {
  const key = p.join('/');
  if (sd_loading.has(key)) return;
  sd_loading.add(key);
  try {
    const r = await dav('PROPFIND', key + (key ? '/' : ''), null, { Depth: '1' });
    const doc = new DOMParser().parseFromString(await r.text(), 'application/xml');
    const me = ('/dav/' + (key ? key + '/' : '')).replace(/\/$/, '');
    const out = [];
    for (const resp of doc.getElementsByTagNameNS('DAV:', 'response')) {
      const href = decodeURIComponent(resp.getElementsByTagNameNS('DAV:', 'href')[0].textContent).replace(/\/$/, '');
      if (href === me) continue;
      const name = href.split('/').pop();
      if (name.startsWith('.')) continue;
      const len = resp.getElementsByTagNameNS('DAV:', 'getcontentlength')[0];
      out.push({ name, dir: resp.getElementsByTagNameNS('DAV:', 'collection').length > 0, size: len ? +len.textContent : undefined });
    }
    sd_cache.set(key, out);
  } catch (e) { sd_cache.set(key, []); toast(why(e), 'err') }
  finally { sd_loading.delete(key); bump() }
}
async function sd_reread() {
  sd_cache.clear();
  try { rev5 = await core.json('/api/rev5') } catch {}
  bump();
}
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

/* Содержимое места: [{key, kind, name, dir, size, ...}]. */
function list(loc) {
  const { d, p } = loc;
  if (d === 'pc') {
    const out = [{ key: 'd:hdd', kind: 'drive', d: 'hdd', dir: true, name: t('ComboLite HD') }];
    if (rev5) out.push({ key: 'd:sd', kind: 'drive', d: 'sd', dir: true, name: sd_name() });
    return out;
  }
  if (d === 'hdd') {
    if (!disk.geom) return [];
    if (!p.length) {
      const out = [];
      for (let n = 1; n <= disk.geom.floppies; n++) {
        const raw = disk.dirRaw.get(n), lab = disk.labels.get(n) || '';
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
    if (!rev5) return [];
    const key = p.join('/');
    if (dav_ok()) {
      if (!sd_cache.has(key)) { sd_load(p); return [] }
      return sd_cache.get(key).map(e => ({ key: 's:' + e.name, kind: e.dir ? 'sddir' : 'sdfile', dir: e.dir, name: e.name,
                                          size: e.size, path: (key ? key + '/' : '') + e.name, attrs: sd_tag(p, e.name) }));
    }
    if (!p.length) return [{ key: 's:fdd', kind: 'sddir', dir: true, name: 'fdd', path: 'fdd' },
                           ...rev5.edd.map(n => ({ key: 's:' + n, kind: 'sdfile', name: n, path: n, attrs: sd_tag(p, n) }))];
    if (p[0] === 'fdd' && p.length === 1)
      return rev5.fdd.map(n => ({ key: 's:' + n, kind: 'sdfile', name: n, path: 'fdd/' + n, attrs: sd_tag(p, n) }));
    return [];
  }
  return [];
}
const virt_areas = new Map();

/* Поиск: в корне винта — по всем дискетам сразу, иначе — в этой папке. */
function mask_rx(m) {
  const s = m.includes('*') || m.includes('?') ? m : '*' + m + '*';
  return new RegExp('^' + s.replace(/[.+^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '.*').replace(/\?/g, '.') + '$', 'i');
}
function shown_items() {
  const q = st.q.trim();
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
    name: (a, b) => (a.sortn !== undefined && b.sortn !== undefined ? a.sortn - b.sortn : a.name.localeCompare(b.name, 'en', { numeric: true })),
    type: (a, b) => type_of(a).localeCompare(type_of(b)) || a.name.localeCompare(b.name),
    size: (a, b) => (a.size || 0) - (b.size || 0),
    free: (a, b) => (a.free || 0) - (b.free || 0),
  }[k] || (() => 0);
  const dirs = items.filter(x => x.dir).sort(by), files = items.filter(x => !x.dir).sort(by);
  if (!up) { dirs.reverse(); files.reverse() }
  return [...dirs, ...files];
}

/* -------------------------------------------------------------- переходы */
function go(loc, keep_hist) {
  if (!keep_hist) { st.back.push(st.loc); st.fwd = [] }
  st.loc = loc; st.sel.clear(); st.anchor = null; st.q = ''; st.rename = null; st.side = false;
  if (loc.d === 'hdd' && loc.p.length && !disk.dirs.has(loc.p[0]))
    core.read_dir(loc.p[0]).then(bump, e => toast(why(e), 'err'));
  if (loc.d === 'sd' && !rev5) sd_reread();
  bump();
}
const go_back = () => { if (st.back.length) { st.fwd.push(st.loc); go(st.back.pop(), true) } };
const go_fwd = () => { if (st.fwd.length) { st.back.push(st.loc); go(st.fwd.pop(), true) } };
const go_up = () => {
  const { d, p } = st.loc;
  if (d === 'pc') return;
  go(p.length ? { d, p: p.slice(0, -1) } : { d: 'pc', p: [] });
};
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
  if (it.kind === 'sdfile' && /\.(fdd|edd)$/i.test(it.name)) return sd_menu(it);
  return view(it);
}

/* ---------------------------------------------------------------- окна */
function dialog(render, wide) {
  return new Promise(res => { st.dlg = { render, wide, close: v => { st.dlg = null; bump(); res(v) } }; bump() });
}
function confirm({ title, text, ok, danger, cancel }) {
  return dialog(close => html`
    <div class="db"><h2>${title}</h2><div>${text}</div></div>
    <div class="df"><button class=${'btn ' + (danger ? 'danger' : 'pri')} onClick=${() => close(true)}>${ok || t('OK')}</button>
      <button class="btn" onClick=${() => close(false)}>${cancel || t('Cancel')}</button></div>`);
}
const alert_ = (title, text) => dialog(close => html`
  <div class="db"><h2>${title}</h2><div style="white-space:pre-wrap">${text}</div></div>
  <div class="df"><button class="btn pri" onClick=${() => close()}>${t('OK')}</button></div>`);
function prompt({ title, label, value, note, max, password }) {
  let v = value || '';
  return dialog(close => html`
    <div class="db"><h2>${title}</h2>
      <label class="field"><span>${label}</span>
        <input class="tx" type=${password ? 'password' : 'text'} value=${v} maxlength=${max || 200} autofocus
          ref=${el => el && !el.dataset.f && (el.dataset.f = 1, setTimeout(() => { el.focus(); el.select() }))}
          onInput=${e => { v = e.target.value }} onKeyDown=${e => e.key === 'Enter' && close(v)}/></label>
      ${note && html`<p class="note">${note}</p>`}</div>
    <div class="df"><button class="btn pri" onClick=${() => close(v)}>${t('OK')}</button>
      <button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button></div>`);
}

let toast_id = 0;
function toast(text, kind, action) {
  const id = ++toast_id;
  st.toasts = [...st.toasts.slice(-3), { id, text, kind: kind || '', action }];
  setTimeout(() => { st.toasts = st.toasts.filter(x => x.id !== id); bump() }, kind === 'err' ? 12000 : 5000);
  bump();
}

/* Ход долгой работы: окно внизу справа. */
async function busy(title, fn) {
  st.prog = { title, text: '', frac: -1 };
  bump();
  const set = (text, frac) => { st.prog = { title, text, frac: frac === undefined ? -1 : frac }; bump() };
  try { return await fn(set) }
  finally { st.prog = null; bump() }
}

/* ------------------------------------------------------- чтение и запись */
async function gather(loc, items, set) {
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
      if (!dav_ok()) throw new Error(t('the card can be read only over WebDAV: Settings → WebDAV'));
      set(t('Reading %1', it.name));
      out.push({ name: it.name, data: new Uint8Array(await (await dav('GET', it.path)).arrayBuffer()) });
    } else if (it.kind === 'sddir') throw new Error(t('copy the files inside the folder, not the folder'));
    else if (it.host) out.push({ name: it.name, data: new Uint8Array(await it.host.arrayBuffer()) });
  }
  for (const f of out) if (!f.image && /\.fdd$/i.test(f.name)) f.image = true;
  return out;
}

const fs_safe = name => [...String(name)].map(c => (c === '/' || c === '\\' || c.charCodeAt(0) < 0x20) ? '_' : c).join('');

/* Положить в место. Образ на дискету — целиком; совпавшие имена — как в
 * Windows: заменить или пропустить. false — человек передумал. */
async function put(loc, files, onto) {
  if (loc.d === 'pc') throw new Error(t('open a disk or folder first'));
  if (loc.d === 'sd') {
    if (!dav_ok()) throw new Error(t('the card can be written only over WebDAV: Settings → WebDAV'));
    await busy(t('Copying'), async set => {
      let i = 0;
      for (const f of files) { set(t('Writing %1', f.name), i++ / files.length); await dav('PUT', [...loc.p, fs_safe(f.name)].join('/'), f.data) }
    });
    await sd_reread();
    return true;
  }
  let p = loc.p;
  if (!p.length && files.length && files.every(f => f.image) && !onto) return fold_insert(files);
  if (!p.length) {
    if (onto && onto.kind === 'floppy') p = [onto.n];
    else if (files.length === 1 && files[0].image) throw new Error(t('select the disk to write the image onto'));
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
        /* имя образа винта-папки: 0001_Games_2.fdd -> «Games 2», как у новой дискеты в fold_insert */
        const lab = f.name.replace(/\.fdd\b.*$/i, '').replace(/^[0-9A-Fa-f]{4}(?:_|$)/, '').replace(/_/g, ' ').trim().slice(0, LAB_LEN);
        if ([...lab].every(c => koi8(c) !== 0x3F || c === '?')) await core.write_label(n, lab);
      }
    });
    return true;
  }
  const u = p.length > 1 ? p[1] - AREA : null;
  const lay0 = new Layout(disk.dirRaw.get(n));
  const items = files.map(f => {
    const raw = f.raw || core.host_name(f.name);
    return { ...f, raw, user: u !== null ? u : (f.user || 0) };
  });
  const clash = items.filter(f => lay0.find_raw(f.raw, f.user).length);
  let skip = new Set();
  if (clash.length) {
    const r = await dialog(close => html`
      <div class="db"><h2>${t('Replace or skip files')}</h2>
        <p>${t('The destination already has %1:', plural(clash.length, 'file', 'files'))}
          ${' ' + clash.slice(0, 4).map(f => Layout.show(f.raw)).join(', ')}${clash.length > 4 ? '…' : ''}</p></div>
      <div class="df"><button class="btn pri" onClick=${() => close('over')}>${t('Replace the files')}</button>
        <button class="btn" onClick=${() => close('skip')}>${t('Skip these files')}</button>
        <button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button></div>`);
    if (!r) return false;
    if (r === 'skip') skip = new Set(clash.map(f => f.user + ':' + f.raw));
  }
  const todo = items.filter(f => !skip.has(f.user + ':' + f.raw));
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

async function remove(loc, items) {
  if (loc.d === 'hdd') {
    const fl = items.filter(x => x.kind === 'floppy');
    if (fl.length) {
      await busy(t('Formatting'), async set => {
        for (const it of fl) {
          set(t('Erasing disk %1', num(it.n)));
          await core.edit_floppy(it.n, lay => lay.erase());
          if (disk.labels.get(it.n)) await core.write_label(it.n, '');
        }
      });
      return;
    }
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
    if (!dav_ok()) throw new Error(t('the card can be written only over WebDAV: Settings → WebDAV'));
    await busy(t('Deleting'), async set => { for (const it of items) { set(it.name); await dav('DELETE', it.path) } });
    await sd_reread();
  }
}

/* ---------------------------------------------------------------- команды */
const sel_items = () => shown_items().filter(x => st.sel.has(x.key));

function cut_copy(cut) {
  const items = sel_items().filter(x => x.kind !== 'drive');
  if (!items.length) return;
  st.clip = { cut, loc: { ...st.loc, p: [...st.loc.p] }, items };
  toast(cut ? t('%1 cut', plural(items.length, 'item', 'items')) : t('%1 copied', plural(items.length, 'item', 'items')));
}

/* Вставка: в эту папку, а в корне винта — на выбранную дискету. */
async function paste(into) {
  const c = st.clip;
  if (!c) return;
  const target = into ? (into.kind === 'dirloc' ? into.loc : loc_of(into)) : st.loc;
  const onto = !into && st.loc.d === 'hdd' && !st.loc.p.length ? sel_items().find(x => x.kind === 'floppy') : null;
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
    const files = await busy(t('Copying'), set => gather(c.loc, c.items, set));
    if (!await put(target, files, onto)) return;
    if (c.cut) { await remove(c.loc, c.items); st.clip = null }
  } catch (e) { toast(why(e), 'err') }
}

async function del() {
  const items = sel_items().filter(x => x.kind !== 'drive');
  if (!items.length) return;
  const fl = items.filter(x => x.kind === 'floppy');
  if (fl.length) return fold_delete(fl.map(x => x.n));
  const what = items.length === 1 ? `«${items[0].name}»` : plural(items.length, 'item', 'items');
  if (!await confirm({ title: t('Delete permanently?'), danger: true, ok: t('Delete'),
                       text: t('Delete %1 permanently? There is no Recycle Bin here.', what) })) return;
  try { await remove(st.loc, items); st.sel.clear() } catch (e) { toast(why(e), 'err') }
}

async function rename(it, to) {
  to = to.trim();
  if (!to || to === it.name) return;
  try {
    if (it.kind === 'floppy') {
      const lab = to.replace(/\s*\([0-9A-F]+\)$/i, '');
      if (hf.in_scheme(disk.fold.names)) return await fold_label(it.n, lab);
      return await set_label(it.n, lab);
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
      if (!dav_ok()) throw new Error(t('the card can be written only over WebDAV: Settings → WebDAV'));
      await dav('MOVE', it.path, null, { Destination: location.origin + '/dav/' + [...st.loc.p, to].map(encodeURIComponent).join('/'), Overwrite: 'F' });
      await sd_reread();
    }
  } catch (e) { toast(why(e), 'err') }
}

async function set_label(n, lab) {
  lab = lab.trim().slice(0, LAB_LEN);
  if (![...lab].every(c => koi8(c) !== 0x3F || c === '?')) throw new Error(t('the label holds a character KOI-8 does not have'));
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
    st.sel = new Set(['a:' + u]);
    return bump();
  }
  if (d === 'sd') {
    if (!dav_ok()) return toast(t('the card can be written only over WebDAV: Settings → WebDAV'), 'err');
    const v = await prompt({ title: t('New folder'), label: t('Name'), value: t('New folder') });
    if (!v) return;
    try { await dav('MKCOL', [...p, fs_safe(v)].join('/')); await sd_reread() } catch (e) { toast(why(e), 'err') }
    return;
  }
  toast(t('user areas live in the root of a disk'), 'err');
}

/* Загрузка с компьютера: в эту папку или на дискету под курсором. */
function upload(onto) {
  const inp = document.createElement('input');
  inp.type = 'file'; inp.multiple = true;
  inp.onchange = () => upload_files([...inp.files], onto);
  inp.click();
}
async function upload_files(list_, onto) {
  if (!list_.length) return;
  const target = onto && onto.kind === 'dirloc' ? onto.loc : onto && loc_of(onto) && onto.kind !== 'floppy' ? loc_of(onto) : st.loc;
  try {
    const files = await busy(t('Uploading'), set => gather(null, list_.map(f => ({ host: f, name: f.name })), set));
    await put(target, files, onto && onto.kind === 'floppy' ? onto : (target.d === 'hdd' && !target.p.length ? sel_items().find(x => x.kind === 'floppy') : null));
  } catch (e) { toast(why(e), 'err') }
  bump();
}

function save_blob(data, name) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([data], { type: 'application/octet-stream' }));
  a.download = name;
  document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 10000);
}

/* Скачать: файл — как есть, дискету — образом .fdd, несколько — одним .zip. */
async function download(items, as_zip) {
  items = (items || sel_items()).filter(x => x.kind !== 'drive');
  if (!items.length) return;
  try {
    const files = await busy(t('Downloading'), set => gather(st.loc, items, set));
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
  try { data = (await busy(t('Opening'), set => gather(st.loc, [it], set)))[0].data } catch (e) { return toast(why(e), 'err') }
  dialog(close => html`<${Viewer} name=${it.name} data=${data} close=${close}/>`, true);
}
function Viewer({ name, data, close }) {
  const [code, setCode] = useState(pref_get('win.code', 'koi8'));
  const [hex, setHex] = useState(false);
  let text;
  if (hex) {
    const rows = [];
    for (let o = 0; o < Math.min(data.length, 65536); o += 16) {
      const r = data.subarray(o, o + 16);
      rows.push(o.toString(16).padStart(6, '0') + '  ' + Array.from(r, b => b.toString(16).padStart(2, '0')).join(' ').padEnd(48) +
                '  ' + CODES[code](r.map(b => (b & 0x7F) < 32 ? 0x2E : b)));
    }
    text = rows.join('\n');
  } else {
    let end = data.indexOf(0x1A);
    if (end < 0) end = data.length;
    text = CODES[code](data.subarray(0, end)).replace(/\r\n?/g, '\n').replace(/[\u0000-\u0008\u000b-\u001f]/g, '·');
  }
  return html`<div class="db"><h2>${name}</h2>
      <div style="display:flex;gap:8px;margin-bottom:8px;align-items:center">
        <select class="tx" value=${code} onChange=${e => { setCode(e.target.value); pref_set('win.code', e.target.value) }}>
          <option value="koi8">KOI-8</option><option value="koi7">KOI-7</option><option value="cp866">CP866</option></select>
        <label class="chk"><input type="checkbox" checked=${hex} onChange=${() => setHex(!hex)}/>${t('Hex')}</label>
        <span class="note">${kb(data.length)}</span></div>
      <pre class="out" style="max-height:60vh">${text}</pre></div>
    <div class="df"><button class="btn" onClick=${() => save_blob(data, fs_safe(name))}>${t('Download')}</button>
      <span class="grow"></span><button class="btn pri" onClick=${() => close()}>${t('Close')}</button></div>`;
}

/* -------------------------------------------------------------- свойства */
async function props(it) {
  if (!it) {
    const { d, p } = st.loc;
    if (d === 'hdd' && p.length) it = list({ d, p: [] }).find(x => x.n === p[0]);
    else if (d === 'hdd' || d === 'pc') return drive_props();
    else return;
  }
  if (it.kind === 'drive') return it.d === 'hdd' ? drive_props() : open_settings('dev');
  if (it.kind === 'floppy') return floppy_props(it.n);
  if (it.kind === 'file') return file_props(it);
  if (it.kind === 'area') return alert_(it.name, `${t('User area')} · ${plural(it.files, 'file', 'files')} · ${kb(it.size)}`);
  return alert_(it.name, `${type_of(it)}${it.size !== undefined ? ' · ' + kb(it.size) : ''}`);
}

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
  let lab = disk.labels.get(n) || '';
  const r = await dialog(close => html`
    <div class="db"><h2>${t('Disk %1 properties', num(n))}</h2>
      <p class="note">${t('File:')} ${fname(n)}</p>
      <label class="field"><span>${t('Label')}</span><input class="tx" value=${lab} maxlength=${LAB_LEN}
        onInput=${e => { lab = e.target.value }}/></label>
      <div class="pie"><${Pie} used=${ds.used_blocks} free=${ds.free_blocks}/>
        <div class="kv"><span>${t('Used')}</span><b>${kb(ds.used_blocks * 2048)}</b>
          <span>${t('Free')}</span><b>${kb(ds.free_blocks * 2048)}</b>
          <span>${t('Files')}</span><b>${(disk.dirs.get(n) || []).length}</b>
          <span>${t('Free entries')}</span><b>${ds.free_slots}</b>
          ${(bad.safe.length + bad.risky.length) > 0 && html`<span>${t('Damaged')}</span><b class="danger-t">${bad.safe.length + bad.risky.length}</b>`}</div></div>
      <h4 style="margin:14px 0 6px">${t('Tools')}</h4>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <button class="btn" onClick=${() => close('check')}>${t('Check')}</button>
        <button class="btn" onClick=${() => close('swap')}>${t('Swap with…')}</button>
        <button class="btn" onClick=${() => close('move')}>${t('Move to…')}</button>
        <button class="btn" onClick=${() => close('img')}>${t('Download image')}</button>
        <button class="btn" onClick=${() => close('fmt')}>${t('Format…')}</button></div></div>
    <div class="df"><button class="btn pri" onClick=${() => close('ok')}>${t('OK')}</button>
      <button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button></div>`);
  try {
    if (r === 'ok' && lab.trim() !== (disk.labels.get(n) || '').trim())
      hf.in_scheme(disk.fold.names) ? await fold_label(n, lab) : await busy(t('Label'), () => set_label(n, lab));
    if (r === 'move') await fold_move(n);
    if (r === 'check') await check_disk(n);
    if (r === 'swap') await swap_disk(n);
    if (r === 'img') await download([list({ d: 'hdd', p: [] }).find(x => x.n === n)]);
    if (r === 'fmt') await format_one(n);         /* очистить, номер остаётся; удалить диск — del */
  } catch (e) { toast(why(e), 'err') }
  bump();
}

async function format_one(n) {
  if (!await confirm({ title: t('Format the disk?'), danger: true, ok: t('Format'),
                       text: t('All files on %1 and the label are lost. There is no Recycle Bin here.', num(n)) })) return;
  await remove({ d: 'hdd', p: [] }, [{ kind: 'floppy', n }]);
}

async function check_disk(n) {
  const raw = disk.dirRaw.get(n), bad = new Layout(raw).bad_slots();
  if (!bad.safe.length) return alert_(t('Check disk %1', num(n)),
    bad.risky.length ? t('Risky entries point at blocks of a file and are left alone.') + ` (${bad.risky.length})` : t('No errors found.'));
  if (!await confirm({ title: t('Check disk %1', num(n)), ok: t('Repair'),
                       text: t('%1 can be freed safely.', plural(bad.safe.length, 'damaged entry', 'damaged entries')) })) return;
  const got = await busy(t('Check disk %1', num(n)), () => core.edit_floppy(n, lay => lay.repair()));
  toast(t('%1 freed', plural(got, 'damaged entry', 'damaged entries')), 'ok');
}

async function swap_disk(n) {
  /* Два списка, как в списке дисков: первый — этот диск, его не выбрать; второй — с каким. */
  const all = [];
  for (let k = 1; k <= disk.geom.floppies; k++) if (k !== n) all.push(k);
  let m = n < disk.geom.floppies ? n + 1 : all[0];
  const ok = await dialog(close => html`
    <div class="db"><h2>${t('Swap disks')}</h2>
      <label class="field"><span>${t('Disk')}</span>
        <select class="tx" disabled><option>${disk_name(n)}</option></select></label>
      <label class="field"><span>${t('Swap with')}</span>
        <select class="tx" autofocus onChange=${e => { m = +e.target.value }}>
          ${all.map(k => html`<option key=${k} value=${k} selected=${k === m}>${disk_name(k)}</option>`)}</select></label>
      <p class="note">${t('Swapping moves the whole disk, label included, to the other number and that one here. An interruption spoils both.')}</p></div>
    <div class="df"><button class="btn danger" onClick=${() => close(true)}>${t('Swap')}</button>
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button></div>`);
  if (!ok || !m || m === n) return;
  if (hf.in_scheme(disk.fold.names)) {      /* переименованием, метки едут с образами */
    if (!await fold_ready()) return;
    const items = hf.keep_items(disk.fold.names);
    [items[n - 1], items[m - 1]] = [items[m - 1], items[n - 1]];
    items[n - 1].moved = items[m - 1].moved = true;
    return fold_go(t('Swap disks'), items, t('Disks %1 and %2 swapped.', num(n), num(m)));
  }
  await busy(t('Swap disks'), set => core.swap_floppies(n, m, d => set(t('swapping %1 and %2…', num(n), num(m)), d / 1570)));
}

async function file_props(it) {
  const f = it.f;
  let ro = f.ro, sys = f.sys;
  const r = await dialog(close => html`
    <div class="db"><h2>${it.name}</h2>
      <div class="kv"><span>${t('Type')}</span><b>${type_of(it)}</b>
        <span>${t('Location')}</span><b>HDD:\\${num(it.n)}${it.user ? '\\USER' + it.user : ''}</b>
        <span>${t('Size')}</span><b>${kb(f.size)} (${t('%1 bytes', f.size.toLocaleString('en'))})</b>
        <span>${t('On disk')}</span><b>${kb(f.blocks.length * 2048)}, ${plural(f.blocks.length, 'block', 'blocks')}</b>
        <span>${t('Directory entries')}</span><b>${f.extents.length}</b></div>
      <h4 style="margin:14px 0 6px">${t('Attributes')}</h4>
      <label class="chk"><input type="checkbox" checked=${ro} onChange=${e => { ro = e.target.checked }}/>${t('Read-only')}</label>
      <label class="chk"><input type="checkbox" checked=${sys} onChange=${e => { sys = e.target.checked }}/>${t('Hidden (SYS)')}</label></div>
    <div class="df"><button class="btn pri" onClick=${() => close(true)}>${t('OK')}</button>
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button></div>`);
  if (!r || (ro === f.ro && sys === f.sys)) return;
  try { await busy(t('Attributes'), () => core.edit_floppy(it.n, lay => core.set_attrs(lay, f.raw, it.user, ro, sys))) }
  catch (e) { toast(why(e), 'err') }
}

function drive_props() {
  const i = disk.info || {};
  return alert_(t('ComboLite HD'), [
    `${t('Source')}: ${i.model || '—'}`, `${t('Capacity')}: ${t('%1 MB', ((i.sectors || 0) * 512 / 1048576).toFixed(1))}`,
    `${t('Disks')}: ${disk.geom ? disk.geom.floppies : '—'}`, `${t('State')}: ${t(i.drive || '?')}`,
    `${t('Writes')}: ${i.read_only ? t('refused — the board is read-only') : t('allowed')}`].join('\n'));
}

/* Образ на карте: что с ним сделать. */
async function sd_menu(it) {
  const fdd = /\.fdd$/i.test(it.name), inroot = !st.loc.p.length;
  const acts = [];
  if (fdd && !inroot) {
    if (rev5.hdd === 'folder') acts.push(['sys', t('System tracks of the HDD from it')]);
    acts.push(['vfdA', t('Into the virtual drive as A:')], ['vfdB', t('Into the virtual drive as B:')],
              ['wrA', t('Write it onto the floppy in A:')], ['wrB', t('Write it onto the floppy in B:')]);
  }
  if (!fdd && inroot) acts.push(['kd1', t('Quasi-disk 10h from it')], ['kd2', t('Quasi-disk 11h from it')]);
  if (!acts.length) return;
  const k = await dialog(close => html`<div class="db"><h2>${it.name}</h2>
      <div class="list">${acts.map(([k, l]) => html`<div class="li" onClick=${() => close(k)}>${l}</div>`)}</div></div>
    <div class="df"><button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button></div>`);
  if (!k) return;
  const enc = encodeURIComponent;
  try {
    if (k === 'sys') rev5 = await core.json('/api/rev5?sys=' + enc(it.name), 'POST');
    if (k === 'vfdA' || k === 'vfdB') rev5 = await core.json(`/api/rev5?vfd_letter=${k === 'vfdA' ? 1 : 2}&vfd=${enc(it.name)}`, 'POST');
    if (k === 'kd1' || k === 'kd2') rev5 = await core.json(`/api/rev5?${k}=${enc(it.name)}`, 'POST');
    if (k === 'wrA' || k === 'wrB') {
      if (!await confirm({ title: t('Floppy drive'), danger: true, ok: t('Write'),
          text: t('Write %1 onto the floppy in %2? It must be formatted for the Vector; what is on it is lost.', it.name, k === 'wrA' ? 'A:' : 'B:') })) return;
      rev5 = await core.json(`/api/rev5/fdd/write?drive=${k === 'wrA' ? 0 : 1}&name=${enc(it.name)}`, 'POST');
      return job_watch();
    }
    toast(t('Done'), 'ok');
  } catch (e) { toast(why(e), 'err') }
  sd_cache.clear(); bump();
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

/* -------------------------------------------------------- контекстное меню */
function ctx_menu(e, it) {
  e.preventDefault();
  e.stopPropagation();
  if (it && !st.sel.has(it.key)) { st.sel = new Set([it.key]); st.anchor = it.key }
  if (!it) st.sel.clear();
  const items = it ? item_menu(it) : back_menu();
  st.menu = { x: Math.min(e.clientX, innerWidth - 240), y: Math.min(e.clientY, innerHeight - items.length * 33 - 12), items };
  bump();
}
const M = (label, act, opt) => ({ label, act, ...(opt || {}) });
function item_menu(it) {
  const many = st.sel.size > 1;
  const m = [M(t('Open'), () => open(it), { b: 1, off: many })];
  if (it.kind === 'floppy') {
    m.push(M(t('Download image .fdd'), () => download()), M(t('Write image…'), () => upload(it)), null,
           M(t('Copy'), () => cut_copy(false)), M(t('Paste'), () => paste(it), { off: !st.clip }), null,
           M(t('Rename'), () => { st.rename = it.key }, { off: many }), M(t('Swap with…'), () => swap_disk(it.n), { off: many }),
           M(t('Move to…'), () => fold_move(it.n), { off: many }), M(t('New disk after it…'), () => fold_new(it.n), { off: many }),
           M(t('Duplicate'), () => fold_dup(it.n), { off: many }),
           M(t('Format…'), () => format_one(it.n), { danger: 1, off: many }),
           M(t('Delete disk'), () => del(), { danger: 1 }), null, M(t('Properties'), () => props(it), { off: many }));
    if (soft.length) m.splice(3, 0, M(t('Add the board programs'), () => board_soft(it.n), { off: many }));
    return m;
  }
  if (it.kind === 'drive') return [M(t('Open'), () => open(it), { b: 1 }), M(t('Properties'), () => props(it))];
  if (it.kind === 'sdfile' && /\.(fdd|edd)$/i.test(it.name)) m.push(M(t('Use the image…'), () => sd_menu(it), { off: many }));
  if (it.kind === 'file' || it.kind === 'sdfile') m.push(M(t('View'), () => view(it), { off: many }));
  m.push(M(t('Download'), () => download()), M(t('Compress to ZIP file'), () => download(null, true)), null,
         M(t('Cut'), () => cut_copy(true)), M(t('Copy'), () => cut_copy(false)));
  if (it.dir) m.push(M(t('Paste'), () => paste(it), { off: !st.clip }));
  m.push(null, M(t('Rename'), () => { st.rename = it.key }, { off: many }), M(t('Delete'), () => del(), { danger: 1 }));
  if (it.kind === 'file' || it.kind === 'area') m.push(null, M(t('Properties'), () => props(it), { off: many }));
  return m;
}
function back_menu() {
  const { d, p } = st.loc;
  return [
    M(st.view === 'details' ? t('Large icons') : t('Details'), () => set_view(st.view === 'details' ? 'tiles' : 'details')),
    M(t('Refresh'), refresh), null,
    M(t('Paste'), () => paste(), { off: !st.clip }),
    M(d === 'hdd' && p.length === 1 ? t('New user area') : t('New folder'), new_folder, { off: !((d === 'hdd' && p.length === 1) || d === 'sd') }),
    M(t('Upload files…'), () => upload(), { off: d === 'pc' }),
    ...(d === 'hdd' && !p.length && fold() ? [M(t('New disk…'), () => fold_new()), M(t('Renumber disks…'), () => fold_renumber())] : []), null,
    M(t('Select all'), select_all), M(t('Properties'), () => props()),
  ];
}
const set_view = v => { st.view = v; pref_set('win.view', v); bump() };
function select_all() { st.sel = new Set(shown_items().map(x => x.key)); bump() }

/* ------------------------------------------------ винт-папка (rev5)
 * Дискета — файл /fdd/NNNN_Метка.fdd на карте, номер — место имени по
 * алфавиту. Новая, перенос, удаление — переименования по плану
 * (www/hdd_fold.mjs, nc_core.fold_run), как в NC. «Вектор» видит набор
 * дискет при старте — после правки его перезапускают. */
const fold = () => core.is_fold() && disk.fold;
/* Винта нет (load_disk, core.hdd_why): что сказать человеку. */
const hdd_why = () => ({
  firmware: t('The board does not keep the hard disk as the folder /fdd of disk images. Update the board firmware: Settings → Update.'),
  image: t('The hard disk on the card is the image vector.hdd. Only the folder /fdd is supported: put the disks there as .fdd files and remove vector.hdd.'),
})[no_hdd] || t('No hard disk: no SD card in the board or no .fdd images in the folder /fdd on it.');
const fname = n => (disk.fold && disk.fold.names[n - 1]) || '';
const hf = core.hf;
const label_ok = lab => [...lab].every(c => koi8(c) !== 0x3F || c === '?');

/* Выбор места: «в начало» или «за такой-то дискетой». */
const place_sel = (val, skip, set) => html`<label class="field"><span>${t('Place after:')}</span>
  <select class="tx" onChange=${e => set(+e.target.value)}>
    <option value="0" selected=${val === 0}>${t('at the start')}</option>
    ${disk.fold.names.map((nm, i) => i + 1 === skip ? null
      : html`<option key=${i} value=${i + 1} selected=${val === i + 1}>${num(i + 1)} ${disk.labels.get(i + 1) || nm}</option>`)}</select></label>`;

async function fold_ready() {
  const j = core.job_saved();
  if (j) {
    const r = await dialog(close => html`
      <div class="db"><h2>${t('Unfinished change')}</h2>
        <div>${t('A change of the disk set was interrupted: %1 of %2 renames done. Finish it?', j.done || 0, j.steps.length)}</div></div>
      <div class="df"><button class="btn pri" onClick=${() => close('go')}>${t('Finish')}</button>
        <button class="btn" onClick=${() => close('drop')}>${t('Drop')}</button>
        <button class="btn" onClick=${() => close(null)}>${t('Cancel')}</button></div>`);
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
    toast(t('The folder /fdd was changed past NC: the board rebuilt the list of disks. Look at it and try again.'), 'err');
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
  const ok = await dialog(close => html`
    <div class="db"><h2>${t('Renumber disks')}</h2>
      <div>${before_op ? t('Disk names in /fdd do not follow the scheme “NNNN_Label.fdd”. A new disk, a move or a delete renames disks by number, so first all of them get names by the scheme:')
                       : t('Names by the scheme “NNNN_Label.fdd”: the number of the disk and its label. The order and the numbers stay.')}</div>
      <pre class="note" style="max-height:40vh;overflow:auto">${diff.map(([a, b]) => a + ' → ' + b).join('\n')}</pre>
      <p class="note">${t('%1 to rename. Without it only the label and swapping are at hand.', plural(diff.length, 'file', 'files'))}</p></div>
    <div class="df"><button class="btn pri" onClick=${() => close(true)}>${t('Rename')}</button>
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button></div>`, true);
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
    const ok = await dialog(close => html`
      <div class="db"><h2>${t('New disk')}</h2>
        <label class="field"><span>${t('Label')}</span><input class="tx" maxlength=${LAB_LEN} autofocus
          onInput=${e => { lab = e.target.value }} onKeyDown=${e => e.key === 'Enter' && close(true)}/></label>
        ${place_sel(at, 0, v => { at = v })}
        <p class="note">${t('An empty disk with the system tracks of the hard disk. The disks after it get numbers one higher.')}</p></div>
      <div class="df"><button class="btn pri" onClick=${() => close(true)}>${t('Create')}</button>
        <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button></div>`);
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

/* Образы (вставка, загрузка с компьютера) — новыми дискетами. */
async function fold_insert(files, after) {
  if (!await fold_ready()) return false;
  const N = disk.fold.names.length;
  if (N + files.length > hf.FOLD_MAX) throw new Error(t('the hard disk holds at most %1 disks', num(hf.FOLD_MAX)));
  let at = after !== undefined ? after : files.length === 1 && files[0].from_floppy ? files[0].from_floppy : N;
  const what = files.length === 1 ? files[0].name : plural(files.length, 'image', 'images');
  const ok = await dialog(close => html`
    <div class="db"><h2>${t('New disk')}</h2><div>${t('%1 as new disks of HDD:', what)}</div>
      ${place_sel(at, 0, v => { at = v })}
      <p class="note">${t('The disks after them get new numbers.')}</p></div>
    <div class="df"><button class="btn pri" onClick=${() => close(true)}>${t('Copy')}</button>
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button></div>`);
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
  try {
    const files = await busy(t('Copying'), set => gather(null, [{ kind: 'floppy', n }], set));
    await fold_insert(files, n);
  } catch (e) { toast(why(e), 'err') }
}

async function fold_delete(ns) {
  ns = [...ns].sort((a, b) => a - b);
  if (!await confirm({ title: t('Delete disk'), danger: true, ok: t('Delete'),
      text: t('Delete disk %1 — the image file and its label? The disks after it get lower numbers. Erase only clears its files and keeps the number.', ns.map(num).join(', ')) })) return;
  try {
    if (!await fold_ready()) return;
    const drop = new Set(ns.map(n => disk.fold.names[n - 1].toLowerCase()));
    st.sel.clear();
    await fold_go(t('Delete disk'), hf.keep_items(disk.fold.names).filter(it => !drop.has(it.from.toLowerCase())),
                  t('Deleted: %1.', ns.map(num).join(', ')));
  } catch (e) { toast(why(e), 'err') }
}

async function fold_move(n) {
  try {
    let at = n - 1;
    const ok = await dialog(close => html`
      <div class="db"><h2>${t('Disk %1', num(n))}</h2>
        ${place_sel(at, n, v => { at = v })}
        <p class="note">${t('A move or a swap renames the image files by their new numbers, labels go along.')}</p></div>
      <div class="df"><button class="btn pri" onClick=${() => close(true)}>${t('Move')}</button>
        <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button></div>`);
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
  if (st.loc.d === 'sd') return sd_reread();
  if (st.loc.d === 'hdd' && st.loc.p.length) {
    try { await core.read_dir(st.loc.p[0]) } catch (e) { toast(why(e), 'err') }
    return bump();
  }
  await core.board_forget();
  core.forget_cache();
  load_disk(true);
}

async function load_disk(rescan) {
  /* Винт — только папка дискет /fdd на карте (fw/hdd_fold.c). Плата без неё
   * (старая прошивка, нет карты или дискет, vector.hdd) — вместо винта
   * объяснение (no_hdd). Обновить — пересобрать список из папки. */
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

/* ------------------------------------------------------- экран «Вектора» */
function ScreenView({ close }) {
  const cv = useRef(null);
  const [fps, setFps] = useState(0);
  const [err, setErr] = useState('');
  const [snd, setSnd] = useState(true);
  const m = useRef(null);
  /* экран и звук — одним счётом кадров машины (www/vscreen.mjs, Mirror) */
  useEffect(() => {
    m.current = new Mirror(cv.current, core.bytes, setFps, e => setErr(why(e)));
    m.current.start(snd);
    return () => m.current.stop();
  }, []);
  const sound = on => { setSnd(on); if (m.current) m.current.set_sound(on) };
  return html`<div class="db"><h2>${t('The screen of the Vector')}</h2>
      <canvas class="vscr" ref=${cv} title=${t('double click: full screen')} onDblClick=${() => toggle_full(cv.current)}></canvas>
      <p class="note">${err || t('%1 frames a second', fps.toFixed(1))}</p></div>
    <div class="df"><label class="chk"><input type="checkbox" checked=${snd} onChange=${e => sound(e.target.checked)}/>${t('Sound')}</label>
      <button class="btn" onClick=${() => toggle_full(cv.current)}>${t('Full screen')}</button>
      <span class="grow"></span>
      <button class="btn pri" onClick=${() => close()}>${t('Close')}</button></div>`;
}
const screen = () => dialog(close => html`<${ScreenView} close=${close}/>`, true);

/* Дискета ↔ образ: инструмент, а не параметр, как и экран. Пока работа идёт, состояние спрашивается раз в секунду. */
function FloppyView({ close }) {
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
  return html`<div class="db"><h2>${t('Floppy ↔ image')}</h2>
      <${CardSec} call=${call} part="job"/></div>
    <div class="df"><span class="grow"></span><button class="btn pri" onClick=${() => close()}>${t('Close')}</button></div>`;
}
const floppy_tool = () => dialog(close => html`<${FloppyView} close=${close}/>`, true);

/* --------------------------------------------------------------- параметры */
const UI_PAGE = ['/win.html', '/nc.html', '/win.html'];
/* Первые четыре раздела — как страницы SETUP.COM (sw/setup.asm), в том же порядке; дальше то, чего в нём нет. */
const SECTIONS = () => [
  ['boot', t('Loader'), I.gear, () => board && board.present && !!(board.features.loader || board.features.kbd_reset)],
  ['dev', t('Devices'), I.props, () => board && board.present],
  ['net', t('Network'), I.pc],
  ['sound', t('Sound'), I.screen, () => board && board.present && !!(board.features.ay || board.features.pcm || board.mix)],
  ['drive', t('Drive'), I.props], ['update', t('Update'), I.down],
  ['look', t('Personalization'), I.view],
];
const open_settings = sec => { st.settings = sec || (SECTIONS().find(x => !x[3] || x[3]()) || ['look'])[0]; st.menu = null; bump() };

function Toggle({ on, set, off }) {
  return html`<button class=${'toggle' + (on ? ' on' : '')} disabled=${off} role="switch" aria-checked=${!!on}
    onClick=${() => set(!on)}></button>`;
}
const Card = ({ title, sub, children, nest }) => html`<div class=${'card' + (nest ? ' nest' : '')}><div class="ct">${title}${sub && html`<small>${sub}</small>`}</div>
  <div class="cc">${children}</div></div>`;
/* Один параметр верхнего уровня со всем вложенным: общая плитка, строки разделены линиями. */
const Blk = ({ children }) => html`<div class="blk">${children}</div>`;
const Sel = ({ value, opts, set }) => html`<select class="tx" value=${value} onChange=${e => set(e.target.value)}>
  ${opts.map(([v, l]) => html`<option key=${v} value=${v}>${l}</option>`)}</select>`;

function Settings() {
  const [, force] = useState(0);
  const [err, setErr] = useState('');
  const redo = () => force(x => x + 1);
  const sec = st.settings;
  const call = async (path, method, assign) => {
    try { const r = await core.json(path, method); assign(r); setErr('') } catch (e) { setErr(why(e)) }
    redo(); bump();
  };
  useEffect(() => {
    if (sec === 'boot' || sec === 'dev' || sec === 'sound') call('/api/board', 'GET', r => { board = r });
    if ((sec === 'dev' || sec === 'net') && rev5) call('/api/rev5', 'GET', r => { rev5 = r });
  }, [sec]);
  useEffect(() => {
    if (sec !== 'dev' || !rev5 || rev5.job.state !== 'run') return;
    const id = setTimeout(() => call('/api/rev5', 'GET', r => { rev5 = r }), 1000);
    return () => clearTimeout(id);
  });
  const secs = SECTIONS().filter(s => !s[3] || s[3]());
  const title = (secs.find(s => s[0] === sec) || [, ''])[1];
  return html`<div class="settings">
    <div class="sh"><button class="nav-btn" title=${t('Back')} onClick=${() => { st.settings = null; bump() }}>${I.back}</button>
      <b>${t('Settings')}</b></div>
    <div class="sn">${secs.map(([k, l, ic]) => html`<div key=${k} class=${'it' + (k === sec ? ' on' : '')}
      onClick=${() => { st.settings = k; bump() }}>${ic}${l}</div>`)}</div>
    <div class="sc" key=${sec}><h1>${title}</h1>
      ${err && html`<div class="card"><div class="ct danger-t">${err}</div></div>`}
      ${sec === 'boot' && html`<${BootSec} call=${call}/>`}
      ${sec === 'dev' && html`<${DevSec} call=${call}/>`}
      ${sec === 'net' && html`<${NetSec}/><${DavSec} call=${call}/>`}
      ${sec === 'sound' && html`<${SoundSec} call=${call}/>`}
      ${sec === 'drive' && html`<${DriveSec}/>`}
      ${sec === 'update' && html`<${UpdateSec}/>`}
      ${sec === 'look' && html`<${LookSec} redo=${redo}/>`}
    </div></div>`;
}

/* Разделы настроек идут так же, как страницы SETUP.COM (sw/setup.asm): Загрузчик, Устройства, Сеть, Звук.
 * Включение устройства стоит первой строкой в его группе, а не отдельным списком. */
const DEVN = { fdc: 1, kd1: 2, kd2: 4, ide: 8, ay: 16, mirror: 32, blit: 64 };
function DevToggle({ bit, name, s, set }) {
  return html`<${Card} title=${name}><${Toggle} on=${!(s.dev_off & bit)} set=${() => set('dev_off=' + (s.dev_off ^ bit))}/></${Card}>`;
}

function BootSec({ call }) {
  if (!board || !board.present) return html`<p class="note">${t('the board has no FPGA answering')}</p>`;
  const f = board.features, s = board.settings;
  const set = q => call('/api/board/settings?' + q, 'POST', r => { board = r });
  return html`
    ${f.loader && html`<${Card} title=${t('Source')} sub=${t('Board ROM: at power-on and after ВВОД, without replacing the computer’s ROM')}>
      <${Sel} value=${s.boot || 0} set=${v => set('boot=' + v)}
        opts=${[[0, t('Built-in ROM')], ...(s.boot === 1 ? [[1, t('Board ROM')]] : []), [f.kbd_reset ? 2 : 1, t('Board ROM')]]}/></${Card}>`}
    ${f.kbd_reset && html`<${Card} title=${t('Autostart after loading')} sub=${t('when the loader blinks РУС/ЛАТ at the end, the board presses СБР itself')}>
      <${Toggle} on=${s.autostart !== 0} set=${() => set('autostart=' + (s.autostart !== 0 ? 0 : 1))}/></${Card}>`}`;
}

function DevSec({ call }) {
  if (!board || !board.present) return html`<p class="note">${t('the board has no FPGA answering')}</p>`;
  const f = board.features, s = board.settings;
  const set = q => call('/api/board/settings?' + q, 'POST', r => { board = r });
  const dt = (bit, name) => html`<${DevToggle} bit=${bit} name=${name} s=${s} set=${set}/>`;
  const cab = s.fdd_cable || 0;
  const steps = Array.from({ length: 16 }, (_, i) => [i, String(i)]);
  return html`
    ${rev5 && !rev5.sd && html`<div class="card"><div class="ct danger-t">${t('no SD card in the board')}</div></div>`}
    ${f.fdc && html`<${Blk}>${dt(DEVN.fdc, t('Floppy (ВГ93)'))}
      <${Card} nest title=${t('floppy cable')}><${Sel} value=${cab & 1} set=${v => set('fdd_cable=' + ((cab & 2) | +v))}
        opts=${[[0, t('Shugart')], [1, t('PC, twisted')]]}/></${Card}>
      <${Card} nest title=${t('drive order')}><${Sel} value=${(cab >> 1) & 1} set=${v => set('fdd_cable=' + ((cab & 1) | (+v << 1)))}
        opts=${[[0, t('Normal')], [1, t('Swapped')]]}/></${Card}>
      <${Card} nest title=${t('floppy ready')}><${Sel} value=${s.fdc_rdy} set=${v => set('fdc_rdy=' + v)}
        opts=${[[0, t('Pin 34')], [1, t('Index')], [2, t('Always')]]}/></${Card}>
      <${Card} nest title=${t('write precompensation (steps)')}><${Sel} value=${s.fdc_pc & 15} set=${v => set('fdc_pc=' + ((s.fdc_pc & 16) | +v))} opts=${steps}/></${Card}>
      <${Card} nest title=${t('precompensation from track 44')}>
        <${Toggle} on=${!!(s.fdc_pc & 16)} set=${() => set('fdc_pc=' + (s.fdc_pc ^ 16))}/></${Card}>
      ${rev5 && html`<${CardSec} call=${call} part="vfd"/>`}</${Blk}>`}
    <${Blk}>${dt(DEVN.kd1, t('Quasi-disk 10h'))}${rev5 && html`<${CardSec} call=${call} part="kd1"/>`}</${Blk}>
    ${(f.kvaz2 || rev5) && html`<${Blk}>${f.kvaz2 && dt(DEVN.kd2, t('Quasi-disk 11h'))}${rev5 && html`<${CardSec} call=${call} part="kd2"/>`}</${Blk}>`}
    ${f.kdfmt && html`<${Card} title=${t('Format quasi-disks C: and D: at power-on')}>
        <${Toggle} on=${!!s.kdfmt} set=${() => set('kdfmt=' + (s.kdfmt ? 0 : 1))}/></${Card}>`}
    <${Blk}>${dt(DEVN.ide, t('Hard disk (IDE)'))}${rev5 && html`<${CardSec} call=${call} part="hdd"/>`}</${Blk}>
    ${(f.video || f.mirror || f.osd) && html`<${Blk}>
      ${f.mirror && dt(DEVN.mirror, t('VGA output (RAM mirror)'))}
      ${f.video && html`<${Card} nest title=${t('mode')}><${Sel} value=${s.vga60} set=${v => set('vga60=' + v)}
        opts=${f.vga54 ? [[0, t('Q50: 1280x1024, 5:4, 50 Hz')], [1, t('W60: 1440x900, 16:10, 60 Hz')], [2, t('Q60: 1280x1024, 5:4, 60 Hz')]]
                       : [[1, t('60 Hz')], [0, t('50 Hz (576p)')]]}/></${Card}>`}
      ${f.video && html`<${Card} nest title=${t('blitter')}><${Toggle} on=${!(s.dev_off & DEVN.blit)} set=${() => set('dev_off=' + (s.dev_off ^ DEVN.blit))}/></${Card}>`}
      ${f.osd && html`<${Card} nest title=${t('status line on the screen')}><${Toggle} on=${s.osd !== 0} set=${() => set('osd=' + (s.osd !== 0 ? 0 : 1))}/></${Card}>`}</${Blk}>`}
    ${f.copier && html`<${Card} title=${t('Copier (port 3Eh)')}>
      <${Toggle} on=${s.copier !== 0} off=${f.pcm && s.pcm === 0} set=${() => set('copier=' + (s.copier !== 0 ? 0 : 1))}/></${Card}>`}
    ${f.mouse && html`<${Blk}><${Card} title=${t('Mouse')}><span></span></${Card}>
      <${Card} nest title=${t('left-handed')} sub=${t('left and right buttons swapped')}>
      <${Toggle} on=${!!s.mouse_left} set=${() => set('mouse_left=' + (s.mouse_left ? 0 : 1))}/></${Card}></${Blk}>`}`;
}

/* Звук: порядок строк как на странице «Звук» SETUP.COM. Громкость (hdl/mixer.v): слой пользователя, 15 — полная,
 * ступень 3 дБ. */
function SoundSec({ call }) {
  if (!board || !board.present) return html`<p class="note">${t('the board has no FPGA answering')}</p>`;
  const f = board.features, s = board.settings, m = board.mix;
  const set = q => call('/api/board/settings?' + q, 'POST', r => { board = r });
  const lv = Array.from({ length: 16 }, (_, i) => [15 - i, String(15 - i)]);
  const vol = (i, name, nest) => m && html`<${Card} nest=${nest} key=${i} title=${name}><${Sel} value=${m[i]} opts=${lv} set=${v => set(`v${i}=${v}`)}/></${Card}>`;
  return html`<${Blk}>${f.ay && html`<${DevToggle} bit=${DEVN.ay} name=${t('AY')} s=${s} set=${set}/>`}
    ${vol(0, t('channel A'), 1)}${vol(1, t('channel B'), 1)}${vol(2, t('channel C'), 1)}</${Blk}>
    <${Blk}>${f.vi53 && html`<${Card} title=${t('Timer')}><${Toggle} on=${s.vi53 !== false && s.vi53 !== 0} set=${() => set('vi53=' + (s.vi53 === false || s.vi53 === 0 ? 1 : 0))}/></${Card}>`}
    ${vol(3, t('volume'), 1)}</${Blk}>
    ${vol(4, t('Speaker (PC0)'), 0)}
    <${Blk}>${f.pcm && html`<${Card} title=${t('PCM')}><${Toggle} on=${s.pcm !== 0} set=${() => set('pcm=' + (s.pcm !== 0 ? 0 : 1))}/></${Card}>`}
    ${vol(5, t('left'), 1)}${vol(6, t('right'), 1)}</${Blk}>`;
}

function CardSec({ call, part }) {
  const [drive, setDrive] = useState(0);
  const [fname, setFname] = useState('');
  const [kdname, setKdname] = useState({ 1: '', 2: '' });
  if (!rev5) return null;
  const r = rev5, enc = encodeURIComponent;
  const set = q => call('/api/rev5?' + q, 'POST', x => { rev5 = x; sd_cache.clear() });
  const fdd = [['', t('none')], ...r.fdd.map(n => [n, n])];
  const edd = v => [['', t('none')], ...[...new Set([...(v ? [v] : []), ...r.edd])].map(n => [n, n])];
  const fn = fname.toLowerCase().endsWith('.fdd') ? fname : fname + '.fdd';
  const kdrows = n => { const cur = n === 1 ? r.kd1 : r.kd2; return html`
      <${Card} nest title=${t('image')}><${Sel} value=${cur} opts=${edd(cur)} set=${v => set('kd' + n + '=' + enc(v))}/></${Card}>
      <${Card} nest title=${t('reset from image on ВВОД+БЛК')} sub=${t('ВВОД+БЛК reloads the quasi-disk from its image; БЛК+СБР leaves it')}>
        <${Toggle} on=${!!(r.kd_vvod & n)} set=${() => set('kd_vvod=' + (r.kd_vvod ^ n))}/></${Card}>
      <${Card} nest title=${t('save to image')} sub=${t('what the Vector writes goes back to the image: after 2 s of quiet, at least once a minute')}>
        <${Toggle} on=${!!(r.kd_save & n)} set=${() => set('kd_save=' + (r.kd_save ^ n))}/></${Card}>
      <${Card} nest title=${t('save changes now')} sub=${t('writes what the Vector changed to the image right away')}>
        <button class="btn" onClick=${() => call('/api/rev5/kd/save?n=' + n, 'POST', x => { rev5 = x })}>${t('Save')}</button></${Card}>
      <${Card} nest title=${t('save as')}>
        <input class="tx" value=${kdname[n]} size="12" placeholder="name.edd" onInput=${e => setKdname({ ...kdname, [n]: e.target.value })}/>
        <button class="btn" disabled=${!kdname[n]} onClick=${() => call('/api/rev5/kd/saveas?n=' + n + '&name=' +
          enc(kdname[n].toLowerCase().endsWith('.edd') ? kdname[n] : kdname[n] + '.edd'), 'POST', x => { rev5 = x })}>${t('Save')}</button></${Card}>`; };
  if (part === 'kd1') return kdrows(1);
  if (part === 'kd2') return kdrows(2);
  if (part === 'hdd') return html`
    ${r.hdd === 'folder' && html`<${Card} nest title=${t('system area (.fdd image)')} sub=${t('the boot loader reads them at start; takes effect at the next boot')}>
        <${Sel} value=${r.sys} opts=${fdd} set=${v => set('sys=' + enc(v))}/></${Card}>`}
    <${Card} nest title=${t('source')}><span>${r.hdd === 'file' ? 'vector.hdd' : r.hdd === 'folder' ? t('folder fdd, %1 disks', r.disks) : t('none')}</span></${Card}>
    ${r.hdd === 'folder' && html`<${Card} nest title=${t('rescan the folder')} sub=${t('picks up added and removed .fdd files; the Vector sees the new count after a restart')}>
        <button class="btn" onClick=${() => call('/api/rev5/hdd/rescan', 'POST', x => { rev5 = x })}>${t('Rescan')}</button></${Card}>`}`;
  if (part === 'vfd') return html`
    <${Card} nest title=${t('virtual')} sub=${t('the board answers for this drive with an image from the card instead of a real one')}>
      <${Sel} value=${r.vfd_letter} opts=${[[0, t('None')], [1, 'A:'], [2, 'B:']]} set=${v => set('vfd_letter=' + v)}/></${Card}>
    ${r.vfd_letter > 0 && html`<${Card} nest title=${t('image')}><${Sel} value=${r.vfd} opts=${fdd} set=${v => set('vfd=' + enc(v))}/></${Card}>`}`;
  return html`
    <${Card} title=${t('Floppy ↔ image')} sub=${job_line(r.job) || t('Reading makes this image on the card; writing puts it on a floppy formatted for the Vector.')}>
      <${Sel} value=${drive} opts=${[[0, 'A:'], [1, 'B:']]} set=${v => setDrive(+v)}/>
      <input class="tx" list="fdd-names" value=${fname} size="14" placeholder="name.fdd" onInput=${e => setFname(e.target.value)}/>
      <datalist id="fdd-names">${r.fdd.map(n => html`<option key=${n} value=${n}/>`)}</datalist>
      <button class="btn" disabled=${!fname || r.job.state === 'run'}
        onClick=${() => call(`/api/rev5/fdd/snap?drive=${drive}&name=${enc(fn)}`, 'POST', x => { rev5 = x })}>${t('floppy → image')}</button>
      <button class="btn" disabled=${!fname || r.job.state === 'run' || !r.fdd.includes(fn)}
        onClick=${() => call(`/api/rev5/fdd/write?drive=${drive}&name=${enc(fn)}`, 'POST', x => { rev5 = x })}>${t('image → floppy')}</button></${Card}>`;
}

function DavSec({ call }) {
  const [u, setU] = useState(null);
  const [p, setP] = useState('');
  if (!rev5) return null;
  const enc = encodeURIComponent;
  return html`
    <${Blk}><${Card} title=${t('WebDAV (card over network)')} sub=${t('the card as a network folder: Finder, Explorer, davfs2; only with its own name and password')}>
      <${Toggle} on=${!!rev5.dav_on} off=${!rev5.dav_ready && !rev5.dav_on}
        set=${() => call('/api/rev5?dav_on=' + (rev5.dav_on ? 0 : 1), 'POST', x => { rev5 = x })}/></${Card}>
    <${Card} nest title=${t('user')}><input class="tx" value=${u ?? rev5.dav_user} onInput=${e => setU(e.target.value)}/></${Card}>
    <${Card} nest title=${t('password')} sub=${t('Basic over plain HTTP: the password travels in the clear, keep the board on your own network')}>
      <input class="tx" type="password" value=${p} onInput=${e => setP(e.target.value)}/>
      <button class="btn pri" disabled=${!p || !(u ?? rev5.dav_user)} onClick=${() => {
        const user = u ?? rev5.dav_user;
        call(`/api/rev5?dav_user=${enc(user)}&dav_pass=${enc(p)}`, 'POST', x => { rev5 = x });
        try { sessionStorage.setItem('nc.dav', btoa(String.fromCharCode(...core.utf8(user + ':' + p)))) } catch {}
        setP(''); sd_cache.clear();
      }}>${t('Save')}</button></${Card}></${Blk}>
    ${(rev5.dav_ready || rev5.dav_on) && html`<p class="note">${t('address: %1', location.origin + '/dav/')}</p>`}`;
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
  return html`
    <${Blk}><${Card} title=${t('Wi-Fi')} sub=${i.rssi ? t('%1 dBm', i.rssi) : '—'}>
      <button class="btn" onClick=${() => ask('/api/wifi')}>${t('the air')}</button>
      <button class="btn" onClick=${() => ask('/api/log')}>${t('the log')}</button></${Card}>
    <${Card} nest title=${t('forget the network')} sub=${t('the board leaves this network and raises its own for setup')}>
      <button class="btn" onClick=${forget}>${t('Forget')}</button></${Card}></${Blk}>
    ${said && html`<pre class="out">${said}</pre>`}`;
}

function DriveSec() {
  const i = disk.info || {};
  return html`
    <${Card} title=${t('State')}><span>${t(i.drive || '?')}</span></${Card}>
    <${Card} title=${t('Source')}><span>${i.model || '—'}</span></${Card}>
    <${Card} title=${t('Serial number')}><span>${i.serial || '—'}</span></${Card}>
    <${Card} title=${t('Capacity')}><span>${t('%1 sectors', (i.sectors || 0).toLocaleString('en'))}</span></${Card}>
    <${Card} title=${t('Writes')}><span>${i.read_only ? t('refused — the board is read-only') : i.write_window ? t('allowed') : t('allowed — no lock at all')}</span></${Card}>
`;
}

function UpdateSec() {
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
  return html`
    <${Card} title=${t('Running now')} sub=${t('slot') + ': ' + (i.firmware || '—')}><span>${i.version || '—'}</span></${Card}>
    ${upd && upd.available ? html`<${Card} title=${t('Published')} sub=${upd.fpga ? t('Flashing the FPGA restarts the computer: save what you are working on.') : ''}>
        <span>${upd.version}</span><button class="btn pri" onClick=${install}>${t('Install and restart')}</button></${Card}>`
      : html`<${Card} title=${t('Nothing new in the release')}></${Card}>`}
    ${say && html`<p class="note">${say}</p>`}`;
}

function LookSec({ redo }) {
  const i = disk.info || {};
  const pick_ui = async n => {
    try { await core.json('/api/ui?n=' + n, 'POST'); disk.info = { ...disk.info, ui: n } } catch (e) { return toast(why(e), 'err') }
    redo();
    if (n !== 2 && await confirm({ title: t('Interface'), ok: t('Go'), text: t('The default UI is now %1. Go there now?', UIS().find(u => u[0] === n)[1]) }))
      location.href = UI_PAGE[n];
  };
  return html`
    <h4>${t('Default UI')}</h4>
    <div class="uis">${UIS().map(([n, name, sub]) => html`<div key=${n} class=${'uic' + (i.ui === n ? ' on' : '')} onClick=${() => pick_ui(n)}>
      ${name}<small>${sub}</small></div>`)}</div>
    <h4>${t('Theme')}</h4>
    <${Card} title=${t('Theme')}><${Sel} value=${st.theme} opts=${[['system', t('As in the system')], ['light', t('Light')], ['dark', t('Dark')]]}
      set=${v => { st.theme = v; pref_set('win.theme', v); wear_theme(); redo() }}/></${Card}>
    <${Card} title=${t('Language')}><${Sel} value=${st.lang} opts=${Object.entries(LANGS)}
      set=${v => { st.lang = v; pref_set('lang', v); bump(); redo() }}/></${Card}>`;
}
const UIS = () => [[1, 'Norton Commander', t('two text panels, F keys')], [2, 'Windows', t('like its File Explorer')]];

/* ------------------------------------------------------------------ окно */
function Side() {
  const it = (loc, icon, label, extra) => html`<div class=${'it' + (same_loc(st.loc, loc) ? ' on' : '') + (extra || '')}
    onClick=${() => go(loc)}
    onDragOver=${e => { e.preventDefault(); st.drop = 'side:' + label; bump() }}
    onDragLeave=${() => { st.drop = null; bump() }}
    onDrop=${e => drop_on(e, loc)}>${icon}${label}</div>`;
  return html`<nav class=${'side' + (st.side ? ' open' : '')}>
    ${it({ d: 'hdd', p: [] }, big('drive', 16), t('ComboLite HD'))}
    ${rev5 && it({ d: 'sd', p: [] }, big('sd', 16), sd_name())}
    <div class="gap"></div>
    ${rev5 && board && board.features && board.features.fdc && html`<div class="it" onClick=${floppy_tool}>${I.props}${t('Floppy ↔ image')}</div>`}
    ${board && board.features && board.features.video && html`<div class="it" onClick=${screen}>${I.screen}${t('The screen of the Vector')}</div>`}
    <div class="it" onClick=${() => open_settings()}>${I.gear}${t('Settings')}</div>
  </nav>`;
}

function Address() {
  const { d, p } = st.loc;
  const parts = [];
  if (d !== 'pc') parts.push([{ d, p: [] }, loc_name(d, [])]);
  p.forEach((_, i) => parts.push([{ d, p: p.slice(0, i + 1) }, loc_name(d, p.slice(0, i + 1))]));
  return html`<div class="addr">${parts.map(([l, name], i) => html`
    ${i > 0 && html`<span class="chev">${I.chev}</span>`}
    <button class="crumb" onClick=${() => go(l)}>${name}</button>`)}</div>`;
}

function Bar() {
  const n = st.sel.size;
  const one = n === 1 ? sel_items()[0] : null;
  const { d, p } = st.loc;
  const can_new = (d === 'hdd' && p.length === 1) || d === 'sd';
  const sortm = () => [['name', t('Name')], ['type', t('Type')], ['size', t('Size')], ...(d === 'hdd' && !p.length ? [['free', t('Free')]] : [])]
    .map(([k, l]) => M((st.sort.k === k ? (st.sort.up ? '↑ ' : '↓ ') : '   ') + l, () => { st.sort = { k, up: st.sort.k === k ? !st.sort.up : true }; bump() }));
  const pop = (e, items) => { e.stopPropagation(); const r = e.currentTarget.getBoundingClientRect(); st.menu = { x: Math.min(r.left, innerWidth - 240), y: r.bottom + 4, items }; bump() };
  return html`<div class="bar">
    <button class="cmd hamb" title=${t('Navigation')} onClick=${() => { st.side = !st.side; bump() }}>${I.menu}</button>
    <button class="cmd" disabled=${!can_new} onClick=${new_folder}>${I.newf}<span class="lbl">${d === 'hdd' ? t('New area') : t('New')}</span></button>
    <span class="sep"></span>
    <button class="cmd" title=${t('Cut')} disabled=${!n || d === 'pc'} onClick=${() => cut_copy(true)}>${I.cut}</button>
    <button class="cmd" title=${t('Copy')} disabled=${!n || d === 'pc'} onClick=${() => cut_copy(false)}>${I.copy}</button>
    <button class="cmd" title=${t('Paste')} disabled=${!st.clip || d === 'pc'} onClick=${() => paste()}>${I.paste}</button>
    <button class="cmd" title=${t('Rename')} disabled=${!one || one.kind === 'drive'} onClick=${() => { st.rename = one.key; bump() }}>${I.rename}</button>
    <button class="cmd" title=${t('Delete')} disabled=${!n || d === 'pc'} onClick=${del}>${I.del}</button>
    <span class="sep"></span>
    <button class="cmd" onClick=${e => pop(e, sortm())}>${I.sort}<span class="lbl">${t('Sort')}</span></button>
    <button class="cmd" onClick=${e => pop(e, [M(t('Large icons'), () => set_view('tiles')), M(t('Details'), () => set_view('details'))])}>${I.view}<span class="lbl">${t('Show as')}</span></button>
    <span class="sep"></span>
    <button class="cmd" disabled=${d === 'pc'} onClick=${() => upload(one && one.kind === 'floppy' ? one : null)}>${I.upl}<span class="lbl">${t('Upload')}</span></button>
    <button class="cmd" disabled=${!n || d === 'pc'} onClick=${() => download()}>${I.down}<span class="lbl">${t('Download')}</span></button>
    <span class="sep"></span>
    <button class="cmd" title=${t('See more')} onClick=${e => pop(e, [
      M(t('Properties'), () => props(one || undefined)), M(t('Select all'), select_all),
      M(t('Select none'), () => { st.sel.clear(); bump() }),
      M(t('Invert selection'), () => { const all = shown_items().map(x => x.key); st.sel = new Set(all.filter(k => !st.sel.has(k))); bump() }), null,
      M(t('Refresh'), refresh), M(t('Settings'), () => open_settings()), M('Norton Commander', () => { location.href = '/nc.html' })])}>${I.more}</button>
  </div>`;
}

/* Бросок на папку или в окно: файлы с компьютера — загрузка, свои — копия
 * (между дискетами) или перенос (между областями одной дискеты). */
const DRAG = 'application/x-combo-win';
const TOUCH = () => matchMedia('(pointer: coarse)').matches;
async function drop_on(e, loc, it) {
  e.preventDefault(); e.stopPropagation();
  st.drop = null; bump();
  const host = [...(e.dataTransfer.files || [])];
  if (host.length) return upload_files(host, it || (loc && !same_loc(loc, st.loc) ? { kind: 'dirloc', loc } : null));
  const own = e.dataTransfer.getData(DRAG);
  if (!own) return;
  const { keys } = JSON.parse(own);
  const items = shown_items().filter(x => keys.includes(x.key));
  const target = loc || (it && loc_of(it));
  if (!target || same_loc(target, st.loc)) return;
  const move = st.loc.d === 'hdd' && target.d === 'hdd' && st.loc.p.length && target.p[0] === st.loc.p[0];
  st.clip = { cut: move, loc: { ...st.loc, p: [...st.loc.p] }, items };
  await paste(it || { kind: 'dirloc', loc: target });
  st.clip = null;
}

function Main() {
  const items = shown_items();
  const { d, p } = st.loc;
  const ref = useRef(null);
  const click = (e, it) => {
    e.stopPropagation();
    st.menu = null;
    if (e.shiftKey && st.anchor) {
      const keys = items.map(x => x.key), a = keys.indexOf(st.anchor), b = keys.indexOf(it.key);
      st.sel = new Set(keys.slice(Math.min(a, b), Math.max(a, b) + 1));
    } else if (e.metaKey || e.ctrlKey) { st.sel.has(it.key) ? st.sel.delete(it.key) : st.sel.add(it.key); st.anchor = it.key }
    else {
      /* На сенсорном экране папка открывается одним касанием, как в Windows в
         режиме планшета: двойное касание там неудобно. */
      if (TOUCH() && it.dir && st.sel.size === 1 && st.sel.has(it.key)) return open(it);
      st.sel = new Set([it.key]); st.anchor = it.key;
      if (TOUCH() && it.dir) return open(it);
    }
    bump();
  };
  const drag = (e, it) => {
    if (!st.sel.has(it.key)) { st.sel = new Set([it.key]); bump() }
    e.dataTransfer.setData(DRAG, JSON.stringify({ keys: [...st.sel] }));
    e.dataTransfer.effectAllowed = 'copyMove';
  };
  const row_drop = it => it.dir ? {
    onDragOver: e => { e.preventDefault(); e.stopPropagation(); if (st.drop !== it.key) { st.drop = it.key; bump() } },
    onDragLeave: () => { st.drop = null; bump() },
    onDrop: e => drop_on(e, null, it) } : {};
  const name_cell = it => it.key === st.rename
    ? html`<input class="rename" value=${it.kind === 'floppy' ? (disk.labels.get(it.n) || '') : it.name}
        ref=${el => el && !el.dataset.f && (el.dataset.f = 1, setTimeout(() => { el.focus(); el.select() }))}
        onClick=${e => e.stopPropagation()}
        onKeyDown=${e => { e.stopPropagation(); if (e.key === 'Enter') e.target.blur(); if (e.key === 'Escape') { st.skip = it.key; st.rename = null; bump() } }}
        onBlur=${e => { const v = e.target.value; st.rename = null; bump(); if (st.skip === it.key) st.skip = null; else rename(it, v) }}/>`
    : html`<span>${it.name}</span>`;

  let body;
  if (d === 'pc') body = html`<${Drives} click=${click}/>`;
  else if (d === 'hdd' && no_hdd) body = html`<div class="banner">${big('drive', 32)}<div style="flex:1">
      <b>${t('No hard disk')}</b><div class="note">${hdd_why()}</div></div>
      <button class="btn" onClick=${refresh}>${t('Refresh')}</button></div>`;
  else if (d === 'sd' && !dav_ok() && rev5 && !p.length) body = null;
  if (body === undefined) {
    const cut = st.clip && st.clip.cut && same_loc(st.clip.loc, st.loc) ? new Set(st.clip.items.map(x => x.key)) : null;
    const searching = st.q && d === 'hdd' && !p.length;
    const cols = d === 'hdd' && !p.length && !searching
      ? [['name', t('Name')], ['type', t('Type')], ['size', t('Used')], ['free', t('Free')]]
      : [['name', t('Name')], ['type', t('Type')], ['size', t('Size')], ['x', searching ? t('Location') : d === 'sd' ? t('Use') : t('Attributes')]];
    const cell = (it, k) => k === 'type' ? type_of(it) : k === 'size' ? (it.dir && it.kind !== 'floppy' && !it.size ? '' : kb(it.size))
      : k === 'free' ? kb(it.free) : (it.where ? 'HDD:\\' + it.where : it.attrs || (it.bad ? '! ' + it.bad : ''));
    body = !items.length
      ? html`<div class="empty">${st.q ? t('No items match your search.') : d === 'hdd' && !disk.geom ? scanning || t('Reading…') : t('This folder is empty.')}</div>`
      : st.view === 'tiles'
      ? html`<div class="tiles">${items.map(it => html`<div key=${it.key} class=${'tile' + (st.sel.has(it.key) ? ' sel' : '')}
          draggable="true" onDragStart=${e => drag(e, it)} ...${row_drop(it)} style=${cut && cut.has(it.key) ? 'opacity:.5' : ''}
          onClick=${e => click(e, it)} onDblClick=${() => open(it)} onContextMenu=${e => ctx_menu(e, it)}>
          ${big(icon_of(it), 40)}<div class="nm">${name_cell(it)}</div></div>`)}</div>`
      : html`<table class="det"><colgroup><col style="width:46%"/><col style="width:20%" class="hide-s"/><col style="width:14%"/><col class="hide-s"/></colgroup>
          <thead><tr>${cols.map(([k, l], i) => html`<th key=${k} class=${(k === 'size' || k === 'free' ? 'r ' : '') + (i % 2 ? 'hide-s' : '')}
            onClick=${() => { if (k !== 'x') { st.sort = { k, up: st.sort.k === k ? !st.sort.up : true }; bump() } }}>
            ${l}${st.sort.k === k ? (st.sort.up ? ' ↑' : ' ↓') : ''}</th>`)}</tr></thead>
          <tbody>${items.map(it => html`<tr key=${it.key}
            class=${(st.sel.has(it.key) ? 'sel' : '') + (st.drop === it.key ? ' drop' : '') + (cut && cut.has(it.key) ? ' cut' : '')}
            draggable="true" onDragStart=${e => drag(e, it)} ...${row_drop(it)}
            onClick=${e => click(e, it)} onDblClick=${() => open(it)} onContextMenu=${e => ctx_menu(e, it)}>
            <td class="nm">${big(icon_of(it))}${name_cell(it)}</td>
            <td class="dim hide-s">${cell(it, 'type')}</td><td class="r dim">${cell(it, cols[2][0])}</td>
            <td class=${'dim hide-s' + (cols[3][0] === 'free' ? ' r' : '')}>${cell(it, cols[3][0])}</td></tr>`)}</tbody></table>`;
  }
  if (body === null) body = html`<div class="banner">${big('sd', 32)}<div style="flex:1">
      <b>${t('The card over WebDAV')}</b><div class="note">${rev5.dav_on && rev5.dav_ready
        ? t('Sign in with the WebDAV name and password to see and change the files on the card.')
        : t('Turn WebDAV on in Settings to see and change the files. Without it only the images are listed.')}</div></div>
      ${rev5.dav_on && rev5.dav_ready ? html`<button class="btn pri" onClick=${dav_login}>${t('Sign in')}</button>`
        : html`<button class="btn" onClick=${() => open_settings('net')}>${t('Settings')}</button>`}</div>
    ${(() => { const its = sorted(list(st.loc)); return html`<table class="det"><tbody>${its.map(it => html`<tr key=${it.key}
      class=${st.sel.has(it.key) ? 'sel' : ''} onClick=${e => click(e, it)} onDblClick=${() => open(it)}>
      <td class="nm">${big(icon_of(it))}<span>${it.name}</span></td><td class="dim">${type_of(it)}</td><td class="dim">${it.attrs || ''}</td></tr>`)}</tbody></table>` })()}`;

  return html`<div class=${'main' + (st.drop === 'main' ? ' drop' : '')} ref=${ref} tabindex="0"
    onClick=${() => { if (st.sel.size || st.menu) { st.sel.clear(); st.menu = null; bump() } }}
    onContextMenu=${e => ctx_menu(e, null)}
    onDragOver=${e => { if (d === 'pc') return; e.preventDefault(); if (st.drop !== 'main' && !st.drop) { st.drop = 'main'; bump() } }}
    onDragLeave=${e => { if (e.currentTarget === e.target) { st.drop = null; bump() } }}
    onDrop=${e => drop_on(e, st.loc)}>${body}</div>`;
}

async function dav_login() {
  let u = (rev5 && rev5.dav_user) || '', p = '';
  const ok = await dialog(close => html`<div class="db"><h2>WebDAV</h2>
      <p class="note">${t('Name and password of WebDAV on the board (Options → SD card → WebDAV). Kept in this tab only.')}</p>
      <label class="field"><span>${t('user')}</span><input class="tx" value=${u} onInput=${e => { u = e.target.value }}/></label>
      <label class="field"><span>${t('password')}</span><input class="tx" type="password" onInput=${e => { p = e.target.value }}
        onKeyDown=${e => e.key === 'Enter' && close(true)}/></label></div>
    <div class="df"><button class="btn pri" onClick=${() => close(true)}>${t('Sign in')}</button>
      <button class="btn" onClick=${() => close(false)}>${t('Cancel')}</button></div>`);
  if (!ok) return;
  try { sessionStorage.setItem('nc.dav', btoa(String.fromCharCode(...core.utf8(u + ':' + p)))) } catch {}
  sd_cache.clear(); bump();
}

function Drives({ click }) {
  const i = disk.info || {};
  let used = 0, cap = 0;
  if (disk.geom) for (let n = 1; n <= disk.geom.floppies; n++) {
    const raw = disk.dirRaw.get(n);
    if (raw) { const ds = dir_stats(raw); used += ds.used_blocks; cap += ds.used_blocks + ds.free_blocks }
  }
  const items = list({ d: 'pc', p: [] });
  const frac = cap ? used / cap : 0;
  return html`<div class="drives"><h3>${t('Devices and drives')}</h3><div class="dgrid">
    ${items.map(it => html`<div key=${it.key} class=${'drive' + (st.sel.has(it.key) ? ' sel' : '')}
      onClick=${e => { click(e, it); if (TOUCH()) open(it) }} onDblClick=${() => open(it)} onContextMenu=${e => ctx_menu(e, it)}>
      ${big(it.d === 'sd' ? 'sd' : 'drive', 40)}<div class="t"><div>${it.name}</div>
      ${it.d === 'hdd' ? html`<div class=${'meter' + (frac > 0.9 ? ' full' : '')}><i style=${`width:${(frac * 100).toFixed(1)}%`}></i></div>
        <div class="note">${disk.geom ? t('%1 free of %2, %3', kb((cap - used) * 2048), kb(cap * 2048), plural(disk.geom.floppies, 'disk', 'disks'))
                                      : scanning || i.model || ''}</div>`
      : html`<div class="note">${rev5 ? (rev5.sd ? t('%1 images', rev5.fdd.length + rev5.edd.length) : t('no SD card in the board')) : ''}</div>`}
      </div></div>`)}</div></div>`;
}

function Status() {
  const items = shown_items();
  const sel = sel_items();
  const i = disk.info || {};
  return html`<div class="status">
    <span>${plural(items.length, 'item', 'items')}</span>
    ${sel.length > 0 && html`<span>${t('%1 selected', plural(sel.length, 'item', 'items'))}${sel.some(x => x.size) ? ' · ' + kb(sel.reduce((s, x) => s + (x.size || 0), 0)) : ''}</span>`}
    ${scanning && html`<span>${scanning}</span>`}
    <span class="grow"></span>
    ${i.vector_touched && html`<button class="crumb warn" onClick=${refresh}>${t('The Vector wrote to the disk — refresh')}</button>`}
    ${i.read_only && html`<span class="warn">${t('read-only')}</span>`}
    <span>${t('drive %1', t(i.drive || '?'))}</span>
    ${i.rssi ? html`<span>${t('%1 dBm', i.rssi)}</span>` : ''}
  </div>`;
}

function Menu() {
  if (!st.menu) return null;
  return html`<div class="menu" style=${`left:${st.menu.x}px;top:${st.menu.y}px`} onClick=${e => e.stopPropagation()}>
    ${st.menu.items.map((m, i) => !m ? html`<div key=${i} class="ms"></div>`
      : html`<div key=${i} class=${'mi' + (m.off ? ' off' : '') + (m.danger ? ' danger' : '')} style=${m.b ? 'font-weight:600' : ''}
          onClick=${() => { st.menu = null; bump(); Promise.resolve(m.act()).catch(e => toast(why(e), 'err')).finally(bump) }}>${m.label}</div>`)}
  </div>`;
}

function Overlays() {
  return html`
    <${Menu}/>
    ${st.dlg && html`<div class="veil" onClick=${e => { if (e.target === e.currentTarget) st.dlg.close(null) }}>
      <div class=${'dlg' + (st.dlg.wide ? ' wide' : '')}>${st.dlg.render(st.dlg.close)}</div></div>`}
    ${st.prog && html`<div class="prog"><b>${st.prog.title}</b><div class="note">${st.prog.text}</div>
      <div class=${'meter' + (st.prog.frac < 0 ? ' ind' : '')}><i style=${st.prog.frac < 0 ? '' : `width:${(st.prog.frac * 100).toFixed(1)}%`}></i></div></div>`}
    ${!st.prog && st.toasts.length > 0 && html`<div class="toasts">${st.toasts.map(x => html`<div key=${x.id} class=${'toast ' + x.kind}>
      <div>${x.text}</div>${x.action && html`<button class="btn" onClick=${() => { st.toasts = st.toasts.filter(y => y.id !== x.id); bump(); Promise.resolve(x.action[1]()).catch(e => toast(why(e), 'err')) }}>${x.action[0]}</button>`}<button class="ib x" onClick=${() => { st.toasts = st.toasts.filter(y => y.id !== x.id); bump() }}>${I.close}</button></div>`)}</div>`}`;
}

/* ------------------------------------------------------------- вход */
function Login() {
  const [msg, setMsg] = useState('');
  const box = useRef();
  const go_ = async () => {
    try { await core.login(box.current.value.trim()); box.current.value = ''; st.login = false; boot() }
    catch (e) { setMsg(e.message) }
  };
  return html`<div class="login"><div class="dlg"><div class="db"><h2>${t('Sign in')}</h2>
      <p class="note">${t('The board secret — printed to its console on first start. Needed once: the session key is derived from it and lives until this tab is closed.')}</p>
      <label class="field"><span>${t('secret')}</span><input class="tx" type="password" ref=${box} autocomplete="current-password"
        placeholder=${t('128-bit hex')} onKeyDown=${e => e.key === 'Enter' && go_()}/></label>
      ${msg && html`<p class="danger-t">${msg}</p>`}</div>
    <div class="df"><span class="grow"></span><button class="btn pri" onClick=${go_}>${t('Sign in')}</button></div></div></div>`;
}

function Setup() {
  const [nets, setNets] = useState(null);
  const [pick, setPick] = useState('');
  const [pass, setPass] = useState('');
  const [ui, setUi] = useState(2);
  const [done, setDone] = useState('');
  const look = async () => {
    setNets(null);
    try { const r = await (await fetch('/api/setup/nets')).json(); setNets(r); if (r.length && !pick) setPick(r[0].ssid) } catch { setNets([]) }
  };
  useEffect(() => { look() }, []);
  const join = async () => {
    try { await fetch('/api/setup/join', { method: 'POST', body: JSON.stringify({ ssid: pick, pass, ui: String(ui) }) }) } catch {}
    setDone(pick);
  };
  const secret = st.setup.secret;
  if (done) return html`<div class="login"><div class="dlg"><div class="db"><h2>${t('Saved')}</h2>
    <p>${t('The board is restarting and joining “%1”. It will get its address from your router — look for it there, or plug the board in and read the log. This page is served by the board itself and will stop answering.', done)}</p>
    ${secret && html`<p><b>${t('the secret')}: ${secret}</b></p>`}</div></div></div>`;
  return html`<div class="login"><div class="dlg wide"><div class="db"><h2>${t('Set up the board')}</h2>
      <p class="note">${t('The board could not join a network, so it put up its own. Pick yours and give the password — it is stored on the board, not here.')}</p>
      ${secret && html`<p class="danger-t">${t('Write down the board secret — you will need it to sign in, and it is shown only now: %1', secret)}</p>`}
      <div class="list">${nets === null ? html`<div class="li note">${t('looking around…')}</div>`
        : !nets.length ? html`<div class="li note">${t('nothing in the air')}</div>`
        : nets.map(n => html`<div key=${n.ssid} class=${'li' + (pick === n.ssid ? ' on' : '')} onClick=${() => setPick(n.ssid)}>
            <span style="flex:1">${n.ssid}</span><span class="note">${t('%1 dBm', n.rssi)}${n.secure ? '' : ' · ' + t('open')}</span></div>`)}</div>
      <label class="field"><span>${t('password')}</span><input class="tx" type="password" value=${pass}
        onInput=${e => setPass(e.target.value)} onKeyDown=${e => e.key === 'Enter' && join()}/></label>
      <h4 style="margin:14px 0 6px">${t('Default UI')}</h4>
      <div class="uis">${UIS().map(([n, name, sub]) => html`<div key=${n} class=${'uic' + (ui === n ? ' on' : '')} onClick=${() => setUi(n)}>
        ${name}<small>${sub}</small></div>`)}</div></div>
    <div class="df"><button class="btn" onClick=${look}>${t('look again')}</button><span class="grow"></span>
      <button class="btn pri" disabled=${!pick} onClick=${join}>${t('Join')}</button></div></div></div>`;
}

/* ------------------------------------------------------------- клавиши */
function on_key(e) {
  if (st.dlg) { if (e.key === 'Escape') st.dlg.close(null); return }
  if (st.settings) { if (e.key === 'Escape') { st.settings = null; bump() } return }
  const tag = (e.target.tagName || '').toLowerCase();
  if (tag === 'input' || tag === 'select' || tag === 'textarea') return;
  const mod = e.metaKey || e.ctrlKey;
  const items = shown_items();
  const cur = items.findIndex(x => x.key === st.anchor);
  const pick_i = (i, extend) => {
    i = Math.max(0, Math.min(items.length - 1, i));
    if (!items[i]) return;
    if (extend && st.anchor) {
      const a = items.findIndex(x => x.key === [...st.sel][0]);
      st.sel = new Set(items.slice(Math.min(a < 0 ? cur : a, i), Math.max(a < 0 ? cur : a, i) + 1).map(x => x.key));
    } else st.sel = new Set([items[i].key]);
    st.anchor = items[i].key;
    bump();
    const el = document.querySelectorAll('.det tbody tr, .tiles .tile')[i];
    if (el) el.scrollIntoView({ block: 'nearest' });
  };
  const k = e.key;
  let done = true;
  if (k === 'Escape') { st.menu = null; st.sel.clear(); bump() }
  else if ((e.altKey || e.metaKey) && k === 'ArrowUp') go_up();
  else if ((e.altKey || e.metaKey) && k === 'ArrowLeft') go_back();
  else if ((e.altKey || e.metaKey) && k === 'ArrowRight') go_fwd();
  else if (e.metaKey && k === 'ArrowDown') { const s = sel_items(); if (s.length === 1) open(s[0]) }
  else if (k === 'ArrowDown') pick_i(cur + 1, e.shiftKey);
  else if (k === 'ArrowUp') pick_i(cur < 0 ? 0 : cur - 1, e.shiftKey);
  else if (k === 'Home') pick_i(0, e.shiftKey);
  else if (k === 'End') pick_i(items.length - 1, e.shiftKey);
  else if (k === 'Enter') { const s = sel_items(); if (s.length === 1) open(s[0]) }
  else if (k === 'Backspace') go_up();
  else if (k === 'Delete') del();
  else if (k === 'F2') { const s = sel_items(); if (s.length === 1) { st.rename = s[0].key; bump() } }
  else if (k === 'F5') refresh();
  else if (mod && k.toLowerCase() === 'a') select_all();
  else if (mod && k.toLowerCase() === 'c') cut_copy(false);
  else if (mod && k.toLowerCase() === 'x') cut_copy(true);
  else if (mod && k.toLowerCase() === 'v') paste();
  else if (mod && k.toLowerCase() === 'f') document.querySelector('.search input').focus();
  else if (e.altKey && k === 'Enter') props(sel_items()[0]);
  else done = false;
  if (done) e.preventDefault();
}

/* ---------------------------------------------------------- опрос, запуск */
async function watch() {
  if (!disk.info || document.hidden) return;
  const was = disk.info.vector_touched;
  try { disk.info = await core.json('/api/info') } catch { return }
  if (disk.info.vector_touched && !was) toast(t('The Vector wrote to the disk itself — what you see may be stale.'), '');
  bump();
}

core.hooks.on_login_lost = () => { st.login = true; bump() };

async function boot() {
  try {
    const r = await fetch('/api/setup');
    if (r.ok) { const d = await r.json(); if (d.setup) { st.setup = d; return bump() } }
  } catch {}
  try { await core.load_info() }
  catch (e) { if (e.status === 401 || st.login) { st.login = true; return bump() } toast(why(e), 'err'); return }
  st.ready = true;
  bump();
  if (!boot.once) {
    boot.once = true;
    setInterval(watch, 5000);
    document.addEventListener('visibilitychange', () => { if (!document.hidden) watch() });
  }
  core.json('/api/board').then(b => { board = b; bump() }).catch(() => {});
  core.json('/api/update').then(u => { upd = u; bump() }).catch(() => {});
  core.json('/api/rev5').then(r => { rev5 = r; bump() }).catch(() => {});
  core.json('/api/soft').then(l => { soft = Array.isArray(l) ? l : []; bump() }).catch(() => {});
  await core.board_forget();
  load_disk();
}

function App() {
  const [, force] = useState(0);
  useEffect(() => {
    bump = () => force(x => x + 1);
    addEventListener('keydown', on_key);
    addEventListener('click', () => { if (st.menu) { st.menu = null; bump() } });
    matchMedia('(prefers-color-scheme: dark)').addEventListener('change', () => { wear_theme() });
    boot();
  }, []);
  if (st.setup) return html`<${Setup}/>`;
  if (st.login) return html`<${Login}/><${Overlays}/>`;
  return html`<div class="win">
    <div class="top">
      <button class="nav-btn" title=${t('Back')} disabled=${!st.back.length} onClick=${go_back}>${I.back}</button>
      <button class="nav-btn" title=${t('Forward')} disabled=${!st.fwd.length} onClick=${go_fwd}>${I.fwd}</button>
      <button class="nav-btn" title=${t('Up')} disabled=${st.loc.d === 'pc'} onClick=${go_up}>${I.up}</button>
      <button class="nav-btn" title=${t('Refresh')} onClick=${refresh}>${I.reload}</button>
      <${Address}/>
      <label class="search">${I.search}<input placeholder=${t('Search')} value=${st.q}
        onInput=${e => { st.q = e.target.value; st.sel.clear(); bump() }}
        onKeyDown=${e => { if (e.key === 'Escape') { st.q = ''; e.target.blur(); bump() } }}/></label>
    </div>
    <${Bar}/>
    <div class="body"><${Side}/><${Main}/></div>
    <${Status}/>
    ${st.settings && html`<${Settings}/>`}
    <${Overlays}/>
  </div>`;
}

wear_theme();
render(html`<${App}/>`, document.getElementById('app'));
window.win = { st, disk, core, t };
