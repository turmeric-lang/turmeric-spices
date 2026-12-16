# tur-manifold-raylib

Draw [tur-manifold](../manifold/) solids with raylib: as a `Model` in your own
render loop, in a viewer window, or into a PNG.

> **Status: 1.0.0.** Built and tested on macOS arm64 and Linux x86-64 (the
> render test runs under xvfb there).

A separate spice so that tur-manifold users do not fetch raylib and tur-raylib
users do not fetch Manifold and oneTBB.

## Install

No version is tagged yet; depend on a checkout by path, as for tur-manifold:

```turmeric no-check
:spices {
  "manifold-raylib" {:path "../turmeric-spices/spices/manifold-raylib"}
}
```

It brings in `manifold` and `raylib` itself. `tur fetch` builds both native
libraries.

## Look at a solid

```turmeric
(import manifold/solid :refer [cube cylinder difference solid-free])
(import manifold-raylib/view :refer [view])

(let [plate (difference (cube 4.5 2.5 0.5 true)
                        (cylinder 1.5 0.75 0.75 48 true))]
  (view plate "plate")
  (solid-free plate))
```

```sweet-exp
import manifold/solid :refer [cube cylinder difference solid-free]
import manifold-raylib/view :refer [view]

let [plate difference(cube(4.5 2.5 0.5 true)
                      cylinder(1.5 0.75 0.75 48 true))]
  view(plate "plate")
  solid-free(plate)
```

`view` opens a window, orbits the solid, and returns when the window is
closed: the mouse wheel zooms, W toggles the triangle edges, Escape closes.
`view` returns nothing, so it does not fit inside `with-solid`, whose body
must produce a value; bind with `let` and free by hand as above.

| Function | Does |
|---|---|
| `view` | a window showing the solid until it is closed |
| `render-png` | the solid from a three-quarter view into a PNG file; opens a hidden window for the GL context unless one is open, and returns false without a display |
| `solid->model` | the solid as a raylib `Model`, for your own loop; needs an open window |
| `unload-solid-model` | releases such a `Model`, its shader included -- use it rather than the raylib spice's `unload-model`, which leaves the shader behind |

## How it is drawn

- **Axes.** Manifold is z-up, raylib y-up. A vertex (x, y, z) is drawn at
  (x, z, -y), so a part modelled standing on the xy plane stands on raylib's
  ground.
- **Colour.** Each original part -- every primitive or `as-original` solid
  that went into the booleans -- has its own colour, so a cutter colours the
  faces it leaves behind. `as-original` makes a combined part one colour.
- **Lighting.** raylib's default shader does no lighting, which would draw a
  silhouette. The `Model` carries a small shader of its own that shades by
  manifold's vertex normals (sharp where faces meet at more than 50 degrees),
  and `unload-solid-model` releases it with the model.
- **Mesh.** One vertex per triangle corner and no index buffer, so there is no
  65535-vertex limit.

`examples/` has three: `plate.tur` (2D, offset, extrude), `turned.tur`
(revolve) and `gyroid.tur` (a parallel level set). Run one with
`tur run examples/plate.tur`.

## Licensing

The Turmeric and C source in this spice is MIT. A program built with it links
raylib 5.5 (zlib license) through tur-raylib, and Manifold, Clipper2 and
oneTBB through tur-manifold, whose README lists their terms.

## See also

- [tur-manifold](../manifold/)
- [tur-raylib](../raylib/)
