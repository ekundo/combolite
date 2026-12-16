/* Текстовый экран для NC (www/nc.html): знакоместа 8x16, атрибут цвета на
 * каждое, как в текстовом режиме VGA. Поверх — рамки, тени, окна диалогов с
 * флажками [x], переключателями ( ), полями ввода и кнопками.
 *
 * Рисуется не по-браузерному, а как в DOS: вся картинка заново в буфер знаков
 * на каждое событие, и только изменившиеся строки уходят в DOM. Две тысячи
 * знакомест на событие — копейки, зато ни одно окно не помнит своего
 * положения и не расходится с тем, что под ним.
 */

/* Цвета VGA, как их выставляет BIOS. */
const VGA = ['#000000', '#0000AA', '#00AA00', '#00AAAA', '#AA0000', '#AA00AA', '#AA5500', '#AAAAAA',
             '#555555', '#5555FF', '#55FF55', '#55FFFF', '#FF5555', '#FF55FF', '#FFFF55', '#FFFFFF'];

export const A = (fg, bg) => (bg << 4) | fg;

/* Стиль на все 256 атрибутов: класс .aXX, XX — атрибут в шестнадцатеричном. */
export function attr_css() {
  let s = '';
  for (let a = 0; a < 256; a++)
    s += `.a${a.toString(16).padStart(2, '0')}{color:${VGA[a & 15]};background:${VGA[(a >> 4) & 7]}}`;
  return s;
}

const esc = c => c === '<' ? '&lt;' : c === '>' ? '&gt;' : c === '&' ? '&amp;' : c;

/* Управляющие знаки — в значки CP437, как их рисует знакогенератор VGA.
 * Браузер рисует 00h-1Fh и 7Fh нулевой ширины, и строка с таким знаком
 * съезжает влево (17.11.2026: в каталоге дискеты лежал «MINESWEP.HI» с
 * управляющим байтом в расширении, и рамка панели поехала). 00h у VGA пустое
 * место, но тогда имя не отличить от имени с пробелом — рисуем точку. C1
 * (80h-9Fh) в шрифте нет, они идут знаком вопроса. */
const CP437_LOW = '·☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼';
const visible = c => {
  const n = c.codePointAt(0);
  return n < 0x20 ? CP437_LOW[n] : n === 0x7F ? '⌂' : n >= 0x80 && n < 0xA0 ? '?' : c;
};

export class Screen {
  constructor(host) {
    this.host = host;
    this.cols = 0; this.rows = 0;
    this.cursor = null;            /* {x, y} — мигающий курсор поля ввода */
    this.resize(80, 25);
  }

  resize(cols, rows) {
    if (cols === this.cols && rows === this.rows) return;
    this.cols = cols; this.rows = rows;
    this.ch = new Array(cols * rows).fill(' ');
    this.at = new Uint8Array(cols * rows);
    this.host.textContent = '';
    this.rowEl = [];
    this.prev = [];
    for (let y = 0; y < rows; y++) {
      const d = document.createElement('div');
      this.host.appendChild(d);
      this.rowEl.push(d);
      this.prev.push('');
    }
  }

  put(x, y, s, a) {
    if (y < 0 || y >= this.rows) return;
    s = String(s);
    let i = 0;
    for (const c of s) {
      const xx = x + i++;
      if (xx < 0) continue;
      if (xx >= this.cols) break;
      const o = y * this.cols + xx;
      this.ch[o] = visible(c);
      if (a !== undefined) this.at[o] = a;
    }
  }

  fill(x, y, w, h, c, a) {
    for (let yy = Math.max(0, y); yy < Math.min(this.rows, y + h); yy++)
      for (let xx = Math.max(0, x); xx < Math.min(this.cols, x + w); xx++) {
        const o = yy * this.cols + xx;
        if (c !== null) this.ch[o] = visible(c);
        this.at[o] = a;
      }
  }

