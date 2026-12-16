/* Папка music проигрывателя — см. music.h. */
#include "music.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* Корень: на плате "/sd/music"; стенды на маке дают длинный путь во
 * временном каталоге и задают предел сами. */
#ifndef MUSIC_ROOT_MAX
#define MUSIC_ROOT_MAX 16
#endif
static char root_[MUSIC_ROOT_MAX];
static char cwd[MUSIC_PATH];            /* текущая папка от корня: "" или «A/B» */
/* папка следующего открытия: q.scope (music_play) или now_dir (music_poll);
 * 0 — текущая */
static const char *pend;
static char now_dir[MUSIC_PATH], now_name[MUSIC_NAME];
static int  now_on;
static unsigned chg;
/* Очередь «подряд»: own — последнюю команду проигрывателю дали мы (номер
 * serial), scope — папка, с которой начали, ok — в этом круге что-то
 * зазвучало (иначе «все по кругу» на одних битых файлах крутилось бы без
 * конца). */
static struct { int own, mode, ok; unsigned long serial; char scope[MUSIC_PATH]; } q;
static char sp[sizeof root_ + MUSIC_PATH + 1];   /* полный путь папки */

/* Что умеет проигрыватель — как pcm_src_known (pcm_src.c): здесь своё,
 * чтобы стенды не тянули разбор файлов. */
static int ext_is(const char *n, const char *e)
{
    size_t a = strlen(n), b = strlen(e);
    return a > b && !strcasecmp(n + a - b, e);
}
static int known(const char *n) { return ext_is(n, ".wav") || ext_is(n, ".mp3") || ext_is(n, ".mod"); }

static const char *full(const char *dir)
{
    snprintf(sp, sizeof sp, "%s%s%s", root_, *dir ? "/" : "", dir);
    return sp;
}

static int depth_of(const char *p)
{
    int d = *p ? 1 : 0;
    for (; *p; p++) d += *p == '/';
    return d;
}

/* Запись папки: 1 — подпапка, 0 — дорожка, -1 — ни то ни другое. */
static int kind(const struct dirent *e)
{
    if (e->d_name[0] == '.') return -1;         /* ., .., ._x.mp3 мака, .Trashes */
    if (e->d_type == DT_DIR) return 1;
    return known(e->d_name) ? 0 : -1;
}

/* k наименьших имён по алфавиту без учёта регистра — ровно первые k, как
 * в отсортированной папке целиком, но памяти — на k имён. */
typedef struct { char **v; int n, k; } top_t;

static int top_init(top_t *t, int k)
{
    t->n = 0; t->k = k;
    t->v = k > 0 ? malloc((size_t)k * sizeof *t->v) : 0;
    return k > 0 && !t->v ? -1 : 0;
}
static void top_free(top_t *t)
{
    int i;
    for (i = 0; i < t->n; i++) free(t->v[i]);
    free(t->v);
    t->v = 0; t->n = 0;
}
static void top_add(top_t *t, const char *nm)
{
    char *s;
    int i;
    if (!t->k || (t->n == t->k && strcasecmp(nm, t->v[t->n - 1]) >= 0)) return;
    if (!(s = strdup(nm))) return;
    if (t->n == t->k) free(t->v[--t->n]);
    for (i = t->n; i > 0 && strcasecmp(t->v[i - 1], nm) > 0; i--) t->v[i] = t->v[i - 1];
    t->v[i] = s;
    t->n++;
}

/* Папку dir — в два списка (любой может быть пустым, k = 0). -1 — нет папки. */
static int collect(const char *dir, top_t *f, top_t *t)
{
    struct dirent *e;
    DIR *d = opendir(full(dir));
    if (!d) return -1;
    while ((e = readdir(d))) {
        int k = kind(e);
        if (k == 1) top_add(f, e->d_name);
        else if (k == 0) top_add(t, e->d_name);
    }
    closedir(d);
    return 0;
}

void music_root(const char *r)
{
    snprintf(root_, sizeof root_, "%s", r);
    cwd[0] = 0; pend = 0; now_on = 0; q.own = 0;
}
const char *music_cwd(void) { return cwd; }
int  music_depth(void) { return depth_of(cwd); }

