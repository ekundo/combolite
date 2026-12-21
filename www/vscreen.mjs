/* Экран «Вектора» из /api/screen — общий для Плиток, NC и Windows.
 * Текстовый режим 80x25 — ниже, «текстовый режим».
 *
 * Ответ платы: 256 строк по 128 байт (четыре слоя по 32 байта), потом 17 байт
 * палитры — ячейки 0..15 BBGGGRRR и порт B {0, 0, 0, режим 512, бордюр 3..0},
 * потом, если ПЛИС их ведёт, 312 байт — цвет бордюра на каждой строке растра
 * 0..311 (fb_copy.v, «БОРДЮР»). Без них рамка одного цвета: бордюр из палитры
 * на конец кадра. Старая плата без палитры — цвета CGA, без рамки.
 *
 * Растр: картинка — строки 40..295, на VGA видны строки 22..311 (vid_play.v,
 * VBL); сверху 18 строк бордюра, снизу 16. По бокам — по BX точек. */
export const SCREEN_BYTES = 256 * 128;
const PAL_BYTES = 17, BORDER_LINES = 312;
const LINE0 = 22, PIC_LINE0 = 40, LINES = 312 - LINE0, BX = 24;

const CGA = [[0,0,0],[0,0,170],[0,170,0],[0,170,170],[170,0,0],[170,0,170],[170,85,0],[170,170,170],
             [85,85,85],[85,85,255],[85,255,85],[85,255,255],[255,85,85],[255,85,255],[255,255,85],[255,255,255]];
export const vectorRGB = b => [(b & 7) * 255 / 7 | 0, ((b >> 3) & 7) * 255 / 7 | 0, ((b >> 6) & 3) * 255 / 3 | 0];

/* ------------------------------------------------------- текстовый режим
 * 80x25 (doc/TEXT.md). На /api/screen?text=1 плата с включённым текстом
 * отдаёт вместо снимка 8 байт состояния (блок 6: режим, адрес экрана, верхняя
 * строка, столбец и строка курсора, рамка, A5h), 4000 байт экрана в порядке
 * буфера — знак и цвет — и, если ведёт, две метки кадра машины, как у
 * снимка. Снимок не короче 32768 байт, текст — 4008 или 4010: по длине и
 * подписи их и различаем. Шрифт — CP866 8x16 с платы (/api/font, тот же,
 * что ESP льёт в статику для VGA), цвета — стандартные EGA: палитру текста
 * ESP не видит. Холст 640x480: 80x25 знаков по 8x16 и рамка по 40 строк
 * сверху и снизу — те же 4:3, что у картинки, и точки квадратные. */
export const TEXT_HDR = 8, TEXT_BYTES = 4000, FONT_BYTES = 4096;
const TEXT_SIGN = 0xA5, TCOLS = 80, TROWS = 25, TBY = 40;
export const TEXT_W = TCOLS * 8, TEXT_H = TROWS * 16 + 2 * TBY;
/* Мигание — от кадров VGA, как у платы: курсор меняется раз в 16 кадров,
   знак с разрядом 7 — раз в 32 (60 Гц). */
const VGA_FRAME_MS = 1000 / 60;

export const is_text = f => f.length >= TEXT_HDR + TEXT_BYTES && f.length < SCREEN_BYTES && f[7] === TEXT_SIGN;

let FONT = null, font_req = null;
/* Шрифт один на страницу: просится с первым текстовым экраном. Нет его (плата
   без /api/font) — знакоместа рисуются одним фоном. */
export function load_font(get) {
  if (FONT) return Promise.resolve(FONT);
  if (!font_req)
    font_req = get('/api/font').then(b => (FONT = b.length >= FONT_BYTES ? b : null))
                               .catch(() => { font_req = null; return null });
  return font_req;
}
export const set_font = b => { FONT = b };

/* Снимок или текст: так экран просят все морды. Старый /api/screen без text=1
   остаётся снимком — его ждут combo.py и прежние морды. */
