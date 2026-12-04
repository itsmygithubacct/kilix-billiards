/* Scripted, deterministic screenshots of the real game screens (README art
 * and render checks).  Drives a headless session through its public input
 * API, then renders one frame with the software or the OpenGL renderer. */
#include "kb_screenshot.h"

#include "kb_game.h"
#include "kb_gfx.h"
#include "kb_png.h"
#include "kb_scene.h"
#include "kb_session.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(KB_HAVE_GPU) && KB_HAVE_GPU
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif

static void key(kb_session *s, uint32_t k)
{
    kb_input in;
    memset(&in, 0, sizeof in);
    in.kind = KB_INPUT_KEY;
    in.key = k;
    in.pressed = true;
    kb_session_input(s, &in);
}

static void keys(kb_session *s, uint32_t k, int n)
{
    for (int i = 0; i < n; ++i) key(s, k);
}

static void run(kb_session *s, double seconds)
{
    for (double t = 0; t < seconds; t += 1.0 / 60.0) (void)kb_session_update(s, 1.0 / 60.0);
}

static void settle(kb_session *s, double limit)
{
    for (double t = 0; t < limit && kb_session_busy(s); t += 1.0 / 60.0) (void)kb_session_update(s, 1.0 / 60.0);
}

static kb_session *make(const kb_runtime_content *content, kb_launch launch, int game, int opponent, int level)
{
    kb_session_options o;
    kb_session_options_default(&o);
    o.audio = false;
    o.persist = false;
    o.launch = launch;
    o.content = content;
    o.game = (kb_game_type)(game < 0 ? 0 : game);
    o.opponent = opponent;
    o.difficulty = level;
    o.seed = 0x5eed;
    return kb_session_create(&o);
}

/* A hot-seat 8-ball game a few shots in, on a human turn. */
static void play_some(kb_session *s, int shots)
{
    for (int i = 0; i < shots && kb_session_screen(s) == KB_SCREEN_GAME; ++i) {
        key(s, KB_KEY_ENTER); /* confirms ball in hand if needed */
        run(s, 0.05);
        keys(s, KB_KEY_UP, i == 0 ? 20 : 4);
        key(s, KB_KEY_SPACE);
        run(s, 0.1);
        settle(s, 60.0);
    }
}

