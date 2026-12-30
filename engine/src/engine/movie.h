/* A Smacker movie playing in real time: pictures by the clock, its sound through the mixer's stream
 * (the timing side of SMACKW32.DLL: SmackWait, SmackDoFrame, SmackNextFrame). */
#ifndef CF6_MOVIE_H
#define CF6_MOVIE_H

#include <stdint.h>
#include "../platform/platform.h"

typedef struct movie movie;

movie *movie_open(const char *name);  /* RSC\<name>, in any letter case; NULL if it can't be read */
void   movie_close(movie *m);
void   movie_play(movie *m);          /* the first picture comes at the next movie_update */
void   movie_pause(movie *m, int pause);

enum { MOVIE_PICTURE = 1, MOVIE_PALETTE = 2, MOVIE_END = 4 };
/* shows what is due, or else prepares some of the next picture. After MOVIE_PICTURE the picture and palette are
 * good until the next movie_update. MOVIE_END comes with the last picture, as the engine stops there */
int    movie_update(movie *m, uint32_t now_ms);

int    movie_width(const movie *m);
int    movie_height(const movie *m);
int    movie_frames(const movie *m);
int    movie_frame(const movie *m);   /* the picture shown, from 0; -1 before the first */
const uint8_t  *movie_picture(const movie *m);
const plat_rgb *movie_palette(const movie *m);

#endif