export async function get_screen(get) {
  const f = await get('/api/screen?text=1');
  if (is_text(f) && !FONT) await load_font(get);
  return f;
}

/* ------------------------------------------------------- изменённые строки
 * Плата со снимком кадра в PSRAM (rev5, doc/NEXT.md 16.3) на ?delta=N отдаёт
 * не кадр, а строки памяти, изменённые после её кадра N, и карту: строка
 * экрана -> строка памяти. Кадр собираем здесь: прокрутка меняет только
 * карту. Ответ (fw/board.h, board_screen_delta): "VDL1", разряд 0 байта 4 —
 * в ответе все показанные строки, байт 5 — горизонтальная прокрутка (порт
 * 3Bh: точка экрана x — точка памяти x + n), номер кадра (байты 8..11), карта 256 байт,
 * 32 байта — какие строки памяти в ответе, сами строки по возрастанию номера
 * (128 байт, как строка снимка), за ними хвост снимка: палитра, бордюр, метки.
 * Старая плата параметр не знает и отдаёт снимок — его и показываем. */
const D_HDR = 300, D_TAILS = [0, PAL_BYTES, PAL_BYTES + BORDER_LINES + 2];

/* Сжатый кадр (fw/board.c, frame_compress): байт 6 = 1, за заголовком (12 байт) идут длина до и после сжатия (по 4
   байта) и PackBits-поток (c < 128 -- c + 1 байт как есть, иначе повторить следующий байт c - 126 раз); дальше хвост
   (палитра, бордюр) как есть. Вернёт тот же ответ без сжатия. */
export function unz(b) {
  if (b.length < 20 || b[6] !== 1) return b;
  const raw = (b[12] | b[13] << 8 | b[14] << 16 | b[15] << 24) >>> 0, pk = (b[16] | b[17] << 8 | b[18] << 16 | b[19] << 24) >>> 0;
  if (20 + pk > b.length || raw > 1 << 20) throw new Error('bad compressed screen frame');
  const tail = b.length - 20 - pk, o = new Uint8Array(12 + raw + tail);
  o.set(b.subarray(0, 12));
  o[6] = 0;
  let i = 20, e = 20 + pk, w = 12;
  while (i < e) {
    const c = b[i++];
    if (c < 128) {
      const n = c + 1;
      if (i + n > e || w + n > 12 + raw) throw new Error('bad compressed screen frame');
      o.set(b.subarray(i, i + n), w); i += n; w += n;
    } else {
      const n = c - 126;
      if (i >= e || w + n > 12 + raw) throw new Error('bad compressed screen frame');
      o.fill(b[i++], w, w + n); w += n;
    }
  }
  if (w !== 12 + raw) throw new Error('bad compressed screen frame');
  o.set(b.subarray(20 + pk), 12 + raw);
  return o;
}

export const is_delta = b => b.length >= D_HDR && b[0] === 0x56 && b[1] === 0x44 && b[2] === 0x4C && b[3] === 0x31;
/* "VDL2": только изменённые байты, прямоугольниками (fw/board.c, rects_build). Байт 4 разряд 1 — за заголовком
   (12 байт) идёт карта 256 байт; дальше число прямоугольников (2 байта) и они: слой, колонка, строка, число колонок
   w, высота-1, данные колонка за колонкой. Хвост — как у снимка. */
export const is_delta2 = b => b.length >= 14 && b[0] === 0x56 && b[1] === 0x44 && b[2] === 0x4C && b[3] === 0x32;

