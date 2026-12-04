/* Terminal front-end: renders the session with the software rasterizer and
 * presents frames through the Kitty graphics protocol. */
#include "kb_game.h"

#include "kb_gfx.h"
#include "kb_input_adapter.h"
#include "kb_pointer.h"
#include "kb_scene.h"
#include "kb_session.h"
#include "kb_shell.h"
#include "kilix_game_runtime.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct kb_live_game {
    kb_session_options options;
    kb_runtime_content content;
    kb_session *session;
    kb_gfx *gfx;
    kb_scene *scene;
    kb_canvas overlay;
    uint32_t *color;
    uint32_t *small;        /* 3D frame at the internal render scale */
    float *depth;
    unsigned width, height;
    double scale;           /* internal render scale, adapted to frame time */
    FILE *frame_log;        /* KILIX_BILLIARDS_FRAME_LOG, for tuning */
    unsigned long frames;
    double last_frame;
    kb_input_adapter input;
} kb_live_game;

/* Frame-time budget for the software 3D pass. */
#define RENDER_BUDGET_S 0.030
#define MIN_SCALE 0.35
#define START_SCALE 0.6 /* begin modest and grow: a busy machine never waits on a full-size first frame */
#define MAX_PIXELS 1400000.0

static double now_s(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* Bilinear upscale of the 3D frame to the presentation size. */
static void upscale(const uint32_t *src, unsigned sw, unsigned sh, uint32_t *dst, unsigned dw, unsigned dh)
{
    if (sw == dw && sh == dh) {
        memcpy(dst, src, (size_t)dw * dh * sizeof *dst);
        return;
    }
    uint32_t *xs = malloc((size_t)dw * 3 * sizeof *xs);
    if (!xs) return;
    for (unsigned x = 0; x < dw; ++x) {
        double sx = (x + 0.5) * (double)sw / dw - 0.5;
        if (sx < 0) sx = 0;
        unsigned x0 = (unsigned)sx;
        xs[x * 3] = x0;
        xs[x * 3 + 1] = x0 + 1 < sw ? x0 + 1 : x0;
        xs[x * 3 + 2] = (uint32_t)((sx - x0) * 256.0);
    }
    for (unsigned y = 0; y < dh; ++y) {
        double sy = (y + 0.5) * (double)sh / dh - 0.5;
        if (sy < 0) sy = 0;
        unsigned y0 = (unsigned)sy, y1 = y0 + 1 < sh ? y0 + 1 : y0;
        uint32_t wy = (uint32_t)((sy - y0) * 256.0);
        const uint32_t *r0 = src + (size_t)y0 * sw, *r1 = src + (size_t)y1 * sw;
        uint32_t *out = dst + (size_t)y * dw;
        for (unsigned x = 0; x < dw; ++x) {
            uint32_t wx = xs[x * 3 + 2], a = r0[xs[x * 3]], b = r0[xs[x * 3 + 1]], c = r1[xs[x * 3]],
                     d = r1[xs[x * 3 + 1]];
            /* Two channels at a time in 0x00ff00ff lanes. */
            uint32_t rb_top = (((a & 0xff00ffu) * (256u - wx) + (b & 0xff00ffu) * wx) >> 8) & 0xff00ffu;
            uint32_t g_top = (((a >> 8) & 0xffu) * (256u - wx) + ((b >> 8) & 0xffu) * wx) >> 8;
            uint32_t rb_bot = (((c & 0xff00ffu) * (256u - wx) + (d & 0xff00ffu) * wx) >> 8) & 0xff00ffu;
            uint32_t g_bot = (((c >> 8) & 0xffu) * (256u - wx) + ((d >> 8) & 0xffu) * wx) >> 8;
            uint32_t rb = ((rb_top * (256u - wy) + rb_bot * wy) >> 8) & 0xff00ffu;
            uint32_t g = (g_top * (256u - wy) + g_bot * wy) >> 8;
            out[x] = 0xff000000u | rb | (g << 8);
        }
    }
    free(xs);
}

static bool live_resize(kb_live_game *game, unsigned width, unsigned height)
{
    if (width < 64) width = 64;
    if (height < 64) height = 64;
    if (width > 4096) width = 4096;
    if (height > 2160) height = 2160;
    size_t count = (size_t)width * height;
    uint32_t *color = calloc(count, sizeof *color), *small = calloc(count, sizeof *small);
    float *depth = malloc(count * sizeof *depth);
    kb_canvas overlay = {0};
    if (!color || !small || !depth || !kb_canvas_init(&overlay, (int)width, (int)height)) {
        free(color);
        free(small);
        free(depth);
        kb_canvas_free(&overlay);
        return false;
    }
    free(game->color);
    free(game->small);
    free(game->depth);
    kb_canvas_free(&game->overlay);
    game->color = color;
    game->small = small;
    game->depth = depth;
    if (game->scale <= 0) game->scale = START_SCALE;
    double cap = sqrt(MAX_PIXELS / (double)count);
    if (game->scale > cap) game->scale = cap;
    game->overlay = overlay;
    game->width = width;
    game->height = height;
    return true;
}

static bool live_start(kilix_game_host *host, void *user)
{
    kb_live_game *game = user;
    int w = kittyts_width(kilix_game_host_terminal(host)), h = kittyts_height(kilix_game_host_terminal(host));
    if (w < 64) w = 640;
    if (h < 64) h = 400;
    if (!live_resize(game, (unsigned)w, (unsigned)h)) return false;
    game->gfx = kb_gfx_create_soft(4096, 2160);
    if (!game->gfx) return false;
    game->scene = kb_scene_create(game->gfx, &game->content.physics);
    if (!game->scene) return false;
    game->options.content = &game->content;
    game->options.gpu = false;
    game->session = kb_session_create(&game->options);
    if (!game->session) return false;
    kb_input_adapter_init(&game->input);
    const char *log = getenv("KILIX_BILLIARDS_FRAME_LOG");
    if (log && *log) game->frame_log = fopen(log, "w");
    return true;
}

static void feed(kb_live_game *game, const kb_input *in) { kb_session_input(game->session, in); }

static void live_event(kilix_game_host *host, void *user, const kittyin_event *event)
{
    kb_live_game *game = user;
    kb_input in;
    memset(&in, 0, sizeof in);
    if (event->kind == KITTYIN_EVENT_FOCUS) {
        if (!event->data.focus.focused) {
            kittyin_action_event released[KB_INPUT_EVENT_CAPACITY];
            (void)kb_input_adapter_release_all(&game->input, released, KB_INPUT_EVENT_CAPACITY);
        }
        in.kind = KB_INPUT_FOCUS;
        in.focused = event->data.focus.focused;
        feed(game, &in);
        return;
    }
    if (event->kind == KITTYIN_EVENT_MOUSE) {
        const kittyin_mouse_event *m = &event->data.mouse;
        double px, py;
        kittyts_session *term = kilix_game_host_terminal(host);
        if (!kb_pointer_local_coordinates(m->x, m->y, kittyts_origin_x(term), kittyts_origin_y(term), game->width,
                                          game->height, &px, &py))
            return;
        in.x = px;
        in.y = py;
        in.shift = (m->modifiers & KITTYKB_MOD_SHIFT) != 0;
        if (m->action == KITTYIN_MOUSE_WHEEL) {
            in.kind = KB_INPUT_POINTER_WHEEL;
            in.wheel = m->wheel_y < 0 ? 1.0 : (m->wheel_y > 0 ? -1.0 : 0.0);
            if (in.wheel == 0) return;
        } else if (m->action == KITTYIN_MOUSE_PRESS || m->action == KITTYIN_MOUSE_RELEASE) {
            in.kind = KB_INPUT_POINTER_BUTTON;
            in.button = m->button;
            in.pressed = m->action == KITTYIN_MOUSE_PRESS;
        } else {
            in.kind = KB_INPUT_POINTER_MOVE;
        }
        feed(game, &in);
        return;
    }
    if (event->kind != KITTYIN_EVENT_KEY) return;
    const kittykb_event *key = &event->data.key;
    if (key->action != KITTYKB_ACTION_PRESS && key->action != KITTYKB_ACTION_REPEAT &&
        key->action != KITTYKB_ACTION_RELEASE)
        return;
    in.kind = KB_INPUT_KEY;
    if (key->action == KITTYKB_ACTION_RELEASE) {
        /* releases let held aim and power keys move smoothly */
        in.key = kb_shell_key_from_terminal(key->key);
        if (in.key) feed(game, &in);
        return;
    }
    in.pressed = true;
    in.repeat = key->action == KITTYKB_ACTION_REPEAT;
    in.shift = (key->modifiers & KITTYKB_MOD_SHIFT) != 0;
    if ((key->modifiers & KITTYKB_MOD_CTRL) && (key->key == 'c' || key->key == 'C')) {
        kb_session_save(game->session);
        kilix_game_host_request_stop(host);
        return;
    }
    in.key = kb_shell_key_from_terminal(key->key);
    if (in.key) feed(game, &in);
}

static bool live_step(kilix_game_host *host, void *user, double step_seconds)
{
    kb_live_game *game = user;
    kittyin_action_event actions[KB_INPUT_EVENT_CAPACITY];
    struct timespec ts = {0};
    int64_t now_ms = 0;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) now_ms = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    size_t count = kb_input_adapter_poll(&game->input, now_ms, actions, KB_INPUT_EVENT_CAPACITY);
    double ms = step_seconds * 1000.0;
    count += kb_input_adapter_advance(&game->input, ms > (double)UINT32_MAX ? UINT32_MAX : (uint32_t)(ms + .5),
                                      actions + count, KB_INPUT_EVENT_CAPACITY - count);
    for (size_t i = 0; i < count; ++i) {
        kb_input in;
        bool pressed = actions[i].phase != KITTYIN_ACTION_RELEASE;
        if (kb_session_action_input((kb_action)actions[i].action, pressed, actions[i].phase == KITTYIN_ACTION_REPEAT, &in))
            feed(game, &in);
    }
    if (!kb_session_update(game->session, step_seconds)) return false;
    if (kb_session_quit_requested(game->session)) kilix_game_host_request_stop(host);
    return true;
}

