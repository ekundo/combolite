/* WebDAV к SD-карте. Разбор — в dav.h. */

#include "dav.h"
#include "serve.h"
#include "hangwd.h"
#include "srvwd.h"
#include "sha256.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Кусок тела и файла — общий буфер сервера (serve.h, как rev4 32a93f2): WebDAV
 * обслуживает тот же однопоточный цикл, а было три статических буфера по 4 КБ. */
#define CHUNK     SRV_BUF
#define PATH_LEN  256

static char    root[96];
static int     on;
static uint8_t want[SHA256_SIZE];
static void  (*changed)(const char *path);
static unsigned lock_seq;

void dav_config(const char *r, int enable, const uint8_t hash[32])
{
    snprintf(root, sizeof root, "%s", r ? r : "");
    on = enable && r && *r;
    if (hash) memcpy(want, hash, sizeof want);
}

void dav_on_change(void (*cb)(const char *path)) { changed = cb; }

/* -------------------------------------------------------------- сокет */

static int wr(int s, const void *buf, size_t n)
{
    const uint8_t *p = buf;
    while (n) {
        ssize_t k = send(s, p, n, 0);
        if (k > 0) srvwd_beat();        /* сторож сервера, srvwd.h */
        if (k < 0) {
            if (errno == EINTR) continue;
            /* Недосланное бросить сразу, как в http.c (rev4 419e0c5): иначе
             * закрытое соединение досылает его минутами из кучи. Срока на
             * ответ, как там, здесь нет: образ винта по WebDAV идёт дольше
             * минуты законно. */
            struct linger lg = { 1, 0 };
            setsockopt(s, SOL_SOCKET, SO_LINGER, &lg, sizeof lg);
            return -1;
        }
        hangwd_progress();
        p += k; n -= (size_t)k;
    }
    return 0;
}

/* Срок на один вызов приёма, как RD_MAX_S в http.c: клиент по байту раз в 4 с
 * держал бы сервер часами (17.12.2026). Тело PUT читается кусками по вызову. */
static long mono_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec;
}

static int rd(int s, void *buf, size_t n)
{
    uint8_t *p = buf;
    long t0 = mono_s();
    while (n) {
        ssize_t k;
        if (mono_s() - t0 > 60) return -1;
        k = recv(s, p, n, 0);
        if (k == 0) return -1;
        if (k < 0) { if (errno == EINTR) continue; return -1; }
        hangwd_progress();
        srvwd_beat();
        p += k; n -= (size_t)k;
    }
    return 0;
}

/* len >= 0 — Content-Length, иначе ответ кусками. */
static int head(int s, int keep, int code, const char *reason, const char *type, long len,
                const char *extra)
{
    char h[512], ln[48];
    int n;
    if (len >= 0) snprintf(ln, sizeof ln, "Content-Length: %ld\r\n", len);
    else snprintf(ln, sizeof ln, "Transfer-Encoding: chunked\r\n");
    n = snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\n%s%s%s%sConnection: %s\r\n%s\r\n",
                 code, reason, type ? "Content-Type: " : "", type ? type : "", type ? "\r\n" : "",
                 ln, keep ? "keep-alive" : "close", extra ? extra : "");
    return wr(s, h, (size_t)n);
}

static int reply(int s, int keep, int code, const char *reason, const char *extra)
{
    head(s, keep, code, reason, 0, 0, extra);
    return keep ? 0 : -1;
}

static int chunk(int s, const char *p, size_t n)
{
    char h[16];
    int k = snprintf(h, sizeof h, "%zx\r\n", n);
    if (!n) return 0;
    return wr(s, h, (size_t)k) || wr(s, p, n) || wr(s, "\r\n", 2) ? -1 : 0;
}

