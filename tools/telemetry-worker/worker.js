/* Приёмник анонимной статистики ComboLite (формат: doc/TELEMETRY.md).
 *
 * POST /v1/ping   плата раз в сутки шлёт JSON, запись плат хранится без срока (одна на плату);
 * GET  /v1/stats  публичный агрегат; страны, где меньше MIN_GROUP плат, уходят в "other".
 *
 * Привязка KV: STATS. Зависимостей нет. */

const MIN_GROUP = 5;
// Записи без срока: Вектор включают редко, и счёт «сколько плат всего» не должен забывать тех, кого неделю не включали.
// Один id перезаписывает свой ключ, хранилище растёт только с числом плат.
const ACTIVE_DAYS = 90;        // срезы по полям считаются по платам, выходившим на связь за этот срок
const RECENT_DAYS = 30;        // отдельный счётчик «были на связи»
const MAX_BODY = 1024;

/* Ровно эти значения принимает схема; всё остальное 400. */
const ENUMS = {
  rev: ['rev2', 'rev4', 'rev5'],
  fpga: ['7000HE', '7000HC', 'none'],
  sd: ['none', '<4G', '4-16G', '16-64G', '>64G'],
  hdd: ['none', 'file', 'folder'],
  disks: ['0', '1-10', '11-50', '>50'],
  mouse: ['none', 'right', 'left'],
  net: ['wifi'],
  ui: ['nc', 'windows'],
  boot: ['builtin', 'custom'],
  cable: ['0', '1', '2', '3'],
  kd: ['0', '1', '2'],
  lang: ['ru', 'en'],
  wifi: ['excellent', 'good', 'weak', 'poor', 'none'],
};
const BOOLS = ['vfd', 'pcm', 'modem', 'vi53', 'auto', 'devoff', 'kdsave', 'dav'];
const RE_ID = /^[0-9a-f]{16}$/;
const RE_FW = /^[\x21-\x7e]{1,48}$/;      // печатный ASCII без пробелов
const RE_VIDEO = /^[A-Za-z0-9_-]{1,12}$/;

/* Возвращает очищенную запись или null. Неизвестные поля не копируются:
 * в хранилище попадает только то, что перечислено здесь. */
export function validate(b) {
  if (!b || typeof b !== 'object' || Array.isArray(b)) return null;
  if (b.v !== 1) return null;
  if (typeof b.id !== 'string' || !RE_ID.test(b.id)) return null;
  if (typeof b.fw !== 'string' || !RE_FW.test(b.fw)) return null;
  if (typeof b.video !== 'string' || !RE_VIDEO.test(b.video)) return null;
  const out = { id: b.id, fw: b.fw, video: b.video };
  for (const k of Object.keys(ENUMS)) {
    if (typeof b[k] !== 'string' || !ENUMS[k].includes(b[k])) return null;
    out[k] = b[k];
  }
  for (const k of BOOLS) {
    if (typeof b[k] !== 'boolean') return null;
    out[k] = b[k];
  }
  return out;
}

/* Страна берётся только из request.cf.country, который Cloudflare заполняет сам.
 * Заголовки с адресом клиента (CF-Connecting-IP, X-Forwarded-For и подобные)
 * здесь и во всём файле не читаются: адрес нужен был бы только для геолокации,
 * а её уже сделала платформа. Поэтому в хранилище и в журналах адреса нет
 * в принципе, а не «стёрт после использования». */
export function country(request) {
  const c = request.cf && request.cf.country;
  return typeof c === 'string' && /^[A-Z]{2}$/.test(c) && c !== 'XX' ? c : '??';
}

const json_headers = {
  'Content-Type': 'application/json; charset=utf-8',
  'Cache-Control': 'public, max-age=3600',
  'Access-Control-Allow-Origin': '*',
};

async function ping(request, env) {
  const ct = request.headers.get('content-type') || '';
  if (!/^application\/json\b/i.test(ct)) return new Response(null, { status: 400 });
  const cl = request.headers.get('content-length');
  if (cl !== null && Number(cl) > MAX_BODY) return new Response(null, { status: 400 });
  /* Content-Length можно не указать (chunked), поэтому длину проверяем и по факту. */
  const bytes = new Uint8Array(await request.arrayBuffer());
  if (bytes.length > MAX_BODY) return new Response(null, { status: 400 });
  let body;
  try { body = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes)); }
  catch { return new Response(null, { status: 400 }); }
  const rec = validate(body);
  if (!rec) return new Response(null, { status: 400 });
  const id = rec.id;
  delete rec.id;                                   // id уже в ключе, в значении он не нужен
  rec.country = country(request);
  rec.date = new Date().toISOString().slice(0, 10);
  const text = JSON.stringify(rec);
  /* Запись дублируется в metadata: list() отдаёт её сразу, и /v1/stats
   * не делает по запросу на каждый ключ. */
  await env.STATS.put('r:' + id, text, { metadata: rec });
  return new Response(null, { status: 204 });
}

/* Группы меньше MIN_GROUP схлопываются в "other", чтобы по таблице нельзя было
 * выделить конкретную плату (редкая версия прошивки, единственная в стране). */
export function fold(counts) {
  const out = {};
  let other = 0;
  for (const [k, n] of Object.entries(counts)) {
    if (n >= MIN_GROUP) out[k] = n; else other += n;
  }
  if (other > 0) out.other = (out.other || 0) + other;
  return out;
}

async function stats(env) {
  const all = [];
  let cursor;
  do {
    const page = await env.STATS.list({ prefix: 'r:', cursor });
    for (const k of page.keys) if (k.metadata) all.push(k.metadata);
    cursor = page.list_complete ? undefined : page.cursor;
  } while (cursor);

  const since = n => new Date(Date.now() - n * 86400000).toISOString().slice(0, 10);
  const recs = all.filter(r => r.date >= since(ACTIVE_DAYS));
  const recent = all.filter(r => r.date >= since(RECENT_DAYS));
  const dims = { rev: 'by_rev', fw: 'by_fw', fpga: 'by_fpga', video: 'by_video',
    sd: 'by_sd', hdd: 'by_hdd', disks: 'by_disks', mouse: 'by_mouse', wifi: 'by_wifi', ui: 'by_ui', boot: 'by_boot', cable: 'by_cable', kd: 'by_kd', lang: 'by_lang', country: 'by_country' };
  const raw = {};
  for (const name of Object.values(dims)) raw[name] = {};
  const usage = Object.fromEntries(BOOLS.map(k => [k, 0]));
  for (const r of recs) {
    for (const [f, name] of Object.entries(dims)) raw[name][r[f]] = (raw[name][r[f]] || 0) + 1;
    for (const u of BOOLS) if (r[u] === true) usage[u]++;
  }
  const res = { total: all.length, recent: recent.length, active: recs.length };
  // Прячется только страна: по ней можно узнать человека. Остальные поля (ревизия, видеорежим и т. п.) ничего не выдают.
  for (const name of Object.values(dims)) res[name] = name === 'by_country' ? fold(raw[name]) : raw[name];
  res.usage = usage;
  return new Response(JSON.stringify(res), { status: 200, headers: json_headers });
}

export default {
  async fetch(request, env) {
    const { pathname } = new URL(request.url);
    if (pathname === '/v1/ping') {
      if (request.method !== 'POST') return new Response(null, { status: 405, headers: { Allow: 'POST' } });
      return ping(request, env);
    }
    if (pathname === '/v1/stats') {
      if (request.method !== 'GET') return new Response(null, { status: 405, headers: { Allow: 'GET' } });
      return stats(env);
    }
    return new Response(null, { status: 404 });
  },
};
