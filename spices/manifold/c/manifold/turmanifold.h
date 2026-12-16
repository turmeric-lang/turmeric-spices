/* c/manifold/turmanifold.h -- C helpers for tur-manifold that need a function
 * of their own at file scope (a callback manifold calls back into) or are
 * too long to read well inside an inline-C body.
 *
 * Errors come back as one int64_t, the convention manifold/error's
 * __code->mesh-io-error reads: 0 is success, a positive value is a C errno,
 * and a negative one is a format error, -(pos * 16 + what).
 */
#ifndef TURMANIFOLD_H
#define TURMANIFOLD_H

#include <stdint.h>
#include <manifold/manifoldc.h>

/* The `what` half of a format error; manifold/error has the descriptions. */
#define TURMANIFOLD_NOT_STL 1
#define TURMANIFOLD_STL_SHORT 2
#define TURMANIFOLD_STL_NUMBER 3
#define TURMANIFOLD_STL_FACET 4
#define TURMANIFOLD_TRIS_NOT_TRIPLES 5
#define TURMANIFOLD_TOO_LARGE 6
#define TURMANIFOLD_OBJ_INDEX 7
#define TURMANIFOLD_FORMAT(pos, what) (-((int64_t)(pos) * 16 + (what)))

/* Read a whole STL file, binary or ASCII, merge coinciding vertices and build
 * a solid from it.  On success *out is a fresh, unchecked solid (its status
 * may still be an error) and the result is 0. */
int64_t turmanifold_read_stl(const char *path, ManifoldManifold **out);

/* Write a solid's mesh as binary STL.  On success *ntri is the number of
 * triangles written and the result is 0. */
int64_t turmanifold_write_stl(ManifoldManifold *m, const char *path, int64_t *ntri);

/* Read a whole OBJ file through manifold's reader. */
int64_t turmanifold_read_obj(const char *path, ManifoldManifold **out);

/* Write a solid through manifold's OBJ writer. */
int64_t turmanifold_write_obj(ManifoldManifold *m, const char *path);

#endif
