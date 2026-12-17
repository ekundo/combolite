#include "serve.h"
#include "srvwd.h"
#include "ata.h"
#include "board.h"
#include "fpga.h"
#include "hangwd.h"

#include <errno.h>
/* sys/poll.h, а не poll.h: в ESP-IDF есть только первый (newlib кладёт его в
   platform_include/sys). На маке работают оба, так что общий файл берёт тот,
   что понимают обе стороны. */
#include <sys/poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/time.h>

/* Сколько соединений держим разом. Восьми хватает: браузер открывает до шести,
 * плюс клиент NBD. Больше на ESP32 незачем — упираемся всё равно в одну шину. */
#define MAX_CONNS   8
#define HTTP_IDLE_S 10          /* столько держим открытым простаивающий HTTP */
#define NBD_CONNS    2

volatile sig_atomic_t srv_stopped;
uint8_t srv_buf[SRV_BUF] __attribute__((aligned(8)));     /* и под структуры */

struct conn {
    int    fd;
    int    is_nbd;
    int    stream;              /* поток кадров экрана (http.c): плата шлёт сама, запросов от клиента нет */
    time_t last;                /* когда в нём последний раз что-то было */
};

/* Часы монотонные: настенные на ESP32 до синхронизации могут скакнуть, и
 * простаивающие соединения закрылись бы разом или не закрылись вовсе. */
static time_t now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec;
}

/* Закрыть, не дожидаясь клиента (17.11.2026). Обычный close оставляет
 * неподтверждённое в lwIP: соединение досылает его, пока не кончатся повторы
 * (TCP_MAXRTX), а это минуты, и всё это время держит буфер отправки — до 5,7 КБ
 * на соединение. На плате №1 после сбоя сети свободной кучи оставалось 6 КБ ещё
 * через пять минут. С нулевым linger lwIP сбрасывает соединение, только если в
 * нём что-то осталось; всё подтверждено — закрывает как обычно (api_msg.c,
 * lwip_netconn_do_close_internal). Для брошенных: молчащих, оборванных,
 * вытесненных. */
static void close_now(int fd)
{
    struct linger lg = { 1, 0 };
    setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof lg);
    close(fd);
}

/* Самое давнее соединение браузера — или -1, если все NBD. */
static int oldest_http(const struct conn *c, int n)
{
    int k, old = -1;
    for (k = 0; k < n; k++)
        if (!c[k].is_nbd && (old < 0 || c[k].last < c[old].last)) old = k;
    return old;
}