/* Заголовок по имени, без учёта регистра. */
static const char *hval(const char *h, const char *end, const char *name, char *out, size_t max)
{
    size_t nl = strlen(name);
    const char *p;
    for (p = h; p + nl < end; p++) {
        size_t i = 0;
        const char *v;
        if (p != h && p[-1] != '\n') continue;
        if (strncasecmp(p, name, nl) || p[nl] != ':') continue;
        v = p + nl + 1;
        while (*v == ' ' || *v == '\t') v++;
        while (v[i] && v[i] != '\r' && v[i] != '\n' && i < max - 1) { out[i] = v[i]; i++; }
        out[i] = 0;
        return out;
    }
    return 0;
}

/* -------------------------------------------------------------- вход */

static int b64v(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static int authorized(const char *h, const char *end)
{
    char a[256], dec[192];
    size_t i, n = 0;
    uint32_t acc = 0;
    int bits = 0;
    uint8_t got[SHA256_SIZE], diff = 0;

    if (!hval(h, end, "Authorization", a, sizeof a) || strncasecmp(a, "Basic ", 6)) return 0;
    for (i = 6; a[i] && n < sizeof dec - 1; i++) {
        int v = b64v((unsigned char)a[i]);
        if (v < 0) continue;
        acc = (acc << 6) | (uint32_t)v; bits += 6;
        if (bits >= 8) { bits -= 8; dec[n++] = (char)((acc >> bits) & 0xFF); }
    }
    combo_sha256(dec, n, got);
    for (i = 0; i < SHA256_SIZE; i++) diff |= (uint8_t)(got[i] ^ want[i]);
    return diff == 0;
}

/* -------------------------------------------------------------- пути */

/* «/fdd/%D0%B8.fdd» -> «<корень>/fdd/и.fdd». Ни «..», ни нулей. 0 — годится.
 * Путь длиннее буфера -- отказ: обрезанный назвал бы другой файл (PUT писал бы
 * в чужое имя, DELETE и MOVE трогали бы чужое). */
static int local(const char *p, char *out, size_t max, char *rel, size_t rmax)
{
    char d[PATH_LEN];
    size_t k = 0;
    while (*p && *p != '?' && k < sizeof d - 1) {
        if (*p == '%' && p[1] && p[2]) {
            char x[3] = { p[1], p[2], 0 };
            int c = (int)strtol(x, 0, 16);
            if (!c) return -1;
            d[k++] = (char)c; p += 3;
        } else d[k++] = *p++;
    }
    if (*p && *p != '?') return -1;                  /* не поместился */
    d[k] = 0;
    if (strchr(d, '\\')) return -1;                  /* для FatFs это тоже разделитель */
    if (strstr(d, "/../") || !strcmp(d, "/..") || !strncmp(d, "../", 3) ||
        (k >= 3 && !strcmp(d + k - 3, "/.."))) return -1;     /* «/x/..» -- корень карты, в обход запрета на «/» */
    while (k > 1 && d[k - 1] == '/') d[--k] = 0;     /* хвостовая косая */
    if (!d[0]) { d[0] = '/'; d[1] = 0; }
    if (rel) snprintf(rel, rmax, "%s", d);
    return snprintf(out, max, "%s%s", root, strcmp(d, "/") ? d : "") < (int)max ? 0 : -1;
}

/* Имя в href: всё, кроме безопасных знаков, — %XX. */
static void href(char *o, size_t max, const char *path)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t n = 0;
    for (; *path && n + 4 < max; path++) {
        unsigned char c = (unsigned char)*path;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '/' || c == '-' || c == '_' || c == '.' || c == '~') o[n++] = (char)c;
        else { o[n++] = '%'; o[n++] = hex[c >> 4]; o[n++] = hex[c & 15]; }
    }
    o[n] = 0;
}

static void xml_esc(char *o, size_t max, const char *s)
{
    size_t n = 0;
    for (; *s && n + 6 < max; s++) {
        if (*s == '&') { memcpy(o + n, "&amp;", 5); n += 5; }
        else if (*s == '<') { memcpy(o + n, "&lt;", 4); n += 4; }
        else if (*s == '>') { memcpy(o + n, "&gt;", 4); n += 4; }
        else o[n++] = *s;
    }
    o[n] = 0;
}

