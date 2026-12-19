/* rev5: винт «Вектора» без привода. ПЛИС изображает регистры IDE (hdl/ide_emu.v),
 * команды исполняет этот файл над образом диска. Переносимый C99, только
 * combo.h: на маке тот же код гоняется против RTL (test_hdd_emu.c,
 * hdl/tb_cosim5.v).
 *
 * ЧТО УМЕЕТ. READ/WRITE SECTORS (LBA и CHS), IDENTIFY, INITIALIZE DEVICE
 * PARAMETERS (смена геометрии для CHS), VERIFY, RECALIBRATE, SEEK, SET FEATURES,
 * EXECUTE DIAGNOSTIC, команды питания — «сделано». Прочее — ABRT.
 *
 * КАК ИДЁТ СЕКТОР. ESP кладёт сектор в буфер ПЛИС и «выкладывает» его машине
 * (EMU_GO); пока машина читает 256 слов, следующий сектор ложится во второй
 * буфер. На запись — наоборот: машина пишет буфер, ESP забирает соседний.
 */
#ifndef COMBO_HDD_EMU_H
#define COMBO_HDD_EMU_H

#include <stdint.h>

typedef struct {
    uint32_t sectors;                   /* LBA28 */
    uint16_t heads, spt;                /* геометрия для CHS и IDENTIFY */
    /* 0 — успех. Буфер — сектор как на диске, младший байт слова первым. */
    int (*read)(void *ctx, uint32_t lba, uint8_t *buf);
    int (*write)(void *ctx, uint32_t lba, const uint8_t *buf);
    void *ctx;
    const char *model;                  /* до 40 знаков, в IDENTIFY */
} hdd_disk_t;

/* Объявить привод машине (MASTER, состояние 50h). Диск должен жить до
 * hdd_emu_stop. 0 — успех, -1 — ПЛИС не ответила. */
int  hdd_emu_start(const hdd_disk_t *disk);
/* Убрать привод: порты 50h..58h замолчат. */
void hdd_emu_stop(void);
/* Один виток: если машина ждёт (разряд ST_EMU состояния), исполнить команду
 * целиком. 1 — что-то сделано, 0 — машина не ждала, -1 — ПЛИС молчит,
 * 2 — разряд ST_EMU поднят не винтом (квазидиск, VFD_KDREQ) или винта нет.
 * Внутри команды ждёт машину, пока та читает или пишет сектор. */
int  hdd_emu_poll(void);
void hdd_emu_invalidate(void);           /* сектор на диске сменили мимо машины */

/* Счётчики для журнала и морды. */
/* vfail — сколько раз сектор не совпал при чтении буфера ПЛИС обратно после записи по SPI
 * (перезаписывается до четырёх раз), vgave — сколько раз не удалось и за четыре, vrd — ошибка пришлась на чтение обратно. */
typedef struct { uint32_t cmds, rd, wr, err, aborted, pre_hit, resets, vfail, vgave, vrd, pre_stale; uint8_t last_cmd; } hdd_emu_stat_t;
/* Последние расхождения записи в буфер: первый отличный байт, сколько байт отличается, что писали и что прочли. */
#define HDD_VLOG 8
typedef struct { uint16_t idx, n; uint8_t w, r; } hdd_vdiff_t;
extern hdd_vdiff_t hdd_vlog[HDD_VLOG];
extern uint32_t hdd_vlog_n;
extern hdd_emu_stat_t hdd_emu_stat;

/* Упреждающее чтение (pre_ok, hdd_emu.c): 1 - включено. Переключатель на время поиска порчи секторов
 * каталога при занятом ESP (19.12.2026): POST /api/rev5?prefetch=0|1 (по умолчанию 1). */
extern int hdd_emu_prefetch;

/* Журнал выходов wait_done: кто и когда бросил обмен. why: 1 сброс машины (EF_RESET), 2 новая команда
 * (EF_PEND), 3 молчание дольше WAIT_MS, 4 нет связи с ПЛИС. flags - EF_* на тот момент (последние
 * прочитанные), cmd - исполняемая команда, lba - сектор, которого ждали, idx - его номер в команде. */
#define HDD_ALOG 16
typedef struct { uint32_t ms, lba; uint8_t why, cmd, flags, idx; } hdd_abort_t;
extern hdd_abort_t hdd_alog[HDD_ALOG];
extern uint32_t hdd_alog_n;

#endif