static kb_session *script(const kb_runtime_content *c, const char *id)
{
    kb_session *s = NULL;
    if (!strcmp(id, "title")) {
        s = make(c, KB_LAUNCH_TITLE, -1, -1, -1);
        run(s, 0.5);
    } else if (!strcmp(id, "setup") || !strcmp(id, "settings") || !strcmp(id, "help") || !strcmp(id, "stats") ||
               !strcmp(id, "challenges")) {
        s = make(c, KB_LAUNCH_TITLE, -1, -1, -1);
        int down = !strcmp(id, "setup") ? 0 : !strcmp(id, "challenges") ? 3 : !strcmp(id, "stats") ? 4
                   : !strcmp(id, "settings")                           ? 5
                                                                       : 6;
        keys(s, KB_KEY_DOWN, down);
        key(s, KB_KEY_ENTER);
        if (!strcmp(id, "help")) key(s, KB_KEY_RIGHT);
        if (!strcmp(id, "challenges")) keys(s, KB_KEY_DOWN, 6);
        run(s, 0.3);
    } else if (!strcmp(id, "break")) {
        s = make(c, KB_LAUNCH_NEW_GAME, 0, 0, 2);
        keys(s, KB_KEY_UP, 16);
        run(s, 1.5);
    } else if (!strcmp(id, "aim") || !strcmp(id, "overhead") || !strcmp(id, "pause") || !strcmp(id, "spin")) {
        s = make(c, KB_LAUNCH_NEW_GAME, 0, 1, -1);
        play_some(s, 4);
        if (!strcmp(id, "spin")) {
            keys(s, 'k', 4);
            keys(s, 'l', 2);
            keys(s, KB_KEY_LEFT, 12);
        }
        if (!strcmp(id, "overhead")) key(s, KB_KEY_TAB);
        if (!strcmp(id, "pause")) key(s, KB_KEY_ESCAPE);
        run(s, 1.5);
    } else if (!strcmp(id, "nine")) {
        s = make(c, KB_LAUNCH_NEW_GAME, 1, 1, -1);
        play_some(s, 2);
        run(s, 1.5);
    } else if (!strcmp(id, "cpu")) {
        s = make(c, KB_LAUNCH_NEW_GAME, 0, 0, 3);
        /* Break, then stop as soon as the computer starts lining up. */
        const kb_pool_state *p = kb_session_pool(s);
        for (int tries = 0; tries < 20 && p->player == 0; ++tries) {
            uint32_t before = p->shot_number;
            key(s, KB_KEY_ENTER);
            keys(s, KB_KEY_UP, 20);
            key(s, KB_KEY_SPACE);
            for (int i = 0; i < 6000 && p->shot_number == before; ++i) (void)kb_session_update(s, 1.0 / 60.0);
        }
        run(s, 1.1);
    } else if (!strcmp(id, "place")) {
        s = make(c, KB_LAUNCH_PRACTICE, -1, -1, -1);
        play_some(s, 1);
        key(s, 'm');
        run(s, 1.2);
    } else if (!strcmp(id, "challenge")) {
        s = make(c, KB_LAUNCH_TITLE, -1, -1, -1);
        keys(s, KB_KEY_DOWN, 3);
        key(s, KB_KEY_ENTER);
        keys(s, KB_KEY_DOWN, 6);
        key(s, KB_KEY_ENTER);
        run(s, 1.5);
    } else if (!strcmp(id, "gameover")) {
        s = make(c, KB_LAUNCH_NEW_GAME, 0, 0, 0);
        for (int i = 0; i < 200 && kb_session_screen(s) == KB_SCREEN_GAME; ++i) play_some(s, 1);
        run(s, 0.6);
    } else if (!strcmp(id, "attract")) {
        s = make(c, KB_LAUNCH_TITLE, -1, -1, -1);
        run(s, 31.0);
        for (int i = 0; i < 2000 && !(kb_session_busy(s) && kb_session_pool(s)->shot_number > 0); ++i)
            (void)kb_session_update(s, 1.0 / 60.0);
        run(s, 0.6);
    }
    return s;
}

const char *kb_screenshot_scene_names(void)
{
    return "title setup challenges stats settings help break aim spin overhead pause nine cpu place challenge "
           "gameover attract";
}

#if defined(KB_HAVE_GPU) && KB_HAVE_GPU
typedef struct headless_gl {
    EGLDisplay display;
    EGLSurface surface;
    EGLContext context;
} headless_gl;

