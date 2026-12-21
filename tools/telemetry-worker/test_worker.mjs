/* Проверки приёмника статистики без Cloudflare: KV подменён картой в памяти.
 * Запуск: node tools/telemetry-worker/test_worker.mjs */
import assert from 'node:assert';
import { readFileSync } from 'node:fs';
import worker from './worker.js';

let fails = 0;
async function check(what, fn) {
  try { await fn(); console.log('  ок      ' + what); }
  catch (e) { fails++; console.log('ПРОВАЛ  ' + what + '  ' + (e.message || e).toString().split('\n')[0]); }
}

/* Страница списка 3 ключа: пагинация по cursor проверяется на малых данных. */
function make_kv() {
  const m = new Map();
  return {
    m,
    async put(k, v, o = {}) { m.set(k, { v, ttl: o.expirationTtl, meta: o.metadata }); },
    async get(k) { return m.has(k) ? m.get(k).v : null; },
    async list({ prefix = '', cursor } = {}) {
      const keys = [...m.keys()].filter(k => k.startsWith(prefix)).sort();
      const from = cursor ? Number(cursor) : 0;
      const page = keys.slice(from, from + 3);
      const done = from + 3 >= keys.length;
      return { keys: page.map(name => ({ name, metadata: m.get(name).meta })), list_complete: done, cursor: done ? undefined : String(from + 3) };
    },
  };
}

const good = (o = {}) => ({ v: 1, id: '9f3c1a7e5b2d4c60', rev: 'rev5', fw: 'fab-Y8-440-g1234567', fpga: '7000HE',
  video: 'VGA60', sd: '16-64G', hdd: 'folder', disks: '11-50', vfd: true, mouse: 'right', pcm: true, modem: false,
  net: 'wifi', wifi: 'good', ui: 'nc', boot: 'custom', cable: '1', vi53: true, auto: false, devoff: false, kd: '2', kdsave: true, dav: false, lang: 'ru', ...o });
const hex = n => n.toString(16).padStart(16, '0');
const post = (env, body, cf, headers = {}) => worker.fetch(Object.assign(new Request('https://t.example/v1/ping', {
  method: 'POST', headers: { 'Content-Type': 'application/json', ...headers },
  body: typeof body === 'string' ? body : JSON.stringify(body) }), cf === undefined ? {} : { cf }), env);
const stats = async env => (await worker.fetch(new Request('https://t.example/v1/stats'), env)).json();

await check('годный ping даёт 204 и попадает в stats', async () => {
  const env = { STATS: make_kv() };
  assert.equal((await post(env, good(), { country: 'DE' })).status, 204);
  const s = await stats(env);
  assert.equal(s.total, 1);
  assert.deepEqual(s.by_rev, { rev5: 1 });  // поля кроме страны показываются как есть
  assert.deepEqual(s.by_country, { other: 1 });
});

await check('плохие поля отклонены (400)', async () => {
  const env = { STATS: make_kv() };
  const bad = [good({ v: 2 }), good({ id: 'XYZ' }), good({ id: '9F3C1A7E5B2D4C60' }), good({ rev: 'rev9' }),
    good({ fw: 'with space' }), good({ fw: 'x'.repeat(49) }), good({ fpga: 'X' }), good({ video: 'a'.repeat(13) }),
    good({ video: 'a b' }), good({ sd: '5G' }), good({ hdd: 'x' }), good({ disks: '3' }), good({ vfd: 'yes' }),
    good({ mouse: 'mid' }), good({ net: 'eth' }), (({ pcm, ...r }) => r)(good()), [], 'не json', '{"v":1'];
  for (const b of bad) assert.equal((await post(env, b)).status, 400, JSON.stringify(b));
  assert.equal(env.STATS.m.size, 0);
});

await check('размер больше 1024 байт отклонён, и без Content-Length тоже', async () => {
  const env = { STATS: make_kv() };
  assert.equal((await post(env, JSON.stringify(good({ pad: 'a'.repeat(1100) })))).status, 400);
  const big = new Request('https://t.example/v1/ping', { method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: new ReadableStream({ start(c) { c.enqueue(new TextEncoder().encode(JSON.stringify(good({ pad: 'a'.repeat(1100) })))); c.close(); } }), duplex: 'half' });
  assert.equal((await worker.fetch(big, env)).status, 400);
  assert.equal((await post(env, JSON.stringify(good()), undefined, { 'Content-Type': 'text/plain' })).status, 400);
});

await check('методы и пути: 405 и 404', async () => {
  const env = { STATS: make_kv() };
  assert.equal((await worker.fetch(new Request('https://t.example/v1/ping'), env)).status, 405);
  assert.equal((await worker.fetch(new Request('https://t.example/v1/stats', { method: 'POST', body: '{}' }), env)).status, 405);
  assert.equal((await worker.fetch(new Request('https://t.example/'), env)).status, 404);
  assert.equal((await worker.fetch(new Request('https://t.example/v1/x'), env)).status, 404);
});

