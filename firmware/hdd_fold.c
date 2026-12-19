/* Винт из папки .fdd. Разбор — в hdd_fold.h. */

#include "hdd_fold.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define SEC 512
#define NAME_MAX_LEN 64

static char dir_path[200];
static char sys_name[NAME_MAX_LEN];
static char *names[HFOLD_MAX + 1];                 /* [n] — имя дискеты n в куче, 0 — дыра */
/* Метки нет (файла .lbl/<имя>): ОС «Вектора», обходя дискеты, читает метку
 * каждой, а меток у немногих — без этой памяти на каждую неудачный fopen
 * (через мост rev4-fb — десятки миллисекунд, 07.11.2026). */
static uint8_t no_lbl[(HFOLD_MAX + 8) / 8];
static int  last_n;                                /* наибольший номер */
static int (*wr_guard)(int n);
static uint8_t tmpl[2 * SEC];
static int  have_tmpl;

/* Открытые файлы дискет — несколько последних тронутых. Был один: ОС на
 * «Векторе» ходит между дискетами (системная область — из дискеты 1), и на
 * каждом переходе fopen перебирал каталог через мост ПЛИС — до 300 мс на
 * сектор (rev4-fb, 07.11.2026). Больше трёх не держим: файлов у тома шесть. */
#define NF 3
static struct { FILE *f; int n, rw; uint32_t used; } of[NF] = { { 0, -1, 0, 0 }, { 0, -1, 0, 0 }, { 0, -1, 0, 0 } };
static uint32_t of_tick;

static void close_one(int i)
{
    if (of[i].f) fclose(of[i].f);
    of[i].f = 0;
    of[i].n = -1;
}

static void close_cur(void)
{
    int i;
    for (i = 0; i < NF; i++) close_one(i);
}

static int is_fdd(const char *n)
{
    size_t l = strlen(n);
    return l > 4 && l < NAME_MAX_LEN && n[0] != '.' && strcasecmp(n + l - 4, ".fdd") == 0;
}

static int cmp_names(const void *a, const void *b)
{
    return strcasecmp(*(char *const *)a, *(char *const *)b);
}

static char *dup_name(const char *n)
{
    size_t l = strlen(n) + 1;
    char *p = malloc(l);
    if (p) memcpy(p, n, l);
    return p;
}

/* Как у Gotek (FlashFloppy): все образы папки по алфавиту, без учёта регистра;
 * первый — дискета 1. */
int hfold_rescan(void)
{
    DIR *d = opendir(dir_path);
    struct dirent *e;
    int n, count = 0;

    close_cur();
    for (n = 0; n <= HFOLD_MAX; n++) { free(names[n]); names[n] = 0; }
    memset(no_lbl, 0, sizeof no_lbl);
    last_n = 0;
    if (!d) return -1;
    while ((e = readdir(d)) && count < HFOLD_MAX)
        if (is_fdd(e->d_name) && (names[count + 1] = dup_name(e->d_name))) count++;
    closedir(d);
    qsort(names + 1, (size_t)count, sizeof *names, cmp_names);
    last_n = count;

    {   /* шаблон заголовка */
        char p[sizeof dir_path + 20];
        FILE *f;
        snprintf(p, sizeof p, "%s/hdd-header.bin", dir_path);
        memset(tmpl, 0, sizeof tmpl);
        have_tmpl = 0;
        if ((f = fopen(p, "rb"))) { have_tmpl = fread(tmpl, 1, sizeof tmpl, f) >= SEC; fclose(f); }
    }
    return count;
}

int hfold_open(const char *dir, const char *sys)
{
    snprintf(dir_path, sizeof dir_path, "%s", dir);
    snprintf(sys_name, sizeof sys_name, "%s", sys ? sys : "");
    return hfold_rescan() > 0 ? 0 : -1;
}

void hfold_close(void)
{
    int n;
    close_cur();
    for (n = 0; n <= HFOLD_MAX; n++) { free(names[n]); names[n] = 0; }
    memset(no_lbl, 0, sizeof no_lbl);
    last_n = 0;
}