  /* Рамка: kind 'd' — двойная, 's' — одинарная. */
  box(x, y, w, h, a, kind = 'd') {
    const b = kind === 'd' ? '╔═╗║╚╝' : '┌─┐│└┘';
    this.put(x, y, b[0] + b[1].repeat(w - 2) + b[2], a);
    for (let i = 1; i < h - 1; i++) { this.put(x, y + i, b[3], a); this.put(x + w - 1, y + i, b[3], a) }
    this.put(x, y + h - 1, b[4] + b[1].repeat(w - 2) + b[5], a);
  }

  /* Тень окна: два знакоместа справа и строка снизу темнеют, знаки остаются. */
  shadow(x, y, w, h) {
    for (let yy = y + 1; yy <= y + h; yy++)
      for (let xx = x + w; xx < x + w + 2; xx++) this.dim(xx, yy);
    for (let xx = x + 2; xx < x + w + 2; xx++) this.dim(xx, y + h);
  }
  dim(x, y) {
    if (x < 0 || y < 0 || x >= this.cols || y >= this.rows) return;
    this.at[y * this.cols + x] = 0x08;
  }

  flush() {
    const c = this.cursor;
    for (let y = 0; y < this.rows; y++) {
      let out = '', run = '', ra = -1, cur = '';
      const o = y * this.cols;
      const close = () => {
        if (ra >= 0) out += `<span class="a${ra.toString(16).padStart(2, '0')}${cur}">${run}</span>`;
      };
      for (let x = 0; x < this.cols; x++) {
        const a = this.at[o + x];
        const here = c && c.x === x && c.y === y ? ' cur' : '';
        if (a !== ra || here || cur) { close(); run = ''; ra = a; cur = here }
        run += esc(this.ch[o + x]);
      }
      close();
      if (out !== this.prev[y]) { this.rowEl[y].innerHTML = out; this.prev[y] = out }
    }
  }
}

/* -------------------------------------------------------------- клавиши
 * Событие клавиатуры в имя: 'Enter', 'Esc', 'F5', 'S-F4', 'A-F1', 'C-r',
 * 'Gray+', или сам знак. Цифровые F-клавиши на маке без Fn недоступны, оттого
 * Alt+цифра — тоже F-клавиша (по e.code: Option+5 на маке набирает не 5). */
const NAMED = { Enter: 'Enter', Escape: 'Esc', Tab: 'Tab', ArrowUp: 'Up', ArrowDown: 'Down',
                ArrowLeft: 'Left', ArrowRight: 'Right', Home: 'Home', End: 'End',
                PageUp: 'PgUp', PageDown: 'PgDn', Insert: 'Ins', Delete: 'Del', Backspace: 'BS' };

export function key_name(e) {
  let k = NAMED[e.key] || (/^F\d+$/.test(e.key) ? e.key : null);
  if (!k && e.altKey && /^Digit\d$/.test(e.code)) {
    const d = +e.code.slice(5);
    return 'F' + (d === 0 ? 10 : d);
  }
  if (!k && e.code && e.code.startsWith('Numpad')) {
    if (e.key === '+') return 'Gray+';
    if (e.key === '-') return 'Gray-';
    if (e.key === '*') return 'Gray*';
  }
  if (k) {
    if (k === 'Tab' && e.shiftKey) return 'S-Tab';
    if (/^F\d+$/.test(k)) return (e.altKey ? 'A-' : e.ctrlKey ? 'C-' : e.shiftKey ? 'S-' : '') + k;
    if (k === 'Ins' || k === 'Del' || k === 'Enter') return (e.ctrlKey ? 'C-' : e.shiftKey ? 'S-' : '') + k;
    return k;
  }
  if (e.ctrlKey && !e.altKey && !e.metaKey && e.key.length === 1) return 'C-' + e.key.toLowerCase();
  if (e.metaKey) return null;                       /* Cmd — браузеру */
  if (e.key.length === 1) return e.key;
  return null;
}