await check('неизвестные поля не попадают в хранилище', async () => {
  const env = { STATS: make_kv() };
  assert.equal((await post(env, good({ ssid: 'home', ip: '1.2.3.4' }), { country: 'DE' })).status, 204);
  const e = env.STATS.m.get('r:9f3c1a7e5b2d4c60');
  const rec = JSON.parse(e.v);
  assert.ok(!('ssid' in rec) && !('ip' in rec) && !('id' in rec));
  assert.ok(!('ssid' in e.meta) && !('ip' in e.meta));
  assert.deepEqual(Object.keys(rec).sort(), ['auto', 'boot', 'cable', 'country', 'date', 'dav', 'devoff', 'disks', 'fpga', 'fw', 'hdd', 'kd', 'kdsave', 'lang', 'modem', 'mouse', 'net', 'pcm', 'rev', 'sd', 'ui', 'vfd', 'vi53', 'video', 'wifi']);
  assert.match(rec.date, /^\d{4}-\d\d-\d\d$/);
  assert.equal(e.ttl, undefined);   // запись без срока: плату могут не включать месяцами
});

await check('тот же id дважды считается один раз', async () => {
  const env = { STATS: make_kv() };
  await post(env, good()); await post(env, good({ fw: 'other' }));
  assert.equal(env.STATS.m.size, 1);
  assert.equal((await stats(env)).total, 1);
});

await check('страна из cf.country, без него "??"', async () => {
  const env = { STATS: make_kv() };
  await post(env, good({ id: hex(1) }), { country: 'FR' });
  await post(env, good({ id: hex(2) }));
  await post(env, good({ id: hex(3) }), { country: 'T1' });
  assert.equal(JSON.parse(env.STATS.m.get('r:' + hex(1)).v).country, 'FR');
  assert.equal(JSON.parse(env.STATS.m.get('r:' + hex(2)).v).country, '??');
  assert.equal(JSON.parse(env.STATS.m.get('r:' + hex(3)).v).country, '??');
});

await check('страны меньше 5 уходят в other, остальные поля как есть, пагинация работает', async () => {
  const env = { STATS: make_kv() };
  let n = 0;
  const add = (cnt, over, cc) => { for (let i = 0; i < cnt; i++) n++, env.STATS.m.set('r:' + hex(n), { v: '', meta: { ...(({ v, id, ...r }) => r)(good()), ...over, country: cc, date: '2026-12-21' } }); };
  add(6, {}, 'DE');                       // 6 плат rev5 в Германии
  add(3, { rev: 'rev4', fw: 'rare' }, 'FR');
  add(2, { rev: 'rev2', fw: 'rare2' }, 'JP');
  const s = await stats(env);
  assert.equal(s.total, 11);
  assert.deepEqual(s.by_rev, { rev5: 6, rev4: 3, rev2: 2 });
  assert.deepEqual(s.by_country, { DE: 6, other: 5 });
  assert.deepEqual(s.by_fw['fab-Y8-440-g1234567'], 6);
  assert.equal(s.by_fw.rare, 3);
  assert.deepEqual(s.usage, { vfd: 11, pcm: 11, modem: 0, vi53: 11, auto: 0, devoff: 0, kdsave: 11, dav: 0 });
  const one = { STATS: make_kv() };
  await post(one, good(), { country: 'DE' });
  assert.deepEqual((await stats(one)).by_country, { other: 1 });   // остаток меньше 5 остаётся как other
});

await check('заголовки ответа stats и отсутствие id в нём', async () => {
  const env = { STATS: make_kv() };
  await post(env, good());
  const r = await worker.fetch(new Request('https://t.example/v1/stats'), env);
  assert.equal(r.headers.get('Cache-Control'), 'public, max-age=3600');
  assert.equal(r.headers.get('Access-Control-Allow-Origin'), '*');
  assert.ok(!(await r.text()).includes('9f3c1a7e5b2d4c60'));
});

await check('в worker.js нет чтения заголовков с IP и console.log', async () => {
  const src = readFileSync(new URL('./worker.js', import.meta.url), 'utf8');
  const code = src.replace(/\/\*[\s\S]*?\*\//g, '').replace(/^\s*\/\/.*$/gm, '').replace(/\s\/\/.*$/gm, '');
  for (const h of ['cf-connecting-ip', 'x-forwarded-for', 'x-real-ip', 'true-client-ip', 'forwarded'])
    assert.ok(!code.toLowerCase().includes(h), 'найдено ' + h);
  const gets = [...code.matchAll(/headers\.get\(\s*['"]([^'"]+)['"]/gi)].map(m => m[1].toLowerCase());
  for (const g of gets) assert.ok(['content-type', 'content-length'].includes(g), 'читается заголовок ' + g);
  assert.ok(!/headers\.(entries|forEach|keys|values)|\[\s*\.\.\.\s*request\.headers/.test(code), 'перебор заголовков');
  assert.ok(!/console\./.test(code), 'console в коде');
});

if (fails) { console.log('\nПРОВАЛОВ: ' + fails); process.exit(1); }
console.log('\nВСЕ ПРОВЕРКИ ПРОЙДЕНЫ');