static bool gl_open(headless_gl *g, unsigned w, unsigned h)
{
    memset(g, 0, sizeof *g);
    PFNEGLGETPLATFORMDISPLAYEXTPROC platform =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    g->display = platform ? platform(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL) : EGL_NO_DISPLAY;
    if (g->display == EGL_NO_DISPLAY || !eglInitialize(g->display, NULL, NULL)) return false;
    const EGLint cfg_attr[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8,
                               EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg;
    EGLint count = 0;
    if (!eglBindAPI(EGL_OPENGL_API) || !eglChooseConfig(g->display, cfg_attr, &cfg, 1, &count) || count != 1)
        return false;
    const EGLint surf_attr[] = {EGL_WIDTH, (EGLint)w, EGL_HEIGHT, (EGLint)h, EGL_NONE};
    g->surface = eglCreatePbufferSurface(g->display, cfg, surf_attr);
    const EGLint ctx_attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                               EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    g->context = eglCreateContext(g->display, cfg, EGL_NO_CONTEXT, ctx_attr);
    return g->surface != EGL_NO_SURFACE && g->context != EGL_NO_CONTEXT &&
           eglMakeCurrent(g->display, g->surface, g->surface, g->context);
}

static void gl_close(headless_gl *g)
{
    if (g->display == EGL_NO_DISPLAY || !g->display) return;
    eglMakeCurrent(g->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (g->context != EGL_NO_CONTEXT) eglDestroyContext(g->display, g->context);
    if (g->surface != EGL_NO_SURFACE) eglDestroySurface(g->display, g->surface);
    eglTerminate(g->display);
}
#endif

/* What one frame shows: a scripted session, or a fixed render-test view. */
typedef struct frame_source {
    kb_session *session;
    const kb_scene_view *view;
} frame_source;

static bool write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fprintf(f, "P6\n%u %u\n255\n", w, h) > 0;
    for (size_t i = 0; ok && i < (size_t)w * h; ++i) {
        unsigned char c[3] = {(unsigned char)(px[i] & 255u), (unsigned char)((px[i] >> 8u) & 255u),
                              (unsigned char)((px[i] >> 16u) & 255u)};
        ok = fwrite(c, 1, 3, f) == 3;
    }
    return fclose(f) == 0 && ok;
}

/* Renders one frame with the software or headless OpenGL renderer and writes
 * it as PNG or binary PPM.  Prints a summary line on success. */
static int render_frame(const char *tag, const char *path, bool ppm, const char *scene_id, unsigned w, unsigned h,
                        bool gl, const kb_runtime_content *content, const frame_source *src)
{
    int status = 1;
    uint32_t *color = calloc((size_t)w * h, sizeof *color), *out = NULL;
    float *depth = malloc((size_t)w * h * sizeof *depth);
    kb_canvas overlay = {0};
    kb_gfx *gfx = NULL;
    kb_scene *scene = NULL;
#if defined(KB_HAVE_GPU) && KB_HAVE_GPU
    headless_gl hgl = {0};
#endif
    if (!color || !depth || !kb_canvas_init(&overlay, (int)w, (int)h)) goto done;
    if (gl) {
#if defined(KB_HAVE_GPU) && KB_HAVE_GPU
        if (!gl_open(&hgl, w, h)) {
            fprintf(stderr, "%s: no headless OpenGL context\n", tag);
            status = 2;
            goto done;
        }
        gfx = kb_gfx_create_gl(w, h, true);
#else
        fprintf(stderr, "%s: built without OpenGL\n", tag);
        status = 2;
        goto done;
#endif
    } else {
        gfx = kb_gfx_create_soft(w, h);
    }
    if (!gfx || !(scene = kb_scene_create(gfx, &content->physics))) {
        fprintf(stderr, "%s: renderer init failed%s\n", tag, gfx && !scene ? ": scene" : "");
        goto done;
    }
    kb_scene_view view;
    if (src->session) {
        kb_session_frame(src->session, w, h, &view, &overlay);
    } else {
        view = *src->view;
        kb_canvas_clear(&overlay, 0);
    }
    kr3d_frame_result r = {.struct_size = sizeof r};
    if (!kb_scene_render(scene, &view, w, h, gl ? NULL : color, gl ? NULL : depth, &overlay, &r)) {
        fprintf(stderr, "%s: render failed: %s\n", tag, kb_scene_error(scene));
        goto done;
    }
    out = color;
    if (gl) {
        if (!r.color) goto done;
        for (unsigned y = 0; y < h; ++y)
            memcpy(&color[(size_t)y * w], &r.color[(size_t)y * r.width], w * sizeof(uint32_t));
    }
    if (!(ppm ? write_ppm(path, out, w, h) : kb_png_write_rgb(path, out, w, h))) {
        fprintf(stderr, "%s: cannot write %s\n", tag, path);
        goto done;
    }
    printf("%s scene=%s size=%ux%u renderer=%s art=%d path=%s\n", tag, scene_id, w, h, gl ? "gl" : "scalar",
           kb_scene_art_loaded(scene), path);
    status = 0;
done:
    kb_scene_destroy(scene);
    kb_gfx_destroy(gfx);
#if defined(KB_HAVE_GPU) && KB_HAVE_GPU
    if (gl) gl_close(&hgl);
#endif
    kb_canvas_free(&overlay);
    free(color);
    free(depth);
    return status;
}

int kb_screenshot_run(const char *path, const char *scene_id, unsigned w, unsigned h, bool gl,
                      const kb_runtime_content *content)
{
    kb_session *s = script(content, scene_id);
    if (!s) {
        fprintf(stderr, "screenshot: unknown scene '%s' (scenes: %s)\n", scene_id, kb_screenshot_scene_names());
        return 2;
    }
    frame_source src = {s, NULL};
    int status = render_frame("screenshot", path, false, scene_id, w, h, gl, content, &src);
    kb_session_destroy(s);
    return status;
}

/* Render-test scenes: fixed cameras on the seed-1337 rack, each aimed at one
 * renderer feature, independent of session timing.  `make contact-sheet`
 * renders them and compares the software frames with reviewed hashes. */
const char *kb_render_test_scene_names(void)
{
    return "aim transform clipping depth uv lighting-material ball-orientation-livery shadow ui";
}

static void aim_view(kb_scene_view *v, const kb_physics_world *w, bool decals)
{
    const kb_ball *cue = &w->balls[0];
    const double r = w->profile.ball_radius;
    double ax = 0.0, ay = 0.0;
    for (uint8_t i = 1; i < KB_MAX_BALLS; ++i)
        if (w->balls[i].active && (ay == 0.0 || w->balls[i].position.y < ay)) {
            ax = w->balls[i].position.x;
            ay = w->balls[i].position.y;
        }
    double dx = ax - cue->position.x, dy = ay - cue->position.y, len = sqrt(dx * dx + dy * dy);
    if (len < 1e-9) { dx = 0.0; dy = 1.0; len = 1.0; }
    dx /= len;
    dy /= len;
    v->eye[0] = cue->position.x - dx * 0.95;
    v->eye[1] = cue->position.y - dy * 0.95;
    v->eye[2] = 0.48;
    v->target[0] = cue->position.x + dx * 0.9;
    v->target[1] = cue->position.y + dy * 0.9;
    v->target[2] = 0.0;
    v->show_cue = true;
    v->cue_angle = atan2(dy, dx);
    v->cue_elevation = 0.08;
    v->cue_pull = 0.06;
    v->cue_tip_x = 0.2;
    v->cue_tip_y = -0.1;
    if (!decals) return;
    double gx = ax - dx * 2.0 * r, gy = ay - dy * 2.0 * r;
    kb_scene_add_line(v, (float)cue->position.x, (float)cue->position.y, (float)gx, (float)gy, 0.004f,
                      KB_SCENE_WHITE, true);
    kb_scene_add_line(v, (float)ax, (float)ay, (float)(ax + dx * 0.5), (float)(ay + dy * 0.5), 0.004f,
                      KB_SCENE_GOLD, false);
    v->ghost_ball = true;
    v->ghost_x = gx;
    v->ghost_y = gy;
    v->highlight_pocket = 5;
}

static bool render_test_view(const char *id, kb_physics_world *w, kb_scene_view *v)
{
    *v = kb_scene_view_default(w);
    v->time = 0.0f;
    if (!strcmp(id, "aim") || !strcmp(id, "ui")) {
        aim_view(v, w, true);
    } else if (!strcmp(id, "transform")) {
        aim_view(v, w, true);
        v->show_cue = false;
        v->eye[0] = 0.0; v->eye[1] = 0.0; v->eye[2] = 3.4;
        v->target[0] = 0.0; v->target[1] = 0.0; v->target[2] = 0.0;
        v->up[0] = -1.0; v->up[1] = 0.0; v->up[2] = 0.0;
    } else if (!strcmp(id, "clipping")) {
        /* Eye at the rail: the near plane cuts the cushion, the cue and a ball. */
        aim_view(v, w, true);
        v->cue_pull = 0.25;
        v->eye[0] = 0.52; v->eye[1] = -1.05; v->eye[2] = 0.09;
        v->target[0] = -0.1; v->target[1] = 0.6; v->target[2] = 0.02;
    } else if (!strcmp(id, "depth")) {
        /* Low along the table from behind the rack: balls hide each other. */
        v->eye[0] = 0.08; v->eye[1] = 1.85; v->eye[2] = 0.16;
        v->target[0] = 0.0; v->target[1] = 0.0; v->target[2] = 0.03;
    } else if (!strcmp(id, "uv") || !strcmp(id, "ball-orientation-livery")) {
        for (uint8_t i = 0; i < KB_MAX_BALLS; ++i) w->balls[i].active = false;
        kb_physics_ball_set(w, 1, (kb_vec3){-0.13, 0, 0});
        kb_physics_ball_set(w, 8, (kb_vec3){0, 0, 0});
        kb_physics_ball_set(w, 9, (kb_vec3){0.13, 0, 0});
        if (!strcmp(id, "ball-orientation-livery")) {
            w->balls[1].orientation = (kb_quat){0.24, 0.31, 0.11, 0.91};
            w->balls[8].orientation = (kb_quat){-0.18, 0.42, 0.09, 0.88};
            w->balls[9].orientation = (kb_quat){0.35, -0.16, 0.21, 0.90};
        }
        v->show_room = false;
        v->eye[0] = 0.0; v->eye[1] = -0.36; v->eye[2] = 0.13;
        v->target[0] = 0.0; v->target[1] = 0.0; v->target[2] = 0.026;
    } else if (!strcmp(id, "lighting-material")) {
        aim_view(v, w, false);
    } else if (!strcmp(id, "shadow")) {
        for (uint8_t i = 1; i < KB_MAX_BALLS; ++i) w->balls[i].active = false;
        const kb_vec3 c = w->balls[0].position;
        v->eye[0] = c.x + 0.32; v->eye[1] = c.y - 0.42; v->eye[2] = 0.3;
        v->target[0] = c.x; v->target[1] = c.y; v->target[2] = 0.0;
    } else {
        return false;
    }
    return true;
}

int kb_render_test_run(const char *directory, const char *scene_id, bool gl, const kb_runtime_content *content)
{
    static kb_physics_world world;
    static kb_match match;
    char path[4096];
    kb_scene_view view;
    if (!directory || !scene_id || strchr(scene_id, '/') || strchr(scene_id, '\\') ||
        snprintf(path, sizeof path, "%s/%s.ppm", directory, scene_id) >= (int)sizeof path ||
        !kb_game_begin_profile(&world, &match, UINT64_C(1337), &content->physics) ||
        !render_test_view(scene_id, &world, &view)) {
        fprintf(stderr, "render-test: unknown scene '%s' (scenes: %s)\n", scene_id ? scene_id : "",
                kb_render_test_scene_names());
        return 2;
    }
    /* The software rasterizer's pixels depend slightly on how the frame is
     * split into bands; reviewed hashes need one fixed split. */
    if (!gl && setenv("KILIX_BILLIARDS_THREADS", "1", 1) != 0) return 1;
    frame_source src = {NULL, &view};
    kb_session *s = NULL;
    if (!strcmp(scene_id, "ui")) {
        /* The game HUD composited over the scene, as the session draws it. */
        s = script(content, "aim");
        if (!s) return 1;
        src.session = s;
    }
    int status = render_frame("render-test", path, true, scene_id, 640, 400, gl, content, &src);
    kb_session_destroy(s);
    return status;
}