/* ---------------------------------------------------------- строки и текст */
export const pad = (s, w) => { s = String(s); return s.length >= w ? s.slice(0, w) : s + ' '.repeat(w - s.length) };
export const rpad = (s, w) => { s = String(s); return s.length >= w ? s.slice(-w) : ' '.repeat(w - s.length) + s };
export const center = (s, w) => { s = String(s).slice(0, w); const l = (w - s.length) >> 1; return ' '.repeat(l) + s + ' '.repeat(w - s.length - l) };

export function wrap(text, w) {
  const out = [];
  for (const para of String(text).split('\n')) {
    let line = '';
    for (const word of para.split(/ +/)) {
      if (!line) line = word;
      else if (line.length + 1 + word.length <= w) line += ' ' + word;
      else { out.push(line); line = word }
      while (line.length > w) { out.push(line.slice(0, w)); line = line.slice(w) }
    }
    out.push(line);
  }
  return out;
}

/* Горячая буква: знак между ~ в подписи. '~C~opy' -> 'Copy', буква c, место 0. */
export function hot(label) {
  const i = label.indexOf('~');
  if (i < 0) return { text: label, at: -1, ch: '' };
  const j = label.indexOf('~', i + 1);
  const text = j < 0 ? label.slice(0, i) + label.slice(i + 1)
                     : label.slice(0, i) + label.slice(i + 1, j) + label.slice(j + 1);
  return { text, at: i, ch: text[i] ? text[i].toLowerCase() : '' };
}

/* Горячая буква совпадает с клавишей и тогда, когда раскладка не та: русская
 * буква меню ловится по своему месту на клавиатуре (ЙЦУКЕН поверх QWERTY). */
const JCUKEN = Object.fromEntries([...'qwertyuiop[]asdfghjkl;\'zxcvbnm,.']
  .map((c, i) => [c, 'йцукенгшщзхъфывапролджэячсмитьбю'[i]]));
export const hot_eq = (ch, k) => {
  if (!ch || !k || k.length !== 1) return false;
  const l = k.toLowerCase();
  return ch === l || ch === JCUKEN[l];
};

/* ------------------------------------------------------------------ окна
 * Окно — объект с draw(scr) и key(k); необязательные mouse(x, y, kind) и
 * text(s) для набора с экранной клавиатуры. Стек окон ведёт морда; диалог
 * возвращает обещание с итогом. */

/* Диалог по описанию. Пункты:
 *   {t:'text', text}                         абзац
 *   {t:'row', label, value}                  строка «название  значение»
 *   {t:'check', key, label}                  [x] флажок
 *   {t:'radio', key, label, options:[[v,text]]}  ( ) переключатели
 *   {t:'choice', key, label, options:[[v,text]]} выбор стрелками ◄ ►
 *   {t:'input', key, label, width, password} поле ввода
 *   {t:'list', key, options:[[v,text]], height} список с прокруткой
 *   {t:'sep'}                                черта
 *   {t:'buttons', buttons:[{label, value, def}]}
 * У любого пункта: hide(vals) — спрятать. vals — значения по ключам.
 * onchange(vals, key) — после правки; может вернуть false и отменить её. */
const SPACER = { t: 'text', text: '' };

export class Dialog {
  constructor(theme, spec, done) {
    this.th = theme;
    this.spec = spec;
    this.vals = { ...(spec.vals || {}) };
    this.done = done;
    this.focus = -1;
    this.edit = {};                /* ключ поля -> {pos, off} */
    this.hits = [];                /* [{x, y, w, act}] — куда попадает мышь */
    this.layout_once = false;
  }

  /* Перед рядом кнопок — всегда пустая строка, если её нет и выше не черта. */
  items() {
    const out = [];
    for (const it of this.spec.items) {
      if (it.hide && it.hide(this.vals)) continue;
      const prev = out[out.length - 1];
      if (it.t === 'buttons' && prev && prev.t !== 'sep' && !(prev.t === 'text' && prev.text === '')) out.push(SPACER);
      out.push(it);
    }
    return out;
  }

