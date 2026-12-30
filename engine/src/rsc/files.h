/* Opening the game's files wherever they lie: a PS2 disc, a FAT or exFAT stick, a PS2-formatted hard disk (whose
 * names tell upper from lower case), a network share. */
#ifndef CF6_FILES_H
#define CF6_FILES_H

#include <stdio.h>

/* For reading, without stdio's buffer: each read goes straight to its place, not in 1 KB pieces (a trip to the IOP
 * each). Tries the name as given, then in capitals. path has '/' between folders. NULL if there is no such file. */
FILE *file_open(const char *path);

#endif
