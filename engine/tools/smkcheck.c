/* smkcheck <movie.smk> [sound.raw]: a line per frame, "frame crcPixels crcPalette", as the decomp's
 * tools\SmackRef.ps1 writes with the game's own SMACKW32.DLL; and the sound, 16-bit, to a file. */
#include "../src/rsc/smk.h"
#include <stdio.h>

static uint32_t crc(const uint8_t *p, size_t n)
{
    static uint32_t t[256];
    uint32_t r = 0xffffffffu;
    if (!t[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ c >> 1 : c >> 1; t[i] = c; }
    while (n--) r = t[(r ^ *p++) & 255] ^ r >> 8;
    return ~r;
}

int main(int argc, char **argv)
{
    smk *s = argc > 1 ? smk_open(argv[1]) : NULL;
    FILE *f = argc > 2 ? fopen(argv[2], "wb") : NULL;
    int n, last = -1;
    if (!s) { fprintf(stderr, "cannot open\n"); return 1; }
    while ((n = smk_next(s)) >= 0) {
        size_t k; int ch, rate;
        const int16_t *a = smk_audio(s, &k, &ch, &rate);
        printf("%d %08x %08x\n", n, crc(smk_picture(s), (size_t)smk_width(s) * (size_t)smk_height(s)), crc(smk_palette(s), 768));
        if (f && k) fwrite(a, 2 * (size_t)ch, k, f);
        last = n;
    }
    if (f) fclose(f);
    n = smk_frames(s);
    smk_close(s);
    return last == n - 1 ? 0 : 2;
}
