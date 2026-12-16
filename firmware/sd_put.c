/* Запись файла на карту частями с открытым между кусками файлом — см. sd_put.h. */
#include "sd_put.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

sdput_stats_t sdput_stats;

static struct {
    int      fd;            /* -1 — ничего не открыто */
    long     size;          /* сколько записано: следующий кусок ждём с этого off */
    uint32_t last;          /* когда пришёл последний кусок */
    char     path[208];         /* путь с точкой монтирования: http.c, SD_PATH */
} cur = { -1, 0, 0, "" };

/* Через write, а не fwrite: stdio без буфера пишет по BUFSIZ (1 КБ в newlib),
 * и 16 КБ ушли бы в FatFs шестнадцатью вызовами по два сектора. С буфером —
 * лишний килобайт кучи на всё время заливки. */
static int wr(int fd, const uint8_t *p, size_t n)
{
    while (n) {
        ssize_t k = write(fd, p, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return -1;
        p += k; n -= (size_t)k;
    }
    return 0;
}

static int drop(void)
{
    int rc = 0;
    if (cur.fd >= 0) {
        rc = close(cur.fd);
        if (rc) sdput_stats.close_errors++;
    }
    cur.fd = -1;
    cur.path[0] = 0;
    return rc;
}

int sdput_close(void) { return drop(); }

void sdput_tick(uint32_t now)
{
    /* вычитанием: часы заворачиваются */
    if (cur.fd >= 0 && (uint32_t)(now - cur.last) >= SDPUT_IDLE_S) drop();
}

const char *sdput_open_path(void) { return cur.fd >= 0 ? cur.path : 0; }

static int open_fresh(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {                                   /* нет папки — завести (одну) и ещё раз */
        char dir[sizeof cur.path];
        char *sl;
        if (strlen(path) >= sizeof dir) return -1;
        strcpy(dir, path);
        if ((sl = strrchr(dir, '/')) && sl > dir) {
            *sl = 0;
            mkdir(dir, 0777);
            fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        }
    }
    return fd;
}

long sdput_part(const sdput_req_t *r, uint32_t now, int *fresh)
{
    struct stat st;
    long end;
    int fd, bad;

    *fresh = 0;
    /* off=0 — всегда заливка заново (проверка overwrite); другой файл или
     * кусок не с того места — закрыть и дальше по-старому, через stat */
    if (cur.fd >= 0 && (r->off == 0 || r->off != cur.size || strcmp(cur.path, r->path)))
        drop();
    if (cur.fd >= 0) {
        fd = cur.fd;
    } else {
        if (r->off == 0) {
            if (stat(r->path, &st) == 0) {
                if (!r->overwrite) return SDPUT_EXISTS;
            } else *fresh = 1;
            fd = open_fresh(r->path);
        } else {
            if (stat(r->path, &st) != 0 || (long)st.st_size != r->off) return SDPUT_ORDER;
            fd = open(r->path, O_RDWR);
            if (fd >= 0 && lseek(fd, (off_t)r->off, SEEK_SET) != (off_t)r->off) { close(fd); fd = -1; }
        }
        if (fd < 0) return SDPUT_OPEN;
        sdput_stats.opens++;
    }

    /* Тело заливки на rev5 лежит в PSRAM (big_alloc, http.c). Драйвер SDMMC
     * ESP32-S3 не берёт из неё DMA и режет запись на одиночные CMD24 с
     * копированием сектора (esp-idf sdmmc_cmd.c, sdmmc_write_sectors): замер
     * 16.12.2026 на rev5 — 7 КБ/с, кусок 16 КБ 2,2 с. Через внутренний буфер
     * (tmp, srv_buf) FatFs отдаёт карте CMD25 по 4 КБ. */
    if (r->len > 0 && r->tmp && r->tmp_len) {
        long done = 0;
        bad = 0;
        while (!bad && done < r->len) {
            size_t k = (size_t)(r->len - done) > r->tmp_len ? r->tmp_len : (size_t)(r->len - done);
            memcpy(r->tmp, r->body + done, k);
            bad = wr(fd, r->tmp, k) != 0;
            done += (long)k;
        }
    } else {
        bad = r->len > 0 && wr(fd, r->body, (size_t)r->len) != 0;
    }
    end = r->off + (r->len > 0 ? r->len : 0);
    /* pad=N: дописать E5h до N байт — новая пустая дискета (морда NC) шлёт
     * системные дорожки и каталог, а не 820 КБ по сети */
    if (!bad && r->pad > end && r->tmp && r->tmp_len) {
        memset(r->tmp, 0xE5, r->tmp_len);
        while (!bad && end < r->pad) {
            size_t k = (size_t)(r->pad - end) > r->tmp_len ? r->tmp_len : (size_t)(r->pad - end);
            bad = wr(fd, r->tmp, k) != 0;
            end += (long)k;
        }
    }

    if (bad || r->last || r->pad > 0 || strlen(r->path) >= sizeof cur.path) {
        /* последний кусок: закрыть здесь, ошибку закрытия — в ответ */
        if (fd == cur.fd) { cur.fd = -1; cur.path[0] = 0; }
        if (close(fd) != 0) { sdput_stats.close_errors++; bad = 1; }
        return bad ? SDPUT_WRITE : end;
    }
    cur.fd = fd;
    cur.size = end;
    cur.last = now;
    strcpy(cur.path, r->path);
    return end;
}
