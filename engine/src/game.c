/* The game loop: a scene script (Scripts\*.mps) run by the VM, with the engine classes of
 * script/natives.c drawing and sounding the scene.
 * It is the port of WinMain / startup_Main (decomp: WinMain): the game starts
 * with STARTUP.MPS, which relays to the sign-in screen. Any other scene can be started for a test. */
#include "game.h"
#include "platform/platform.h"
#include "engine/mixer.h"
#include "rsc/files.h"
#include "script/vm.h"
#include "script/natives.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void log_line(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    printf("cf6: %s", buf);
}

static void *read_all(const char *path, size_t *size)
{
    FILE *f = file_open(path);
    void *buf = NULL;
    long n;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0) {
        buf = malloc((size_t)n);
        if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
        *size = (size_t)n;
    }
    fclose(f);
    return buf;
}

/* load scripts\<name> and run its main thread until it waits; 0 on success */
static int start_script(vm *v, const char *name)
{
    static const char *const state_names[] = { "running", "yielded", "waiting", "idle", "ended" };
    char path[300];
    size_t size = 0;
    void *data;
    uint32_t now = plat_ticks_ms();
    int st;

    snprintf(path, sizeof path, "%sScripts/%s", plat_data_root(), name);
    data = read_all(path, &size);
    if (!data || vm_load(v, data, size, name) != 0) {
        log_line("cannot load %s\n", path);
        free(data);
        return -1;
    }
    free(data);
    natives_set_time(now);
    st = vm_run(v, now, 200000);
    log_line("%s: main thread %s after %ld instructions\n", name, state_names[st], vm_get_stats(v)->instructions);
    vm_dispatch_events(v);
    return 0;
}

int game_run(const char *script)
{
    vm *v;
    plat_pointer p;
    int frames = 0;
    uint32_t now, stats_ms;
    unsigned long audio_at_stats = 0;
    uint32_t work_ms = 0, slow[4] = { 0 };  /* for the log: all frames' work, and the slowest one's parts */

    if (mixer_init() != 0) log_line("mixer has no audio output\n");
    vm_log = log_line;
    v = vm_new();
    natives_init(v);
    {
        uint32_t seed = plat_seed();
        if (seed) {
            vm_seed(seed);
            natives_seed(seed ^ 0x5bd1e995u);
            log_line("random numbers start at %lu\n", (unsigned long)seed);
        }
    }
    if (strcasecmp(script, "StartUp.mps") != 0 || getenv("CF6_STATE")) {
        /* a test: StartUp.mps describes the map, then the game begins somewhere else */
        const char *e = getenv("CF6_STATE"), *at = NULL;
        int state = 0, level = 0, practice = 0;
        if (start_script(v, "StartUp.mps") != 0) return 1;
        natives_end_scene();
        if (e && sscanf(e, "%d:%d:%d", &state, &level, &practice) >= 1) at = natives_test_state(state, level, practice);
        if (at) script = at;
        if (at) log_line("map state %d: %s\n", state, at);
        vm_clear_relay(v);
    }

    if (start_script(v, script) != 0) return 1;
    now = plat_ticks_ms();
    stats_ms = now + 5000;
    for (;;) {
        uint32_t t_sound, t_draw, t_end;
        now = plat_ticks_ms();
        natives_set_time(now);
        plat_poll_input(&p);
        if (p.quit > 1) break;
        if (p.quit) natives_close();

        /* the main thread (after "yield" or "wait"), then clicks, the engine, and the events they raised */
        vm_run(v, now, 20000);
        natives_pointer(&p);
        natives_update(now);
        vm_dispatch_events(v);
        if (vm_quit_wanted(v) || natives_quit_wanted()) { log_line("the script quit the game\n"); break; }
        if (vm_relay_target(v)) {
            /* yThread_ServiceAll applies a pending relay after the threads ran: YThread::set kills this
             * script (its heap and objects) and compiles the named one */
            char next[64];
            snprintf(next, sizeof next, "%s", vm_relay_target(v));
            log_line("relay to %s\n", next);
            natives_end_scene();
            if (start_script(v, next) != 0) {
                log_line("%s did not load: the screen stays as it is\n", next);
            }
            continue;
        }

        t_sound = plat_ticks_ms();
        mixer_update();
        t_draw = plat_ticks_ms();
        natives_render(plat_framebuffer());
        t_end = plat_ticks_ms();
        work_ms += t_end - now;
        if (t_end - now > slow[0]) {
            slow[0] = t_end - now; slow[1] = t_sound - now; slow[2] = t_draw - t_sound; slow[3] = t_end - t_draw;
        }

        natives_draw_notice(plat_framebuffer());
        natives_draw_cursor(plat_framebuffer(), &p);
        plat_present();
        frames++;
        if ((int32_t)(now - stats_ms) >= 0) {
            unsigned long a = mixer_frames_written();
            const vm_stats *s = vm_get_stats(v);
            log_line("%d frames, %lu audio frames in 5 s; script: %ld instructions, %ld native calls, %ld stubbed, %ld errors\n",
                     frames, a - audio_at_stats, s->instructions, s->native_calls, s->stub_calls, s->errors);
            log_line("work per frame: %lu/100 ms on average, slowest %lu ms (engine %lu, sound %lu, drawing %lu)\n",
                     (unsigned long)(work_ms * 100 / (uint32_t)frames), (unsigned long)slow[0], (unsigned long)slow[1],
                     (unsigned long)slow[2], (unsigned long)slow[3]);
            work_ms = 0;
            memset(slow, 0, sizeof slow);
            audio_at_stats = a;
            stats_ms = now + 5000;
            frames = 0;
        }
    }
    natives_end_scene();
    vm_free(v);
    return 0;
}
