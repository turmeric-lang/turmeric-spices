/* c/manifold/turmanifold.c -- file formats for tur-manifold.  See
 * turmanifold.h for the error convention. */

#include "turmanifold.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Files over this size are refused rather than read whole into memory. */
#define TURMANIFOLD_MAX_FILE ((long)1 << 31)

static int64_t os_error(void) { return errno ? (int64_t)errno : (int64_t)EIO; }

/* Read a whole file into a NUL-terminated buffer the caller frees. */
static int64_t slurp(const char *path, unsigned char **buf, long *size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return os_error();
    if (fseek(fp, 0, SEEK_END) != 0) {
        int64_t e = os_error();
        fclose(fp);
        return e;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        int64_t e = os_error();
        fclose(fp);
        return e;
    }
    if (sz > TURMANIFOLD_MAX_FILE) {
        fclose(fp);
        return TURMANIFOLD_FORMAT(0, TURMANIFOLD_TOO_LARGE);
    }
    rewind(fp);
    unsigned char *b = malloc((size_t)sz + 1);
    size_t got = fread(b, 1, (size_t)sz, fp);
    int64_t e = ferror(fp) ? os_error() : 0;
    fclose(fp);
    if (got != (size_t)sz) {
        free(b);
        return e ? e : EIO;
    }
    b[sz] = 0;
    *buf = b;
    *size = sz;
    return 0;
}

static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void put_le32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v & 0xff);
    p[1] = (unsigned char)((v >> 8) & 0xff);
    p[2] = (unsigned char)((v >> 16) & 0xff);
    p[3] = (unsigned char)((v >> 24) & 0xff);
}

/* Binary STL: an 80-byte header, a little-endian uint32 triangle count, then
 * 50 bytes a triangle (normal, three vertices, a 2-byte attribute). */
static void parse_binary(const unsigned char *buf, uint32_t ntri, float *pos) {
    for (size_t t = 0; t < ntri; t++) {
        const unsigned char *r = buf + 84 + t * 50 + 12; /* skip the normal */
        for (int k = 0; k < 9; k++) {
            uint32_t u = le32(r + 4 * k);
            memcpy(&pos[t * 9 + k], &u, 4);
        }
    }
}

/* ASCII STL: only `vertex x y z` and the `endloop` closing each facet's three
 * vertices matter; the normals and names are not read. */
static int64_t parse_ascii(const char *p, float **pos_out, size_t *ntri_out) {
    float *pos = NULL;
    size_t ntri = 0, cap = 0;
    long line = 1;
    int in_facet = 0;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) {
            if (*p == '\n') line++;
            p++;
        }
        if (!*p) break;
        const char *w = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        size_t wl = (size_t)(p - w);
        if (wl == 6 && strncmp(w, "vertex", 6) == 0) {
            if (in_facet == 3) goto bad_facet;
            if (in_facet == 0) {
                if (ntri == cap) {
                    cap = cap ? cap * 2 : 64;
                    pos = realloc(pos, cap * 9 * sizeof *pos);
                }
                ntri++;
            }
            for (int k = 0; k < 3; k++) {
                while (*p == ' ' || *p == '\t' || *p == '\r') p++;
                char *end = NULL;
                float f = strtof(p, &end);
                if (end == p) {
                    free(pos);
                    return TURMANIFOLD_FORMAT(line, TURMANIFOLD_STL_NUMBER);
                }
                pos[(ntri - 1) * 9 + (size_t)in_facet * 3 + (size_t)k] = f;
                p = end;
            }
            in_facet++;
        } else if (wl == 7 && strncmp(w, "endloop", 7) == 0) {
            if (in_facet != 3) goto bad_facet;
            in_facet = 0;
        }
    }
    if (in_facet != 0) goto bad_facet;
    *pos_out = pos;
    *ntri_out = ntri;
    return 0;
bad_facet:
    free(pos);
    return TURMANIFOLD_FORMAT(line, TURMANIFOLD_STL_FACET);
}

