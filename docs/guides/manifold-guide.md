---
title: Solid Modeling with Manifold
category: Graphics
description: CSG on guaranteed-manifold meshes -- solids as linear handles, 2D sketches extruded and revolved, level sets, STL and OBJ files, and a raylib viewer
audience: developers modelling parts for 3D printing, CAD-style scripting, procedural geometry, or games
since: manifold v1.0.0
---

# tur-manifold Guide

`tur-manifold` wraps [Manifold](https://github.com/elalish/manifold), a
constructive solid geometry library whose meshes are guaranteed to stay
manifold: watertight, with no self-intersections, after any sequence of
booleans. You build a part from primitives and 2D sketches, combine them,
check the result, and write it to a file a slicer or a renderer can read.
`tur-manifold-raylib` draws it.

This guide builds one part end to end, then walks the rest of the surface:

1. [Solids are owned](#1-solids-are-owned)
2. [A part from a 2D sketch](#2-a-part-from-a-2d-sketch)
3. [Checking a solid](#3-checking-a-solid)
4. [Files and meshes](#4-files-and-meshes)
5. [Shapes from functions](#5-shapes-from-functions)
6. [Seeing a solid](#6-seeing-a-solid)
7. [Where the time goes](#7-where-the-time-goes)
8. [Current limits](#8-current-limits)

The spice README has the function tables; this guide is about using them
together.

## 1. Solids are owned

Every solid is a C++ object that has to be deleted, and a `Solid` is a
`^linear` handle: the compiler checks that each one is consumed exactly once.
The rule that makes this pleasant is that **operations consume their
operands**. `(difference (cube ...) (cylinder ...))` frees both operands for
you; only the outermost result needs a name and a `solid-free`. Queries such
as `volume` borrow.

Three patterns cover almost everything:

- **Nest.** Build an expression of operations; bind the result once.
- **Copy to reuse.** An operation uses up its operand, so pass `solid-copy`
  when the same solid feeds two operations. A copy shares the geometry: it
  costs a reference, not a mesh.
- **Accumulate.** In a loop, `(set! acc (union acc part))` consumes the old
  value in the new one's own expression. A `SolidVec` holds a run-time number
  of solids for `union-all`, `hull-all` or `compose`.

The compiler rejects the mistakes these patterns avoid -- a solid never
freed, used after an operation took it, freed in one branch only, passed as
both operands of one boolean, overwritten while live, handed straight to a
query with no owner -- and the spice pins each with a compile-fail fixture.
`Mesh`, `CrossSection`, `RayHits` and `ExecContext` are owned the same way.

Why linear rather than `^affine` with a `Drop` instance, which would free a
forgotten solid at scope exit? Measured on turmeric `main` in December 2026,
affine frees correctly in most shapes but silently leaks a handle overwritten
by `set!` or captured by a closure, both of which linear rejects at compile
time. `manifold/types` records the measurements.

## 2. A part from a 2D sketch

Most real parts are easiest to draw in 2D and then extrude or revolve. Here
is an L-bracket -- `examples/bracket.tur` in the spice -- whose profile is
two rectangles with the inside corner rounded by offsetting out and back in:

```turmeric
(defn profile [] : CrossSection
  (offset (offset (section-union (square 4.0 0.5 false) (square 0.5 3.0 false))
                  0.25 (JoinRound) 2.0 32)
          -0.25 (JoinRound) 2.0 32))

(defn bracket [] : Solid
  (difference (difference (extrude-linear (profile) 2.0)
                          (translate (rotate (cylinder 1.5 0.3 0.3 32 true) 90.0 0.0 0.0)
                                     2.75 0.25 1.0))
              (translate (rotate (cylinder 1.5 0.3 0.3 32 true) 0.0 90.0 0.0)
                         0.25 2.0 1.0)))
```

```sweet-exp
defn profile [] : CrossSection
  offset(offset(section-union(square(4.0 0.5 false) square(0.5 3.0 false))
                0.25 JoinRound() 2.0 32)
         -0.25 JoinRound() 2.0 32)

defn bracket [] : Solid
  difference(difference(extrude-linear(profile() 2.0)
                        translate(rotate(cylinder(1.5 0.3 0.3 32 true) 90.0 0.0 0.0)
                                  2.75 0.25 1.0))
             translate(rotate(cylinder(1.5 0.3 0.3 32 true) 0.0 90.0 0.0)
                       0.25 2.0 1.0))
```

The 2D module is the counterpart of the 3D one. A `CrossSection` is owned the
same way; `square`, `circle`, `polygon` and `polygons` make one; `offset`
grows or shrinks it, turning corners by a `JoinType`; `extrude`,
`extrude-linear` and `revolve` consume it into a `Solid`; `slice` and
`project` come back down. Where a 2D operation has a 3D twin it carries a
`section-` prefix (`section-union`, `section-translate`), so the two modules
can be imported into one program; section 8 says why.

`revolve` turns the profile's x into the distance from the axis and its y into
the height, which is the natural way to draw anything turned on a lathe. A
twisted `extrude` builds each layer's sides from flat triangles and overshoots
the untwisted prism's volume by roughly 1 / `slices`, so give a large twist
more slices.

## 3. Checking a solid

Manifold never fails an operation outright. When it cannot build a solid --
a negative size, a mesh that does not close, a cancelled job -- it returns an
empty solid that records why, and every later operation carries the reason
along. `solid-check` turns that into a `Result`:

```turmeric
(match (solid-check (bracket))
  (Ok b)  (let [v (volume b)]
            (solid-free b)
            v)
  (Err e) (do (println (error-name e))
              0.0))
```

```sweet-exp
(match solid-check(bracket())
  (Ok b)  (let [v volume(b)]
            solid-free(b)
            v)
  (Err e) (do println(error-name(e))
              0.0))
```

On the `Err` path `solid-check` has already freed the empty solid, so every
path leaves exactly one thing to consume. `SolidError` has one constructor per
manifold error; `error-name` spells it.

## 4. Files and meshes

`manifold/io` reads and writes STL (binary or ASCII in, binary out) and OBJ.
Readers return `(Result Solid MeshIoError)`, which distinguishes a file that
could not be opened (`CannotOpen` with the errno), bytes that are not the
format (`Malformed` with a line or byte position), and a mesh that does not
close into a solid (`MeshInvalid`). STL repeats every vertex for every
triangle; the reader merges the coincident ones, so a well-formed STL of a
closed part reads as a solid.

manifold's own OBJ reader, which `read-obj` uses, is meant for files
`write-obj` wrote: it takes only triangles with absolute indices, and skips a
quad without a word. The spice refuses an OBJ face index too large for an
`int` itself, because manifold's reader would abort the program on it.

Underneath is `manifold/mesh`. A linear `Mesh` is manifold's MeshGL: vertex
properties as floats, position first, and triangles as vertex indices.
`mesh-props` and `mesh-tris` copy them out into stdlib's `F32Vec` and
`I32Vec`; `mesh-of-arrays` copies them in, checking the lengths and indices
before manifold sees them; `mesh-merge` joins coincident vertices. That is the
layer for a format of your own or a renderer other than raylib.

## 5. Shapes from functions

`manifold/sdf` builds solids from Turmeric functions of position. `level-set`
meshes the region where a function is **positive** -- manifold's convention,
the reverse of the usual signed distance -- over a box, at a grid spacing you
choose. `warp` moves every vertex by three functions, one per coordinate, and
`set-properties` computes per-vertex properties (a colour, texture
coordinates) from position.

Each function is typed `#fx{}`: it may compute and allocate but not perform an
effect, which the compiler checks, because manifold calls it from C where
nothing could handle one. `level-set` calls its function on the calling
thread; `level-set-par`, `warp` and `set-properties` call theirs from
manifold's worker threads, several at once. A function that only reads what
it captured is safe there; one that writes to a captured `^mut` binding races
with itself. With pure and allocating closures, the parallel calls were
measured clean under ThreadSanitizer.

The functions are borrowed, so a capturing closure is freed by its owner as
usual. `examples/gyroid.tur` in tur-manifold-raylib clips a gyroid lattice,
built by `level-set-par`, to a sphere.

## 6. Seeing a solid

`tur-manifold-raylib` is a separate spice, so that modelling does not fetch
raylib. `view` opens a window that orbits a solid; `render-png` draws one into
a PNG through a hidden window, which is the way to put a model in a document
or check one in CI under a virtual display; `solid->model` gives a raylib
`Model` for your own render loop. Each original part -- every primitive or
`as-original` solid that went into the booleans -- gets its own colour, so the
faces a cutter left behind show which cutter made them.

Manifold is z-up and raylib y-up; the bridge draws (x, y, z) at (x, z, -y), so
a part modelled standing on the xy plane stands on raylib's ground.

## 7. Where the time goes

Manifold evaluates lazily. A boolean returns a node of a CSG tree at once; the
mesh is computed the first time something asks -- `volume`, `num-tri`,
`solid-check`, `solid->mesh`. So the cost of a long chain shows up at the
first query, not at the operations.

For a long evaluation, attach an `ExecContext` with `with-context` to the solid
you are about to check. `solid-check` then reports progress through it
(`context-progress`) and stops early once `context-cancel!` is called, from
any thread, leaving `(Err (Cancelled))`.

Manifold runs its own work in parallel on oneTBB's worker threads: a large
boolean or hull spreads across the machine without anything from you.

The first `tur fetch` builds Manifold, Clipper2 and oneTBB from source: about
3 minutes 45 seconds serially, about 65 seconds with
`CMAKE_BUILD_PARALLEL_LEVEL=4`, and roughly 535 MB under `cmake/build/`.
oneTBB is about two thirds of that.

## 8. Current limits

Measured in December 2026 against turmeric `main`; each is a turmeric report.

- **Two modules' same-named exports cannot be told apart.** A module alias
  does not qualify a name, and the module imported last wins, for qualified
  and unqualified uses alike. That is why the 2D operations carry a
  `section-` prefix rather than living under an alias.
  (`docs/reported/module-imports-share-one-namespace.md`)
- **`with-solid` needs a body that produces a value.** A body that ends in a
  void call such as `view` is `TUR-E0023`; bind with `let` and free by hand.
  A `defer`-based macro would lift this, but the checker counts a deferred
  free as the consume. (`docs/reported/defer-of-linear-consume-counts-at-registration.md`)
- **A linear value pushed into an untyped `(vec-new)` is not checked.**
  Written as `(Vec Solid)` the same code is rejected; inferred, it compiles
  and leaks. Use a `SolidVec`.
  (`docs/reported/linear-value-pushed-into-inferred-vec-is-not-checked.md`)
- **No released `tur` builds the spice yet.** It needs the `:cmake-deps` C++
  runtime and oneTBB link fixes that came after v0.73.0; until a release has
  them, build `tur` from `main`.