int srv_run(http_cfg_t *hc, net_cfg_t *nc, int once)
{
    struct pollfd p[2 + MAX_CONNS];
    struct conn c[MAX_CONNS];
    int drop[MAX_CONNS];
    int lfd[2], lkind[2];       /* 0 — HTTP, 1 — NBD */
    int nl = 0, nc_used = 0, done = 0, i;

    if (hc) {
        int fd = http_listen(hc->port);
        if (fd < 0) { fprintf(stderr, "port %u is busy\n", (unsigned)hc->port); return -1; }
        lfd[nl] = fd; lkind[nl] = 0; nl++;
        printf("HTTP listening on port %u, static files from %s\n", (unsigned)hc->port, hc->root);
    }
    if (nc) {
        int fd = nbd_listen(nc->port);
        if (fd < 0) { fprintf(stderr, "port %u is busy\n", (unsigned)nc->port); return -1; }
        lfd[nl] = fd; lkind[nl] = 1; nl++;
        printf("NBD listening on port %u\n", (unsigned)nc->port);
    }
    if (!nl) return -1;
    fflush(stdout);
    srvwd_bind();               /* отметки сторожа считаются только отсюда */

    while (!srv_stopped) {
        int nfds = 0, r;
        time_t t;

        srvwd_beat();           /* сторож сервера: виток жив (srvwd.h) */
        for (i = 0; i < nl; i++)      { p[nfds].fd = lfd[i];  p[nfds].events = POLLIN; nfds++; }
        for (i = 0; i < nc_used; i++) { p[nfds].fd = c[i].fd; p[nfds].events = POLLIN; nfds++; }

        /* Пока привод поднимается, оборачиваемся чаще: шаг сброса делается
         * раз в виток, и на секундном опросе готовность замечалась бы с
         * секундным опозданием. */
        {   int any_stream = 0;
            for (i = 0; i < nc_used; i++) if (c[i].stream) any_stream = 1;
            /* Поток кадров: витки по 2 мс, чтобы кадр уходил почти сразу после появления. */
            r = poll(p, (unsigned)nfds,
                     any_stream ? 2 : ata_drive_state() == ATA_DRIVE_RESET ? 200 : 1000);
        }
        if (srv_stopped) break;
        hangwd_beat(HW_SERVE);      /* виток сделан: сторож зависаний (hangwd.h) видит, что сервер жив */
        if (r < 0) { if (errno == EINTR) continue; break; }
        srvwd_beat();
        t = now_s();

        /* Один шаг фоновых дел привода. Дёшев: захват шины при молчащей
         * машине плюс одно чтение регистра. */
        ata_tick();
        /* И один шаг узлов ПЛИС: перезалитой ПЛИС вернуть настройки. */
        board_tick();
        fpga_tick((uint32_t)t);     /* брошенную загрузку образа ПЛИС — выбросить */
        if (hc) http_tick((uint32_t)t); /* замолчавшую заливку на карту — закрыть */

        /* Сперва уже принятые: по ОДНОМУ запросу за виток. Так ни долгий сеанс
         * NBD, ни соединение браузера не запирают остальных.
         *
         * УПЛОТНЯТЬ МАССИВ ЗДЕСЬ НЕЛЬЗЯ. События лежат в p[] в прежнем порядке,
         * и стоит переставить c[], как чужой revents достанется не тому
         * соединению. Поэтому сначала помечаем, потом уплотняем. */
        for (i = 0; i < nc_used; i++) {
            int ev = p[nl + i].revents;

            /* 1 — закрыть как обычно (ответ с Connection: close должен
             * дойти целиком), 2 — бросить (close_now). */
            drop[i] = 0;
            if (ev & (POLLHUP | POLLERR | POLLNVAL)) drop[i] = 2;
            else if (c[i].stream) {
                char junk[32];
                c[i].last = t;
                /* от зрителя ничего не ждём: прочесть и выбросить, обрыв — закрыть */
                if ((ev & POLLIN) && recv(c[i].fd, junk, sizeof junk, MSG_DONTWAIT) == 0) drop[i] = 2;
                else if (http_stream_tick(c[i].fd) < 0) drop[i] = 2;
            }
            else if (ev & POLLIN) {
                int rq;
                c[i].last = t;
                hangwd_in_request(1);
                if (c[i].is_nbd) hangwd_request("NBD", "");
                rq = c[i].is_nbd ? nbd_request(c[i].fd, nc) : http_request(c[i].fd, hc);
                hangwd_in_request(0);
                if (rq == 2 && !c[i].is_nbd) {          /* запрос оставил соединение потоком кадров */
                    int k;
                    for (k = 0; k < nc_used; k++)       /* зритель один: прежний поток закрыть */
                        if (k != i && c[k].stream) drop[k] = 2;
                    c[i].stream = 1;
                    drop[i] = 0;
                } else drop[i] = rq < 0;
            }
            else if (!c[i].is_nbd && t - c[i].last > HTTP_IDLE_S) {
                /* Простаивающее соединение браузера занимает место. У NBD так
                 * нельзя: смонтированный диск может молчать часами. */
                drop[i] = 2;
            }
        }
        {   int w = 0;
            for (i = 0; i < nc_used; i++) {
                if (drop[i] == 2) { if (c[i].stream) http_stream_closed(c[i].fd); close_now(c[i].fd); done++; }
                else if (drop[i]) { if (c[i].stream) http_stream_closed(c[i].fd); close(c[i].fd); done++; }
                else c[w++] = c[i];
            }
            nc_used = w;
        }

        for (i = 0; i < nl; i++) {
            struct timeval tv = { 5, 0 };
            int fd, nbd_open = 0, k;

            struct sockaddr_in peer;
            socklen_t plen = sizeof peer;

            if (!(p[i].revents & POLLIN)) continue;
            /* Места нет — освободить ДО accept: гнёзд lwIP на всю плату
             * десять (LWIP_MAX_SOCKETS), их делят ещё TLS, модем и XVC, и при
             * полном сервере accept отказывал (ENFILE), а вытеснение ниже до
             * дела не доходило — новые соединения получали сброс, пока
             * давние не протухнут. */
            if (nc_used >= MAX_CONNS) {
                k = oldest_http(c, nc_used);
                if (k >= 0) { close_now(c[k].fd); c[k] = c[--nc_used]; }
            }
            fd = accept(lfd[i], (struct sockaddr *)&peer, &plen);
            if (fd < 0) {
                /* Гнёзд или памяти нет — отдать самое давнее соединение
                 * браузера, чтобы следующая попытка клиента прошла. */
                if ((errno == ENFILE || errno == EMFILE || errno == ENOMEM) &&
                    (k = oldest_http(c, nc_used)) >= 0) {
                    close_now(c[k].fd);
                    c[k] = c[--nc_used];
                }
                continue;
            }

            /* Отключить алгоритм Нейгла НАДО ЗДЕСЬ, на принятом сокете.
             *
             * Раньше это делалось в http_serve_conn — функции, которую никто не
             * вызывает: живой путь идёт через accept и http_request мимо неё.
             * То есть задержка не отключалась нигде, хотя по коду казалось, что
             * отключена. Повод её убрать простой: ответ уходит двумя посылками,
             * заголовок и тело, и Нейгл вправе придержать вторую до
             * подтверждения первой.
             *
             * ВЫИГРЫШ ИЗМЕРИТЬ НЕ УДАЛОСЬ, и придумывать его не будем. На плате
             * разброс от качества радио (десятки миллисекунд на запрос, см.
             * wifi_rssi) больше самого эффекта, а на стенде петля подтверждает
             * мгновенно, и Нейглу нечего придерживать. Так что это правка по
             * рассуждению, а не по замеру, — и знать об этом полезнее, чем
             * иметь в комментарии красивое число.
             *
             * Ставим обоим видам соединений: NBD выставляет своё в net.c, но
             * лишний раз не помешает, а забыть здесь — помешает. */
            {
                int one = 1;
                setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            }

            /* Список разрешённых адресов — ПЕРИМЕТР, а не авторизация: адрес
             * берётся из самого соединения, а не из заголовка X-Forwarded-For,
             * который ставит кто угодно. Проверка секрета остаётся и при
             * непустом списке, см. allow.h. */
            {
                const allow_t *al = lkind[i] == 0 ? hc->allow
                                  : (nc ? nc->allow : 0);
                if (al && !allow_ok(al, ntohl(peer.sin_addr.s_addr))) {
                    close(fd);
                    continue;
                }
            }

            /* Таймаут приёма — страховка от полузамолчавшего клиента: запрос
             * читается целиком, и без него оборванный на середине заголовок
             * застопорил бы весь цикл. */
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            /* И передачи (16.11.2026). Без него send ждал места в очереди lwIP
             * вечно: под музыкой MP3 куча кончалась, очередь не уходила, и
             * сервер — он однопоточный — вставал насовсем, новые соединения
             * получали сброс (плата №1, больше 6 минут до сброса питания).
             * С ним send через 5 с отдает ошибку, соединение закрывается и
             * его память возвращается. */
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

            for (k = 0; k < nc_used; k++) if (c[k].is_nbd) nbd_open++;

            /* Мест нет — вытесняем самое давнее простаивающее соединение
             * браузера. Ждать, пока оно протухнет по времени, нельзя: браузер
             * открывает соединения впрок пачкой, и следующий клиент получал бы
             * отказ на все десять секунд. Соединения NBD не трогаем — там
             * молчание в порядке вещей, диск может быть смонтирован без дела. */
            if (nc_used >= MAX_CONNS) {     /* все места — NBD */
                close_now(fd);
                continue;
            }

            if ((lkind[i] == 1 && nbd_open >= NBD_CONNS) ||
                (lkind[i] == 1 && nbd_greet(fd, nc) < 0)) {
                close_now(fd);
                continue;
            }
            c[nc_used].fd     = fd;
            c[nc_used].is_nbd = (lkind[i] == 1);
            c[nc_used].stream = 0;
            c[nc_used].last   = t;
            nc_used++;
        }

        if (once && done) break;
    }

    for (i = 0; i < nc_used; i++) close(c[i].fd);
    for (i = 0; i < nl; i++) close(lfd[i]);
    return 0;
}