static bool live_render(kilix_game_host *host, void *user, double alpha)
{
    kb_live_game *game = user;
    int rw = 0, rh = 0;
    (void)alpha;
    if (kittyts_check_resize(kilix_game_host_terminal(host), &rw, &rh))
        if (!live_resize(game, (unsigned)rw, (unsigned)rh)) return false;
    kb_scene_view view;
    kb_session_frame(game->session, game->width, game->height, &view, &game->overlay);
    kr3d_frame_result result = {.struct_size = sizeof result};
    double max_scale = fmin(1.0, sqrt(MAX_PIXELS / ((double)game->width * game->height)));
    if (game->scale > max_scale) game->scale = max_scale;
    unsigned rw3 = (unsigned)(game->width * game->scale + 0.5), rh3 = (unsigned)(game->height * game->scale + 0.5);
    if (rw3 < 32) rw3 = 32;
    if (rh3 < 32) rh3 = 32;
    if (rw3 > game->width) rw3 = game->width;
    if (rh3 > game->height) rh3 = game->height;
    double t0 = now_s();
    if (!kb_scene_render(game->scene, &view, rw3, rh3, game->small, game->depth, NULL, &result)) return false;
    double spent = now_s() - t0;
    if (!view.skip_world) {
        /* Steer the pixel count toward the budget, gently. */
        double want = game->scale * sqrt(RENDER_BUDGET_S / fmax(spent, 1e-3));
        want = fmax(MIN_SCALE, fmin(max_scale, want));
        /* drop at once when a frame is far over budget, grow back gently */
        game->scale += (want - game->scale) * (spent > 2.0 * RENDER_BUDGET_S ? 1.0 : 0.25);
    }
    upscale(game->small, rw3, rh3, game->color, game->width, game->height);
    kb_canvas_composite(game->color, (int)game->width, (int)game->height, &game->overlay);
    double t1 = now_s();
    bool presented = kittyts_present(kilix_game_host_terminal(host), (const uint8_t *)game->color, (int)game->width,
                                     (int)game->height);
    if (game->frame_log) {
        double t2 = now_s();
        fprintf(game->frame_log, "frame=%lu size=%ux%u render=%ux%u scene_ms=%.1f compose_ms=%.1f present_ms=%.1f interval_ms=%.1f\n",
                ++game->frames, game->width, game->height, rw3, rh3, spent * 1e3, (t1 - t0 - spent) * 1e3,
                (t2 - t1) * 1e3, game->last_frame > 0 ? (t2 - game->last_frame) * 1e3 : 0.0);
        game->last_frame = t2;
    }
    return presented;
}

