/* PC test platform (tools/hostrun): no window and no sound card. Time is virtual (one 60 Hz frame per
 * plat_present), audio is consumed at the real rate and counted, clicks come from CF6_CLICKS and
 * screenshots go to BMP files at the times in CF6_SHOTS, so a run is repeatable.
 *   CF6_CLICKS="5000:300:250,9000:120:400"   time_ms:x:y (screen coordinates)
 *   CF6_DRAGS="5000:600:240:30:50"            time_ms:x1:y1:x2:y2 (pressed, moved for 0.5 s, released)
 *   CF6_KEYS="5000:32,9000:13"               time_ms:key (a character code; 8 Backspace, 13 Return, 18 Ctrl-R, 27 Esc)
 *   CF6_SHOTS="3000,6000"                   writes shot_<ms>.bmp in the current folder
 *   CF6_END=30000                            quits at this time (default 30000) */
#include "../platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t fb[CF6_SCREEN_W * CF6_SCREEN_H];
static plat_rgb pal[256];
static uint64_t frame_no;
static unsigned long audio_written;
static int audio_rate = 22050;

static uint32_t now_ms(void) { return (uint32_t)(frame_no * 1000 / 60); }

int plat_init(const char *self) { return 0; }
/* CF6_PC=1: as the Windows program (no on-screen keyboard, no memory card in the messages) */
void plat_shutdown(void) {}
uint8_t *plat_framebuffer(void) { return fb; }

void plat_set_palette(int first, int count, const plat_rgb *colors)
{
    for (int i = 0; i < count && first + i < 256; i++) pal[first + i] = colors[i];
}

static void write_bmp(const char *path)
{
    FILE *f = fopen(path, "wb");
    uint8_t h[54 + 1024];
    uint32_t size = 54 + 1024 + CF6_SCREEN_W * CF6_SCREEN_H;
    if (!f) return;
    memset(h, 0, sizeof h);
#define P32(o, v) do { h[o] = (uint8_t)(v); h[o + 1] = (uint8_t)((v) >> 8); h[o + 2] = (uint8_t)((v) >> 16); h[o + 3] = (uint8_t)((v) >> 24); } while (0)
    h[0] = 'B'; h[1] = 'M';
    P32(2, size); P32(10, 54 + 1024); P32(14, 40); P32(18, CF6_SCREEN_W); P32(22, CF6_SCREEN_H);
    h[26] = 1; h[28] = 8; P32(46, 256);
    for (int i = 0; i < 256; i++) { h[54 + i * 4] = pal[i].b; h[55 + i * 4] = pal[i].g; h[56 + i * 4] = pal[i].r; }
    fwrite(h, 1, sizeof h, f);
    for (int y = CF6_SCREEN_H - 1; y >= 0; y--) fwrite(fb + y * CF6_SCREEN_W, 1, CF6_SCREEN_W, f);
    fclose(f);
#undef P32
}

/* the next number in a list like "3000,6000" or "5000:300:250,..." */
static const char *next_num(const char *s, long *out)
{
    char *end;
    if (!s) return NULL;
    while (*s == ',' || *s == ':' || *s == ' ') s++;
    if (!*s) return NULL;
    *out = strtol(s, &end, 10);
    return end == s ? NULL : end;
}

void (*plat_host_frame)(uint32_t now);  /* a test looks at each frame (hostrun.c) */

void plat_present(void)
{
    uint32_t before = now_ms(), after;
    const char *s = getenv("CF6_SHOTS");
    long t;
    if (plat_host_frame) plat_host_frame(before);
    frame_no++;
    after = now_ms();
    while ((s = next_num(s, &t)) != NULL)
        if ((uint32_t)t > before && (uint32_t)t <= after) {
            char name[64];
            snprintf(name, sizeof name, "shot_%05ld.bmp", t);
            write_bmp(name);
            printf("host: wrote %s\n", name);
        }
}

