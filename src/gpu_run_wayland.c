/* Wayland/EGL front-end: renders the session through OpenGL in a native
 * window.  Game logic, UI and audio live in the session. */
#include "kb_gpu.h"
#include "kb_gpu_platform.h"

#include "kb_gfx.h"
#include "kb_input_adapter.h"
#include "kb_scene.h"
#include "kb_session.h"
#include "kb_shell.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_ns(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) return 0;
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

static void log_failure(const char *where, kb_gpu_failure f)
{
    fprintf(stderr, "GPU %s failed: stage=%d code=%d %s\n", where, (int)f.stage, (int)f.technical_code,
            f.message[0] ? f.message : "no technical detail");
}

static void translate_event(kb_session *session, const kb_gpu_event *ev)
{
    kb_input in;
    memset(&in, 0, sizeof in);
    in.x = ev->surface_x;
    in.y = ev->surface_y;
    switch (ev->kind) {
    case KB_GPU_EVENT_KEY:
        if (!ev->pressed) return;
        in.kind = KB_INPUT_KEY;
        in.key = kb_shell_key_from_gpu(ev->key);
        in.pressed = true;
        in.repeat = ev->repeat;
        in.shift = ev->shift;
        if (!in.key) return;
        break;
    case KB_GPU_EVENT_FOCUS:
        in.kind = KB_INPUT_FOCUS;
        in.focused = ev->focused;
        break;
    case KB_GPU_EVENT_OVERFLOW:
        in.kind = KB_INPUT_POINTER_LEAVE;
        break;
    case KB_GPU_EVENT_POINTER_LEAVE: in.kind = KB_INPUT_POINTER_LEAVE; break;
    case KB_GPU_EVENT_POINTER_ENTER:
    case KB_GPU_EVENT_POINTER_MOTION: in.kind = KB_INPUT_POINTER_MOVE; break;
    case KB_GPU_EVENT_POINTER_BUTTON:
        in.kind = KB_INPUT_POINTER_BUTTON;
        in.button = ev->button == KB_GPU_POINTER_BUTTON_LEFT ? 1 : ev->button == KB_GPU_POINTER_BUTTON_RIGHT ? 3 : 0;
        in.pressed = ev->pressed;
        if (!in.button) return;
        break;
    case KB_GPU_EVENT_POINTER_AXIS: {
        double v = ev->axis_y120 ? (double)ev->axis_y120 / 120.0 : ev->axis_y;
        if (v == 0) return;
        in.kind = KB_INPUT_POINTER_WHEEL;
        in.wheel = v > 0 ? -1.0 : 1.0;
        break;
    }
    }
    kb_session_input(session, &in);
}