uint32_t hfold_sectors(void) { return HFOLD_FIRST + HFOLD_DISK_SEC * (uint32_t)last_n; }
int hfold_disks(void) { return last_n; }
const char *hfold_name(int n) { return (n >= 1 && n <= HFOLD_MAX) ? names[n] : 0; }

static FILE *open_disk(int n, int rw)
{
    char p[sizeof dir_path + NAME_MAX_LEN + 2];
    int i, v = 0;
    for (i = 0; i < NF; i++)
        if (of[i].f && of[i].n == n) {
            if (rw && !of[i].rw) { close_one(i); v = i; break; }   /* открыть заново на запись */
            of[i].used = ++of_tick;
            return of[i].f;
        }
    if (i == NF)                                    /* свободный или давно не тронутый */
        for (i = 0; i < NF; i++) {
            if (!of[i].f) { v = i; break; }
            if (of[i].used < of[v].used) v = i;
        }
    close_one(v);
    if (!hfold_name(n)) return 0;
    snprintf(p, sizeof p, "%s/%s", dir_path, names[n]);
    of[v].f = fopen(p, rw ? "r+b" : "rb");
    if (of[v].f) { of[v].n = n; of[v].rw = rw; of[v].used = ++of_tick; }
    return of[v].f;
}

static FILE *open_side(const char *sub, const char *name, const char *mode)
{
    char p[sizeof dir_path + NAME_MAX_LEN + 8];
    /* «.» в пути FatFs на ESP не понимает (FF_FS_RPATH = 0): файл не
     * открывался, и системная область уходила одними E5h (rev4-fb, 07.11.2026) */
    if (sub[0] == '.' && sub[1] == 0) snprintf(p, sizeof p, "%s/%s", dir_path, name);
    else snprintf(p, sizeof p, "%s/%s/%s", dir_path, sub, name);
    return fopen(p, mode);
}

/* Сектор s файла f (с E5h за концом). */
static int file_read(FILE *f, long s, uint8_t *buf)
{
    size_t got = 0;
    if (f && fseek(f, s * SEC, SEEK_SET) == 0) got = fread(buf, 1, SEC, f);
    if (got < SEC) memset(buf + got, 0xE5, SEC - got);
    return 0;
}

/* Записать сектор s; за концом — дополнить E5h до него. */
static int file_write(FILE *f, long s, const uint8_t *buf)
{
    long size;
    if (!f || fseek(f, 0, SEEK_END) != 0) return -1;
    size = ftell(f);
    if (size < s * SEC) {
        static uint8_t e5[SEC];
        memset(e5, 0xE5, sizeof e5);
        while (size < s * SEC) {
            long k = s * SEC - size > SEC ? SEC : s * SEC - size;
            if (fwrite(e5, 1, (size_t)k, f) != (size_t)k) return -1;
            size += k;
        }
    }
    if (fseek(f, s * SEC, SEEK_SET) != 0) return -1;
    return fwrite(buf, 1, SEC, f) == SEC ? 0 : -1;
}

static void header(uint8_t *buf)
{
    uint32_t total = hfold_sectors();
    uint32_t cyl = (total + HFOLD_SPT * HFOLD_HEADS - 1) / (HFOLD_SPT * HFOLD_HEADS);
    memcpy(buf, tmpl, SEC);
    buf[0x80] = HFOLD_SPT;
    buf[0x81] = HFOLD_HEADS;
    buf[0x82] = (uint8_t)((cyl - 1) & 0xFF);
    buf[0x83] = (uint8_t)((cyl - 1) >> 8);
    buf[0x84] = (uint8_t)(last_n & 0xFF);
    buf[0x85] = (uint8_t)(last_n >> 8);
}

