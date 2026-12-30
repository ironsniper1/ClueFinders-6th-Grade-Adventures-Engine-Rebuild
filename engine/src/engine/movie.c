#include "movie.h"
#include "mixer.h"
#include "../rsc/smk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* pictures decoded in one update when the clock is ahead; further behind than LATE_MS, the clock gives way */
#define CATCH_UP 4
#define LATE_MS 1500
/* between pictures the next one is prepared, in each frame until this long after the frame's start */
#define PREPARE_MS 10

struct movie {
    smk *s;
    int playing, frame;
    int stream;           /* it holds the mixer's stream */
    uint32_t start, paused_at;
    char name[32];
    /* for the log: how long decoding takes, and how often the clock was ahead */
    uint32_t decode_ms, worst_ms;   /* worst: in one update */
    int unready;          /* pictures due before they were prepared */
    int caught_up, slipped;
    int32_t behind0;      /* sound sent out, against the clock, once it had begun */
    int32_t worst_behind, held_ms;
};

movie *movie_open(const char *name)
{
    char path[300];
    movie *m;
    smk *s = NULL;
    snprintf(path, sizeof path, "%sMovies/%s", plat_data_root(), name);
    s = smk_open(path);
    if (!s) return NULL;
    if (!(m = calloc(1, sizeof *m))) { smk_close(s); return NULL; }
    m->s = s;
    m->frame = -1;
    snprintf(m->name, sizeof m->name, "%s", name);
    return m;
}

void movie_close(movie *m)
{
    if (!m) return;
    if (m->stream) mixer_stream_close();
    if (m->frame >= 0)
        printf("cf6: movie %s: %d of %d pictures, decoding %u ms each (at most %u in one frame), %d not ready in time, %d late, %d slips, sound at most %d ms behind, pictures held %d ms\n", m->name, m->frame + 1,
               smk_frames(m->s), (unsigned)(m->decode_ms / (uint32_t)(m->frame + 1)), (unsigned)m->worst_ms, m->unready, m->caught_up, m->slipped,
               (int)m->worst_behind, (int)m->held_ms);
    smk_close(m->s);
    free(m);
}

void movie_play(movie *m) { m->playing = 1; }

void movie_pause(movie *m, int pause)
{
    pause = pause != 0;
    if (m->playing != pause) return;
    m->playing = !pause;
    if (pause) m->paused_at = plat_ticks_ms();
    else m->start += plat_ticks_ms() - m->paused_at;
    if (m->stream) mixer_stream_pause(pause);
}

static void count_ms(movie *m, uint32_t t)
{
    t = plat_ticks_ms() - t;
    m->decode_ms += t;
    if (t > m->worst_ms) m->worst_ms = t;
}

static void prepare(movie *m, uint32_t now_ms)
{
    uint32_t t = plat_ticks_ms();
    while (smk_work(m->s) == 0 && plat_ticks_ms() - now_ms < PREPARE_MS) ;
    count_ms(m, t);
}

static int next_picture(movie *m)
{
    uint32_t t = plat_ticks_ms();
    size_t n;
    int channels, rate, flags;
    const int16_t *pcm;
    if (m->frame >= 0) { int r = smk_work(m->s); if (r == 0 || r == SMK_WAITING) m->unready++; }
    if (smk_next(m->s) < 0) return -1;
    m->frame++;
    flags = MOVIE_PICTURE | (smk_palette_changed(m->s) ? MOVIE_PALETTE : 0);
    pcm = smk_audio(m->s, &n, &channels, &rate);
    if (n) {
        if (!m->stream) m->stream = mixer_stream_open(rate, channels) == 0;
        if (m->stream) mixer_stream_write(pcm, n);
    }
    count_ms(m, t);
    return flags;
}

int movie_update(movie *m, uint32_t now_ms)
{
    int flags = 0, last = smk_frames(m->s) - 1;
    if (!m->playing) return 0;
    if (m->frame < 0) m->start = now_ms;
    for (int k = 0; k < CATCH_UP; k++) {
        int64_t due = (int64_t)(smk_frame_us(m->s, m->frame + 1) / 1000);
        int32_t at = (int32_t)(now_ms - m->start);  /* below 0 just after a slip */
        int f;
        if (at < due) break;
        if (k) m->caught_up++;
        if ((f = next_picture(m)) < 0) { m->playing = 0; return flags | MOVIE_END; }
        flags |= f;
        if (m->stream && m->frame >= 2) {
            /* a picture that takes long to decode can leave a gap in the sound: the pictures then wait for it */
            int32_t behind = at - (int32_t)mixer_stream_ms();
            if (m->frame == 2) m->behind0 = behind;
            behind -= m->behind0;
            if (behind > m->worst_behind) m->worst_behind = behind;
            if (behind > 40) { m->start += (uint32_t)behind / 4; m->held_ms += behind / 4; }
        }
        if (m->frame == last) { m->playing = 0; return flags | MOVIE_END; }
        if (at - due > LATE_MS) { m->start += (uint32_t)(at - due); m->slipped++; }
    }
    /* not in the frame that shows a picture: preparing the next one overwrites it */
    if (!flags) prepare(m, now_ms);
    return flags;
}

int movie_width(const movie *m) { return smk_width(m->s); }
int movie_height(const movie *m) { return smk_height(m->s); }
int movie_frames(const movie *m) { return smk_frames(m->s); }
int movie_frame(const movie *m) { return m->frame; }
const uint8_t *movie_picture(const movie *m) { return smk_picture(m->s); }
const plat_rgb *movie_palette(const movie *m) { return (const plat_rgb *)smk_palette(m->s); }
