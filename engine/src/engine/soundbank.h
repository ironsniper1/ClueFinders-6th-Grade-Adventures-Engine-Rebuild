/* WAVE resources by id, loaded on first use from the open archives and kept as they are
 * (decomp: anim_GetCueSound finds or loads the sound for an animation cue). */
#ifndef CF6_SOUNDBANK_H
#define CF6_SOUNDBANK_H

#include "../rsc/ne.h"

void soundbank_add_archive(const ne_archive *a);  /* searched in the order added */
int  soundbank_play(int wave_id);
int  soundbank_play_ex(int wave_id, int volume, int loop);  /* see mixer_play_ex */  /* voice (mixer tag = wave_id), or -1 (missing, unreadable or no free voice) */
const uint8_t *soundbank_pcm(int wave_id, size_t *frames);  /* the 8-bit samples of a loaded sound; stays while a voice plays it; or NULL */
void soundbank_clear(void);
/* the script engine's lookup over the active resource DLLs; when set it replaces the archive list */
void soundbank_set_finder(void *(*find)(const char *type, int id, size_t *size));
void soundbank_flush_except(int wave_id);  /* drop cached sounds (scene change), keeping one (the music) */

#endif
