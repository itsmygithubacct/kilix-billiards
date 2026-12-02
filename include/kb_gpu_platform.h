#ifndef KB_GPU_PLATFORM_H
#define KB_GPU_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

typedef struct kb_gpu_window kb_gpu_window;
typedef enum kb_gpu_failure_stage {
    KB_GPU_FAILURE_NONE=0,
    KB_GPU_FAILURE_PLATFORM_CREATE,
    KB_GPU_FAILURE_SCENE_INIT,
    KB_GPU_FAILURE_FRAME_BEGIN,
    KB_GPU_FAILURE_DRAW_SUBMIT,
    KB_GPU_FAILURE_FRAME_END,
    KB_GPU_FAILURE_SWAP
} kb_gpu_failure_stage;
enum { KB_GPU_FAILURE_MESSAGE_CAPACITY=160 };
typedef struct kb_gpu_failure {
    kb_gpu_failure_stage stage;
    int32_t technical_code;
    char message[KB_GPU_FAILURE_MESSAGE_CAPACITY];
} kb_gpu_failure;
enum { KB_GPU_MIN_WIDTH=320, KB_GPU_MIN_HEIGHT=200,
       KB_GPU_MAX_WIDTH=4096, KB_GPU_MAX_HEIGHT=4096,
       KB_GPU_EVENT_CAPACITY=64 };
typedef enum kb_gpu_key {
    KB_GPU_KEY_NONE=0, KB_GPU_KEY_ESCAPE, KB_GPU_KEY_ENTER, KB_GPU_KEY_SPACE,
    KB_GPU_KEY_LEFT, KB_GPU_KEY_RIGHT, KB_GPU_KEY_UP, KB_GPU_KEY_DOWN,
    KB_GPU_KEY_A, KB_GPU_KEY_D, KB_GPU_KEY_G, KB_GPU_KEY_H, KB_GPU_KEY_I, KB_GPU_KEY_J,
    KB_GPU_KEY_K, KB_GPU_KEY_L, KB_GPU_KEY_O, KB_GPU_KEY_Q, KB_GPU_KEY_R,
    KB_GPU_KEY_P, KB_GPU_KEY_LEFT_BRACKET, KB_GPU_KEY_RIGHT_BRACKET,
    KB_GPU_KEY_TAB, KB_GPU_KEY_C, KB_GPU_KEY_V, KB_GPU_KEY_W, KB_GPU_KEY_S,
    KB_GPU_KEY_X, KB_GPU_KEY_Z, KB_GPU_KEY_B, KB_GPU_KEY_E, KB_GPU_KEY_F,
    KB_GPU_KEY_M, KB_GPU_KEY_N, KB_GPU_KEY_U, KB_GPU_KEY_T, KB_GPU_KEY_Y,
    KB_GPU_KEY_BACKSPACE, KB_GPU_KEY_MINUS, KB_GPU_KEY_EQUAL, KB_GPU_KEY_F1
} kb_gpu_key;
typedef enum kb_gpu_event_kind {
    KB_GPU_EVENT_KEY=0,
    KB_GPU_EVENT_FOCUS,
    KB_GPU_EVENT_POINTER_ENTER,
    KB_GPU_EVENT_POINTER_LEAVE,
    KB_GPU_EVENT_POINTER_MOTION,
    KB_GPU_EVENT_POINTER_BUTTON,
    KB_GPU_EVENT_POINTER_AXIS,
    KB_GPU_EVENT_OVERFLOW
} kb_gpu_event_kind;
typedef enum kb_gpu_pointer_button {
    KB_GPU_POINTER_BUTTON_NONE=0,
    KB_GPU_POINTER_BUTTON_LEFT,
    KB_GPU_POINTER_BUTTON_RIGHT
} kb_gpu_pointer_button;
typedef struct kb_gpu_event {
    kb_gpu_event_kind kind;
    kb_gpu_key key;
    kb_gpu_pointer_button button;
    bool pressed;
    bool repeat;
    bool focused;
    bool shift;
    double surface_x,surface_y;
    double axis_x,axis_y;
    int32_t axis_x120,axis_y120;
} kb_gpu_event;

/* Fixed storage used by the platform adapter. Overflow is coalesced into one
 * explicit event delivered after all events accepted before the overflow. */
typedef struct kb_gpu_event_buffer {
    kb_gpu_event events[KB_GPU_EVENT_CAPACITY];
    unsigned read_at,write_at;
    bool overflow_pending;
} kb_gpu_event_buffer;

/* Protocol-rate keyboard repetition, separated from Wayland I/O so timing and
 * focus/release behavior are identical and directly testable. */
typedef struct kb_gpu_repeat_state {
    kb_gpu_key key;
    uint64_t next_ns,interval_ns;
    int32_t rate_hz,delay_ms;
    bool active;
} kb_gpu_repeat_state;

