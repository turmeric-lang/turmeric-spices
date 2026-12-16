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

/* A Turmeric callback as manifold calls it.  An effect-annotated function
 * parameter -- (fn [float float float] #fx{} float) -- reaches inline C as a
 * fat closure: an int64_t pointing at a box whose first slot is the thunk.
 * The thunk takes the box itself first, then the arguments, doubles as
 * doubles.  TURMANIFOLD_FN3 unpacks one. */
typedef struct {
    void *env;
    double (*fn)(void *, double, double, double);
    int64_t calls; /* see TURMANIFOLD_JOINED */
} turmanifold_fn3;

#define TURMANIFOLD_FN3(f)                                                      \
    ((turmanifold_fn3){.env = (void *)(intptr_t)(f),                            \
                       .fn = *(double (**)(void *, double, double, double))(intptr_t)(f)})

/* The same for (fn [int float float float] #fx{} float). */
typedef struct {
    void *env;
    double (*fn)(void *, int64_t, double, double, double);
    int n;
    int64_t calls; /* see TURMANIFOLD_JOINED */
} turmanifold_fn4;

#define TURMANIFOLD_FN4(f, count)                                               \
    ((turmanifold_fn4){.env = (void *)(intptr_t)(f),                            \
                       .fn = *(double (**)(void *, int64_t, double, double, double))(intptr_t)(f), \
                       .n = (int)(count)})

/* ThreadSanitizer cannot see oneTBB join its workers before a parallel call
 * returns (oneTBB is not instrumented), so it reports the caller's next write
 * to a callback context as racing with a worker's last read.  Under TSan
 * only, each callback does a release increment of `calls` and the caller an
 * acquire load once manifold returns -- the edge TSan was missing.  Other
 * builds pay nothing. */
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define TURMANIFOLD_TSAN 1
#endif
#endif
#if defined(__SANITIZE_THREAD__)
#define TURMANIFOLD_TSAN 1
#endif
#ifdef TURMANIFOLD_TSAN
#define TURMANIFOLD_CALLED(ctxp) __atomic_fetch_add(&(ctxp)->calls, 1, __ATOMIC_RELEASE)
#define TURMANIFOLD_JOINED(ctxp) ((void)__atomic_load_n(&(ctxp)->calls, __ATOMIC_ACQUIRE))
#else
#define TURMANIFOLD_CALLED(ctxp) ((void)0)
#define TURMANIFOLD_JOINED(ctxp) ((void)0)
#endif

/* A ManifoldSdf: calls the turmanifold_fn3 its context points to. */
double turmanifold_sdf_call(double x, double y, double z, void *ctx);

/* manifold_warp's callback: three turmanifold_fn3, one per new coordinate. */
typedef struct {
    turmanifold_fn3 x, y, z;
} turmanifold_warp3;

ManifoldVec3 turmanifold_warp_call(double x, double y, double z, void *ctx);

/* manifold_set_properties' callback: property i of each vertex is the
 * turmanifold_fn4 of (i, x, y, z), for i below its n. */
void turmanifold_props_call(double *new_prop, ManifoldVec3 position, const double *old_prop,
                            void *ctx);

#endif
