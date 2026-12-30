/* Software mixer: the game plays several WAVEs at once (voice, effects, music), so voices are mixed
 * on the EE and one stereo stream goes to audsrv (the WAVEs are mono; the movies' sound is stereo). Replaces the waveOut side of OMWaveSound. */
#ifndef CF6_MIXER_H
#define CF6_MIXER_H

#include <stdint.h>
#include <stddef.h>

#define MIXER_RATE   22050  /* the game's WAVEs are 22050 Hz (a few are 11025: resampled on load) */
#define MIXER_VOICES 8

int  mixer_init(void);                                         /* 0 on success */
/* pcm: 8-bit unsigned mono, as in the WAVEs; it must stay until the voice is over. Voice number, or -1 if all are busy. */
int  mixer_play(const uint8_t *pcm, size_t frames, int tag);
/* volume 0..100 (the scripts' scale, e.g. backgroundMusicVolume 75); loop: start again at the end */
int  mixer_play_ex(const uint8_t *pcm, size_t frames, int tag, int volume, int loop);
void mixer_stop_tag(int tag);
void mixer_stop_all_but(int tag);                              /* every voice not tagged tag (scene change) */
int  mixer_busy(int tag);                                      /* a voice with this tag is still playing */
void mixer_pause_tag(int tag, int pause);
void mixer_set_volume(int tag, int volume);                    /* 0..100, for the voices with this tag */
/* one voice, if it still plays this tag */
void mixer_stop_voice(int voice, int tag);
void mixer_pause_voice(int voice, int tag, int pause);
void mixer_pause_all(int pause);                               /* snd_PauseAllSounds / snd_ResumeAllSounds: the voices of now */
/* one stream beside the voices, for a movie's sound: MIXER_RATE, 1 or 2 channels; 0 on success */
int  mixer_stream_open(int rate, int channels);
void mixer_stream_write(const int16_t *pcm, size_t frames);    /* what does not fit (3 s) is dropped */
uint32_t mixer_stream_ms(void);                                /* how much of it has gone to the audio output */
void mixer_stream_pause(int pause);
void mixer_stream_close(void);
void mixer_update(void);                                       /* call once per frame */
unsigned long mixer_frames_written(void);                      /* total sent to the audio output */

#endif
