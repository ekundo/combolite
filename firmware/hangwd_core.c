/* Решение сторожа зависаний без платформы: см. hangwd.h. */
#include "hangwd.h"

/* Пределы молчания, мс. Серверу и замкам дано больше, чем любой законной
 * паузе без обмена: проверка хеша прошивки идёт до 60 с, но под busy;
 * опрос карты после включения держал занятость до 2,5 с; копирование
 * дискеты занимает замок винта на секунды. Задачи винта и канала не имеют
 * права на паузу вовсе, поэтому им хватает 45-60 с, а смеситель живёт витками
 * в 2 мс. */
const uint32_t hw_limit_ms[HW_N] = {
    [HW_SERVE] = 60000,
    [HW_TICK]  = 30000,
    [HW_RTASK] = 45000,
    [HW_VCHAN] = 60000,
};

const char *const hw_name[HW_N] = {
    [HW_SERVE] = "serve", [HW_TICK] = "btick", [HW_RTASK] = "rev5", [HW_VCHAN] = "vchan",
};

int hw_busy_active(int busy, uint32_t busy_until_ms, uint32_t now_ms)
{
    return busy && (int32_t)(busy_until_ms - now_ms) > 0;
}

int hw_check(hw_state_t *w, const uint32_t beats[HW_N], uint32_t now_ms,
             int busy_active, uint32_t *quiet_ms)
{
    int i, bad = -1;
    uint32_t worst = 0;

    for (i = 0; i < HW_N; i++) {
        if (beats[i] != w->seen[i] || !w->armed[i]) {
            /* первый отсчёт вооружает источник, и счёт идёт с этого момента */
            w->armed[i] = beats[i] != 0 || w->armed[i];
            w->seen[i] = beats[i];
            w->since_ms[i] = now_ms;
            continue;
        }
        if (busy_active) { w->since_ms[i] = now_ms; continue; }
        {
            uint32_t q = now_ms - w->since_ms[i];
            if (q >= hw_limit_ms[i] && q >= worst) { bad = i; worst = q; }
        }
    }
    if (bad >= 0 && quiet_ms) *quiet_ms = worst;
    return bad;
}
