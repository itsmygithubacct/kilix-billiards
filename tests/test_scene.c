/* Renders the shared 3D scene through the soft backend (and the GL backend
 * when available and a headless EGL context can be made) and checks that the
 * two images agree.  Optional argv[1]/argv[2] write PPM dumps. */
#include "kb_game.h"
#include "kb_scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef KB_HAVE_GPU
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif

#define CHECK(x)                                                                                    \
    do {                                                                                            \
        if (!(x)) {                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);                           \
            return false;                                                                           \
        }                                                                                           \
    } while (0)

enum { W = 640, H = 360 };

static bool write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (size_t i = 0; i < (size_t)w * h; ++i) {
        unsigned char c[3] = {(unsigned char)(px[i] & 255u), (unsigned char)((px[i] >> 8u) & 255u),
                              (unsigned char)((px[i] >> 16u) & 255u)};
        fwrite(c, 1, 3, f);
    }
    return fclose(f) == 0;
}

static void make_view(kb_scene_view *v, const kb_physics_world *world)
{
    *v = kb_scene_view_default(world);
    v->eye[0] = 0.0;
    v->eye[1] = -2.35;
    v->eye[2] = 1.35;
    v->target[1] = 0.1;
    v->show_cue = true;
    v->cue_angle = 1.5707963;
    v->cue_elevation = 0.08;
    v->cue_pull = 0.06;
    kb_scene_add_line(v, 0.0f, -0.64f, 0.0f, 0.4f, 0.004f, KB_SCENE_WHITE, true);
    v->ghost_ball = true;
    v->ghost_x = 0.0;
    v->ghost_y = 0.45;
    v->highlight_pocket = 5;
}

static bool render_soft(const kb_physics_world *world, uint32_t *out)
{
    kb_gfx *gfx = kb_gfx_create_soft(W, H);
    CHECK(gfx);
    kb_scene *scene = kb_scene_create(gfx, NULL);
    CHECK(scene);
    kb_scene_view v;
    make_view(&v, world);
    kb_canvas overlay = {0};
    CHECK(kb_canvas_init(&overlay, W, H));
    kb_canvas_clear(&overlay, 0);
    kb_canvas_fill_round_rect(&overlay, 16, 16, 160, 40, 8, kb_rgba(10, 12, 16, 200));
    float *depth = malloc((size_t)W * H * sizeof(float));
    CHECK(depth);
    kr3d_frame_result r = {.struct_size = sizeof r};
    bool ok = kb_scene_render(scene, &v, W, H, out, depth, &overlay, &r);
    if (!ok) fprintf(stderr, "soft render: %s\n", kb_scene_error(scene));
    CHECK(ok);
    CHECK(r.submitted_triangles > 1000u);
    /* Panel composited over the corner, cloth visible mid-frame. */
    uint32_t panel = out[30 * W + 40];
    CHECK((panel & 255u) < 40u);
    double px = 0, py = 0;
    const double cloth_pt[3] = {0.3, 0.6, 0};
    CHECK(kb_scene_project(&v, W, H, cloth_pt, &px, &py));
    uint32_t cloth = out[(size_t)py * W + (size_t)px];
    CHECK(((cloth >> 8u) & 255u) > (cloth & 255u));
    double back[3];
    CHECK(kb_scene_unproject(&v, W, H, px, py, 0.0, back));
    CHECK(fabs(back[0] - 0.3) < 0.01 && fabs(back[1] - 0.6) < 0.01);
    free(depth);
    kb_canvas_free(&overlay);
    kb_scene_destroy(scene);
    kb_gfx_destroy(gfx);
    return true;
}

#ifdef KB_HAVE_GPU
static bool render_gl(const kb_physics_world *world, uint32_t *out, bool *ran)
{
    *ran = false;
    PFNEGLGETPLATFORMDISPLAYEXTPROC platform =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay display = platform ? platform(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL) : EGL_NO_DISPLAY;
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, NULL, NULL)) return true;
    const EGLint cfg_attr[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8,
                               EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg;
    EGLint count = 0;
    if (!eglBindAPI(EGL_OPENGL_API) || !eglChooseConfig(display, cfg_attr, &cfg, 1, &count) || count != 1) {
        eglTerminate(display);
        return true;
    }
    const EGLint surf_attr[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE};
    EGLSurface surface = eglCreatePbufferSurface(display, cfg, surf_attr);
    const EGLint ctx_attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                               EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    EGLContext ctx = eglCreateContext(display, cfg, EGL_NO_CONTEXT, ctx_attr);
    bool ok = surface != EGL_NO_SURFACE && ctx != EGL_NO_CONTEXT && eglMakeCurrent(display, surface, surface, ctx);
    if (ok) {
        kb_gfx *gfx = kb_gfx_create_gl(W, H, true);
        kb_scene *scene = gfx ? kb_scene_create(gfx, NULL) : NULL;
        if (scene) {
            kb_scene_view v;
            make_view(&v, world);
            kb_canvas overlay = {0};
            if (kb_canvas_init(&overlay, W, H)) {
                kb_canvas_clear(&overlay, 0);
                kb_canvas_fill_round_rect(&overlay, 16, 16, 160, 40, 8, kb_rgba(10, 12, 16, 200));
                kr3d_frame_result r = {.struct_size = sizeof r};
                if (kb_scene_render(scene, &v, W, H, NULL, NULL, &overlay, &r) && r.color) {
                    /* Readback rows are already top-down. */
                    for (unsigned y = 0; y < H; ++y)
                        memcpy(&out[(size_t)y * W], &r.color[(size_t)y * r.width],
                               W * sizeof(uint32_t));
                    *ran = true;
                } else {
                    fprintf(stderr, "gl render: %s\n", kb_scene_error(scene));
                }
                kb_canvas_free(&overlay);
            }
            kb_scene_destroy(scene);
        }
        kb_gfx_destroy(gfx);
    }
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (ctx != EGL_NO_CONTEXT) eglDestroyContext(display, ctx);
    if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
    eglTerminate(display);
    return true;
}
#endif

int main(int argc, char **argv)
{
    kb_physics_world world;
    kb_match match;
    static uint32_t soft[W * H], gl[W * H];
    if (!kb_game_begin(&world, &match, 1337)) return 1;
    if (!render_soft(&world, soft)) return 1;
    if (argc > 1 && !write_ppm(argv[1], soft, W, H)) return 1;
#ifdef KB_HAVE_GPU
    bool ran = false;
    if (!render_gl(&world, gl, &ran)) return 1;
    if (ran) {
        if (argc > 2 && !write_ppm(argv[2], gl, W, H)) return 1;
        double diff = 0;
        for (size_t i = 0; i < (size_t)W * H; ++i)
            for (unsigned k = 0; k < 3; ++k)
                diff += fabs((double)((soft[i] >> (k * 8u)) & 255u) - (double)((gl[i] >> (k * 8u)) & 255u));
        diff /= (double)(W * H) * 3.0;
        printf("scene backend mean abs difference: %.2f\n", diff);
        if (diff > 8.0) {
            fprintf(stderr, "FAIL soft/GL images diverge\n");
            return 1;
        }
    } else {
        puts("scene GL comparison skipped (no headless EGL)");
    }
#else
    (void)gl;
#endif
    puts("scene tests passed");
    return 0;
}