export function delta2_frame(cache, b) {
  const seq = (b[8] | b[9] << 8 | b[10] << 16 | b[11] << 24) >>> 0;
  if (!cache.have || !cache.map) return null;          // базы нет: просить с нуля
  let at = 12;
  if (b[4] & 2) { cache.map = b.slice(12, 268); at = 268 }
  const n = b[at] | b[at + 1] << 8;
  at += 2;
  for (let i = 0; i < n; i++) {
    const q = b[at], c = b[at + 1], y0 = b[at + 2], w = b[at + 3], h = b[at + 4] + 1;
    at += 5;
    if (q > 3 || c + w > 32 || y0 + h > 256 || at + w * h > b.length) throw new Error('bad screen delta2');
    for (let k = 0; k < w; k++)
      for (let j = 0; j < h; j++) cache.rows[(y0 + j) * 128 + q * 32 + c + k] = b[at++];
  }
  const tail = b.length - at;
  if (!D_TAILS.includes(tail)) throw new Error('bad screen delta2: ' + b.length + ' bytes, ' + n + ' rects');
  const map = cache.map, f = new Uint8Array(SCREEN_BYTES + tail);
  for (let y = 0; y < 256; y++) f.set(cache.rows.subarray(map[y] * 128, map[y] * 128 + 128), y * 128);
  if (b[5]) hscroll(f, b[5]);
  f.set(b.subarray(b.length - tail), SCREEN_BYTES);
  return { f, seq, rows: n };
}

/* Горизонтальная прокрутка: строка кадра — слой 0..3 x колонка 0..31, точка
   экрана x — точка памяти x + hs по кругу (как у ПЛИС, hdl/vid_play.v). */
export function hscroll(f, hs) {
  const c0 = hs >> 3, sh = hs & 7, t = new Uint8Array(128);
  for (let y = 0; y < 256; y++) {
    const at = y * 128;
    for (let q = 0; q < 4; q++)
      for (let x = 0; x < 32; x++) {
        const a = f[at + q * 32 + ((c0 + x) & 31)], b = f[at + q * 32 + ((c0 + x + 1) & 31)];
        t[q * 32 + x] = ((a << 8 | b) << sh) >> 8 & 255;
      }
    f.set(t, at);
  }
}

/* Ответ-дельту — в кадр как у снимка. cache = {rows: 256 x 128, have}: строки
   памяти, что браузер уже знает. Вернёт {f, seq}; null — дельта без целого
   кадра раньше (кэш пуст: надо просить delta=0). */
export function delta_frame(cache, b) {
  const full = b[4] & 1, seq = (b[8] | b[9] << 8 | b[10] << 16 | b[11] << 24) >>> 0;
  const map = b.subarray(12, 268), bm = b.subarray(268, 300);
  let n = 0;
  for (let i = 0; i < 32; i++) for (let v = bm[i]; v; v &= v - 1) n++;
  const tail = b.length - D_HDR - 128 * n;
  if (!D_TAILS.includes(tail)) throw new Error('bad screen delta: ' + b.length + ' bytes, ' + n + ' rows');
  if (!full && !cache.have) return null;
  if (!cache.rows) cache.rows = new Uint8Array(SCREEN_BYTES);
  for (let r = 0, at = D_HDR; r < 256; r++)
    if ((bm[r >> 3] >> (r & 7)) & 1) { cache.rows.set(b.subarray(at, at + 128), r * 128); at += 128 }
  cache.have = true;
  cache.map = map.slice();
  const f = new Uint8Array(SCREEN_BYTES + tail);
  for (let y = 0; y < 256; y++) f.set(cache.rows.subarray(map[y] * 128, map[y] * 128 + 128), y * 128);
  if (b[5]) hscroll(f, b[5]);
  f.set(b.subarray(b.length - tail), SCREEN_BYTES);
  return { f, seq, rows: n };
}