/* Хозяин (hdd_esp.c) забывает свои открытые файлы — ДО правки и после (как
 * rev4 76a5a8b). Винт держит дискеты открытыми на запись, и дескриптор старого
 * файла, закрытый уже после обрезки или удаления, вписал бы в каталог прежние
 * длину и кластеры (на rev4 17.11.2026 так вернулся прежний размер); после —
 * машина могла открыть файл посреди правки. */
static void tell(const char *rel) { if (changed) changed(rel); }

/* -------------------------------------------------------------- PROPFIND */

static int prop(int s, const char *rel, const char *name, const struct stat *st)
{
    /* static: на стеке главной задачи (8 КБ, под ней http_request с заголовками и dav_request) эти 2,3 КБ вместе
     * с printf/strftime не помещались, и первый же PROPFIND ронял плату (16.12.2026: перезагрузка по сторожу или
     * в lwip, 100 % воспроизводится). Цикл сервера однопоточный, prop не вложен сам в себя. */
    static char b[1024], h[3 * PATH_LEN], nm[2 * PATH_LEN];
    char date[40];
    struct tm tm;
    time_t t = st->st_mtime;
    int dir = S_ISDIR(st->st_mode), n;

    gmtime_r(&t, &tm);
    strftime(date, sizeof date, "%a, %d %b %Y %H:%M:%S GMT", &tm);
    href(h, sizeof h, rel);
    xml_esc(nm, sizeof nm, name);
    {
        char len[160] = "";
        if (!dir) snprintf(len, sizeof len, "<D:getcontentlength>%ld</D:getcontentlength>"
                           "<D:getcontenttype>application/octet-stream</D:getcontenttype>", (long)st->st_size);
        n = snprintf(b, sizeof b,
            "<D:response><D:href>/dav%s%s</D:href><D:propstat><D:prop>"
            "<D:displayname>%s</D:displayname>"
            "<D:resourcetype>%s</D:resourcetype>%s"
            "<D:getlastmodified>%s</D:getlastmodified>"
            "</D:prop><D:status>HTTP/1.1 200 OK</D:status></D:propstat></D:response>",
            h, dir && strcmp(rel, "/") ? "/" : "", nm, dir ? "<D:collection/>" : "", len, date);
    }
    if (n >= (int)sizeof b) n = (int)sizeof b - 1;
    return chunk(s, b, (size_t)n);
}

static int __attribute__((noinline)) propfind(int s, int keep, const char *rel, const char *full, const char *h, const char *end)
{
    char depth[8] = "1", child_rel[PATH_LEN], child[PATH_LEN + 96];
    struct stat st;
    static const char top[] = "<?xml version=\"1.0\" encoding=\"utf-8\"?><D:multistatus xmlns:D=\"DAV:\">";

    if (stat(full, &st) != 0 && strcmp(rel, "/")) return reply(s, keep, 404, "Not Found", 0);
    if (!strcmp(rel, "/")) { memset(&st, 0, sizeof st); st.st_mode = S_IFDIR; }
    hval(h, end, "Depth", depth, sizeof depth);
    head(s, keep, 207, "Multi-Status", "application/xml; charset=utf-8", -1, 0);
    chunk(s, top, sizeof top - 1);
    {
        const char *nm = strrchr(rel, '/');
        prop(s, rel, nm && nm[1] ? nm + 1 : "/", &st);
    }
    if (S_ISDIR(st.st_mode) && depth[0] != '0') {
        DIR *d = opendir(full);
        struct dirent *e;
        while (d && (e = readdir(d))) {
            struct stat cs;
            if (e->d_name[0] == '.' && (!e->d_name[1] || (e->d_name[1] == '.' && !e->d_name[2]))) continue;
            /* слишком длинные имена — мимо, обрезанное указывало бы не туда */
            if (snprintf(child, sizeof child, "%s/%s", full, e->d_name) >= (int)sizeof child ||
                snprintf(child_rel, sizeof child_rel, "%s%s%s", rel, strcmp(rel, "/") ? "/" : "",
                         e->d_name) >= (int)sizeof child_rel) continue;
            if (stat(child, &cs) == 0) prop(s, child_rel, e->d_name, &cs);
        }
        if (d) closedir(d);
    }
    chunk(s, "</D:multistatus>", 16);
    wr(s, "0\r\n\r\n", 5);
    return keep ? 0 : -1;
}