  /* Фокусируемое: [{item, sub}] — кнопки по одной. */
  stops() {
    const out = [];
    for (const it of this.items()) {
      if (it.t === 'buttons') it.buttons.forEach((b, i) => out.push({ it, b: i }));
      else if (['check', 'radio', 'choice', 'input', 'list'].includes(it.t) && !it.disabled) out.push({ it });
    }
    return out;
  }

  cur() { const s = this.stops(); return s[Math.min(Math.max(this.focus, 0), s.length - 1)] }

  set(key, v) {
    const was = this.vals[key];
    this.vals[key] = v;
    if (this.spec.onchange && this.spec.onchange(this.vals, key, this) === false) this.vals[key] = was;
  }

  def_button() {
    const b = this.items().find(it => it.t === 'buttons');
    if (!b) return null;
    return b.buttons.find(x => x.def) || b.buttons[0];
  }

  press(b) {
    if (!b) return;
    if (b.check && b.check(this.vals, this) === false) return;
    this.done({ button: b.value, vals: this.vals });
  }

  measure(cols) {
    /* Ряд кнопок окно не обрезает: длинный перевод («Пропустить», «Перестроить
     * fdd») расширяет окно, а не вылезает за рамку. */
    /* То же для флажков и строк «название  значение»: окно шире, а не текст обрезан. */
    const rlw = this.row_lw();
    let need = 0;
    for (const it of this.items()) {
      if (it.t === 'buttons')
        need = Math.max(need, it.buttons.reduce((s, b) => s + hot(b.label).text.length + 4, 0) + 2 * (it.buttons.length - 1) + 6);
      else if (it.t === 'check') need = Math.max(need, it.label.length + 4 + 4);
      else if (it.t === 'row') need = Math.max(need, (it.lw || rlw) + String(it.value).length + 4);
    }
    const w = Math.min(Math.max(this.spec.w || 50, need), cols - 2);
    const iw = w - 4;
    let h = 0;
    for (const it of this.items()) h += this.item_h(it, iw);
    return { w, h: h + 2 + 2 };            /* рамка и поля сверху и снизу */
  }

  /* Колонка названий у строк без своей lw — одна на окно, по самому длинному. */
  row_lw() {
    return this.items().filter(it => it.t === 'row' && !it.lw).reduce((m, it) => Math.max(m, it.label.length + 1), 18);
  }

  item_h(it, iw) {
    switch (it.t) {
      case 'text': return wrap(it.text, iw).length;
      case 'radio': return (it.label ? 1 : 0) + (this.radio_inline(it, iw) ? 1 : it.options.length);
      case 'list': return it.height || 8;
      case 'input': return it.label && (it.label.length + 2 + (it.width || 20) > iw) ? 2 : 1;
      default: return 1;
    }
  }

  radio_inline(it, iw) {
    if (it.vertical) return false;
    const len = it.options.reduce((s, [, t]) => s + t.length + 5, 0);
    return len <= iw - (it.label ? 0 : 0);
  }