int music_list(void (*fn)(void *ctx, const char *name, int dir), void *ctx, int *nf, int *nt)
{
    top_t f, t;
    int i, rc;
    *nf = *nt = 0;
    if (top_init(&f, MUSIC_FOLDERS) || top_init(&t, MUSIC_TRACKS)) { top_free(&f); return -1; }
    rc = collect(cwd, &f, &t);
    for (i = 0; i < f.n; i++) fn(ctx, f.v[i], 1);
    for (i = 0; i < t.n; i++) fn(ctx, t.v[i], 0);
    *nf = f.n; *nt = t.n;
    top_free(&f); top_free(&t);
    return rc;
}

int music_enter(int i)
{
    top_t f, none = { 0, 0, 0 };
    int rc = -1;
    size_t l;
    if (i < 1 || i > MUSIC_FOLDERS) return -1;
    if (top_init(&f, i)) return -1;
    if (collect(cwd, &f, &none) == 0 && f.n >= i) {
        l = strlen(cwd);
        if (depth_of(cwd) >= MUSIC_DEPTH || l + (l ? 1 : 0) + strlen(f.v[i - 1]) >= MUSIC_PATH) rc = -2;
        else {
            if (l) cwd[l++] = '/';
            strcpy(cwd + l, f.v[i - 1]);
            rc = 0;
        }
    }
    top_free(&f);
    return rc;
}

int music_up(void)
{
    /* имя, из которого вышли, остаётся за нулём на месте «/»: без копии на
     * стеке задачи канала */
    char *sl = strrchr(cwd, '/');
    const char *was = sl ? sl + 1 : cwd;
    top_t f, none = { 0, 0, 0 };
    int i, at = 0, rc;
    if (!cwd[0]) return 0;
    if (sl) *sl = 0;
    if (top_init(&f, MUSIC_FOLDERS)) { if (!sl) cwd[0] = 0; return 0; }
    rc = collect(sl ? cwd : "", &f, &none);
    if (rc == 0)
        for (i = 0; i < f.n && !at; i++) if (!strcasecmp(f.v[i], was)) at = i + 1;
    top_free(&f);
    if (!sl) cwd[0] = 0;
    return at;
}

void music_home(void) { cwd[0] = 0; }

int music_track_path(int n, char *out, int max)
{
    const char *dir = pend ? pend : cwd;
    top_t t, none = { 0, 0, 0 };
    int rc = -1;
    pend = 0;
    if (n < 1 || n > MUSIC_TRACKS || top_init(&t, n)) return -1;
    if (collect(dir, &none, &t) == 0 && t.n >= n) {
        if (dir != now_dir) snprintf(now_dir, sizeof now_dir, "%s", dir);
        snprintf(now_name, sizeof now_name, "%s", t.v[n - 1]);
        now_on = 1; chg++;
        snprintf(out, (size_t)max, "%s/%s", full(dir), t.v[n - 1]);
        rc = 0;
    }
    top_free(&t);
    return rc;
}

int music_play(int n, int m)
{
    if (n < 1 || n > MUSIC_TRACKS || m < MUSIC_ONE || m > MUSIC_ALL) return -1;
    strcpy(q.scope, cwd);
    pend = q.scope;
    q.mode = m; q.ok = 0; q.own = 0;
    now_on = 0;                                 /* играющей станет та, что откроется */
    return m == MUSIC_LOOP ? 0x80 | n : n;
}

void music_issued(unsigned long serial) { q.serial = serial; q.own = 1; }
void music_mode(int m) { if (m >= MUSIC_ONE && m <= MUSIC_ALL) q.mode = m; }
int  music_get_mode(void) { return q.mode; }
int  music_seq_on(void) { return q.own && q.mode >= MUSIC_SEQ; }
void music_cancel(void) { q.own = 0; }

/* ОБХОД. Рабочие буферы — из кучи на время поиска: стеки задач малы, а
 * статикой они лежали бы всегда. */
typedef struct { char path[MUSIC_PATH], best[MUSIC_NAME], aft[MUSIC_NAME]; } walk_t;

/* Лучшая запись вида want в папке w->path строго после after (0 — первая)
 * — в w->best. 1 — нашлась, 0 — нет (или папки нет). *before — сколько
 * записей того же вида не позже after: номер найденной — *before + 1. */