int hfold_read(uint32_t lba, uint8_t *buf)
{
    uint32_t n, k;

    if (lba >= hfold_sectors()) return -1;
    if (lba == 0) { header(buf); return 0; }
    if (lba == 1) { memcpy(buf, tmpl + SEC, SEC); return 0; }
    if (lba < HFOLD_FIRST) {
        /* Системная область обычно из дискеты 1 — через её открытый файл:
         * fopen на каждый сектор на ESP стоит миллисекунды. */
        FILE *f;
        int n, sn = 0;
        for (n = 1; n <= last_n && !sn; n++) if (names[n] && !strcmp(names[n], sys_name)) sn = n;
        if (sn) return file_read(open_disk(sn, 0), (long)(lba - 2), buf);
        f = sys_name[0] ? open_side(".", sys_name, "rb") : 0;
        file_read(f, (long)(lba - 2), buf);
        if (f) fclose(f);
        return 0;
    }
    n = (lba - HFOLD_FIRST) / HFOLD_DISK_SEC + 1;
    k = (lba - HFOLD_FIRST) % HFOLD_DISK_SEC;
    if (k < 1568) return file_read(open_disk((int)n, 0), (long)(HFOLD_SYS_SEC + k), buf);
    if (k == 1568 && hfold_name((int)n)) {
        FILE *f = (no_lbl[n >> 3] >> (n & 7)) & 1 ? 0 : open_side(".lbl", names[n], "rb");
        if (!f) no_lbl[n >> 3] |= (uint8_t)(1u << (n & 7));
        file_read(f, 0, buf);
        if (f) fclose(f);
        return 0;
    }
    memset(buf, 0xE5, SEC);
    return 0;
}

int hfold_write(uint32_t lba, const uint8_t *buf)
{
    uint32_t n, k;

    if (lba >= hfold_sectors()) return -1;
    if (lba < 2) return 0;                          /* заголовок — наш, запись пропадает */
    if (lba < HFOLD_FIRST) {
        FILE *f;
        int rc;
        int n2, sn = 0;
        if (!sys_name[0]) return 0;
        for (n2 = 1; n2 <= last_n && !sn; n2++) if (names[n2] && !strcmp(names[n2], sys_name)) sn = n2;
        if (sn) {
            if (wr_guard && wr_guard(sn)) return -1;
            return file_write(open_disk(sn, 1), (long)(lba - 2), buf);
        }
        if (!(f = open_side(".", sys_name, "r+b"))) return -1;
        rc = file_write(f, (long)(lba - 2), buf);
        fclose(f);
        return rc;
    }
    n = (lba - HFOLD_FIRST) / HFOLD_DISK_SEC + 1;
    k = (lba - HFOLD_FIRST) % HFOLD_DISK_SEC;
    if (k < 1568) {
        if (wr_guard && wr_guard((int)n)) return -1;
        return file_write(open_disk((int)n, 1), (long)(HFOLD_SYS_SEC + k), buf);
    }
    if (k == 1568 && hfold_name((int)n)) {
        char p[sizeof dir_path + 8];
        FILE *f;
        int rc;
        snprintf(p, sizeof p, "%s/.lbl", dir_path);
#ifdef _WIN32
        mkdir(p);
#else
        mkdir(p, 0777);
#endif
        if (!(f = open_side(".lbl", names[n], "wb"))) return -1;
        no_lbl[n >> 3] &= (uint8_t)~(1u << (n & 7));
        rc = fwrite(buf, 1, SEC, f) == SEC ? 0 : -1;
        fclose(f);
        return rc;
    }
    return 0;
}

/* Метку могли положить или убрать снаружи (sd put в .lbl): память «метки
 * нет» тоже забыть, иначе новая метка не видна до пересборки списка. */
void hfold_forget(void) { close_cur(); memset(no_lbl, 0, sizeof no_lbl); }
void hfold_set_write_guard(int (*cb)(int n)) { wr_guard = cb; }

/* Системная область — из другого образа: после пересборки первой по
 * алфавиту может стать другая дискета. */
void hfold_set_sys(const char *sys)
{
    snprintf(sys_name, sizeof sys_name, "%s", sys ? sys : "");
}

int hfold_flush(void)
{
    int i, rc = 0;
    for (i = 0; i < NF; i++) if (of[i].f && of[i].rw && fflush(of[i].f) != 0) rc = -1;
    return rc;
}
