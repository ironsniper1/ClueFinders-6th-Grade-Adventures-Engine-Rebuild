#include "wave.h"
#include <string.h>

static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

int wave_parse(wave_info *w, const void *data, size_t size)
{
    const uint8_t *b = data;
    size_t p = 12;
    int have_fmt = 0;

    memset(w, 0, sizeof *w);
    if (size < 12 || memcmp(b, "RIFF", 4) != 0 || memcmp(b + 8, "WAVE", 4) != 0) return -1;
    while (p + 8 <= size) {
        uint32_t len = u32(b + p + 4);
        const uint8_t *body = b + p + 8;
        if (p + 8 + len > size) len = (uint32_t)(size - p - 8);  /* tolerate a short last chunk */
        if (memcmp(b + p, "fmt ", 4) == 0 && len >= 16) {
            if (u16(body) != 1) return -1;  /* PCM only */
            w->channels = u16(body + 2);
            w->rate = (int)u32(body + 4);
            w->bits = u16(body + 14);
            have_fmt = 1;
        } else if (memcmp(b + p, "data", 4) == 0) {
            w->samples = body;
            w->bytes = len;
        }
        p += 8 + len + (len & 1);
    }
    return (have_fmt && w->samples && (w->bits == 8 || w->bits == 16) && w->channels >= 1) ? 0 : -1;
}
