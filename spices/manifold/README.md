# tur-manifold

Solid modeling for Turmeric: constructive solid geometry on meshes that are
guaranteed to stay manifold (watertight, no self-intersections), wrapping
[Manifold](https://github.com/elalish/manifold) through its C API.

> **Status: 1.0.0.** Primitives, booleans, transforms, hulls, splits,
> Minkowski sums, refinement and smoothing, queries and ray casts, batch
> operations, typed errors, meshes, STL and OBJ files, 2D cross-sections with
> extrude, revolve, slice and project, level sets, warps, per-vertex
> properties, and progress and cancellation. Built and tested on Linux x86-64
> and macOS arm64; Windows and Linux arm64 are untested. To see a solid, use
> [tur-manifold-raylib](../manifold-raylib/). The
> [guide](../../docs/guides/manifold-guide.md) walks a part end to end.

## Install

No version of this spice is tagged yet, because no released `tur` can build
it (see below). Until one is, depend on a checkout by path:

```turmeric no-check
:spices {
  "manifold" {:path "../turmeric-spices/spices/manifold"}
}
```

`tur fetch` builds Manifold v3.5.5, the Clipper2 commit it pins and oneTBB
v2022.3.0 from source and links all three statically. That needs a C++17
compiler, CMake 3.20 or newer, git, and network access at fetch time. A cold
build takes about 3 minutes 45 seconds and leaves roughly 535 MB under
`cmake/build/`. `tur fetch` compiles one file at a time unless told otherwise;
`CMAKE_BUILD_PARALLEL_LEVEL=4 tur fetch` brings it to about 65 seconds on four
cores.

Most of that is oneTBB, the parallel backend (see "Threading"). Measured
2026-12-15 on eight cores, a Release build of Manifold's C library took 19
seconds and 117 MB with it and 10 seconds and 25 MB without. The spice keeps
it: a large boolean then uses every core. A project cannot turn it off for a
dependency today; `:cmake-deps` options belong to the spice that declares them.

It needs a `tur` newer than v0.73.0, which today means one built from
turmeric `main`. v0.73.0 and earlier do not put the C++ runtime or oneTBB on
the link line, so the first program fails to link on undefined symbols,
`operator new` among them.

## Quick start

A plate with a hole through it:

```turmeric
(import manifold/solid :refer [cube cylinder difference volume genus solid-free])

(let [plate (difference (cube 4.5 2.5 0.5 true)
                        (cylinder 1.5 0.75 0.75 48 true))
      v (volume plate)
      g (genus plate)]
  (solid-free plate)
  (println v)
  (println g))
```

```sweet-exp
#lang sweet-exp
import manifold/solid :refer [cube cylinder difference volume genus solid-free]

let [plate difference(cube(4.5 2.5 0.5 true)
                      cylinder(1.5 0.75 0.75 48 true))
     v volume(plate)
     g genus(plate)]
  solid-free(plate)
  println(v)
  println(g)
```

This prints `4.74395` and `1`: the plate's 5.625 less the 48-sided cylinder
drilled out of it, and one handle.

## Ownership

Manifold solids are immutable -- every operation makes a new one -- and each
one is a C++ object that has to be deleted. `Solid` is a `^linear` handle, so
the compiler checks that every solid you bind is consumed exactly once.

| Kind | Functions | What happens to a `Solid` argument |
|---|---|---|
| Constructors | `cube` `cylinder` `sphere` `tetrahedron` `empty-solid` | none taken; returns a fresh one |
| Operations | `union` `difference` `intersection` `translate` `rotate` `scale` `mirror` `transform` `hull` `minkowski-sum` `refine` `smooth-out` `calculate-normals` `decompose` ... | **consumed**; returns a fresh one |
| Splits | `split` `split-by-plane` | **consumed**; returns a `SolidPair` |
| Queries | `volume` `surface-area` `genus` `num-vert` `num-edge` `num-tri` `empty?` `solid-status` `solid-ok?` `bounding-box` `min-gap` `ray-cast` ... | borrowed |
| Copy | `solid-copy` | borrowed; returns a second handle |
| Check | `solid-check` | consumed; handed back in `Ok`, or freed and the error returned |
| To a mesh, to a file | `solid->mesh` `write-stl` `write-obj` | borrowed |
| Release | `solid-free` | consumed |

Operations consume their operands so that an expression can nest: in
`(difference (cube ...) (cylinder ...))` neither operand has a name, and
`difference` is what frees them. Only the outermost result needs a binding and
a `solid-free`.

Since an operation uses up its operand, give it a copy when the solid is
needed again. `solid-copy` shares the geometry, so it costs a reference, not a
mesh:

```turmeric
(let [a (cube 1.5 1.5 1.5 false)
      both (union (solid-copy a) (translate (solid-copy a) 2.5 0.0 0.0))]
  (solid-free a)
  both)
```

```sweet-exp
let [a cube(1.5 1.5 1.5 false)
     both union(solid-copy(a) translate(solid-copy(a) 2.5 0.0 0.0))]
  solid-free(a)
  both
```

`with-solid` binds a solid for a body and frees it afterwards:

```turmeric
(with-solid [d (difference (cube 2.5 2.5 2.5 true) (sphere 1.5 48))]
  (volume d))
```

```sweet-exp
with-solid [d difference(cube(2.5 2.5 2.5 true) sphere(1.5 48))]
  volume(d)
```

### Loops

A loop can accumulate into a `^mut` solid. `union` consumes the old value and
`set!` puts the result in its place, so the binding holds exactly one solid
before and after every iteration:

```turmeric
(let [^mut acc (empty-solid)
      ^mut x   0.0]
  (while (< x 9.0)
    (set! acc (union acc (translate (cube 1.5 1.5 1.5 false) x 0.0 0.0)))
    (set! x (+ x 2.5)))
  acc)
```

```sweet-exp
let [^mut acc empty-solid()
     ^mut x   0.0]
  while {x < 9.0}
    set!(acc union(acc translate(cube(1.5 1.5 1.5 false) x 0.0 0.0)))
    set!(x {x + 2.5})
  acc
```

The new value has to use up the old one in its own expression. Assigning over
a solid that is still live -- `(set! acc (cube 1.5 1.5 1.5 false))` -- would
orphan it, and is rejected.

A `SolidVec` holds a list of solids instead. `solid-vec-push!` borrows the
vector and consumes the solid, and one batch operation consumes the vector:

```turmeric
(let [parts  (solid-vec-new)
      ^mut x 0.0]
  (while (< x 9.0)
    (solid-vec-push! parts (translate (cube 1.5 1.5 1.5 false) x 0.0 0.0))
    (set! x (+ x 2.5)))
  (hull-all parts))
```

```sweet-exp
let [parts  solid-vec-new()
     ^mut x 0.0]
  while {x < 9.0}
    solid-vec-push!(parts translate(cube(1.5 1.5 1.5 false) x 0.0 0.0))
    set!(x {x + 2.5})
  hull-all(parts)
```

`union-all`, `intersection-all` and `hull-all` consume the vector;
`solid-vec-free` releases one you decide not to use. `decompose` returns one.

### What the compiler catches

Each of these is a compile error, pinned by a fixture under `errors/`:

| Mistake | Diagnostic |
|---|---|
| A bound solid or vector that is never consumed | `TUR-E0100` |
| Using a solid after `solid-free`, or after an operation took it | `TUR-E0101` |
| Passing one handle as both operands, `(union a a)` | `TUR-E0101` |
| Consuming a solid in one branch of an `if` but not the other | `TUR-E0104` |
| Freeing a solid inside a function that only borrowed it | `TUR-E0109` |
| An operation written as a statement, its result bound to nothing | `TUR-E0100` |
| `set!` over a solid that has not been consumed | `TUR-E0100` |
| A temporary handed straight to a query, `(volume (cube ...))` | `TUR-E0100` |
| A `Solid` field in a struct that is not `^linear` | `TUR-E0100` |
| A vector literal of solids, `[(cube ...) (sphere ...)]` | `TUR-E0110` |
| An `(Option Solid)` bound and dropped | `TUR-E0100` |

### What the checker does not catch

One shape still compiles and leaks: solids pushed into a stdlib vector whose
type the compiler infers, `(let [v (vec-new)] (vec-push! v (cube ...)) ...)`.
Written with its type, `(let [v : (Vec Solid) (vec-new)] ...)`, the same code
is `TUR-E0110`. Use a `SolidVec`, which is what the batch operations take
anyway. turmeric tracks this as
`docs/reported/linear-value-pushed-into-inferred-vec-is-not-checked.md`.

The spice's own tests run under LeakSanitizer in CI (`TUR_SANITIZE_PROGRAMS=1`).
Doing the same in your project is the practical guard against what the checker
misses.

## Errors

Manifold does not fail an operation. When it cannot build a solid -- a
negative edge length, a mesh that is not manifold, a cancelled job -- it
returns an empty solid that records why, and every later operation on it
passes the reason along. `solid-status` reads the reason as an
`(Option SolidError)`, and `solid-check` turns a solid into a `Result`:

```turmeric
(match (solid-check (difference (cube 2.5 2.5 2.5 true) (sphere 1.5 48)))
  (Ok d)  (let [v (volume d)]
            (solid-free d)
            v)
  (Err e) (do (println (error-name e))
              0.0))
```

```sweet-exp
(match solid-check(difference(cube(2.5 2.5 2.5 true) sphere(1.5 48)))
  (Ok d)  (let [v volume(d)]
            solid-free(d)
            v)
  (Err e) (do println(error-name(e))
              0.0))
```

On the `Err` path `solid-check` has already freed the empty solid, so each
path leaves exactly one thing to consume. Both functions force Manifold's lazy
evaluation (see "Threading"), so they are where a long chain of booleans
spends its time. `SolidError` and `error-name` live in `manifold/error`.

## More operations

| Group | Functions |
|---|---|
| Splits | `split` (inside and outside a cutter), `split-by-plane`, `trim-by-plane` |
| Minkowski | `minkowski-sum`, `minkowski-difference` |
| Hulls | `hull`, `hull-all`, `hull-points` (an `F64Vec` of x y z triples) |
| Transforms | `translate` `rotate` `scale` `mirror`, and `transform` with an `Affine3` |
| Composition | `compose` (no boolean, for parts known to be apart), `decompose`, `as-original`, `original-id` |
| Refinement | `refine`, `refine-to-length`, `refine-to-tolerance`, `simplify`, `set-tolerance` |
| Smoothing | `smooth-out`, then a `refine`: the surface curves only when it is refined |
| Properties | `calculate-normals` (a renderer's vertex normals), `smooth-by-normals`, `calculate-curvature`, `num-prop`, `num-prop-vert` |
| Queries | `bounding-box` (a `Box3`), `epsilon`, `tolerance`, `min-gap` |
| Rays | `ray-cast` returns a linear `RayHits`, nearest first: `ray-hits-len`, `ray-hit`, `ray-hits-free` |
| Circle quality (`manifold/quality`) | `set-circular-segments!` and friends: what a segment count of 0 means |

A split returns both halves in a linear `SolidPair`. Take it apart with
`match`; reading one field would drop the other, and is `TUR-E0100`:

```turmeric
(match (split-by-plane (cube 2.5 2.5 2.5 true) 0.0 0.0 1.0 0.25)
  (SolidPair top bottom) (do (solid-free bottom)
                             top))
```

```sweet-exp
(match split-by-plane(cube(2.5 2.5 2.5 true) 0.0 0.0 1.0 0.25)
  (SolidPair top bottom) (do solid-free(bottom)
                             top))
```

After `calculate-normals`, `solid->mesh` hands out a normal with every
vertex, turned to match every transform applied since; that is what a
renderer wants. The circle-quality settings are process-wide state inside
manifold: change them before building, not while another thread builds.

## 2D: cross-sections

Most parts are easiest to draw in 2D and then extrude or revolve.
`manifold/cross-section` has the 2D counterpart of a `Solid`, a linear
`CrossSection`, owned the same way: operations consume, queries borrow,
`section-free` or `with-section` releases. Where a 2D operation has a 3D twin
it carries a `section-` prefix (`section-union`, `section-translate`), so the
two modules can be imported together. An alias such as `cs` reads well; refer
`with-section` by name, since a macro is not reached through an alias:

```turmeric
(import manifold/cross-section :as cs :refer [with-section])
(import manifold/extrude :refer [extrude-linear revolve])

(let [plate (extrude-linear (cs/section-difference (cs/square 4.5 2.5 true)
                                           (cs/circle 0.75 48))
                            0.5)
      ring  (revolve (cs/section-translate (cs/circle 0.25 32) 1.5 0.0) 64 360.0)]
  (union plate ring))
```

```sweet-exp
import manifold/cross-section :as cs :refer [with-section]
import manifold/extrude :refer [extrude-linear revolve]

let [plate extrude-linear(cs/section-difference(cs/square(4.5 2.5 true)
                                        cs/circle(0.75 48))
                          0.5)
     ring  revolve(cs/section-translate(cs/circle(0.25 32) 1.5 0.0) 64 360.0)]
  union(plate ring)
```

| Kind | Functions |
|---|---|
| Constructors | `square` `circle` `polygon` `polygons` `empty-section` |
| Operations (consume) | `section-union` `section-difference` `section-intersection` `section-hull` `section-translate` `section-rotate` `section-scale` `section-mirror` `section-simplify` `offset` |
| Queries (borrow) | `area` `section-num-vert` `num-contour` `section-empty?` `bounds` `contour-points` `contour-counts` |
| Lists | `section-vec-new` `section-vec-push!` `section-vec-get` `section-vec-len` `section-vec-free` `section-union-all` `section-hull-all` `section-decompose` |
| To and from 3D (`manifold/extrude`) | `extrude` `extrude-linear` `revolve` consume a section; `slice` `project` borrow a solid |

Points go in and out as an `F64Vec` of x y pairs. `polygon` takes one
contour; `polygons` takes several plus an `I64Vec` of their point counts, for
outlines with holes. Which side of a contour is inside is a `FillRule`:
under `(FillPositive)`, the one manifold uses itself, counter-clockwise
contours fill and clockwise ones cut holes. `offset` grows or shrinks a
region, turning corners by a `JoinType` -- `(JoinRound)`, `(JoinMiter)`,
`(JoinSquare)` or `(JoinBevel)`.

A twisted `extrude` builds each layer's sides from flat triangles, so its
volume overshoots the untwisted prism's by roughly 1 / `slices`: give a
large twist more slices.

## Shapes from functions

`manifold/sdf` builds a solid from a function of position:

```turmeric
(import manifold/sdf :refer [level-set])
(load "stdlib/math.tur")   ; sqrt

(let [r 1.5]
  (level-set (fn [x : float y : float z : float] : float
               (- r (sqrt (+ (* x x) (+ (* y y) (* z z))))))
             (Box3 -2.0 -2.0 -2.0 2.0 2.0 2.0)
             0.05
             0.0
             (None)))
```

```sweet-exp
import manifold/sdf :refer [level-set]
load "stdlib/math.tur"   ; sqrt

let [r 1.5]
  level-set (fn [x : float y : float z : float] : float
              {r - sqrt({{x * x} + {{y * y} + {z * z}}})})
            Box3(-2.0 -2.0 -2.0 2.0 2.0 2.0)
            0.05
            0.0
            None()
```

The function is **positive inside** the solid and negative outside -- the
reverse of the usual signed-distance convention -- so a sphere of radius `r`
is `r` minus the distance from the origin. The other arguments are the box to
sample, the grid spacing (roughly the longest triangle edge), the level to
draw the surface at, and a tolerance: `(Some t)` to pull each vertex within
`t` of the true surface, `(None)` to interpolate.

| Function | Calls its function(s) |
|---|---|
| `level-set` | on the calling thread |
| `level-set-par` | on manifold's oneTBB worker threads, several at once |
| `warp` | one function per new coordinate, `(fn [x y z] new-x)` and so on; worker threads |
| `set-properties` | `(fn [i x y z] value)` for property `i` of each vertex; worker threads |

Every one of these functions is typed `#fx{}`: it may compute and allocate,
but not perform an effect (print, touch a file, raise one of your own). The
compiler checks that (`TUR-E0009`); manifold calls the function from C,
where nothing could handle one. One that runs on the worker threads must
also be safe to call concurrently: reading what it captured is, writing to a
captured `^mut` binding is not. With pure and allocating closures, the
parallel calls were measured clean under ThreadSanitizer.

`manifold/context` watches and stops a long evaluation. Attach an
`ExecContext` with `with-context` to the solid you are about to check;
`solid-check` then reports progress through it and stops once
`context-cancel!` is called, from any thread, leaving
`(Err (Cancelled))`. The solid keeps its own reference, so `context-free`
is safe at any time.

## Meshes and files

`manifold/io` reads and writes STL and OBJ files:

```turmeric
(with-solid [plate (difference (cube 4.5 2.5 0.5 true)
                               (cylinder 1.5 0.75 0.75 48 true))]
  (match (write-stl plate "plate.stl")
    (Ok n)  n
    (Err e) (do (println (mesh-io-error-message e))
                0)))
```

```sweet-exp
with-solid [plate difference(cube(4.5 2.5 0.5 true)
                             cylinder(1.5 0.75 0.75 48 true))]
  (match write-stl(plate "plate.stl")
    (Ok n)  n
    (Err e) (do println(mesh-io-error-message(e))
                0))
```

| Function | Does |
|---|---|
| `read-stl` | binary or ASCII STL; coinciding vertices are merged, so a closed part reads as a solid |
| `write-stl` | binary STL, each triangle with the unit normal of its plane |
| `read-obj` `write-obj` | OBJ through manifold's own reader and writer |

A reader returns `(Result Solid MeshIoError)`: `(CannotOpen errno)` when the
file cannot be opened, `(Malformed what pos)` when it is not the format (`pos`
is the line of a text file, the size of a binary one), and
`(MeshInvalid e)` when it is but its triangles do not close up into a solid.
`mesh-io-error-message` gives any of them as a line of text. A writer returns
the number of triangles written.

manifold's OBJ reader is meant for the files `write-obj` writes. It reads only
triangular faces with absolute indices; a quad or a relative index is skipped
without a word, which usually leaves the mesh open and the read fails as
`(MeshInvalid (NotManifold))`.

`manifold/mesh` is the layer underneath, for a renderer or a format of your
own. A `Mesh` is linear like a `Solid`: `solid->mesh` borrows a solid and
returns one, `mesh->solid` consumes one and returns
`(Result Solid SolidError)`. `mesh-props` and `mesh-tris` copy the vertex
properties and triangle indices out into stdlib's `F32Vec` and `I32Vec`
(`(load "stdlib/numvec.tur")`), and `mesh-of-arrays` copies them back in.
`mesh-merge` joins vertices that coincide, which a mesh from a format that
repeats them needs before `mesh->solid`.

## Threading

Manifold is built with its parallel backend (`MANIFOLD_PAR=ON`). A call still
returns only when its work is done, but a large boolean, hull or query splits
that work across oneTBB's worker threads -- by default as many as the machine
has hardware threads. Nothing in this API starts or configures those threads;
they belong to oneTBB.

What this does not make safe is your own threads. The spice has only been
tested with each `Solid` used from the thread that made it, and says nothing
about handing one to another Turmeric thread. The exceptions are the
functions you hand `level-set-par`, `warp` and `set-properties`, which run
on oneTBB's threads (see "Shapes from functions"), and `context-cancel!`
and `context-progress`, which are meant to be called from another thread.

oneTBB is compiled in as a static archive (`MANIFOLD_USE_BUILTIN_TBB=ON`), so
nothing has to be installed first. Manifold warns that a static oneTBB can
misbehave in a program that also links another copy of it, which matters only
if a second native dependency of yours brings its own.

Manifold also evaluates lazily. A boolean returns immediately with a node of a
CSG tree; the mesh is computed the first time something asks about it. The
cost of a long chain of operations therefore shows up in the first query --
`volume`, `num-tri`, `solid-status` -- not in the operations themselves.

## Licensing

The Turmeric source in this spice is MIT, like the other bindings in this
repository. Nothing from Manifold is vendored here: `tur fetch` downloads it
at build time. A program built with this spice, however, statically links the
following, checked against the sources at the pinned versions:

| Component | Version | License |
|---|---|---|
| [Manifold](https://github.com/elalish/manifold) | v3.5.5 | Apache-2.0 (no `NOTICE` file) |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | commit `46f6391`, the one Manifold pins | BSL-1.0 |
| [oneTBB](https://github.com/oneapi-src/oneTBB) | v2022.3.0, the one Manifold pins | Apache-2.0 (no `NOTICE` file) |

Manifold's tree also carries code under other terms, each stated in the file's
own header:

| File in Manifold | Origin | Terms |
|---|---|---|
| `src/svd.h` | wi-re, 2019 | MIT |
| `src/disjoint_sets.h` | Wenzel Jakob's `dset`, 2015 | zlib-style |
| `include/manifold/math.h` | FreeBSD msun, via musl | Sun Microsystems permission notice |
| `include/manifold/linalg.h` | Sterling Orsten's `linalg.h` | public domain |
| `src/quickhull.cpp`, `src/quickhull.h` | Antti Kuukka's QuickHull | public domain |

oneTBB's `third-party-programs.txt` lists six components. One is compiled into
the archive this spice links: the ITT Notify API, listed there under a
BSD-3-Clause notice. The others are not part of it: hwloc, gperftools, a
Python recipe and doctest are not linked, and the libstdc++ workaround is
compiled only against libstdc++ 4.7 to 5.

All of these are permissive licenses. If you distribute a binary built with
this spice, Apache-2.0 asks you to pass on a copy of that license, and the MIT,
BSD and Sun notices ask to be preserved. This is a summary of what the files say,
not legal advice.

## Benchmarks

`bench/bench.tur` times three fixed cases -- a union of two 32768-triangle
spheres, a `union-all` of 100 overlapping cubes, and a gyroid level set --
for comparing runs on one machine, e.g. before and after a Manifold bump:
`tur run bench/bench.tur`. On an 8-core Apple Silicon Mac in December 2026
they took about 40 ms, 10 ms and 230 ms.

## See also

- [Guide](../../docs/guides/manifold-guide.md)
- [tur-manifold-raylib](../manifold-raylib/), the viewer

- [API reference](api/)
- Source: <https://github.com/turmeric-lang/turmeric-spices/tree/main/spices/manifold>
- Upstream Manifold: <https://github.com/elalish/manifold>
