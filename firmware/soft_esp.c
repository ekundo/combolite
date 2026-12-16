/* Программы «Вектора» в прошивке. Разбор — soft.h; файлы вшивает
 * EMBED_FILES (esp32/main/CMakeLists.txt) из sw/. */

#include "soft.h"

#define SOFT(sym) \
    extern const uint8_t _binary_##sym##_start[]; \
    extern const uint8_t _binary_##sym##_end[];
SOFT(SETUP_COM)
SOFT(TERM_COM)
SOFT(IRC_COM)
SOFT(GOPHER_COM)
SOFT(CLAUDE_COM)
SOFT(PLAY_COM)
SOFT(MP3_COM)
SOFT(TEXT_COM)
SOFT(TXTDEMO_COM)

static const struct { const char *name; const uint8_t *a, *b; } files[] = {
    { "SETUP.COM",  _binary_SETUP_COM_start,  _binary_SETUP_COM_end },
    { "TERM.COM",   _binary_TERM_COM_start,   _binary_TERM_COM_end },
    { "IRC.COM",    _binary_IRC_COM_start,    _binary_IRC_COM_end },
    { "GOPHER.COM", _binary_GOPHER_COM_start, _binary_GOPHER_COM_end },
    { "CLAUDE.COM", _binary_CLAUDE_COM_start, _binary_CLAUDE_COM_end },
    { "PLAY.COM",   _binary_PLAY_COM_start,   _binary_PLAY_COM_end },
    { "MP3.COM",    _binary_MP3_COM_start,    _binary_MP3_COM_end },
    { "TEXT.COM",   _binary_TEXT_COM_start,   _binary_TEXT_COM_end },
    { "TXTDEMO.COM", _binary_TXTDEMO_COM_start, _binary_TXTDEMO_COM_end },
};

int soft_count(void) { return (int)(sizeof files / sizeof files[0]); }

const char *soft_name(int i)
{
    return (i >= 0 && i < soft_count()) ? files[i].name : 0;
}

const uint8_t *soft_data(int i, size_t *len)
{
    if (i < 0 || i >= soft_count()) { *len = 0; return 0; }
    *len = (size_t)(files[i].b - files[i].a);
    return files[i].a;
}
