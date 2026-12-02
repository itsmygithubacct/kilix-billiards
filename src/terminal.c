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
    float *depth;
    unsigned width, height;
    kb_input_adapter input;
} kb_live_game;

static bool live_resize(kb_live_game *game, unsigned width, unsigned height)
{
    if (width < 64) width = 64;
    if (height < 64) height = 64;
    if (width > 4096) width = 4096;
    if (height > 2160) height = 2160;
    size_t count = (size_t)width * height;
    uint32_t *color = calloc(count, sizeof *color);
    float *depth = malloc(count * sizeof *depth);
    kb_canvas overlay = {0};
    if (!color || !depth || !kb_canvas_init(&overlay, (int)width, (int)height)) {
        free(color);
        free(depth);
        kb_canvas_free(&overlay);
        return false;
    }
    free(game->color);
    free(game->depth);
    kb_canvas_free(&game->overlay);
    game->color = color;
    game->depth = depth;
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
    if (key->action == KITTYKB_ACTION_RELEASE) return;
    if (key->action != KITTYKB_ACTION_PRESS && key->action != KITTYKB_ACTION_REPEAT) return;
    in.kind = KB_INPUT_KEY;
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
        if (actions[i].phase == KITTYIN_ACTION_RELEASE) continue;
        if (kb_session_action_input((kb_action)actions[i].action, true, actions[i].phase == KITTYIN_ACTION_REPEAT, &in))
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
    if (!kb_scene_render(game->scene, &view, game->width, game->height, game->color, game->depth, &game->overlay,
                         &result))
        return false;
    return kittyts_present(kilix_game_host_terminal(host), (const uint8_t *)game->color, (int)game->width,
                           (int)game->height);
}

static void live_stop(kilix_game_host *host, void *user)
{
    kb_live_game *game = user;
    (void)host;
    kb_input_adapter_close(&game->input);
    kb_session_destroy(game->session);
    game->session = NULL;
    kb_scene_destroy(game->scene);
    game->scene = NULL;
    kb_gfx_destroy(game->gfx);
    game->gfx = NULL;
    kb_canvas_free(&game->overlay);
    free(game->color);
    free(game->depth);
    game->color = NULL;
    game->depth = NULL;
}

int kb_terminal_run_session(const struct kb_session_options *options)
{
    kb_live_game game;
    kilix_game_host host;
    kilix_game_host_options ho;
    kilix_game_host_callbacks callbacks = {live_start, live_event, live_step, live_render, live_stop};
    if (!options || !kb_shell_content_valid(options->content)) return 2;
    memset(&game, 0, sizeof game);
    game.options = *options;
    game.content = *options->content;
    kilix_game_host_options_init(&ho);
    ho.clock.step_ns = INT64_C(1000000000) / KB_PHYSICS_HZ;
    ho.clock.max_steps_per_frame = 16;
    ho.terminal.framebuffer.min_width = 64;
    ho.terminal.framebuffer.min_height = 64;
    ho.terminal.framebuffer.max_width = 4096;
    ho.terminal.framebuffer.max_height = 2160;
    ho.terminal.mouse_tracking = KITTYIN_MOUSE_TRACKING_MOTION;
    ho.terminal.pixel_mouse = true;
    return kilix_game_host_run(&host, &ho, &callbacks, &game);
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
