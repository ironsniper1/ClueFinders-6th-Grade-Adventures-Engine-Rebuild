/* PC test build of the whole game (src/game.c over src/platform/host):
 *   CF6_DATA=../../Data CF6_SHOTS=3000,8000 CF6_END=12000 ./hostrun signin.mps
 * and look at the shot_*.bmp files and the log. CF6_TRACE=1 logs every script event.
 * CF6_STATE=5:2 starts at map state 5 (StartUp.mps's MapState lines) with its activity at level 2.
 * CF6_SPY=ms,ms lists what is on the screen then, and the variables of CF6_VARS=a,b.*
 * CF6_CALL=ms:procedure,... runs procedures of the script then.
 * CF6_OVERLAP=1 lists the pictures that covered each other (overlap.c). The rest is in plat_host.c. */
#include "../src/platform/platform.h"
#include "../src/game.h"
#include "../src/script/natives.h"
#include "overlap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void (*plat_host_frame)(uint32_t now);
static const char *spy_at, *call_at;
static void each_frame(uint32_t now)
{
    while (call_at && *call_at && now >= (uint32_t)atol(call_at)) {
        char proc[64] = "";
        sscanf(call_at, "%*d:%63[^,]", proc);
        printf("cf6: call: %s at %lu ms\n", proc, (unsigned long)now);
        natives_call(proc);
        call_at += strcspn(call_at, ",");
        if (*call_at) call_at++;
    }
    if (getenv("CF6_OVERLAP")) overlap_frame(natives_scene(), now);
    while (spy_at && *spy_at && now >= (uint32_t)atol(spy_at)) {
        printf("cf6: spy: ---- %lu ms\n", (unsigned long)now);
        natives_spy(getenv("CF6_VARS"));
        spy_at += strcspn(spy_at, ",");
        if (*spy_at) spy_at++;
    }
}

int main(int argc, char **argv)
{
    int r;
    vm_trace = getenv("CF6_TRACE") != NULL;
    if (plat_init(argv[0]) != 0) return 1;
    spy_at = getenv("CF6_SPY");
    call_at = getenv("CF6_CALL");
    if (getenv("CF6_OVERLAP") || spy_at || call_at) plat_host_frame = each_frame;
    r = game_run(argc > 1 ? argv[1] : "StartUp.mps");
    plat_shutdown();
    return r;
}