static void live_stop(kilix_game_host *host, void *user)
{
    kb_live_game *game = user;
    (void)host;
    kb_input_adapter_close(&game->input);
    if (game->frame_log) fclose(game->frame_log);
    game->frame_log = NULL;
    kb_session_destroy(game->session);
    game->session = NULL;
    kb_scene_destroy(game->scene);
    game->scene = NULL;
    kb_gfx_destroy(game->gfx);
    game->gfx = NULL;
    kb_canvas_free(&game->overlay);
    free(game->color);
    free(game->small);
    free(game->depth);
    game->color = NULL;
    game->small = NULL;
    game->depth = NULL;
}

int kb_terminal_run_session(const struct kb_session_options *options)
{
    kb_live_game game;
    kilix_game_host host;
    kilix_game_host_options ho;
    kilix_game_host_callbacks callbacks = {live_start, live_event, live_step, live_render, live_stop};
    int rc;
    if (!options || !kb_shell_content_valid(options->content)) return 2;
    memset(&game, 0, sizeof game);
    game.options = *options;
    game.content = *options->content;
    kilix_game_host_options_init(&ho);
    ho.clock.step_ns = INT64_C(1000000000) / KB_PHYSICS_HZ;
    /* Up to 0.15 s of simulation per frame, so a slow frame never puts the
     * balls into slow motion. */
    ho.clock.max_steps_per_frame = 36;
    ho.terminal.framebuffer.min_width = 64;
    ho.terminal.framebuffer.min_height = 64;
    ho.terminal.framebuffer.max_width = 4096;
    ho.terminal.framebuffer.max_height = 2160;
    ho.terminal.mouse_tracking = KITTYIN_MOUSE_TRACKING_MOTION;
    ho.terminal.pixel_mouse = true;
    /* A terminal that is still opening its tab can answer the graphics probe
     * late: wait longer, then start once more, so a late reply still counts
     * instead of ending the game before it starts. */
    ho.terminal.framebuffer.probe_timeout_ms = 3000;
    rc = kilix_game_host_run(&host, &ho, &callbacks, &game);
    if (rc != EXIT_SUCCESS && host.terminal_errno == ENOTSUP && host.suspension_count == 0)
        rc = kilix_game_host_run(&host, &ho, &callbacks, &game);
    if (rc != EXIT_SUCCESS && host.terminal_errno != 0 && host.suspension_count == 0)
        fprintf(stderr, "kilix-billiards: cannot start in this terminal: %s\n"
                        "Run it in a Kitty-graphics terminal (Kilix, kitty), or use "
                        "--renderer=gl in a Wayland session.\n",
                host.terminal_errno == ENOTSUP ? "no Kitty graphics support"
                                               : strerror(host.terminal_errno));
    return rc;
}

int kb_terminal_run_content_notice(bool practice, const kb_runtime_content *content, kb_notice_code initial_notice)
{
    kb_session_options o;
    if (!kb_shell_content_valid(content) || initial_notice > KB_NOTICE_RUNTIME_FATAL) return 2;
    kb_session_options_default(&o);
    o.launch = practice ? KB_LAUNCH_PRACTICE : KB_LAUNCH_MATCH;
    o.content = content;
    o.initial_notice = initial_notice;
    return kb_terminal_run_session(&o);
}

int kb_terminal_run_content(bool practice, const kb_runtime_content *content)
{
    return kb_terminal_run_content_notice(practice, content, KB_NOTICE_NONE);
}

int kb_terminal_run_profile(bool practice, const kb_physics_profile *profile)
{
    kb_runtime_content content = kb_shell_content_from_profile(profile);
    return kb_terminal_run_content(practice, &content);
}

int kb_terminal_run(bool practice)
{
    kb_physics_profile profile = kb_physics_default_profile();
    return kb_terminal_run_profile(practice, &profile);
}
