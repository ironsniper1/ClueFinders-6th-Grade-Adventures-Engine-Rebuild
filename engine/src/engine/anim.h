/* Animations: a trinket that plays the sequences of an ASEQ (decomp: OMAnimation). The names in brackets are the
 * original's. An animation's place is its box: the steps' offsets move it as it plays. */
#ifndef CF6_ANIM_H
#define CF6_ANIM_H

#include "trinket.h"

enum { ANIM_STOPPED, ANIM_PLAYING, ANIM_PAUSED };
#define ANIM_DEFAULT_POS 11111  /* as x or y: where the file says */

typedef struct { aseq_step *step; int count; } anim_steps;   /* count: the index of the closing step -1 */
typedef struct { int color; uint8_t map[256]; } anim_shade;  /* color -1: every pixel */

typedef struct anim anim;
struct anim {
    trinket t;
    aseq a;
    anim_steps *seqs;   /* own copies, as scripts add sounds and sequences */
    int nseq;
    int seq;            /* [currentSequence] */
    int cur, shown;     /* the step to show next, the step on screen [currentStep, shownStep] */
    int state;          /* ANIM_* [playState] */
    int repeat;         /* 0 stop and vanish at the end, 1 stop on the last frame, n > 1 again, < 0 forever */
    uint32_t next_ms;
    int timed;          /* next_ms counts; not yet for one just set going [nextStepTime = 0] */
    int in_step;        /* keeps to its schedule when late [syncToSchedule] */
    int fps;
    int dir;            /* how it is turned [drawDirection]: 1 left-right, 2 upside down, 4 on its side */
    int sound_on;
    uint8_t *cmap;      /* its colours replaced, 256 bytes, or NULL */
    anim_shade *shade;  /* colours that change what is under them, or NULL */
    int nshade;
    int stop_at;        /* pauses when the next step is this one, -1 none */
    struct { uint8_t *pix, *mask; int cel, w, h; } dec;  /* the cel on screen, unpacked, if it is turned or shaded */
    /* what its owner is told; each may free the animation */
    void (*on_sound)(anim *a, int sound_id);
    void (*on_special)(anim *a);
    void (*on_finished)(anim *a);   /* it paused by itself or came to its end [startFrameSounds] */
    void (*on_advance)(anim *a);    /* before each step forward [frameCallback] */
    void (*on_loop)(anim *a);
    void (*on_pause)(anim *a);      /* its sounds stop with it */
    void *owner;
};

/* data must outlive the animation. 0 on success. use_z: also take the file's z. */
int  anim_init(anim *a, const void *data, size_t size, int x, int y, int use_z, const char *name);
int  anim_copy(anim *dst, const anim *src);
void anim_free(anim *a);
void anim_select(anim *a, int seq, int force);         /* [selectSequence], from 0 */
void anim_restart(anim *a);                            /* [restartSequence] */
void anim_resume(anim *a);                             /* [resumeFromPause] */
void anim_pause(anim *a);
void anim_set_frame(anim *a, int n);                   /* shows the nth frame, from 1, and pauses [gotoVisibleFrame] */
void anim_show_step(anim *a, int force);               /* [showSequenceFrame] */
int  anim_frame_number(const anim *a);                 /* [countVisibleFrames] */
int  anim_frame_count(const anim *a);                  /* [countVisibleSteps] */
void anim_set_dir(anim *a, int dir);
void anim_set_x(anim *a, int x);
void anim_set_y(anim *a, int y);
int  anim_opaque_at(const anim *a, int x, int y);
/* n steps as a new sequence at the end; copies them and closes them with -1 if need be */
int  anim_add_sequence(anim *a, const aseq_step *s, int n);
void anim_delete_sequence(anim *a, int seq);
void anim_insert_step(anim *a, int at, const aseq_step *s);   /* in the current sequence */
void anim_reverse(anim *a, int seq);                   /* adds a sequence that plays seq backwards */
void anim_attach_sound(anim *a, int sound_id, int frame);      /* before that frame; -1: the one now [addWaveSync] */
void anim_replace_color(anim *a, int from, int to);
void anim_paint(trinket *t, uint8_t *fb, const rect *clip, int dx, int dy);
void anim_update(trinket *t, uint32_t now_ms);

#endif
