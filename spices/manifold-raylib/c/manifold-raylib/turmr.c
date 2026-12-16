/* c/manifold-raylib/turmr.c -- a manifold solid as a raylib model.  See
 * turmr.h. */

#include "turmr.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Distinct, mid-saturation colours for the original parts of a solid. */
static const unsigned char PALETTE[][3] = {
    {214, 150, 72},  {86, 140, 196},  {120, 176, 96}, {196, 96, 110},
    {150, 120, 196}, {92, 170, 166},  {212, 196, 96}, {170, 120, 84},
};
#define PALETTE_N ((int)(sizeof PALETTE / sizeof PALETTE[0]))

/* raylib's default shader does no lighting, which draws a solid as a flat
 * silhouette.  This one shades by the vertex normal under a key light and a
 * dim fill light.  raylib binds the attribute and uniform names below by
 * itself.  GLSL 330 is what raylib's desktop OpenGL 3.3 backend runs; on the
 * web (WebGL2, raylib's OpenGL ES 3 backend) the same body is GLSL ES 3.00,
 * which also needs a precision for the fragment shader's floats. */
#ifdef __EMSCRIPTEN__
#define GLSL_HEAD "#version 300 es\nprecision mediump float;\n"
#else
#define GLSL_HEAD "#version 330\n"
#endif

static const char *VS =
    GLSL_HEAD
    "in vec3 vertexPosition;\n"
    "in vec3 vertexNormal;\n"
    "in vec4 vertexColor;\n"
    "uniform mat4 mvp;\n"
    "uniform mat4 matNormal;\n"
    "out vec3 fragNormal;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "  fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));\n"
    "  fragColor = vertexColor;\n"
    "  gl_Position = mvp * vec4(vertexPosition, 1.0);\n"
    "}\n";

static const char *FS =
    GLSL_HEAD
    "in vec3 fragNormal;\n"
    "in vec4 fragColor;\n"
    "uniform vec4 colDiffuse;\n"
    "out vec4 finalColor;\n"
    "void main() {\n"
    "  vec3 n = normalize(fragNormal);\n"
    "  float key = max(dot(n, normalize(vec3(0.45, 0.85, 0.35))), 0.0);\n"
    "  float fill = max(dot(n, normalize(vec3(-0.5, -0.2, -0.6))), 0.0);\n"
    "  float light = 0.28 + 0.62 * key + 0.18 * fill;\n"
    "  finalColor = vec4(fragColor.rgb * colDiffuse.rgb * light, fragColor.a * colDiffuse.a);\n"
    "}\n";

int turmr_build_mesh(ManifoldManifold *s, Mesh *out) {
    ManifoldManifold *withn = manifold_calculate_normals(manifold_alloc_manifold(), s, 0, 50.0);
    ManifoldMeshGL *g = manifold_get_meshgl(manifold_alloc_meshgl(), withn);
    manifold_delete_manifold(withn);

    size_t np = manifold_meshgl_num_prop(g);
    size_t nt = manifold_meshgl_num_tri(g);
    size_t pl = manifold_meshgl_vert_properties_length(g);
    size_t nrun = manifold_meshgl_run_original_id_length(g);
    float *pr = malloc((pl ? pl : 1) * sizeof *pr);
    uint32_t *tv = malloc((nt ? nt * 3 : 1) * sizeof *tv);
    uint32_t *run_index = malloc((nrun + 1) * sizeof *run_index);
    uint32_t *run_id = malloc((nrun ? nrun : 1) * sizeof *run_id);
    if (pl) manifold_meshgl_vert_properties(pr, g);
    if (nt) manifold_meshgl_tri_verts(tv, g);
    if (nrun) {
        manifold_meshgl_run_index(run_index, g);
        manifold_meshgl_run_original_id(run_id, g);
    }
    manifold_delete_meshgl(g);

    /* A colour per distinct original id, in order of first appearance. */
    int *run_colour = malloc((nrun ? nrun : 1) * sizeof *run_colour);
    int ncolour = 0;
    for (size_t r = 0; r < nrun; r++) {
        int found = -1;
        for (size_t q = 0; q < r; q++)
            if (run_id[q] == run_id[r]) {
                found = run_colour[q];
                break;
            }
        run_colour[r] = found >= 0 ? found : ncolour++;
    }

    Mesh m;
    memset(&m, 0, sizeof m);
    m.vertexCount = (int)(nt * 3);
    m.triangleCount = (int)nt;
    m.vertices = RL_MALLOC((nt ? nt : 1) * 9 * sizeof(float));
    m.normals = RL_MALLOC((nt ? nt : 1) * 9 * sizeof(float));
    m.colors = RL_MALLOC((nt ? nt : 1) * 12);
    size_t run = 0;
    for (size_t t = 0; t < nt; t++) {
        /* run_index counts triVerts entries, three to a triangle. */
        while (nrun && run + 1 < nrun && 3 * t >= run_index[run + 1]) run++;
        const unsigned char *rgb = PALETTE[(nrun ? run_colour[run] : 0) % PALETTE_N];
        for (int k = 0; k < 3; k++) {
            const float *v = pr + (size_t)tv[3 * t + (size_t)k] * np;
            float *pos = m.vertices + 9 * t + 3 * (size_t)k;
            float *nor = m.normals + 9 * t + 3 * (size_t)k;
            unsigned char *col = m.colors + 12 * t + 4 * (size_t)k;
            pos[0] = v[0];
            pos[1] = v[2];
            pos[2] = -v[1];
            if (np >= 6) {
                nor[0] = v[3];
                nor[1] = v[5];
                nor[2] = -v[4];
            } else {
                nor[0] = 0.0f;
                nor[1] = 1.0f;
                nor[2] = 0.0f;
            }
            col[0] = rgb[0];
            col[1] = rgb[1];
            col[2] = rgb[2];
            col[3] = 255;
        }
    }
    free(pr);
    free(tv);
    free(run_index);
    free(run_id);
    free(run_colour);
    *out = m;
    return ncolour;
}