/* Точки текстового экрана, RGBA TEXT_W x TEXT_H. ms — время для мигания. */
export function text_image(f, font, ms = 0) {
  const d = new Uint8ClampedArray(TEXT_W * TEXT_H * 4);
  const mode = f[0], top = f[3], cx = f[4], cy = f[5];
  const blink = (mode & 4) !== 0;
  const cur_on = (mode & 2) && Math.floor(ms / (16 * VGA_FRAME_MS)) % 2 === 0;
  const chr_on = Math.floor(ms / (32 * VGA_FRAME_MS)) % 2 === 0;
  const fill = (y0, y1, rgb) => {
    for (let at = y0 * TEXT_W * 4; at < y1 * TEXT_W * 4; at += 4) {
      d[at] = rgb[0]; d[at + 1] = rgb[1]; d[at + 2] = rgb[2]; d[at + 3] = 255;
    }
  };
  const brd = CGA[f[6] & 15];
  fill(0, TBY, brd);
  fill(TBY + TROWS * 16, TEXT_H, brd);
  for (let r = 0; r < TROWS; r++) {
    const row = TEXT_HDR + ((r + top) % TROWS) * TCOLS * 2;
    for (let c = 0; c < TCOLS; c++) {
      const ch = f[row + 2 * c], a = f[row + 2 * c + 1];
      const fg = CGA[a & 15], bg = CGA[blink ? (a >> 4) & 7 : a >> 4];
      const hide = blink && (a & 0x80) && !chr_on;
      const cur = cur_on && r === cy && c === cx;
      for (let s = 0; s < 16; s++) {
        let bits = font && !hide ? font[ch * 16 + s] : 0;
        if (cur && s >= 14) bits = 0xFF;
        let at = ((TBY + r * 16 + s) * TEXT_W + c * 8) * 4;
        for (let b = 7; b >= 0; b--, at += 4) {
          const rgb = (bits >> b) & 1 ? fg : bg;
          d[at] = rgb[0]; d[at + 1] = rgb[1]; d[at + 2] = rgb[2]; d[at + 3] = 255;
        }
      }
    }
  }
  return d;
}

function paint_text(cv, f) {
  if (cv.width !== TEXT_W) cv.width = TEXT_W;
  if (cv.height !== TEXT_H) cv.height = TEXT_H;
  const g = cv.getContext('2d');
  if (!g) return;                                 // холста нет (стенд в jsdom)
  const im = g.createImageData(TEXT_W, TEXT_H);
  im.data.set(text_image(f, FONT, performance.now()));
  g.putImageData(im, 0, 0);
}

export function paint(cv, f) {
  if (is_text(f)) return paint_text(cv, f);
  const has = f.length >= SCREEN_BYTES + PAL_BYTES;
  const brd = f.length >= SCREEN_BYTES + PAL_BYTES + BORDER_LINES ? f.subarray(SCREEN_BYTES + PAL_BYTES) : null;
  const pal = has ? Array.from(f.subarray(SCREEN_BYTES, SCREEN_BYTES + 16), vectorRGB) : CGA;
  const pb = has ? f[SCREEN_BYTES + 16] : 0;
  const k = pb & 0x10 ? 2 : 1;                    // режим 512: точка вдвое уже
  const bx = has ? BX * k : 0, by = has ? PIC_LINE0 - LINE0 : 0;
  const w = 256 * k + 2 * bx, h = has ? LINES : 256;
  if (cv.width !== w) cv.width = w;
  if (cv.height !== h) cv.height = h;
  const g = cv.getContext('2d');
  if (!g) return;                                 // холста нет (стенд в jsdom)
  const im = g.createImageData(w, h), d = im.data;
  const put = (x, y, rgb) => { const at = (y * w + x) * 4; d[at] = rgb[0]; d[at + 1] = rgb[1]; d[at + 2] = rgb[2]; d[at + 3] = 255 };
  if (has)
    for (let y = 0; y < h; y++) {
      const rgb = brd ? vectorRGB(brd[y + LINE0]) : pal[pb & 15];
      for (let x = 0; x < w; x++) put(x, y, rgb);
    }
  for (let y = 0; y < 256; y++)
    for (let c = 0; c < 32; c++) {
      const o = y * 128 + c, p0 = f[o], p1 = f[o + 32], p2 = f[o + 64], p3 = f[o + 96];
      for (let b = 7; b >= 0; b--) {
        const n = ((p0 >> b) & 1) << 3 | ((p1 >> b) & 1) << 2 | ((p2 >> b) & 1) << 1 | ((p3 >> b) & 1);
        const x = c * 8 + 7 - b;
        if (k === 1) put(bx + x, by + y, pal[n]);
        else { put(bx + 2 * x, by + y, pal[n & 3]); put(bx + 2 * x + 1, by + y, pal[n & 12]) }
      }
    }
  g.putImageData(im, 0, 0);
}