/* -------------------------------------------------------------- тело */

/* Тело запроса -> файл f (0 — выбросить): по Content-Length или кусками. */
static int body_to(int s, FILE *f, const char *pre, size_t have, long len, int chunked)
{
    char *buf = (char *)srv_buf;
    if (!chunked) {
        size_t take = have < (size_t)len ? have : (size_t)len;
        if (f && take && fwrite(pre, 1, take, f) != take) return -1;
        len -= (long)take;
        while (len > 0) {
            size_t k = (size_t)(len < CHUNK ? len : CHUNK);
            if (rd(s, buf, k) < 0) return -1;
            if (f && fwrite(buf, 1, k, f) != k) return -1;
            len -= (long)k;
        }
        return 0;
    }
    /* кусками: «размер\r\n данные\r\n», ноль — конец. Начало уже в pre. */
    {
        size_t pos = 0;
        for (;;) {
            char line[20];
            size_t ln = 0;
            long sz;
            for (;;) {                                  /* строка размера */
                char c;
                if (pos < have) c = pre[pos++];
                else if (rd(s, &c, 1) < 0) return -1;
                if (c == '\n') break;
                if (c != '\r' && ln < sizeof line - 1) line[ln++] = c;
            }
            line[ln] = 0;
            sz = strtol(line, 0, 16);
            if (sz <= 0) {                              /* хвост: пустая строка */
                char c = 0, p2 = 0;
                while (!(p2 == '\r' && c == '\n')) {
                    p2 = c;
                    if (pos < have) c = pre[pos++]; else if (rd(s, &c, 1) < 0) return -1;
                    if (p2 == '\n' && c != '\r') break;
                }
                return 0;
            }
            while (sz > 0) {
                size_t k;
                if (pos < have) {
                    k = have - pos < (size_t)sz ? have - pos : (size_t)sz;
                    if (f && fwrite(pre + pos, 1, k, f) != k) return -1;
                    pos += k;
                } else {
                    k = (size_t)(sz < CHUNK ? sz : CHUNK);
                    if (rd(s, buf, k) < 0) return -1;
                    if (f && fwrite(buf, 1, k, f) != k) return -1;
                }
                sz -= (long)k;
            }
            {                                           /* \r\n после куска */
                char c;
                int i;
                for (i = 0; i < 2; i++) {
                    if (pos < have) c = pre[pos++]; else if (rd(s, &c, 1) < 0) return -1;
                }
            }
        }
    }
}

/* Тело запроса, который всё равно будет отвергнут (нет входа, плохой путь):
 * дочитать и выбросить, чтобы ответ не затёрло сбросом соединения. Но не
 * сколько попросят: без входа Content-Length в гигабайт держал бы однопоточный
 * сервер, пока клиент льёт данные (как DRAIN_MAX в http.c). Кусками (chunked)
 * длину не знаем -- тоже не вычитываем. 0 -- вычитано, -1 -- закрыть. */
#define DAV_DRAIN_MAX 1048576L

static int discard(int s, const char *pre, size_t have, long len, int chunked)
{
    if (chunked || len > DAV_DRAIN_MAX) return -1;
    return body_to(s, 0, pre, have, len, chunked);
}

/* -------------------------------------------------------------- прочее */

static int __attribute__((noinline)) copy_file(const char *a, const char *b)
{
    char *buf = (char *)srv_buf;
    FILE *f = fopen(a, "rb"), *g;
    size_t n;
    int rc = 0;
    if (!f) return -1;
    if (!(g = fopen(b, "wb"))) { fclose(f); return -1; }
    while ((n = fread(buf, 1, CHUNK, f)) > 0) {
        if (fwrite(buf, 1, n, g) != n) { rc = -1; break; }
        srvwd_beat();
        hangwd_progress();          /* сети нет, но копия идёт: сторож зависаний ждёт отметок раз в минуту (hangwd.h) */
    }
    fclose(f);
    if (fclose(g) != 0) rc = -1;
    return rc;
}

