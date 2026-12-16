/* c/manifold-raylib/turmr.h -- a manifold solid as a raylib model.
 *
 * Manifold is z-up, raylib y-up: a vertex (x, y, z) is drawn at (x, z, -y),
 * so a part modelled standing on the xy plane stands on raylib's ground.
 */
#ifndef TURMR_H
#define TURMR_H

#include <stdint.h>
#include <manifold/manifoldc.h>
#include <raylib.h>

/* Fill *out with the CPU side of a raylib Mesh for a solid: one vertex per
 * triangle corner (no index buffer, so no 65535-vertex limit), manifold's
 * vertex normals (sharp above 50 degrees), and a colour per original part:
 * every primitive or as-original solid that went into it gets the next
 * colour of a fixed palette.  Allocates with RL_MALLOC, so UnloadMesh (or
 * turmr_free_cpu_mesh) frees it.  Returns the number of distinct colours. */
int turmr_build_mesh(ManifoldManifold *s, Mesh *out);

/* Free a mesh built by turmr_build_mesh that was never uploaded. */
void turmr_free_cpu_mesh(Mesh *m);

/* Upload a solid as a Model with turmr's lit shader.  Needs an open window.
 * The Model is malloc'd, as the raylib spice's load-model makes one.  Release
 * it with turmr_unload_model: raylib's UnloadModel (and so the raylib spice's
 * unload-model) leaves a material's shader to the caller, and this one would
 * leak. */
Model *turmr_solid_to_model(ManifoldManifold *s);

/* Unload a Model made by turmr_solid_to_model, shader and all, and free it. */
void turmr_unload_model(Model *m);

/* A camera looking at the solid's bounding box from azimuth and elevation in
 * degrees (raylib's axes), far enough back that the box fills about 80% of
 * the view. */
Camera3D turmr_frame_camera(ManifoldManifold *s, float az_deg, float el_deg);

/* Open a window showing the solid, orbiting it, until it is closed. */
void turmr_view(ManifoldManifold *s, const char *title, int width, int height);

/* Render the solid from a fixed three-quarter view into a PNG file.  Opens a
 * hidden window for the GL context unless one is already open.  Returns 1 on
 * success. */
int turmr_render_png(ManifoldManifold *s, const char *path, int width, int height);

#endif