/* ------------------------------------------------------------ зеркало со звуком
 * Экран и звук по одному счёту — номеру кадра машины 0..63 (hdl/snd_tap.v).
 * Звук: /api/audio?from=N отдаёт готовые кадры, по строке растра левый и
 * правый 0..200 (fw/http.c, api_audio). Кадр звука k играется в момент
 * t(k) = t0 + (k - k0) x 19,968 мс по часам звуковой карты, с запасом LAT на
 * рывки Wi-Fi. Экран: снимок помечен кадрами начала и конца съёмки (последние
 * два байта ответа), и показывается, когда до середины съёмки дошёл звук, —
 * не раньше. Так картинка и звук опаздывают одинаково: задержку не победить,
 * а рассинхрон — можно.
 *
 * Без звука (старая плата или выключен) экран рисуется сразу, как приходит. */
export const FRAME_S = 312 * 64e-6;
const SND_RATE = 15625, SND_LINES = 312, LAT = 0.12, LAT_MAX = 0.35;
const TAIL = SCREEN_BYTES + PAL_BYTES + BORDER_LINES + 2;

/* метки кадра снимка: середина съёмки 0..63 или null */
export function shot_frame(f) {
  if (is_text(f))
    return f.length >= TEXT_HDR + TEXT_BYTES + 2
      ? (f[TEXT_HDR + TEXT_BYTES] + (((f[TEXT_HDR + TEXT_BYTES + 1] - f[TEXT_HDR + TEXT_BYTES]) & 63) >> 1)) & 63
      : null;
  if (f.length < TAIL) return null;
  const a = f[TAIL - 2], b = f[TAIL - 1];
  return (a + (((b - a) & 63) >> 1)) & 63;
}

/* На весь экран. На компьютере и iPad — Fullscreen API на самом холсте. iPhone даёт полный экран только видео, поэтому
 * холст превращается в видеопоток (captureStream) и разворачивается как видео (webkitEnterFullscreen); звук идёт
 * своим путём через WebAudio и от этого не зависит. Если не вышло и это, холст растягивается на окно страницы классом
 * vfull (стиль живёт в страницах морд), выход касанием. */
export const is_full = el => document.fullscreenElement === el || !!(el && (el.classList.contains('vfull') || el._vfs));

async function video_full(cv) {
  if (!cv.captureStream || !HTMLVideoElement.prototype.webkitEnterFullscreen) return false;
  let v = cv._vid;
  if (!v) {
    v = cv._vid = document.createElement('video');
    v.muted = true; v.playsInline = true; v.setAttribute('playsinline', '');
    v.srcObject = cv.captureStream(30);
    v.style.cssText = 'position:fixed;width:2px;height:2px;opacity:0;pointer-events:none;left:0;top:0';
    document.body.appendChild(v);
    v.addEventListener('webkitendfullscreen', () => { cv._vfs = false; v.pause() });
  }
  try { await v.play(); v.webkitEnterFullscreen(); cv._vfs = true; return true } catch { return false }
}

export async function toggle_full(el) {
  if (is_full(el)) {
    el.classList.remove('vfull');
    if (document.fullscreenElement) await document.exitFullscreen();
    if (el._vfs && el._vid && el._vid.webkitExitFullscreen) el._vid.webkitExitFullscreen();
    return false;
  }
  const rq = el.requestFullscreen || el.webkitRequestFullscreen;
  if (rq) { try { await rq.call(el); return true } catch {} }
  if (el instanceof HTMLCanvasElement && await video_full(el)) return true;
  el.classList.add('vfull');
  el.addEventListener('click', () => el.classList.remove('vfull'), { once: true });
  return true;
}

