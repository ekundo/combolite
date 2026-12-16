/* Винт-папка rev4: имена образов дискет и план переименований. Без платы и
 * без экрана: отсюда берут и морда NC (nc_core.mjs), и tools/test_nc.mjs.
 *
 * ЧТО ДАНО (fw/hdd_fold.c). Винт «Вектора» собирается из папки /fdd: каждый
 * *.fdd — дискета, номер — место имени по алфавиту БЕЗ УЧЁТА РЕГИСТРА
 * (strcasecmp, как Gotek/FlashFloppy), метка — файл .lbl/<имя образа>.
 * Добавленный или удалённый образ сдвигает номера всех за ним.
 *
 * СХЕМА ИМЁН (решение владельца 18.11.2026): «NNNN_Хвост.fdd» — номер
 * дискеты четырьмя шестнадцатеричными знаками, заглавными, как его пишет сам
 * «Вектор» и морда, затем «_» и хвост из метки; без метки — «NNNN.fdd».
 * Пробелов нет. При ширине 4 и ведущих нулях порядок strcasecmp совпадает с
 * числовым: 0-9 (30h-39h) идут раньше a-f (61h-66h), а регистр strcasecmp
 * снимает; знак за номером на порядок не влияет — номера разные.
 *
 * Хвост — метка, очищенная до знаков, удобных и FAT, и оболочке: латиница,
 * цифры, «.» и «-»; кириллица — латиницей (транслит), прочее — «_».
 * Кириллицу в имя не пускаем: FatFs на плате в кодовой странице 437, и имя,
 * созданное с платы в UTF-8, на маке читалось бы мусором. Сама метка в .lbl
 * остаётся как есть, в КОИ-8 и с пробелами.
 *
 * ПЕРЕСТАНОВКИ. Вставка, перенос, удаление — это переименование всех
 * дискет, чей номер сдвинулся. Порядок шагов такой, чтобы на каждом шаге
 * порядок по алфавиту уже был итоговым (кроме перенумерации чужих имён):
 *   1. переезжающая или новая дискета сначала получает имя «NNNN~_Хвост»,
 *      где NNNN — номер (старый) её будущего соседа слева: «~» (7Eh) старше
 *      «_» и «.», значит имя встаёт сразу за соседом и раньше следующего;
 *   2. остальные сдвигаются по одной в освободившийся номер: съезжающие
 *      вниз — от меньших номеров, вверх — от больших (при вставке — с
 *      конца), так что цель всегда свободна;
 *   3. имена с «~» — в окончательные.
 * Прерванная правка оставляет набор в итоговом ПОРЯДКЕ, но с именами
 * вперемешку старыми и новыми; NC хранит недоделанный план (nc_core.mjs) и
 * доделывает его, а без плана «Перенумеровать» приводит имена к схеме по
 * нынешнему порядку. */

export const FOLD_MAX = 1023;           /* hdd_fold.h, HFOLD_MAX */
export const NAME_MAX = 63;             /* hdd_fold.c: имя короче 64 */
export const TAIL_MAX = 40;

export const fold_num = n => n.toString(16).toUpperCase().padStart(4, '0');

/* strcasecmp из libc над байтами имени. Имена приходят знаками U+0000..U+00FF
 * — байтами FatFs (прошивка экранирует их \u00XX), так что код знака и есть
 * байт; tolower — только A-Z, как в локали C. */
const lower = c => c >= 0x41 && c <= 0x5A ? c + 0x20 : c;
export function fold_cmp(a, b) {
  const n = Math.min(a.length, b.length);
  for (let i = 0; i < n; i++) {
    const x = lower(a.charCodeAt(i)), y = lower(b.charCodeAt(i));
    if (x !== y) return x - y;
  }
  return a.length - b.length;
}
export const same_name = (a, b) => fold_cmp(a, b) === 0;

/* Что hdd_fold.c считает образом: не скрытый, .fdd в любом регистре, имя
 * короче 64. */
export const is_fdd = n => n.length > 4 && n.length <= NAME_MAX && n[0] !== '.' && /\.fdd$/i.test(n);

/* Список дискет папки, как его соберёт плата. */
export const fold_order = names => names.filter(is_fdd).sort(fold_cmp).slice(0, FOLD_MAX);

const SCHEME = /^([0-9A-Fa-f]{4})(?:_([^~]*))?\.fdd$/;
export function parse_name(name) {
  const m = SCHEME.exec(name);
  return m ? { num: parseInt(m[1], 16), tail: m[2] || '' } : null;
}