typedef struct kb_gpu_frame_pacer {
    uint64_t period_ns,next_deadline_ns,last_now_ns;
    bool started;
} kb_gpu_frame_pacer;

typedef enum kb_gpu_present_mode {
    KB_GPU_PRESENT_DEADLINE=0,
    KB_GPU_PRESENT_VSYNC
} kb_gpu_present_mode;

void kb_gpu_frame_pacer_init(kb_gpu_frame_pacer *pacer,uint32_t refresh_hz,
                             uint64_t now_ns);
void kb_gpu_frame_pacer_reset(kb_gpu_frame_pacer *pacer,uint64_t now_ns);
int kb_gpu_frame_pacer_timeout_ms(const kb_gpu_frame_pacer *pacer,
                                  uint64_t now_ns,int idle_timeout_ms);
bool kb_gpu_frame_pacer_consume(kb_gpu_frame_pacer *pacer,uint64_t now_ns);
kb_gpu_present_mode kb_gpu_present_mode_select(bool swap_interval_enabled);
void kb_gpu_repeat_configure(kb_gpu_repeat_state *state,int32_t rate_hz,
                             int32_t delay_ms);
void kb_gpu_repeat_key(kb_gpu_repeat_state *state,kb_gpu_key key,bool pressed,
                       bool repeatable,uint64_t now_ns);
bool kb_gpu_repeat_next(kb_gpu_repeat_state *state,uint64_t now_ns,
                        kb_gpu_event *event);
void kb_gpu_repeat_cancel(kb_gpu_repeat_state *state);

static inline void kb_gpu_event_buffer_reset(kb_gpu_event_buffer *buffer)
{if(buffer)*buffer=(kb_gpu_event_buffer){0};}
static inline bool kb_gpu_event_buffer_push(kb_gpu_event_buffer *buffer,
                                             kb_gpu_event event)
{if(!buffer)return false;unsigned next=(buffer->write_at+1u)%KB_GPU_EVENT_CAPACITY;if(next==buffer->read_at){buffer->overflow_pending=true;return false;}buffer->events[buffer->write_at]=event;buffer->write_at=next;return true;}
static inline bool kb_gpu_event_buffer_pop(kb_gpu_event_buffer *buffer,
                                            kb_gpu_event *event)
{if(!buffer||!event)return false;if(buffer->read_at!=buffer->write_at){*event=buffer->events[buffer->read_at];buffer->read_at=(buffer->read_at+1u)%KB_GPU_EVENT_CAPACITY;return true;}if(buffer->overflow_pending){*event=(kb_gpu_event){.kind=KB_GPU_EVENT_OVERFLOW};buffer->overflow_pending=false;return true;}return false;}

/* A zero compositor suggestion retains current. Nonzero suggestions are
 * clamped to the backend's published safe range. */
static inline uint32_t kb_gpu_dimension_resolve(uint32_t suggested,
                                                uint32_t current,
                                                uint32_t minimum,
                                                uint32_t maximum)
{if(!minimum||minimum>maximum)return 0;if(!suggested)suggested=current;if(suggested<minimum)return minimum;if(suggested>maximum)return maximum;return suggested;}
static inline bool kb_gpu_surface_renderable(bool configured,bool suspended)
{return configured&&!suspended;}

bool kb_gpu_window_create(uint32_t width,uint32_t height,const char *title,
                          kb_gpu_window **out,char *error,uint32_t error_size);
bool kb_gpu_window_create_diagnostic(uint32_t width,uint32_t height,
                          const char *title,kb_gpu_window **out,char *error,
                          uint32_t error_size,kb_gpu_failure *failure);
void kb_gpu_window_destroy(kb_gpu_window *window);
bool kb_gpu_window_dispatch(kb_gpu_window *window,int timeout_ms);
bool kb_gpu_window_next_event(kb_gpu_window *window,kb_gpu_event *event);
bool kb_gpu_window_should_close(const kb_gpu_window *window);
bool kb_gpu_window_renderable(const kb_gpu_window *window);
bool kb_gpu_window_frame_ready(const kb_gpu_window *window);
bool kb_gpu_window_request_frame(kb_gpu_window *window);
kb_gpu_present_mode kb_gpu_window_present_mode(const kb_gpu_window *window);
uint32_t kb_gpu_window_width(const kb_gpu_window *window);
uint32_t kb_gpu_window_height(const kb_gpu_window *window);
bool kb_gpu_window_swap(kb_gpu_window *window);
bool kb_gpu_window_swap_diagnostic(kb_gpu_window *window,
                                   kb_gpu_failure *failure);
kb_gpu_failure kb_gpu_window_get_failure(const kb_gpu_window *window);

#endif
