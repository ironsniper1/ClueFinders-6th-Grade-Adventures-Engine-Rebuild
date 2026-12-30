/* Platform layer: everything the engine needs from the machine.
 * The engine (OMApp, OMCanvas, OMSound ... rewritten from the decompiled CF6.EXE) calls only this.
 * Backends: src/platform/win32/ (Windows) and host/ (tests without a window). */
#ifndef CF6_PLATFORM_H
#define CF6_PLATFORM_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#define CF6_SCREEN_W 640
#define CF6_SCREEN_H 480

/* ---- lifetime ---- */
int  plat_init(const char *self); /* self: the program's own path (argv[0]) or NULL; 0 on success */
void plat_shutdown(void);

/* ---- video: one 640x480 8-bit frame buffer and a 256-entry palette ----
 * The game draws everything as 8-bit pixels (DirectDraw 8bpp / DIB sections on Windows). */
typedef struct { uint8_t r, g, b; } plat_rgb;

uint8_t *plat_framebuffer(void);  /* CF6_SCREEN_W * CF6_SCREEN_H bytes, row pitch CF6_SCREEN_W */
void plat_set_palette(int first, int count, const plat_rgb *colors);
void plat_present(void);          /* show the frame buffer; waits for vsync */

/* ---- input: a mouse-style pointer (the game is point-and-click) ---- */
enum { PLAT_BUTTON_LEFT = 1, PLAT_BUTTON_RIGHT = 2 };
/* the two keys the scenes listen to: Space and Return skip speeches and movies */
enum { PLAT_KEY_SPACE = 1, PLAT_KEY_RETURN = 2 };
typedef struct {
    int x, y;          /* 0..639, 0..479 */
    unsigned buttons;  /* PLAT_BUTTON_* held now */
    unsigned pressed;  /* went down since the last poll */
    unsigned released; /* went up since the last poll */
    unsigned keys;     /* PLAT_KEY_* that went down since the last poll */
    const char *key;   /* a key that went down since the last poll, by RKbdInp's name for it ("a", "Backspace",
                        * "Return", "Ctrl-R" ...), or NULL */
    int quit;          /* the user asked to leave; 2: at once (the end of a test) */
} plat_pointer;

void plat_poll_input(plat_pointer *out);

/* ---- time ---- */
uint32_t plat_ticks_ms(void);     /* replaces timeGetTime */
uint32_t plat_seed(void);         /* where random numbers start, different each time; 0: always the same (tests) */

/* ---- sound: 16-bit signed PCM, mixed by the engine ---- */
int  plat_audio_open(int rate, int channels);
int  plat_audio_write(const int16_t *samples, size_t frames); /* frames written */
int  plat_audio_room(void);       /* frames that can be written now without blocking */
void plat_audio_close(void);

/* ---- the player's own files ---- */
const char *plat_user_dir(void);  /* a folder that can be written to; ends with a slash */

/* ---- files: plat_init finds the game's folder; read them with file_open (rsc/files.h) ---- */
const char *plat_data_root(void); /* e.g. "mass0:/CF5/"; below it are RSC/, Scripts/ and Movies/ */

/* A file read ahead in the background, from where it stands; f stays the caller's, to be closed after this.
 * NULL: this platform doesn't, read f itself. */
typedef struct plat_ahead plat_ahead;
plat_ahead *plat_ahead_open(FILE *f);
int    plat_ahead_ready(plat_ahead *a, size_t n);            /* n bytes can be had without waiting, or the file has ended */
size_t plat_ahead_read(plat_ahead *a, void *buf, size_t n);  /* waits; less than n only at the file's end */
void   plat_ahead_close(plat_ahead *a);

#endif