int64_t turmanifold_read_stl(const char *path, ManifoldManifold **out) {
    unsigned char *buf = NULL;
    long sz = 0;
    int64_t e = slurp(path, &buf, &sz);
    if (e) return e;

    float *pos = NULL; /* 9 floats per triangle */
    size_t ntri = 0;
    uint32_t claimed = sz >= 84 ? le32(buf + 80) : 0;
    /* Binary is decided by the size adding up, because some binary files
     * also open their header with "solid". */
    if (sz >= 84 && (uint64_t)84 + (uint64_t)claimed * 50 == (uint64_t)sz) {
        ntri = claimed;
        pos = malloc((ntri ? ntri : 1) * 9 * sizeof *pos);
        parse_binary(buf, claimed, pos);
    } else {
        const char *c = (const char *)buf;
        while (*c && isspace((unsigned char)*c)) c++;
        if (strncmp(c, "solid", 5) != 0) {
            free(buf);
            /* More triangles claimed than the file holds: a cut-off binary
             * STL.  Anything else is not STL at all. */
            if (sz >= 84 && (uint64_t)84 + (uint64_t)claimed * 50 > (uint64_t)sz)
                return TURMANIFOLD_FORMAT(sz, TURMANIFOLD_STL_SHORT);
            return TURMANIFOLD_FORMAT(0, TURMANIFOLD_NOT_STL);
        }
        e = parse_ascii(c, &pos, &ntri);
        if (e) {
            free(buf);
            return e;
        }
    }
    free(buf);

    /* A triangle soup: every triangle its own three vertices.  Merging joins
     * the ones that coincide, which is what makes it a closed solid. */
    uint32_t *tv = malloc((ntri ? ntri : 1) * 3 * sizeof *tv);
    for (size_t i = 0; i < ntri * 3; i++) tv[i] = (uint32_t)i;
    float none = 0.0f;
    ManifoldMeshGL *soup =
        manifold_meshgl(manifold_alloc_meshgl(), pos ? pos : &none, ntri * 3, 3, tv, ntri);
    free(pos);
    free(tv);
    ManifoldMeshGL *merged = manifold_meshgl_merge(manifold_alloc_meshgl(), soup);
    manifold_delete_meshgl(soup);
    *out = manifold_of_meshgl(manifold_alloc_manifold(), merged);
    manifold_delete_meshgl(merged);
    return 0;
}

int64_t turmanifold_write_stl(ManifoldManifold *m, const char *path, int64_t *ntri) {
    ManifoldMeshGL *g = manifold_get_meshgl(manifold_alloc_meshgl(), m);
    size_t np = manifold_meshgl_num_prop(g);
    size_t nt = manifold_meshgl_num_tri(g);
    size_t pl = manifold_meshgl_vert_properties_length(g);
    float *pr = malloc((pl ? pl : 1) * sizeof *pr);
    uint32_t *tv = malloc((nt ? nt * 3 : 1) * sizeof *tv);
    if (pl) manifold_meshgl_vert_properties(pr, g);
    if (nt) manifold_meshgl_tri_verts(tv, g);
    manifold_delete_meshgl(g);

    FILE *fp = fopen(path, "wb");
    if (!fp) {
        int64_t e = os_error();
        free(pr);
        free(tv);
        return e;
    }
    unsigned char hdr[84];
    memset(hdr, 0, sizeof hdr);
    memcpy(hdr, "binary STL written by tur-manifold", 34);
    put_le32(hdr + 80, (uint32_t)nt);
    fwrite(hdr, 1, sizeof hdr, fp);
    for (size_t t = 0; t < nt; t++) {
        const float *a = pr + (size_t)tv[3 * t] * np;
        const float *b = pr + (size_t)tv[3 * t + 1] * np;
        const float *c = pr + (size_t)tv[3 * t + 2] * np;
        float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        float v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        float n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
                      u[0] * v[1] - u[1] * v[0]};
        float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len > 0.0f) {
            n[0] /= len;
            n[1] /= len;
            n[2] /= len;
        }
        float rec[12] = {n[0], n[1], n[2], a[0], a[1], a[2],
                         b[0], b[1], b[2], c[0], c[1], c[2]};
        unsigned char rowbuf[50];
        for (int k = 0; k < 12; k++) {
            uint32_t w;
            memcpy(&w, &rec[k], 4);
            put_le32(rowbuf + 4 * k, w);
        }
        rowbuf[48] = rowbuf[49] = 0;
        fwrite(rowbuf, 1, sizeof rowbuf, fp);
    }
    free(pr);
    free(tv);
    int64_t e = ferror(fp) ? os_error() : 0;
    if (fclose(fp) != 0 && !e) e = os_error();
    if (e) return e;
    *ntri = (int64_t)nt;
    return 0;
}