/* Весь набор по схеме: у k-го по порядку имя с номером k. */
export const in_scheme = names => names.every((n, i) => { const p = parse_name(n); return p && p.num === i + 1 });

const TR = {
  а: 'a', б: 'b', в: 'v', г: 'g', д: 'd', е: 'e', ё: 'e', ж: 'zh', з: 'z', и: 'i', й: 'y', к: 'k',
  л: 'l', м: 'm', н: 'n', о: 'o', п: 'p', р: 'r', с: 's', т: 't', у: 'u', ф: 'f', х: 'h', ц: 'ts',
  ч: 'ch', ш: 'sh', щ: 'sch', ъ: '', ы: 'y', ь: '', э: 'e', ю: 'yu', я: 'ya',
};

/* Хвост имени из метки (или из старого имени): латиница, цифры, «.», «-»;
 * пробелы и прочее — «_», подряд — один; по краям ни «_», ни «.». */
export function tail_of(text) {
  let s = '';
  for (const c of String(text || '')) {
    const l = c.toLowerCase();
    if (/[A-Za-z0-9.-]/.test(c)) s += c;
    else if (TR[l] !== undefined) {
      const r = TR[l];
      s += c !== l && r ? r[0].toUpperCase() + r.slice(1) : r;
    } else s += '_';
  }
  s = s.replace(/_+/g, '_').replace(/^[_.]+|[_.]+$/g, '');
  if (s.length > TAIL_MAX) s = s.slice(0, TAIL_MAX).replace(/[_.]+$/, '');
  return s;
}

export const scheme_name = (k, tail) => fold_num(k) + (tail ? '_' + tail : '') + '.fdd';

/* Хвост для старого имени не по схеме: без «.fdd» и без порядкового начала
 * («001 », «0-», «048», «zz », «0005~_»). */
export function tail_from_name(name) {
  const p = parse_name(name);
  if (p) return p.tail;
  let s = name.replace(/\.fdd$/i, '');
  s = s.replace(/^(?:[0-9A-Fa-f]{4}(?=$|[_~])|[0-9]+|z{2,}(?=[ _-]))[ _~-]*/, '');
  return tail_of(s);
}

/* Хвост дискеты при перенумерации: из метки, если она есть, иначе из имени. */
export const tail_for = (name, label) => (label || '').trim() ? tail_of(label) : tail_from_name(name);

/* Наибольшая по весу возрастающая подпоследовательность: какие дискеты
 * остаются на своих местах относительно друг друга (их имена меняются только
 * номером), а какие переезжают. Вес — чтобы переезжала та, которую двигают,
 * а не её сосед. O(n²) при n до 1023 — миллион шагов, пустяк. */
function keep_set(order, weight) {
  const n = order.length, best = new Array(n), prev = new Array(n).fill(-1);
  let top = -1;
  for (let i = 0; i < n; i++) {
    best[i] = weight[i];
    for (let j = 0; j < i; j++)
      if (order[j] < order[i] && best[j] + weight[i] > best[i]) { best[i] = best[j] + weight[i]; prev[i] = j }
    if (top < 0 || best[i] > best[top]) top = i;
  }
  const keep = new Set();
  for (let i = top; i >= 0; i = prev[i]) keep.add(i);
  return keep;
}

/* План правки набора.
 *   cur    — нынешние имена по номерам (cur[0] — дискета 1)
 *   items  — итоговый набор по порядку: { from: имя | null, tmp: временное
 *             имя нового образа (не .fdd), tail, label: текст метки нового,
 *             moved: его двигают }; не названные в items дискеты удаляются
 *   labels — имена образов, у которых есть файл .lbl
 * Итог: { steps, names } — шаги для nc_core.fold_run и имена по номерам после.
 * Шаги: {op:'mv', from, to} (пути от /fdd), {op:'rm', path}, {op:'label',
 * name, text}. */