  draw(scr) {
    const th = this.th;
    const { w, h } = this.measure(scr.cols);
    const x0 = Math.max(0, (scr.cols - w) >> 1);
    const y0 = Math.max(0, ((scr.rows - h) >> 1) - 1);
    const pa = this.spec.kind === 'error' ? th.err : th.dlg;
    const iw = w - 4;
    scr.fill(x0, y0, w, h, ' ', pa.body);
    scr.box(x0 + 1, y0, w - 2, h, pa.frame, 'd');
    scr.fill(x0, y0, 1, h, ' ', pa.body);
    if (this.spec.title) scr.put(x0 + ((w - this.spec.title.length - 2) >> 1), y0, ' ' + this.spec.title + ' ', pa.title);
    scr.shadow(x0, y0, w, h);
    this.hits = [];
    scr.cursor = null;

    const stops = this.stops();
    if (this.focus < 0) {
      const di = this.spec.focus !== undefined ? stops.findIndex(s => s.it.key === this.spec.focus) : -1;
      this.focus = di >= 0 ? di : 0;
    }
    if (this.focus >= stops.length) this.focus = stops.length - 1;
    const f = stops[this.focus];
    const is_f = (it, b) => f && f.it === it && (b === undefined || f.b === b);

    let y = y0 + 2;
    const x = x0 + 2;
    for (const it of this.items()) {
      const ih = this.item_h(it, iw);
      switch (it.t) {
        case 'text': {
          wrap(it.text, iw).forEach((l, i) =>
            scr.put(x, y + i, it.center ? center(l, iw) : l, it.attr !== undefined ? it.attr : pa.body));
          break;
        }
        case 'sep':
          scr.put(x0 + 1, y, '╟' + '─'.repeat(w - 4) + '╢', pa.frame);
          break;
        case 'row': {
          const lw = it.lw || Math.min(this.row_lw(), iw >> 1);
          scr.put(x, y, pad(it.label, lw), pa.body);
          scr.put(x + lw, y, pad(String(it.value), iw - lw), pa.hi);
          break;
        }
        case 'check': {
          const on = !!this.vals[it.key];
          const a = is_f(it) ? pa.focus : pa.body;
          scr.put(x, y, `[${on ? 'x' : ' '}] ` + pad(it.label, iw - 4), a);
          if (is_f(it)) scr.cursor = { x: x + 1, y };
          if (!it.disabled)
            this.hits.push({ x, y, w: iw, act: () => { this.focus_it(it); this.set(it.key, !this.vals[it.key]) } });
          break;
        }
        case 'radio': {
          let yy = y;
          if (it.label) { scr.put(x, yy, pad(it.label, iw), pa.body); yy++ }
          const inline = this.radio_inline(it, iw);
          let xx = x;
          it.options.forEach(([v, t]) => {
            const on = this.vals[it.key] === v;
            const s = `(${on ? '•' : ' '}) ${t}`;
            const a = is_f(it) && on ? pa.focus : pa.body;
            scr.put(xx, yy, s, a);
            if (is_f(it) && on) scr.cursor = { x: xx + 1, y: yy };
            this.hits.push({ x: xx, y: yy, w: s.length, act: () => { this.focus_it(it); this.set(it.key, v) } });
            if (inline) xx += s.length + 2; else yy++;
          });
          break;
        }
        case 'choice': {
          const lw = it.label ? (it.lw || Math.min(it.label.length + 1, iw >> 1)) : 0;
          if (it.label) scr.put(x, y, pad(it.label, lw), pa.body);
          const o = it.options.find(([v]) => v === this.vals[it.key]);
          const vw = iw - lw;
          const s = '◄ ' + pad(o ? o[1] : '', vw - 4) + ' ►';
          scr.put(x + lw, y, s, is_f(it) ? pa.focus : pa.input);
          this.hits.push({ x: x + lw, y, w: 2, act: () => { this.focus_it(it); this.step(it, -1) } });
          this.hits.push({ x: x + lw + vw - 2, y, w: 2, act: () => { this.focus_it(it); this.step(it, 1) } });
          this.hits.push({ x: x + lw + 2, y, w: vw - 4, act: () => { this.focus_it(it); this.popup(it) } });
          break;
        }
        case 'input': {
          const two = ih === 2;
          const lw = it.label && !two ? it.label.length + 1 : 0;
          if (it.label) scr.put(x, y, it.label, pa.body);
          const yy = two ? y + 1 : y;
          const fw = Math.min(it.width || 20, iw - lw);
          const v = String(this.vals[it.key] ?? '');
          const e = this.edit[it.key] || (this.edit[it.key] = { pos: v.length, off: 0 });
          e.rect = { x: x + lw, y: yy, w: fw };    /* где поле: над ним кладут настоящее (вход, 1Password) */
          if (e.pos > v.length) e.pos = v.length;
          if (e.pos < e.off) e.off = e.pos;
          if (e.pos - e.off >= fw) e.off = e.pos - fw + 1;
          const shown = (it.password ? '*'.repeat(v.length) : v).slice(e.off, e.off + fw);
          scr.put(x + lw, yy, pad(shown, fw), is_f(it) ? pa.input_f : pa.input);
          if (is_f(it)) scr.cursor = { x: x + lw + e.pos - e.off, y: yy };
          this.hits.push({ x: x + lw, y: yy, w: fw, act: cx => {
            this.focus_it(it); e.pos = Math.min(v.length, e.off + cx - (x + lw)) } });
          break;
        }
        case 'list': {
          const hgt = ih;
          const opts = it.options;
          const i = Math.max(0, opts.findIndex(([v]) => v === this.vals[it.key]));
          const st = this.edit[it.key] || (this.edit[it.key] = { top: 0 });
          if (i < st.top) st.top = i;
          if (i >= st.top + hgt) st.top = i - hgt + 1;
          for (let r = 0; r < hgt; r++) {
            const k = st.top + r;
            const o = opts[k];
            const sel = o && k === i;
            scr.put(x, y + r, pad(o ? ' ' + o[1] : '', iw),
                    sel ? (is_f(it) ? pa.focus : pa.hi) : pa.body);
            if (o) this.hits.push({ x, y: y + r, w: iw, act: (cx, kind) => {
              this.focus_it(it); this.set(it.key, o[0]);
              if (kind === 'dbl') this.press(this.def_button()) } });
          }
          break;
        }
        case 'buttons': {
          const parts = it.buttons.map(b => (b.def ? '[ ' : '[ ') + hot(b.label).text + (b.def ? ' ]' : ' ]'));
          const total = parts.reduce((s, p) => s + p.length, 0) + 2 * (parts.length - 1);
          let xx = x + ((iw - total) >> 1);
          it.buttons.forEach((b, bi) => {
            const p = parts[bi];
            const fo = is_f(it, bi);
            scr.put(xx, y, p, fo ? pa.btn_f : pa.btn);
            const hk = hot(b.label);
            if (hk.at >= 0) scr.put(xx + 2 + hk.at, y, hk.text[hk.at], fo ? pa.btn_f : pa.btn_hot);
            this.hits.push({ x: xx, y, w: p.length, act: () => this.press(b) });
            xx += p.length + 2;
          });
          break;
        }
      }
      y += ih;
    }
  }

