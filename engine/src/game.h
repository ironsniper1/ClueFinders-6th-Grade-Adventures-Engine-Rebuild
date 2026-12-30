/* The game loop, shared by the PS2 build and the PC test build (tools/hostrun). */
#ifndef CF6_GAME_H
#define CF6_GAME_H

/* Runs scripts/<script> until the platform asks to quit. Returns 0, or nonzero if it could not start. */
int game_run(const char *script);

#endif