void turmr_free_cpu_mesh(Mesh *m) {
    RL_FREE(m->vertices);
    RL_FREE(m->normals);
    RL_FREE(m->colors);
    memset(m, 0, sizeof *m);
}

Model *turmr_solid_to_model(ManifoldManifold *s) {
    Mesh mesh;
    turmr_build_mesh(s, &mesh);
    UploadMesh(&mesh, false);
    Model *model = malloc(sizeof *model);
    *model = LoadModelFromMesh(mesh);
    model->materials[0].shader = LoadShaderFromMemory(VS, FS);
    return model;
}

void turmr_unload_model(Model *m) {
    /* raylib's UnloadModel frees the materials' maps but not their shaders,
     * which it leaves to the caller in case models share one; this one is
     * the model's own. */
    UnloadShader(m->materials[0].shader);
    UnloadModel(*m);
    free(m);
}

/* A camera looking at the solid's bounding box from azimuth and elevation
 * (degrees), far enough back that the box fills about 80% of the view. */
Camera3D turmr_frame_camera(ManifoldManifold *s, float az_deg, float el_deg) {
    ManifoldBox *b = manifold_bounding_box(manifold_alloc_box(), s);
    ManifoldVec3 lo = manifold_box_min(b), hi = manifold_box_max(b);
    int finite = manifold_box_is_finite(b);
    manifold_delete_box(b);
    Camera3D cam;
    memset(&cam, 0, sizeof cam);
    cam.up = (Vector3){0.0f, 1.0f, 0.0f};
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;
    if (!finite) {
        cam.position = (Vector3){4.0f, 3.0f, 4.0f};
        return cam;
    }
    /* z-up to y-up, as the mesh is drawn */
    Vector3 c = {(float)((lo.x + hi.x) / 2), (float)((lo.z + hi.z) / 2),
                 (float)(-(lo.y + hi.y) / 2)};
    float dx = (float)(hi.x - lo.x), dy = (float)(hi.y - lo.y), dz = (float)(hi.z - lo.z);
    float radius = 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
    if (radius <= 0.0f) radius = 1.0f;
    float dist = radius / sinf(0.5f * cam.fovy * (float)PI / 180.0f) / 0.8f;
    float az = az_deg * (float)PI / 180.0f, el = el_deg * (float)PI / 180.0f;
    cam.target = c;
    cam.position = (Vector3){c.x + dist * cosf(el) * cosf(az), c.y + dist * sinf(el),
                             c.z + dist * cosf(el) * sinf(az)};
    return cam;
}

void turmr_view(ManifoldManifold *s, const char *title, int width, int height) {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(width, height, title);
    SetTargetFPS(60);
    Model *model = turmr_solid_to_model(s);
    Camera3D cam = turmr_frame_camera(s, 45.0f, 30.0f);
    float spacing = 1.0f;
    {
        float ex = cam.position.x - cam.target.x, ey = cam.position.y - cam.target.y,
              ez = cam.position.z - cam.target.z;
        float span = 2.0f * sqrtf(ex * ex + ey * ey + ez * ez);
        while (spacing * 40.0f < span) spacing *= 2.0f;
        while (spacing * 10.0f > span && spacing > 0.01f) spacing /= 2.0f;
    }
    bool wires = false;
    while (!WindowShouldClose()) {
        UpdateCamera(&cam, CAMERA_ORBITAL);
        if (IsKeyPressed(KEY_W)) wires = !wires;
        BeginDrawing();
        ClearBackground((Color){32, 34, 40, 255});
        BeginMode3D(cam);
        DrawModel(*model, (Vector3){0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
        if (wires) DrawModelWires(*model, (Vector3){0.0f, 0.0f, 0.0f}, 1.0f, (Color){0, 0, 0, 90});
        DrawGrid(20, spacing);
        EndMode3D();
        DrawText("orbiting -- mouse wheel zooms, W toggles edges, Esc closes", 10, 10, 18,
                 (Color){200, 200, 200, 255});
        EndDrawing();
    }
    turmr_unload_model(model);
    CloseWindow();
}

int turmr_render_png(ManifoldManifold *s, const char *path, int width, int height) {
    bool opened = false;
    if (!IsWindowReady()) {
        SetConfigFlags(FLAG_WINDOW_HIDDEN);
        SetTraceLogLevel(LOG_WARNING);
        InitWindow(width, height, "tur-manifold render");
        if (!IsWindowReady()) return 0;
        opened = true;
    }
    Model *model = turmr_solid_to_model(s);
    Camera3D cam = turmr_frame_camera(s, 45.0f, 30.0f);
    RenderTexture2D rt = LoadRenderTexture(width, height);
    BeginTextureMode(rt);
    ClearBackground((Color){32, 34, 40, 255});
    BeginMode3D(cam);
    DrawModel(*model, (Vector3){0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
    EndMode3D();
    EndTextureMode();
    Image img = LoadImageFromTexture(rt.texture);
    ImageFlipVertical(&img); /* render textures are stored bottom-up */
    int ok = ExportImage(img, path) ? 1 : 0;
    UnloadImage(img);
    UnloadRenderTexture(rt);
    turmr_unload_model(model);
    if (opened) CloseWindow();
    return ok;
}
