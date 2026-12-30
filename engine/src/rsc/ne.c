#include "ne.h"
#include "files.h"
#include <stdlib.h>
#include <string.h>

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

int ne_open(ne_archive *a, const char *path)
{
    uint8_t mz[64], hdr[64];
    uint8_t *rt = NULL;
    uint32_t ne;
    long rt_off, rt_len;
    int cap = 0;

    memset(a, 0, sizeof *a);
    a->f = file_open(path);
    if (!a->f) return -1;
    if (fread(mz, 1, 64, a->f) != 64 || mz[0] != 'M' || mz[1] != 'Z') goto fail;
    ne = u32(mz + 0x3c);
    if (fseek(a->f, (long)ne, SEEK_SET) != 0 || fread(hdr, 1, 64, a->f) != 64 || hdr[0] != 'N' || hdr[1] != 'E') goto fail;

    /* the resource table runs from +0x24 up to the resident-name table at +0x26 */
    rt_off = (long)ne + u16(hdr + 0x24);
    rt_len = (long)u16(hdr + 0x26) - u16(hdr + 0x24);
    if (rt_len < 4) goto fail;
    rt = malloc((size_t)rt_len);
    if (!rt || fseek(a->f, rt_off, SEEK_SET) != 0 || fread(rt, 1, (size_t)rt_len, a->f) != (size_t)rt_len) goto fail;

    {
        unsigned shift = u16(rt);
        long p = 2;
        while (p + 8 <= rt_len) {
            uint16_t type_id = u16(rt + p), n = u16(rt + p + 2);
            char tname[16];
            if (type_id == 0) break;
            if (type_id & 0x8000) {
                snprintf(tname, sizeof tname, "#%u", type_id & 0x7fff);
            } else {
                unsigned len = (type_id < rt_len) ? rt[type_id] : 0;
                if (len > sizeof tname - 1) len = sizeof tname - 1;
                memcpy(tname, rt + type_id + 1, len);
                tname[len] = 0;
            }
            p += 8;
            for (unsigned i = 0; i < n && p + 12 <= rt_len; i++, p += 12) {
                uint16_t rid = u16(rt + p + 6);
                if (!(rid & 0x8000)) continue;
                if (a->count == cap) {
                    cap = cap ? cap * 2 : 256;
                    ne_entry *grown = realloc(a->entries, (size_t)cap * sizeof *grown);
                    if (!grown) goto fail;
                    a->entries = grown;
                }
                ne_entry *e = &a->entries[a->count++];
                strcpy(e->type, tname);
                e->id = rid & 0x7fff;
                e->offset = (uint32_t)u16(rt + p) << shift;
                e->length = (uint32_t)u16(rt + p + 2) << shift;
            }
        }
    }
    free(rt);
    rt = NULL;

    /* The game's types are numeric (0xFF01 ...); a NAMETABLE (type 15) maps them to names such as ASEQ.
     * Entry: u16 size, u16 type ordinal, u16 id ordinal, type name NUL, id name NUL. */
    {
        const ne_entry *nt = ne_find(a, "#15", 1);
        uint8_t *n = nt ? ne_load(a, nt) : NULL;
        size_t p = 0;
        while (n && p + 7 <= nt->length) {
            unsigned sz = u16(n + p);
            char num[16], name[16];
            size_t s = p + 6, k = 0;
            if (sz < 7) break;
            snprintf(num, sizeof num, "#%u", u16(n + p + 2) & 0x7fff);
            while (s < nt->length && n[s] && k < sizeof name - 1) name[k++] = (char)n[s++];
            name[k] = 0;
            if (k)
                for (int i = 0; i < a->count; i++)
                    if (strcmp(a->entries[i].type, num) == 0) strcpy(a->entries[i].type, name);
            p += sz;
        }
        free(n);
    }
    return 0;

fail:
    free(rt);
    ne_close(a);
    return -1;
}

void ne_close(ne_archive *a)
{
    if (a->f) fclose(a->f);
    free(a->entries);
    memset(a, 0, sizeof *a);
}

const ne_entry *ne_find(const ne_archive *a, const char *type, uint16_t id)
{
    for (int i = 0; i < a->count; i++)
        if (a->entries[i].id == id && strcmp(a->entries[i].type, type) == 0) return &a->entries[i];
    return NULL;
}

const ne_entry *ne_nth(const ne_archive *a, const char *type, int n)
{
    for (int i = 0; i < a->count; i++)
        if (strcmp(a->entries[i].type, type) == 0 && n-- == 0) return &a->entries[i];
    return NULL;
}

void *ne_load(const ne_archive *a, const ne_entry *e)
{
    void *buf = malloc(e->length ? e->length : 1);
    if (!buf) return NULL;
    if (fseek(a->f, (long)e->offset, SEEK_SET) != 0 || fread(buf, 1, e->length, a->f) != e->length) {
        free(buf);
        return NULL;
    }
    return buf;
}