static int __attribute__((noinline)) rm_tree(const char *p)
{
    struct stat st;
    if (stat(p, &st) != 0) return -1;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(p);
        struct dirent *e;
        char c[PATH_LEN + 96];
        while (d && (e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            snprintf(c, sizeof c, "%s/%s", p, e->d_name);
            rm_tree(c);
            srvwd_beat();
            hangwd_progress();
        }
        if (d) closedir(d);
        return rmdir(p);
    }
    return remove(p);
}

/* Destination: http://хост/dav/путь -> локальный путь. */
static int __attribute__((noinline)) dest(const char *h, const char *end, char *out, size_t max, char *rel, size_t rmax)
{
    char d[PATH_LEN * 3];
    const char *p;
    if (!hval(h, end, "Destination", d, sizeof d)) return -1;
    if (strlen(d) >= sizeof d - 1) return -1;          /* hval обрезал: «до куда дошли» -- не адрес */
    p = strstr(d, "://");
    p = p ? strchr(p + 3, '/') : d;
    if (!p || strncmp(p, "/dav", 4) || (p[4] && p[4] != '/')) return -1;
    return local(p + 4, out, max, rel, rmax);
}

/* -O2 (16.12.2026) вклеил dest (768 Б), propfind и прочее в dav_request: кадр 2,2 КБ поверх 3,6 КБ у http_request, и запись 8 МБ
 * по WebDAV переполнила стек главной задачи (8 КБ). Поэтому тяжёлые куски — noinline. */