export function plan(cur, items, labels) {
  const lbl = new Set([...(labels || [])].map(s => s.toLowerCase()));
  const has_lbl = n => lbl.has(n.toLowerCase());
  const now = new Set(cur.map(s => s.toLowerCase()));
  const steps = [];
  const mv = (from, to) => {
    if (from === to) return;
    if (now.has(to.toLowerCase()) && !same_name(from, to)) throw new Error('name collision: ' + to);
    steps.push({ op: 'mv', from, to });
    now.delete(from.toLowerCase()); now.add(to.toLowerCase());
    if (has_lbl(from)) {
      steps.push({ op: 'mv', from: '.lbl/' + from, to: '.lbl/' + to });
      lbl.delete(from.toLowerCase()); lbl.add(to.toLowerCase());
    }
  };
  const pos = new Map(cur.map((n, i) => [n.toLowerCase(), i + 1]));
  const old_num = it => it.from ? pos.get(it.from.toLowerCase()) : 0;
  for (const it of items) if (it.from && !pos.has(it.from.toLowerCase())) throw new Error('no such disk: ' + it.from);
  const final = items.map((it, i) => scheme_name(i + 1, it.tail));

  /* 0. удаление */
  const stay = new Set(items.filter(it => it.from).map(it => it.from.toLowerCase()));
  for (const n of cur) if (!stay.has(n.toLowerCase())) {
    steps.push({ op: 'rm', path: n });
    now.delete(n.toLowerCase());
    if (has_lbl(n)) { steps.push({ op: 'rm', path: '.lbl/' + n }); lbl.delete(n.toLowerCase()) }
  }

  /* кто остаётся на месте */
  const idx = [], w = [], at = [];
  items.forEach((it, i) => { if (it.from) { idx.push(old_num(it)); w.push(it.moved ? 1 : 3); at.push(i) } });
  const ks = keep_set(idx, w);
  const kept = new Set([...ks].map(j => at[j]));

  /* 1. переезжающие и новые — за левого соседа, с «~» */
  const tilde = new Map();
  let left = 0, run = 0;
  items.forEach((it, i) => {
    if (kept.has(i)) { left = old_num(it); run = 0; return }
    run++;
    const t = fold_num(left) + '~'.repeat(run) + (it.tail ? '_' + it.tail : '') + '.fdd';
    tilde.set(i, t);
    if (it.from) mv(it.from, t);
    else {
      if (now.has(t.toLowerCase())) throw new Error('name collision: ' + t);
      steps.push({ op: 'mv', from: it.tmp, to: t });
      now.add(t.toLowerCase());
      if (it.label) { steps.push({ op: 'label', name: t, text: it.label }); lbl.add(t.toLowerCase()) }
    }
  });

  /* 2. оставшиеся — в свои номера: вниз от меньших, вверх от больших; те,
   * чей номер не меняется (новый хвост), — первыми. Цель занята ещё не
   * сдвинутым — отложить; кольцо (бывает только у чужих имён) — через
   * временное имя. */
  const all = [...kept].map(i => ({ i, from: items[i].from, to: final[i], d: i + 1 - old_num(items[i]) }))
    .filter(x => x.from !== x.to);
  const todo = [...all.filter(x => !x.d),
                ...all.filter(x => x.d < 0).sort((a, b) => a.i - b.i),
                ...all.filter(x => x.d > 0).sort((a, b) => b.i - a.i)];
  while (todo.length) {
    const j = todo.findIndex(x => !now.has(x.to.toLowerCase()) || same_name(x.from, x.to));
    if (j >= 0) { const x = todo.splice(j, 1)[0]; mv(x.from, x.to); continue }
    const x = todo[0];
    let k = 0, tmp;
    do tmp = fold_num(x.i + 1) + '~tmp' + (k++ || '') + '.fdd'; while (now.has(tmp.toLowerCase()));
    mv(x.from, tmp);
    x.from = tmp;
  }

  /* 3. имена с «~» — окончательные */
  for (const [i, t] of tilde) mv(t, final[i]);
  /* новая метка у прежней дискеты — в файл метки под окончательным именем */
  items.forEach((it, i) => {
    if (it.from && it.label !== undefined) steps.push({ op: 'label', name: final[i], text: it.label });
  });
  return { steps, names: final };
}

/* Перенумерация: тот же порядок, имена по схеме. */
export function renumber_items(cur, labels_by_name) {
  return cur.map(n => ({ from: n, tail: tail_for(n, labels_by_name ? labels_by_name(n) : '') }));
}

/* Нынешний набор как пункты плана: хвосты прежние. */
export const keep_items = cur => cur.map(n => ({ from: n, tail: tail_from_name(n) }));

/* Порядок имён, который увидит плата после шагов, — для проверки плана. */
export function apply_steps(names, steps) {
  const set = new Map(names.filter(is_fdd).map(n => [n.toLowerCase(), n]));
  for (const s of steps) {
    if (s.op === 'mv') {
      if (s.from.startsWith('.lbl/')) continue;
      set.delete(s.from.toLowerCase());
      set.set(s.to.toLowerCase(), s.to);
    } else if (s.op === 'rm' && !s.path.startsWith('.lbl/')) set.delete(s.path.toLowerCase());
  }
  return fold_order([...set.values()]);
}