  focus_it(it) {
    const i = this.stops().findIndex(s => s.it === it);
    if (i >= 0) this.focus = i;
  }

  step(it, d) {
    const o = it.options;
    const i = o.findIndex(([v]) => v === this.vals[it.key]);
    const j = Math.min(o.length - 1, Math.max(0, (i < 0 ? 0 : i) + d));
    this.set(it.key, o[j][0]);
  }

  popup(it) {
    if (!this.spec.pick) return;
    this.spec.pick(it.label || this.spec.title, it.options, this.vals[it.key])
      .then(v => { if (v !== undefined) this.set(it.key, v); });
  }

  move(d) {
    const n = this.stops().length;
    if (n) this.focus = (this.focus + d + n) % n;
  }

  text(s) {
    const f = this.cur();
    if (!f || f.it.t !== 'input') return false;
    const it = f.it;
    const v = String(this.vals[it.key] ?? '');
    const e = this.edit[it.key] || (this.edit[it.key] = { pos: v.length, off: 0 });
    const max = it.max || 255;
    const add = s.replace(/[\r\n]/g, '').slice(0, Math.max(0, max - v.length));
    this.set(it.key, v.slice(0, e.pos) + add + v.slice(e.pos));
    e.pos += add.length;
    return true;
  }

  key(k) {
    const f = this.cur();
    const it = f && f.it;
    if (k === 'Esc') { this.done({ button: null, vals: this.vals }); return true }
    if (k === 'Tab') { this.move(1); return true }
    if (k === 'S-Tab') { this.move(-1); return true }

    if (it && it.t === 'input') {
      const v = String(this.vals[it.key] ?? '');
      const e = this.edit[it.key] || (this.edit[it.key] = { pos: v.length, off: 0 });
      switch (k) {
        case 'Left': e.pos = Math.max(0, e.pos - 1); return true;
        case 'Right': e.pos = Math.min(v.length, e.pos + 1); return true;
        case 'Home': e.pos = 0; return true;
        case 'End': e.pos = v.length; return true;
        case 'BS': if (e.pos) { this.set(it.key, v.slice(0, e.pos - 1) + v.slice(e.pos)); e.pos-- } return true;
        case 'Del': this.set(it.key, v.slice(0, e.pos) + v.slice(e.pos + 1)); return true;
        case 'C-y': this.set(it.key, ''); e.pos = 0; return true;
        case 'Up': this.move(-1); return true;
        case 'Down': this.move(1); return true;
        case 'Enter': this.press(this.def_button()); return true;
      }
      if (k.length === 1) return this.text(k);
      return false;
    }
    if (it && it.t === 'check' && (k === ' ' || k === 'Ins')) { this.set(it.key, !this.vals[it.key]); return true }
    if (it && it.t === 'radio') {
      const o = it.options, i = o.findIndex(([v]) => v === this.vals[it.key]);
      if (k === ' ') return true;
      if ((k === 'Down' || k === 'Right') && i < o.length - 1) { this.set(it.key, o[i + 1][0]); return true }
      if ((k === 'Up' || k === 'Left') && i > 0) { this.set(it.key, o[i - 1][0]); return true }
    }
    if (it && it.t === 'choice') {
      if (k === 'Left') { this.step(it, -1); return true }
      if (k === 'Right' || k === ' ') { this.step(it, 1); return true }
      if (k === 'C-Enter' || k === 'F2') { this.popup(it); return true }
    }
    if (it && it.t === 'list') {
      const o = it.options, i = o.findIndex(([v]) => v === this.vals[it.key]);
      const hgt = it.height || 8;
      const go = j => { if (o.length) this.set(it.key, o[Math.max(0, Math.min(o.length - 1, j))][0]); return true };
      if (k === 'Up') return go(i - 1);
      if (k === 'Down') return go(i + 1);
      if (k === 'PgUp') return go(i - hgt);
      if (k === 'PgDn') return go(i + hgt);
      if (k === 'Home') return go(0);
      if (k === 'End') return go(o.length - 1);
    }
    if (f && f.b !== undefined) {
      if (k === 'Left') { this.move(-1); return true }
      if (k === 'Right') { this.move(1); return true }
      if (k === 'Enter' || k === ' ') { this.press(f.it.buttons[f.b]); return true }
    }
    if (k === 'Up') { this.move(-1); return true }
    if (k === 'Down') { this.move(1); return true }
    if (k === 'Enter') { this.press(this.def_button()); return true }
    /* Горячая буква кнопки: Alt+буква или просто буква, если фокус не в поле. */
    if (k.length === 1) {
      const b = this.items().filter(x => x.t === 'buttons').flatMap(x => x.buttons)
        .find(x => hot_eq(hot(x.label).ch, k));
      if (b) { this.press(b); return true }
    }
    return false;
  }

