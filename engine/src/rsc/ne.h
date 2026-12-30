/* Reader for the game's resource archives (RSC\*.RSC): 16-bit Windows NE resource DLLs.
 * Port of the engine's OMResMgr / rsc_* file side (decomp: rsc_OpenFileDLL16 @ 00476e10, rsc_FindResource @ 004770b0). */
#ifndef CF6_NE_H
#define CF6_NE_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    char     type[16];  /* "ASEQ", "WAVE", "RRGB" ...; numeric types as "#<n>" */
    uint16_t id;        /* numeric id (named ids are skipped: the game uses numbers) */
    uint32_t offset;
    uint32_t length;
} ne_entry;

typedef struct {
    FILE     *f;
    ne_entry *entries;
    int       count;
} ne_archive;

int  ne_open(ne_archive *a, const char *path);   /* 0 on success */
void ne_close(ne_archive *a);
const ne_entry *ne_find(const ne_archive *a, const char *type, uint16_t id);
const ne_entry *ne_nth(const ne_archive *a, const char *type, int n); /* n-th resource of a type, or NULL */
void *ne_load(const ne_archive *a, const ne_entry *e);  /* malloc'd copy, free() it */

#endif
