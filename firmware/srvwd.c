/* Сторож сервера, переносимое ядро — см. srvwd.h. */
#include "srvwd.h"
#include <string.h>
#include <time.h>

static volatile uint32_t last_ms;
static volatile int armed;
static __thread int is_server;  /* отметки ставит только задача сервера: чужая задача (запись квазидиска, проигрыватель) не должна скрыть его зависание */
static char what[40];           /* пишет задача сервера, читает сторож: гонка безвредна, это строка для журнала */

uint32_t srvwd_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint32_t)ts.tv_nsec / 1000000u);
}

void srvwd_bind(void) { is_server = 1; }

void srvwd_beat(void)
{
    if (!is_server) return;
    last_ms = srvwd_ms();
    armed = 1;
}

void srvwd_disarm(void) { armed = 0; }

void srvwd_what(const char *line, const char *path)
{
    size_t i = 0, k;
    char t[sizeof what];
    if (line) for (k = 0; line[k] && i < 5; k++) t[i++] = line[k];
    if (i && path) t[i++] = ' ';
    if (path) for (k = 0; path[k] && i < sizeof t - 1; k++) t[i++] = path[k];
    t[i] = 0;
    memcpy(what, t, sizeof what);
}

const char *srvwd_what_get(void) { return what; }

int srvwd_stalled(uint32_t now_ms, uint32_t limit_ms, uint32_t *idle_ms)
{
    uint32_t d;
    if (!armed) { if (idle_ms) *idle_ms = 0; return 0; }
    d = (uint32_t)(now_ms - last_ms);       /* вычитанием: часы заворачиваются */
    if (idle_ms) *idle_ms = d;
    return d >= limit_ms;
}