  mouse(cx, cy, kind) {
    const h = this.hits.find(h => cy === h.y && cx >= h.x && cx < h.x + h.w);
    if (h) { h.act(cx, kind); return true }
    return true;                  /* мимо — окно модальное, ничего не делаем */
  }
}

/* Выпадающий список у выбора и выбора диска: окно с рамкой, стрелки, Enter. */
export class Picker {
  constructor(theme, title, options, value, done, at) {
    this.th = theme; this.title = title; this.opts = options; this.done = done; this.at = at;
    this.i = Math.max(0, options.findIndex(([v]) => v === value));
    this.top = 0;
    this.hits = [];
  }
  draw(scr) {
    const pa = this.th.dlg;
    const w = Math.min(scr.cols - 2, Math.max(this.title.length + 6, ...this.opts.map(([, t]) => t.length + 4)));
    const hmax = Math.max(3, scr.rows - 6);
    const vis = Math.min(this.opts.length, hmax);
    const h = vis + 2;
    const x0 = this.at ? Math.min(this.at.x, scr.cols - w - 2) : (scr.cols - w) >> 1;
    const y0 = this.at ? Math.min(this.at.y, scr.rows - h - 1) : ((scr.rows - h) >> 1);
    if (this.i < this.top) this.top = this.i;
    if (this.i >= this.top + vis) this.top = this.i - vis + 1;
    scr.fill(x0, y0, w, h, ' ', pa.body);
    scr.box(x0, y0, w, h, pa.frame, 'd');
    scr.put(x0 + ((w - this.title.length - 2) >> 1), y0, ' ' + this.title + ' ', pa.title);
    scr.shadow(x0, y0, w, h);
    scr.cursor = null;
    this.hits = [];
    for (let r = 0; r < vis; r++) {
      const k = this.top + r;
      scr.put(x0 + 1, y0 + 1 + r, pad(' ' + this.opts[k][1], w - 2), k === this.i ? pa.focus : pa.body);
      this.hits.push({ y: y0 + 1 + r, x: x0 + 1, w: w - 2, k });
    }
  }
  key(k) {
    const n = this.opts.length;
    if (k === 'Esc') { this.done(undefined); return true }
    if (k === 'Enter') { this.done(this.opts[this.i][0]); return true }
    if (k === 'Up') this.i = Math.max(0, this.i - 1);
    else if (k === 'Down') this.i = Math.min(n - 1, this.i + 1);
    else if (k === 'Home') this.i = 0;
    else if (k === 'End') this.i = n - 1;
    else if (k === 'PgUp') this.i = Math.max(0, this.i - 10);
    else if (k === 'PgDn') this.i = Math.min(n - 1, this.i + 10);
    else if (k.length === 1) {
      const j = this.opts.findIndex(([, t], idx) => idx > this.i && t.trim().toLowerCase().startsWith(k.toLowerCase()));
      const j2 = j >= 0 ? j : this.opts.findIndex(([, t]) => t.trim().toLowerCase().startsWith(k.toLowerCase()));
      if (j2 >= 0) this.i = j2;
    }
    return true;
  }
  mouse(cx, cy, kind) {
    const h = this.hits.find(h => h.y === cy && cx >= h.x && cx < h.x + h.w);
    if (!h) { if (kind === 'down') this.done(undefined); return true }
    this.i = h.k;
    if (kind === 'up' || kind === 'dbl') this.done(this.opts[h.k][0]);
    return true;
  }
}

