/* Host test for the script VM: runs a compiled scene script (scripts\*.mps) on the PC with every engine
 * class stubbed, then fires the events given on the command line, and reports what the script needed.
 * build: make -f Makefile.host     run: ./mpsrun ../data/scripts/ICLUE1.mps eJoniClicked eChickenManClicked */
#include "../src/script/vm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    void *buf;
    long n;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)n);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
    fclose(f);
    *size = (size_t)n;
    return buf;
}

static void show(vm *v, const char *name)
{
    char tmp[64];
    const value *x = vm_var_get(v, name);
    printf("  %-24s = %s\n", name, x ? val_text(x, tmp, sizeof tmp) : "(unset)");
}

int main(int argc, char **argv)
{
    size_t size;
    void *data;
    vm *v;
    int state;
    static const char *state_names[] = { "running", "yielded", "waiting", "idle", "ended" };

    if (argc < 2) { fprintf(stderr, "usage: mpsrun script.mps [event-procedure ...]\n"); return 2; }
    data = read_file(argv[1], &size);
    if (!data) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
    v = vm_new();
    if (vm_load(v, data, size, argv[1]) != 0) { fprintf(stderr, "not a compiled script: %s\n", argv[1]); return 1; }
    free(data);

    /* run the main thread until it settles; yields resume at once here */
    /* capped: with stubbed objects a polling loop never sees the change it waits for */
    for (int slice = 0; slice < 200; slice++) {
        state = vm_run(v, (uint32_t)slice * 16, 10000);
        if (state == VM_IDLE || state == VM_ENDED) break;
    }
    printf("main thread: %s after %ld instructions\n", state_names[state], vm_get_stats(v)->instructions);

    for (int i = 2; i < argc; i++) {
        long before = vm_get_stats(v)->instructions;
        int r = vm_fire(v, argv[i], NULL);
        printf("event %s: %s, %ld instructions\n", argv[i], r == 0 ? "ran" : "not found",
               vm_get_stats(v)->instructions - before);
    }

    printf("some variables:\n");
    show(v, "kScreenWidth");
    show(v, "kChickenIDs.2");
    show(v, "numChickens");
    show(v, "visit");
    show(v, "joni");
    show(v, "navHotspots.4");
    show(v, "joniClickCtr");
    {
        const vm_stats *s = vm_get_stats(v);
        printf("stats: %ld instructions, %ld native calls, %ld stub calls, %ld errors\n",
               s->instructions, s->native_calls, s->stub_calls, s->errors);
    }
    vm_free(v);
    return 0;
}