void plat_poll_input(plat_pointer *out)
{
    static int x = 320, y = 240, held, done;  /* done: clicks already given */
    const char *s = getenv("CF6_CLICKS"), *e = getenv("CF6_END");
    uint32_t now = now_ms();
    long t, cx, cy;
    out->pressed = out->released = 0;
    if (held) { held = 0; out->released = PLAT_BUTTON_LEFT; }
    /* a click at the first frame at or after its time: pressed now, released on the next poll */
    for (int k = 0; (s = next_num(s, &t)) && (s = next_num(s, &cx)) && (s = next_num(s, &cy)); k++)
        if (k == done && (uint32_t)t <= now) { x = (int)cx; y = (int)cy; out->pressed = PLAT_BUTTON_LEFT; held = 1; done++; break; }
    /* a drag: pressed at x1,y1 at its time, moved to x2,y2 over half a second, released there */
    {
        static int dragging, ddone;
        static long dt, dx1, dy1, dx2, dy2;
        const char *d = getenv("CF6_DRAGS");
        if (!dragging && !out->pressed && !held) {
            for (int k = 0; (d = next_num(d, &t)) && (d = next_num(d, &cx)) && (d = next_num(d, &cy)) &&
                            (d = next_num(d, &dx2)) && (d = next_num(d, &dy2)); k++)
                if (k == ddone && (uint32_t)t <= now) {
                    dt = t; dx1 = cx; dy1 = cy;
                    x = (int)cx; y = (int)cy;
                    out->pressed = PLAT_BUTTON_LEFT;
                    dragging = 1;
                    ddone++;
                    break;
                }
        } else if (dragging) {
            long el = (long)now - dt;
            if (el >= 500) {
                x = (int)dx2; y = (int)dy2;
                if (el >= 550) { dragging = 0; out->released = PLAT_BUTTON_LEFT; }
            } else {
                x = (int)(dx1 + (dx2 - dx1) * el / 500);
                y = (int)(dy1 + (dy2 - dy1) * el / 500);
            }
        }
        out->x = x;
        out->y = y;
        out->buttons = held || (dragging && !out->released) ? PLAT_BUTTON_LEFT : 0;
    }
    {
        static int kdone;
        const char *ks = getenv("CF6_KEYS");
        long key;
        static char ch[2];
        out->keys = 0;
        out->key = NULL;
        for (int k = 0; (ks = next_num(ks, &t)) && (ks = next_num(ks, &key)); k++)
            if (k == kdone && (uint32_t)t <= now) {
                out->keys = key == 32 ? PLAT_KEY_SPACE : key == 13 ? PLAT_KEY_RETURN : 0;
                ch[0] = (char)key;
                out->key = key == 13 ? "Return" : key == 8 ? "Backspace" : key == 18 ? "Ctrl-R" : key == 27 ? "Esc" : ch;
                kdone++;
                break;
            }
    }
    out->quit = now >= (uint32_t)(e ? atol(e) : 30000) ? 2 : 0;
}

uint32_t plat_ticks_ms(void) { return now_ms(); }

/* CF6_SEED: a number, as the log of another run gives it; without it every run is the same */
uint32_t plat_seed(void)
{
    const char *s = getenv("CF6_SEED");
    return s ? (uint32_t)strtoul(s, NULL, 10) : 0;
}

int plat_audio_open(int rate, int channels) { (void)channels; audio_rate = rate; return 0; }
int plat_audio_room(void)
{
    /* what real hardware would have played by now */
    unsigned long due = (unsigned long)((uint64_t)now_ms() * (uint64_t)audio_rate / 1000);
    static unsigned long silence;  /* time with nothing to play is gone: the buffer holds 5120 frames, as audsrv's */
    if (due > audio_written + silence + 5120) silence = due - audio_written - 5120;
    return due > audio_written + silence ? (int)(due - audio_written - silence) : 0;
}
/* CF6_WAV=1 writes the sound to sound.raw in the current folder: 16-bit stereo at the opened rate, without the silent gaps */
int plat_audio_write(const int16_t *samples, size_t frames)
{
    static FILE *f;
    if (!f && getenv("CF6_WAV")) f = fopen("sound.raw", "wb");
    if (f) { fwrite(samples, 4, frames, f); fflush(f); }
    audio_written += frames;
    return (int)frames;
}
void plat_audio_close(void) {}

/* CF6_SAVE_DIR: the player's folder (default: the current one) */
const char *plat_user_dir(void)
{
    static char dir[300];
    const char *s = getenv("CF6_SAVE_DIR");
    if (!dir[0]) snprintf(dir, sizeof dir, "%s/", s && *s ? s : ".");
    return dir;
}

/* CF6_DISK=300 plays a disk of 300 KB/s: a movie's file then comes in the background at that speed */
struct plat_ahead { FILE *f; uint32_t t0; size_t taken; int rate; };
plat_ahead *plat_ahead_open(FILE *f)
{
    const char *r = getenv("CF6_DISK");
    plat_ahead *a = r ? calloc(1, sizeof *a) : NULL;
    if (!a) return NULL;
    a->f = f;
    a->rate = atoi(r);
    a->t0 = plat_ticks_ms();
    return a;
}
int plat_ahead_ready(plat_ahead *a, size_t n) { return (uint64_t)(plat_ticks_ms() - a->t0) * (unsigned)a->rate >= a->taken + n; }
size_t plat_ahead_read(plat_ahead *a, void *buf, size_t n) { a->taken += n; return fread(buf, 1, n, a->f); }
void plat_ahead_close(plat_ahead *a) { free(a); }

/* CF6_DATA: the game's folder (default: data) */
const char *plat_data_root(void)
{
    static char root[300];
    const char *s = getenv("CF6_DATA");
    if (!root[0]) snprintf(root, sizeof root, "%s/", s && *s ? s : "data");
    return root;
}
