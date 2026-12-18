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
#define EVICT_IDLE_S 2          /* вытеснять можно только простоявшее не меньше этого */
#define NBD_CONNS    2

volatile sig_atomic_t srv_stopped;
uint8_t srv_buf[SRV_BUF] __attribute__((aligned(8)));     /* и под структуры */

struct conn {
    int    fd;
    int    is_nbd;
    int    stream;              /* поток кадров экрана (http.c): плата шлёт сама, запросов от клиента нет */
    http_rq_t *rq;              /* запрос, который принимается (http.c); 0 между запросами */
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

/* Самое давнее простаивающее соединение браузера — или -1, если жертвы нет.
 * Соединение с начатым запросом (rq: принято хоть байт заголовка или тела) не
 * трогаем: его вытеснение оборвало бы заливку посреди куска. Срок приёма
 * (http_rq_expired) ограничивает такое соединение само. Нет жертвы -- новое
 * соединение остаётся в очереди ожидания ядра (не принимается), пока место
 * не освободится или кто-то не простоит EVICT_IDLE_S. Соединение, простоявшее
 * секунду, только что получило ответ, и следующий запрос клиента уже в пути:
 * вытеснение рвало его, а повтор клиента на новом соединении вытеснялся так же
 * (при десяти клиентах на восемь мест sdstress видел «обрыв»). */
static int oldest_http(const struct conn *c, int n, time_t now, int min_idle)
{
    int k, old = -1;
    for (k = 0; k < n; k++)
        if (!c[k].is_nbd && !c[k].rq && now - c[k].last >= min_idle &&
            (old < 0 || c[k].last < c[old].last)) {
            /* Результат poll устарел, пока сервер занимался долгим запросом
             * (sd/bench держит его секунды): клиент мог прислать следующий.
             * Байты в сокете — соединение живое. */
            char ch;
            if (recv(c[k].fd, &ch, 1, MSG_PEEK | MSG_DONTWAIT) > 0) continue;
            old = k;
        }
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
        int nfds = 0, r, full;
        time_t t;

        srvwd_beat();           /* сторож сервера: виток жив (srvwd.h) */
        /* Мест нет и вытеснить некого: приём стоит, клиенты ждут в очереди ядра. */
        full = nc_used >= MAX_CONNS && oldest_http(c, nc_used, now_s(), EVICT_IDLE_S) < 0;
        for (i = 0; i < nl; i++)      { p[nfds].fd = lfd[i];  p[nfds].events = full ? 0 : POLLIN; nfds++; }
        for (i = 0; i < nc_used; i++) {
            p[nfds].fd = c[i].fd;
            /* ждущему памяти под тело не слушаем: данные в сокете остаются, а
             * цикл крутился бы впустую. Он проверяется каждый виток ниже. */
            p[nfds].events = http_rq_waiting(c[i].rq) ? 0 : POLLIN;
            nfds++;
        }

        /* Пока привод поднимается, оборачиваемся чаще: шаг сброса делается
         * раз в виток, и на секундном опросе готовность замечалась бы с
         * секундным опозданием. */
        {   int any_stream = 0;
            for (i = 0; i < nc_used; i++) if (c[i].stream) any_stream = 1;
            /* Поток кадров: витки по 2 мс, чтобы кадр уходил почти сразу после появления. */
            int any_wait = 0;
            for (i = 0; i < nc_used; i++) if (http_rq_waiting(c[i].rq)) any_wait = 1;
            r = poll(p, (unsigned)nfds,
                     any_stream ? 2 : any_wait ? 10 : (ata_drive_state() == ATA_DRIVE_RESET || full) ? 200 : 1000);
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
            if (ev & (POLLHUP | POLLERR | POLLNVAL)) { drop[i] = 2; hangwd_note("poll hup/err", ev, c[i].fd); }
            else if (c[i].stream) {
                char junk[32];
                c[i].last = t;
                /* от зрителя ничего не ждём: прочесть и выбросить, обрыв — закрыть */
                if ((ev & POLLIN) && recv(c[i].fd, junk, sizeof junk, MSG_DONTWAIT) == 0) drop[i] = 2;
                else if (http_stream_tick(c[i].fd) < 0) drop[i] = 2;
            }
            else if ((ev & POLLIN) || http_rq_waiting(c[i].rq)) {
                int rq;
                if (ev & POLLIN) c[i].last = t;
                if (!c[i].is_nbd) {
                    /* Принять, что уже пришло, не ожидая остального (http.c):
                     * медленный клиент не держит цикл. Запрос идёт в обработчик,
                     * когда принят целиком. */
                    int f;
                    if (!c[i].rq && !(c[i].rq = http_rq_new((uint32_t)t))) {
                        drop[i] = 2; hangwd_note("no memory for request", c[i].fd, 0);
                        continue;
                    }
                    f = http_rq_feed(c[i].fd, c[i].rq);
                    if (f < 0) {
                        /* клиент закрыл соединение между запросами (combo.py после заливки): штатно */
                        if (http_rq_empty(c[i].rq)) drop[i] = 1;
                        else { int b, a = http_rq_diag(c[i].rq, &b); drop[i] = 2; hangwd_note("request closed while receiving", a, b); }
                        continue;
                    }
                    if (f == 0) {
                        if (http_rq_expired(c[i].rq)) {
                            int b, a = http_rq_diag(c[i].rq, &b);
                            drop[i] = 2;
                            hangwd_note("request receive deadline", a, b);
                        }
                        continue;
                    }
                }
                hangwd_in_request(1);
                if (c[i].is_nbd) hangwd_request("NBD", "");
                rq = c[i].is_nbd ? nbd_request(c[i].fd, nc) : http_request(c[i].fd, hc, c[i].rq);
                hangwd_in_request(0);
                if (c[i].rq) { http_rq_free(c[i].rq); c[i].rq = 0; }
                if (rq == 2 && !c[i].is_nbd) {          /* запрос оставил соединение потоком кадров */
                    int k;
                    for (k = 0; k < nc_used; k++)       /* зритель один: прежний поток закрыть */
                        if (k != i && c[k].stream) drop[k] = 2;
                    c[i].stream = 1;
                    drop[i] = 0;
                } else { drop[i] = rq < 0; if (rq < 0) hangwd_note("request failed, close", c[i].fd, (int)(t - c[i].last)); }
            }
            else if (c[i].rq && http_rq_expired(c[i].rq)) {
                /* байт за байтом, но не дошёл: срок заголовка и тела */
                int b, a = http_rq_diag(c[i].rq, &b);
                drop[i] = 2;
                hangwd_note("request receive deadline", a, b);
            }
            else if (!c[i].is_nbd && t - c[i].last > HTTP_IDLE_S) {
                /* Простаивающее соединение браузера занимает место. У NBD так
                 * нельзя: смонтированный диск может молчать часами. */
                drop[i] = 2;
                hangwd_note("idle close", c[i].fd, (int)(t - c[i].last));
            }
        }
        {   int w = 0;
            for (i = 0; i < nc_used; i++) {
                if (drop[i]) { http_rq_free(c[i].rq); c[i].rq = 0; }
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
                k = oldest_http(c, nc_used, t, EVICT_IDLE_S);
                if (k < 0) continue;    /* ждать в очереди ядра */
                if (k >= 0) { hangwd_note("evict oldest (full)", nc_used, (int)(t - c[k].last)); http_rq_free(c[k].rq); close_now(c[k].fd); c[k] = c[--nc_used]; }
            }
            fd = accept(lfd[i], (struct sockaddr *)&peer, &plen);
            if (fd < 0) {
                /* Гнёзд или памяти нет — отдать самое давнее соединение
                 * браузера, чтобы следующая попытка клиента прошла. */
                if ((errno == ENFILE || errno == EMFILE || errno == ENOMEM) &&
                    (k = oldest_http(c, nc_used, t, 0)) >= 0) {
                    hangwd_note("evict oldest (accept failed)", errno, nc_used);
                    http_rq_free(c[k].rq);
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
            c[nc_used].rq     = 0;
            c[nc_used].last   = t;
            nc_used++;
        }

        if (once && done) break;
    }

    for (i = 0; i < nc_used; i++) { http_rq_free(c[i].rq); close(c[i].fd); }
    for (i = 0; i < nl; i++) close(lfd[i]);
    return 0;
}
