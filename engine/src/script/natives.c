/* The engine's script classes and commands for ClueFinders 6th Grade, over src/engine. One unit in parts, so that they
 * can share their insides without a header for each. The names in [brackets] are the decompiled original's. */
#include "natives.h"
#include "../rsc/files.h"
#include "../rsc/ne.h"
#include "../rsc/aseq.h"
#include "../engine/anim.h"
#include "../engine/mixer.h"
#include "../engine/soundbank.h"
#include "../engine/nfnt.h"
#include "../engine/movie.h"
#include <dirent.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "cf6/core.c"
#include "cf6/animation.c"
#include "cf6/sound.c"
#include "cf6/input.c"
#include "cf6/text.c"
#include "cf6/group.c"
#include "cf6/actions.c"
#include "cf6/dialog.c"
#include "cf6/ledger.c"
#include "cf6/dataset.c"
#include "cf6/puzzles.c"
#include "cf6/frame.c"