export class Mirror {
  /* get(url) -> Uint8Array; on_fps(fps); on_err(e) */
  constructor(cv, get, on_fps, on_err) {
    Object.assign(this, { cv, get, on_fps, on_err, run: false, ctx: null, sound: false });
    this.dc = { rows: null, have: false };   // строки памяти для дельты
    this.dseq = 0;                           // кадр платы, после которого просим
  }
  /* кадр: дельтой, если плата её знает (is_delta), иначе снимок или текст.
     Сбой дельты — ещё раз с нуля (снимок переписали, пока ESP читал). */
  async grab() {
    const ask = async since => {
      const b = await this.get('/api/screen?text=1&v2=1&delta=' + since);
      if (is_text(b)) { if (!FONT) await load_font(this.get); this.dseq = 0; this.dc.have = false; return b }
      if (!is_delta(b) && !is_delta2(b)) return b;
      const d = is_delta2(b) ? delta2_frame(this.dc, b) : delta_frame(this.dc, b);
      if (!d) return null;
      this.dseq = d.seq;
      return d.f;
    };
    let f;
    try { f = await ask(this.dseq) } catch (e) { if (!this.dseq) throw e; f = null }
    if (f === null) { this.dseq = 0; this.dc.have = false; f = await ask(0) }
    return f;
  }
  start(sound) {
    this.run = true;
    this.sound = !!sound;
    this.screens = [];              // [{abs, f}] — ждут своего звука
    this.anchor = null;             // {abs, t}: кадр abs играется в момент t
    this.last = null;               // последний кадр звука, абсолютный
    if (this.sound) this.start_sound();
    this.screen_loop();
  }
  stop() {
    this.run = false;
    if (this.reader) { this.reader.cancel().catch(() => {}); this.reader = null }
    if (this.ctx) { this.ctx.close(); this.ctx = null }
  }
  set_sound(on) {
    if (on === this.sound) return;
    this.sound = on;
    if (on) this.start_sound();
    else if (this.ctx) { this.ctx.close(); this.ctx = null; this.anchor = null; this.last = null }
  }
  start_sound() {
    const AC = globalThis.AudioContext || globalThis.webkitAudioContext;
    if (!AC) { this.sound = false; return }
    this.ctx = new AC({ latencyHint: 'interactive' });
    /* уровень 0..200 — с постоянной составляющей: её снимает фильтр */
    this.hp = this.ctx.createBiquadFilter();
    this.hp.type = 'highpass'; this.hp.frequency.value = 20;
    this.hp.connect(this.ctx.destination);
    this.sound_loop(this.ctx);
  }
  /* номер кадра 0..63 -> абсолютный, ближайший к последнему звуку */
  abs_of(k) {
    return this.last === null ? null : this.last + ((((k - this.last) & 63) + 32) & 63) - 32;
  }
  t_of(abs) { return this.anchor.t + (abs - this.anchor.abs) * FRAME_S }

  async sound_loop(ctx) {
    let from = 255;
    while (this.run && this.ctx === ctx) {
      let b;
      try { b = await this.get('/api/audio?from=' + from) } catch (e) { this.sound = false; return }
      if (this.ctx !== ctx) return;
      const n = b[1], step = 1 + 2 * SND_LINES;
      if (n) {
        /* часы — по самому свежему кадру пачки: он играется через LAT. Рывок
           сети съел запас — часы позже; запас разросся — раньше. */
        const k1 = b[2 + (n - 1) * step];
        const a1 = this.last === null ? k1 : this.abs_of(k1);
        const now = ctx.currentTime;
        if (!this.anchor || this.t_of(a1) < now + 0.02 || this.t_of(a1) > now + LAT_MAX)
          this.anchor = { abs: a1, t: now + LAT };
      }
      let at = 2;
      for (let i = 0; i < n; i++, at += step) {
        const k = b[at];
        const abs = this.last === null ? k : this.abs_of(k);
        this.last = abs;
        from = (k + 1) & 63;
        const t = this.t_of(abs);
        if (t < ctx.currentTime + 0.005) continue;              // опоздал — не играть
        const buf = ctx.createBuffer(2, SND_LINES, SND_RATE);
        const l = buf.getChannelData(0), r = buf.getChannelData(1);
        for (let y = 0; y < SND_LINES; y++) {
          l[y] = b[at + 1 + 2 * y] / 100 - 1;
          r[y] = b[at + 2 + 2 * y] / 100 - 1;
        }
        const src = ctx.createBufferSource();
        src.buffer = buf; src.connect(this.hp); src.start(t);
      }
      await new Promise(r => setTimeout(r, n ? 5 : 10));
    }
  }