/* Окно хода долгой работы: текст и полоса. Клавиш не принимает. */
export class Progress {
  constructor(theme, title) { this.th = theme; this.title = title; this.lines = ['']; this.frac = -1 }
  set(text, frac) { this.lines = String(text).split('\n'); this.frac = frac === undefined ? -1 : frac }
  draw(scr) {
    const pa = this.th.dlg;
    const w = Math.min(scr.cols - 2, 56);
    const iw = w - 4;
    const lines = this.lines.flatMap(l => wrap(l, iw));
    const h = lines.length + 4 + (this.frac >= 0 ? 1 : 0);
    const x0 = (scr.cols - w) >> 1, y0 = ((scr.rows - h) >> 1) - 1;
    scr.fill(x0, y0, w, h, ' ', pa.body);
    scr.box(x0 + 1, y0, w - 2, h, pa.frame, 'd');
    scr.put(x0 + ((w - this.title.length - 2) >> 1), y0, ' ' + this.title + ' ', pa.title);
    scr.shadow(x0, y0, w, h);
    lines.forEach((l, i) => scr.put(x0 + 2, y0 + 2 + i, center(l, iw), pa.body));
    if (this.frac >= 0) {
      const n = Math.round(Math.min(1, this.frac) * iw);
      scr.put(x0 + 2, y0 + 2 + lines.length, '█'.repeat(n) + '░'.repeat(iw - n), pa.body);
    }
    scr.cursor = null;
  }
  key() { return true }
  mouse() { return true }
}