int kb_gpu_run_session(const struct kb_session_options *options)
{
    kb_gpu_window *window = NULL;
    kb_gfx *gfx = NULL;
    kb_scene *scene = NULL;
    kb_session *session = NULL;
    kb_canvas overlay = {0};
    kb_input_adapter input;
    bool input_ready = false;
    kb_gpu_failure failure = {0};
    kb_gpu_frame_pacer pacer;
    char error[128];
    int status = 1;
    uint64_t trace_frame = 0;
    const char *trace_env = getenv("KILIX_GPU_FRAME_TRACE");
    bool trace = trace_env && *trace_env && strcmp(trace_env, "0") != 0;
    if (!options || !kb_shell_content_valid(options->content)) return 2;
    if (!kb_gpu_window_create_diagnostic(1280, 800, "Kilix Billiards", &window, error, sizeof error, &failure)) {
        log_failure("backend create", failure);
        return 2;
    }
    gfx = kb_gfx_create_gl(KB_GPU_MAX_WIDTH, KB_GPU_MAX_HEIGHT, false);
    if (!gfx) {
        fputs("GPU renderer initialization failed\n", stderr);
        kb_gpu_window_destroy(window);
        return 2;
    }
    scene = kb_scene_create(gfx, &options->content->physics);
    if (!scene) {
        fputs("GPU scene initialization failed\n", stderr);
        kb_gfx_destroy(gfx);
        kb_gpu_window_destroy(window);
        return 2;
    }
    {
        kb_session_options o = *options;
        o.gpu = true;
        session = kb_session_create(&o);
    }
    if (!session) goto done;
    kb_input_adapter_init(&input);
    input_ready = true;

    uint64_t previous = now_ns(), input_previous = previous;
    bool was_renderable = kb_gpu_window_renderable(window), first = true;
    kb_gpu_frame_pacer_init(&pacer, 60, previous);
    /* Nested Wayland/PipeWire presentation must keep advancing while
     * visible: if commits stop, the compositor can retain every EGL buffer
     * and the first clear after idle blocks on its slow repaint fallback. */
    while (!kb_gpu_window_should_close(window) && !kb_session_quit_requested(session)) {
        kb_gpu_event ev;
        kittyin_action_event actions[KB_INPUT_EVENT_CAPACITY];
        uint64_t dispatch_now = now_ns(), input_elapsed = dispatch_now - input_previous;
        int timeout = was_renderable && kb_gpu_window_frame_ready(window)
                          ? kb_gpu_frame_pacer_timeout_ms(&pacer, dispatch_now, 100)
                          : 100;
        if (!kb_gpu_window_dispatch(window, timeout)) goto done;
        input_previous = dispatch_now;
        size_t count = kb_input_adapter_poll(&input, (int64_t)(dispatch_now / UINT64_C(1000000)), actions,
                                             KB_INPUT_EVENT_CAPACITY);
        uint64_t ems = input_elapsed / UINT64_C(1000000);
        count += kb_input_adapter_advance(&input, ems > UINT32_MAX ? UINT32_MAX : (uint32_t)ems, actions + count,
                                          KB_INPUT_EVENT_CAPACITY - count);
        for (size_t i = 0; i < count; ++i) {
            kb_input in;
            if (actions[i].phase == KITTYIN_ACTION_RELEASE) continue;
            if (kb_session_action_input((kb_action)actions[i].action, true,
                                        actions[i].phase == KITTYIN_ACTION_REPEAT, &in))
                kb_session_input(session, &in);
        }
        while (kb_gpu_window_next_event(window, &ev)) {
            if (ev.kind == KB_GPU_EVENT_FOCUS && !ev.focused) {
                kittyin_action_event released[KB_INPUT_EVENT_CAPACITY];
                (void)kb_input_adapter_release_all(&input, released, KB_INPUT_EVENT_CAPACITY);
            }
            translate_event(session, &ev);
        }

        uint64_t current = now_ns();
        bool renderable = kb_gpu_window_renderable(window);
        if (renderable != was_renderable) {
            was_renderable = renderable;
            if (!renderable) {
                kb_input in = {.kind = KB_INPUT_FOCUS, .focused = false};
                kb_session_input(session, &in);
            }
            previous = current;
            kb_gpu_frame_pacer_reset(&pacer, current);
            first = renderable;
        }
        uint64_t elapsed = current - previous;
        previous = current;
        if (elapsed > UINT64_C(250000000)) elapsed = UINT64_C(250000000);
        if (!kb_session_update(session, (double)elapsed / 1e9)) goto done;

        if (renderable && kb_gpu_window_frame_ready(window) && (first || kb_gpu_frame_pacer_consume(&pacer, current))) {
            uint64_t frame_start = now_ns();
            unsigned w = kb_gpu_window_width(window), h = kb_gpu_window_height(window);
            if (first) kb_gpu_frame_pacer_reset(&pacer, current);
            first = false;
            if (overlay.width != (int)w || overlay.height != (int)h) {
                kb_canvas_free(&overlay);
                if (!kb_canvas_init(&overlay, (int)w, (int)h)) goto done;
            }
            if (!kb_gpu_window_request_frame(window)) goto done;
            kb_scene_view view;
            kr3d_frame_result result = {.struct_size = sizeof result};
            kb_session_frame(session, w, h, &view, &overlay);
            if (!kb_scene_render(scene, &view, w, h, NULL, NULL, &overlay, &result)) {
                fprintf(stderr, "GPU scene draw failed: %s\n", kb_scene_error(scene));
                goto done;
            }
            uint64_t draw_end = now_ns();
            if (!kb_gpu_window_swap_diagnostic(window, &failure)) {
                log_failure("swap", failure);
                goto done;
            }
            if (trace) {
                uint64_t frame_end = now_ns();
                fprintf(stderr,
                        "kilix-billiards: frame-work frame=%" PRIu64 " width=%u height=%u work_ns=%" PRIu64
                        " draw_ns=%" PRIu64 " swap_ns=%" PRIu64 "\n",
                        ++trace_frame, w, h, frame_end - frame_start, draw_end - frame_start, frame_end - draw_end);
            }
        }
    }
    status = 0;
done:
    if (input_ready) kb_input_adapter_close(&input);
    kb_session_destroy(session);
    kb_canvas_free(&overlay);
    kb_scene_destroy(scene);
    kb_gfx_destroy(gfx);
    kb_gpu_window_destroy(window);
    return status;
}

int kb_gpu_run_content(bool practice, const kb_runtime_content *content)
{
    kb_session_options o;
    if (!kb_shell_content_valid(content)) return 2;
    kb_session_options_default(&o);
    o.launch = practice ? KB_LAUNCH_PRACTICE : KB_LAUNCH_MATCH;
    o.content = content;
    return kb_gpu_run_session(&o);
}

int kb_gpu_run_profile(bool practice, const kb_physics_profile *profile)
{
    kb_runtime_content content = kb_shell_content_from_profile(profile);
    return kb_gpu_run_content(practice, &content);
}

int kb_gpu_run(bool practice)
{
    kb_physics_profile profile = kb_physics_default_profile();
    return kb_gpu_run_profile(practice, &profile);
}