  /* показать снимок, когда его кадр дошёл до динамика */
  show_due() {
    if (!this.run) return;
    const now = this.ctx ? this.ctx.currentTime : 0;
    let due = null;
    /* +8 мс: половина кадра монитора, кадр экрана уходит на ближайший показ */
    while (this.screens.length && (!this.anchor || this.t_of(this.screens[0].abs) <= now + 0.008))
      due = this.screens.shift();
    if (due) paint(this.cv, due.f);
    if (this.screens.length) requestAnimationFrame(() => this.show_due());
  }

  /* показать кадр f: сразу или когда дойдёт его звук */
  present(f) {
    if (this.on_frame) this.on_frame(f);
    const k = shot_frame(f);
    const abs = this.sound && this.anchor && k !== null ? this.abs_of(k) : null;
    if (abs === null) paint(this.cv, f);
    else {
      this.screens.push({ abs, f });
      if (this.screens.length > 32) this.screens.shift();    // больше LAT_MAX не ждём
      if (this.screens.length === 1) requestAnimationFrame(() => this.show_due());
    }
    this.n_fps = (this.n_fps || 0) + 1;
    const now = performance.now();
    if (!this.t_fps) this.t_fps = now;
    if (now - this.t_fps >= 1000) { if (this.on_fps) this.on_fps(this.n_fps * 1000 / (now - this.t_fps)); this.n_fps = 0; this.t_fps = now }
  }

  /* ПОТОК: плата сама шлёт кадр, как только он есть (/api/screen/stream): 4 байта длины и ответ, как у
     /api/screen?delta=N&v2=1. Нет круга запрос-ответ, и частота упирается в радио, а не в задержку. Нужен
     get.stream(path) -> Response. false — потока нет (старая плата, текстовый режим): ходим запросами. */
  async stream_loop() {
    let resp;
    try { resp = await this.get.stream('/api/screen/stream?z=1') } catch (e) { return false }
    if (!resp.body) return false;
    this.reader = resp.body.getReader();
    this.dc.have = false;
    let buf = new Uint8Array(0), first = true;
    try {
      while (this.run) {
        const { value, done } = await this.reader.read();
        if (done) break;
        const nb = new Uint8Array(buf.length + value.length);
        nb.set(buf); nb.set(value, buf.length); buf = nb;
        let latest = null;
        while (buf.length >= 4) {
          const n = (buf[0] | buf[1] << 8 | buf[2] << 16 | buf[3] << 24) >>> 0;
          if (buf.length < 4 + n) break;
          const b = unz(buf.subarray(4, 4 + n));
          buf = buf.subarray(4 + n);
          const d = is_delta2(b) ? delta2_frame(this.dc, b) : is_delta(b) ? delta_frame(this.dc, b) : null;
          if (!d) throw new Error('screen stream lost its base');
          latest = d.f;                    // несколько кадров подряд — показываем последний
          first = false;
        }
        if (latest) this.present(latest);
      }
    } catch (e) {
      this.reader = null;
      if (first) return false;
      if (this.run) return this.stream_loop();   // оборвалось на ходу: переподключиться с целого кадра
      return true;
    }
    this.reader = null;
    return true;
  }

  async screen_loop() {
    if (this.get.stream && !this.no_stream) {
      const ok = await this.stream_loop();
      if (this.run && !ok) this.no_stream = true;
      else return;
    }
    while (this.run) {
      let f;
      try { f = await this.grab() } catch (e) { this.run = false; if (this.on_err) this.on_err(e); return }
      if (!this.run) return;
      this.present(f);
      await new Promise(r => setTimeout(r, 0));
    }
  }
}
