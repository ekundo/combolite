/* WebDAV к SD-карте платы: /dav/... — корень карты (rev5: /sd).
 *
 * ЗАЧЕМ (предложение 27.10, решение владельца 30.10.2026). Образы дискет и
 * квазидисков правят на ПК своими средствами: Finder, Проводник, davfs2,
 * cpmtools по смонтированной папке. Сырую карту не отдаём (две логики FAT
 * разом испортили бы её), отдаём файлы.
 *
 * ВХОД — ОТДЕЛЬНЫЙ, BASIC (doc/SECURITY.md, «WebDAV»). Морда и вызовы /api
 * подписаны HMAC, но клиенты WebDAV умеют только Basic. Поэтому у WebDAV свои
 * имя и пароль (задаются в морде подписанным вызовом), по умолчанию он
 * выключен, и пускает он только в /dav, ни в один вызов платы. Пароль на
 * плате не хранится: только SHA-256 от «имя:пароль». По HTTP пароль идёт
 * открытым текстом — это цена Basic; сеть должна быть своя.
 *
 * Что умеет: OPTIONS, PROPFIND (глубина 0 и 1), GET и HEAD, PUT (тело по
 * Content-Length или кусками — так шлёт Finder), DELETE, MKCOL, MOVE, COPY,
 * LOCK и UNLOCK (замки ненастоящие: без них Finder монтирует только на
 * чтение). Сервер однопоточный: пока идёт большой файл, морда ждёт.
 *
 * Переносимо: на маке — img_host с COMBO_DAV_ROOT/USER/PASS. */
#ifndef COMBO_DAV_H
#define COMBO_DAV_H

#include <stddef.h>
#include <stdint.h>

/* Корень (0 — WebDAV нет), включён ли, SHA-256 от «имя:пароль». */
void dav_config(const char *root, int on, const uint8_t hash[32]);
/* Что-то на карте меняется через WebDAV (путь от корня карты): хозяин
 * сбрасывает свои открытые файлы. Зовётся до правки и после неё. Может быть
 * нулём. */
void dav_on_change(void (*cb)(const char *path));

/* path — после «/dav»; hdr..hdr_end — заголовок, body — начало тела, уже
 * прочитанного body_have байт. Ответ — как у http_request: 0 — соединение
 * держать, -1 — закрыть. */
int  dav_request(int fd, int keep, const char *method, const char *path,
                 const char *hdr, const char *hdr_end,
                 const char *body, size_t body_have, long body_len);

#endif