int dav_request(int fd, int keep, const char *m, const char *path,
                const char *h, const char *end, const char *body, size_t have, long len)
{
    char full[PATH_LEN + 96], rel[PATH_LEN], te[32] = "";
    int chunked = hval(h, end, "Transfer-Encoding", te, sizeof te) && strstr(te, "chunked");
    struct stat st;

    if (!on) { discard(fd, body, have, len, chunked); return reply(fd, 0, 404, "Not Found", 0); }
    if (!authorized(h, end)) {
        if (discard(fd, body, have, len, chunked) < 0) keep = 0;
        return reply(fd, keep, 401, "Unauthorized", "WWW-Authenticate: Basic realm=\"ComboLite SD\"\r\n");
    }
    if (local(path, full, sizeof full, rel, sizeof rel) != 0) {
        if (discard(fd, body, have, len, chunked) < 0) keep = 0;
        return reply(fd, keep, 400, "Bad Request", 0);
    }

    if (!strcmp(m, "OPTIONS"))
        return reply(fd, keep, 200, "OK",
                     "DAV: 1, 2\r\nMS-Author-Via: DAV\r\n"
                     "Allow: OPTIONS, PROPFIND, GET, HEAD, PUT, DELETE, MKCOL, MOVE, COPY, LOCK, UNLOCK\r\n");
    if (!strcmp(m, "PROPFIND")) {
        body_to(fd, 0, body, have, len, chunked);
        return propfind(fd, keep, rel, full, h, end);
    }
    if (!strcmp(m, "GET") || !strcmp(m, "HEAD")) {
        char *buf = (char *)srv_buf;
        FILE *f;
        size_t n;
        if (stat(full, &st) != 0 || S_ISDIR(st.st_mode)) return reply(fd, keep, 404, "Not Found", 0);
        if (!(f = fopen(full, "rb"))) return reply(fd, keep, 403, "Forbidden", 0);
        head(fd, keep, 200, "OK", "application/octet-stream", (long)st.st_size, 0);
        if (m[0] == 'G') while ((n = fread(buf, 1, CHUNK, f)) > 0) if (wr(fd, buf, n) < 0) { keep = 0; break; }
        fclose(f);
        return keep ? 0 : -1;
    }
    if (!strcmp(m, "PUT")) {
        int existed = stat(full, &st) == 0;
        FILE *f;
        int rc;
        tell(rel);
        f = fopen(full, "wb");
        if (!f) { body_to(fd, 0, body, have, len, chunked); return reply(fd, keep, 409, "Conflict", 0); }
        rc = body_to(fd, f, body, have, len, chunked);
        if (fclose(f) != 0) rc = -1;
        tell(rel);
        if (rc != 0) return reply(fd, 0, 500, "Internal Server Error", 0);
        return reply(fd, keep, existed ? 204 : 201, existed ? "No Content" : "Created", 0);
    }
    body_to(fd, 0, body, have, len, chunked);
    if (!strcmp(m, "DELETE")) {
        if (!strcmp(rel, "/")) return reply(fd, keep, 403, "Forbidden", 0);
        tell(rel);
        if (rm_tree(full) != 0) return reply(fd, keep, 404, "Not Found", 0);
        tell(rel);
        return reply(fd, keep, 204, "No Content", 0);
    }
    if (!strcmp(m, "MKCOL")) {
        if (mkdir(full, 0777) != 0) return reply(fd, keep, errno == EEXIST ? 405 : 409, "Conflict", 0);
        return reply(fd, keep, 201, "Created", 0);
    }
    if (!strcmp(m, "MOVE") || !strcmp(m, "COPY")) {
        char to[PATH_LEN + 96], to_rel[PATH_LEN], ow[4] = "T";
        int existed, same;
        if (dest(h, end, to, sizeof to, to_rel, sizeof to_rel) != 0) return reply(fd, keep, 400, "Bad Request", 0);
        hval(h, end, "Overwrite", ow, sizeof ow);
        existed = stat(to, &st) == 0;
        /* Цель, совпавшая с источником (FAT не различает регистр), -- не «уже
         * есть»: rm_tree(to) стёр бы сам источник, а rename или copy потом не
         * нашли бы его. На себя -- 403 (RFC 4918, 9.8.5); смена одного регистра
         * в имени идёт прямым rename без удаления. */
        same = !strcasecmp(full, to);
        if (same && (m[0] == 'C' || !strcmp(full, to))) return reply(fd, keep, 403, "Forbidden", 0);
        if (same) existed = 0;
        if (existed && ow[0] == 'F') return reply(fd, keep, 412, "Precondition Failed", 0);
        if (m[0] == 'M') tell(rel);
        tell(to_rel);
        if (existed) rm_tree(to);
        if (m[0] == 'M' ? rename(full, to) != 0 : copy_file(full, to) != 0)
            return reply(fd, keep, 409, "Conflict", 0);
        tell(rel); tell(to_rel);
        return reply(fd, keep, existed ? 204 : 201, existed ? "No Content" : "Created", 0);
    }
    if (!strcmp(m, "LOCK")) {
        char b[600], tok[48];
        int n;
        snprintf(tok, sizeof tok, "opaquelocktoken:combolite-%u", ++lock_seq);
        n = snprintf(b, sizeof b,
            "<?xml version=\"1.0\" encoding=\"utf-8\"?><D:prop xmlns:D=\"DAV:\"><D:lockdiscovery>"
            "<D:activelock><D:locktype><D:write/></D:locktype><D:lockscope><D:exclusive/></D:lockscope>"
            "<D:depth>0</D:depth><D:timeout>Second-3600</D:timeout>"
            "<D:locktoken><D:href>%s</D:href></D:locktoken></D:activelock>"
            "</D:lockdiscovery></D:prop>", tok);
        {
            char ex[96];
            snprintf(ex, sizeof ex, "Lock-Token: <%s>\r\n", tok);
            head(fd, keep, 200, "OK", "application/xml; charset=utf-8", n, ex);
        }
        wr(fd, b, (size_t)n);
        return keep ? 0 : -1;
    }
    if (!strcmp(m, "UNLOCK")) return reply(fd, keep, 204, "No Content", 0);
    return reply(fd, keep, 405, "Method Not Allowed", 0);
}
