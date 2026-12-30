/* Prints an ASEQ's sequences and steps: aseqdump <archive.rsc> <id>   (run from the port folder) */
#include "../src/rsc/ne.h"
#include "../src/rsc/aseq.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    ne_archive ar;
    const ne_entry *e;
    void *raw;
    aseq a;
    if (argc < 3 || ne_open(&ar, argv[1]) != 0) { fprintf(stderr, "usage: aseqdump archive id\n"); return 2; }
    e = ne_find(&ar, "ASEQ", (uint16_t)atoi(argv[2]));
    if (!e || !(raw = ne_load(&ar, e)) || aseq_parse(&a, raw, e->length) != 0) { fprintf(stderr, "no ASEQ %s\n", argv[2]); return 1; }
    printf("ASEQ %s: %d sequences, %d cels, %d fps\n", argv[2], a.seq_count, a.cel_count, a.fps);
    for (int s = 0; s < a.seq_count; s++) {
        int rx, ry, n = aseq_step_count(&a, s);
        aseq_seq_reg(&a, s, &rx, &ry);
        printf("seq %d reg (%d,%d), %d steps:", s, rx, ry, n);
        for (int k = 0; k < n; k++) {
            aseq_step st;
            aseq_get_step(&a, s, k, &st);
            if (st.cel >= 0) printf(" %d", st.cel); else printf(" [%d%s%d]", st.cel, st.extra ? ":" : "", st.extra);
        }
        printf("\n");
    }
    return 0;
}