static int scan(walk_t *w, int want, const char *after, int *before)
{
    struct dirent *e;
    DIR *d = opendir(full(w->path));
    int found = 0, n = 0;
    if (!d) return 0;
    while ((e = readdir(d))) {
        if (kind(e) != want) continue;
        if (after && strcasecmp(e->d_name, after) <= 0) { n++; continue; }
        if (!found || strcasecmp(e->d_name, w->best) < 0) {
            snprintf(w->best, sizeof w->best, "%s", e->d_name);
            found = 1;
        }
    }
    closedir(d);
    if (before) *before = n;
    return found;
}

/* Следующая дорожка вглубь после дорожки name папки dir (name = 0 — первая
 * дорожка поддерева dir), не выходя из scope. 1 — нашлась: папка в
 * w->path, имя в w->best, номер в папке — *n. */
static int walk_next(walk_t *w, const char *dir, const char *name, const char *scope, int *n)
{
    int before;
    size_t l, sl = strlen(scope);
    snprintf(w->path, sizeof w->path, "%s", dir);
    if (scan(w, 0, name, &before) && before < MUSIC_TRACKS) { *n = before + 1; return 1; }
    w->aft[0] = 0;                              /* подпапки — с первой */
    for (;;) {
        if (depth_of(w->path) < MUSIC_DEPTH && scan(w, 1, w->aft[0] ? w->aft : 0, 0)) {
            l = strlen(w->path);
            if (l + (l ? 1 : 0) + strlen(w->best) >= MUSIC_PATH) {   /* не войти: путь длинен */
                strcpy(w->aft, w->best);
                continue;
            }
            if (l) w->path[l++] = '/';
            strcpy(w->path + l, w->best);
            if (scan(w, 0, 0, &before)) { *n = 1; return 1; }
            w->aft[0] = 0;                      /* дорожек нет — в её подпапки */
            continue;
        }
        /* подпапки кончились — наверх, к следующей соседке */
        l = strlen(w->path);
        if (l <= sl || strcmp(w->path, scope) == 0) return 0;
        {
            char *s = strrchr(w->path, '/');
            strcpy(w->aft, s ? s + 1 : w->path);
            if (s) *s = 0; else w->path[0] = 0;
        }
    }
}

int music_poll(int playing, unsigned long serial)
{
    walk_t *w;
    int n = 0, found;
    if (!q.own) return 0;
    if (serial != q.serial) { q.own = 0; return 0; }        /* чужая команда */
    if (playing) { q.ok = 1; return 0; }
    if (q.mode < MUSIC_SEQ) { q.own = 0; return 0; }        /* одна: доиграла */
    /* дорожки n в папке не оказалось (не открылась даже по имени) — идти не
     * от чего: стоп */
    if (!now_on || !(w = malloc(sizeof *w))) { q.own = 0; return 0; }
    found = walk_next(w, now_dir, now_name, q.scope, &n);
    if (!found && q.mode == MUSIC_ALL && q.ok) {          /* круг — сначала */
        q.ok = 0;
        found = walk_next(w, q.scope, 0, q.scope, &n);
    }
    if (found) {
        /* играющей считаем её сразу: не откроется — следующий виток пойдёт
         * дальше от неё, а не по кругу на ней */
        strcpy(now_dir, w->path);
        pend = now_dir;
        strcpy(now_name, w->best);
        now_on = 1; chg++;
    } else q.own = 0;
    free(w);
    return found ? n : 0;
}

/* Длинный путь — хвостом: имя дорожки важнее папок над ней. */
int music_now_path(char *out, int max)
{
    size_t d = strlen(now_dir), n = strlen(now_name), l = d + (d ? 1 : 0) + n, skip;
    if (max <= 0) return 0;
    out[0] = 0;
    if (!now_on) return 0;
    skip = l + 1 > (size_t)max ? l + 1 - (size_t)max : 0;
    /* путь — папка, «/», имя; skip первых байт долой */
    {
        size_t i, k = 0;
        for (i = skip; i < l; i++)
            out[k++] = i < d ? now_dir[i] : (d && i == d) ? '/' : now_name[i - d - (d ? 1 : 0)];
        out[k] = 0;
        return (int)k;
    }
}
int music_now_here(void) { return now_on && !strcmp(now_dir, cwd); }
unsigned music_changes(void) { return chg; }