/* manifold's OBJ reader turns face indices into ints with std::stoi, which
 * throws -- and so aborts the program, since the C API catches nothing -- on
 * one that does not fit.  Refuse such a file up front: the 1-based line of
 * the first `f` line holding a run of more than 9 digits, or 0. */
static long obj_oversized_index(const char *p) {
    long line = 1;
    while (*p) {
        const char *q = p;
        while (*q == ' ' || *q == '\t') q++;
        int face = q[0] == 'f' && (q[1] == ' ' || q[1] == '\t');
        int digits = 0;
        for (; *q && *q != '\n'; q++) {
            if (isdigit((unsigned char)*q)) {
                if (face && ++digits > 9) return line;
            } else {
                digits = 0;
            }
        }
        if (!*q) break;
        p = q + 1;
        line++;
    }
    return 0;
}

int64_t turmanifold_read_obj(const char *path, ManifoldManifold **out) {
    unsigned char *buf = NULL;
    long sz = 0;
    int64_t e = slurp(path, &buf, &sz);
    if (e) return e;
    long bad = obj_oversized_index((const char *)buf);
    if (bad) {
        free(buf);
        return TURMANIFOLD_FORMAT(bad, TURMANIFOLD_OBJ_INDEX);
    }
    *out = manifold_read_obj(manifold_alloc_manifold(), (char *)buf);
    free(buf);
    return 0;
}

static void obj_sink(char *text, void *arg) { fputs(text, (FILE *)arg); }

int64_t turmanifold_write_obj(ManifoldManifold *m, const char *path) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return os_error();
    manifold_write_obj(m, obj_sink, fp);
    int64_t e = ferror(fp) ? os_error() : 0;
    if (fclose(fp) != 0 && !e) e = os_error();
    return e;
}

/* ---- callbacks ------------------------------------------------------------
 * Under MANIFOLD_PAR these may run on oneTBB worker threads, several at once:
 * level-set-par, warp and set-properties do.  They only read their context,
 * but for the TSan-only counter in turmanifold.h. */

double turmanifold_sdf_call(double x, double y, double z, void *ctx) {
    turmanifold_fn3 *f = ctx;
    double r = f->fn(f->env, x, y, z);
    TURMANIFOLD_CALLED(f);
    return r;
}

ManifoldVec3 turmanifold_warp_call(double x, double y, double z, void *ctx) {
    turmanifold_warp3 *w = ctx;
    ManifoldVec3 r;
    r.x = w->x.fn(w->x.env, x, y, z);
    r.y = w->y.fn(w->y.env, x, y, z);
    r.z = w->z.fn(w->z.env, x, y, z);
    TURMANIFOLD_CALLED(&w->x);
    return r;
}

void turmanifold_props_call(double *new_prop, ManifoldVec3 position, const double *old_prop,
                            void *ctx) {
    turmanifold_fn4 *f = ctx;
    (void)old_prop;
    for (int i = 0; i < f->n; i++)
        new_prop[i] = f->fn(f->env, (int64_t)i, position.x, position.y, position.z);
    TURMANIFOLD_CALLED(f);
}
