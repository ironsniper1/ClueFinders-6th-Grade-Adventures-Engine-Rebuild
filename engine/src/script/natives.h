/* The engine's script classes and commands, over src/engine: what a scene's script creates and drives (script/cf6). */
#ifndef CF6_NATIVES_H
#define CF6_NATIVES_H

#include "vm.h"
#include "../engine/trinket.h"

void   natives_init(vm *v);
void   natives_seed(uint32_t seed);         /* where the engine's own random choices start */
scene *natives_scene(void);
void   natives_end_scene(void);             /* before the next script loads: the old one's objects and actions go */
void   natives_set_time(uint32_t now_ms);
void   natives_update(uint32_t now_ms);     /* the movie, or timers, characters, actions and trinkets; posts their events */
void   natives_render(uint8_t *fb);         /* the scene, or the movie over it */
int    natives_movie_on(void);
void   natives_pointer(const plat_pointer *p);
void   natives_draw_cursor(uint8_t *fb, const plat_pointer *p);  /* over the finished picture */
void   natives_close(void);                 /* the window's close box: the script asks the player, if it can */
int    natives_quit_wanted(void);           /* it could not */
void   natives_save(void);                  /* the game in progress, now */
void   natives_notice(const char *text, uint32_t ms);  /* a line at the bottom of the picture for a while */
void   natives_draw_notice(uint8_t *fb);

/* tests */
const char *natives_test_state(int state, int level, int practice);  /* a game at that place of the map; its script, or NULL */
void   natives_give_player(const char *name);
void   natives_call(const char *proc);        /* runs a procedure of the script: tests */
void   natives_spy(const char *vars);        /* logs what is on the screen, and script variables */

#endif
