#ifndef KB_GPU_PLATFORM_H
#define KB_GPU_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

typedef struct kb_gpu_window kb_gpu_window;
typedef enum kb_gpu_key {
    KB_GPU_KEY_NONE=0, KB_GPU_KEY_ESCAPE, KB_GPU_KEY_ENTER, KB_GPU_KEY_SPACE,
    KB_GPU_KEY_LEFT, KB_GPU_KEY_RIGHT, KB_GPU_KEY_UP, KB_GPU_KEY_DOWN,
    KB_GPU_KEY_A, KB_GPU_KEY_D, KB_GPU_KEY_G, KB_GPU_KEY_H, KB_GPU_KEY_I, KB_GPU_KEY_J,
    KB_GPU_KEY_K, KB_GPU_KEY_L, KB_GPU_KEY_O, KB_GPU_KEY_Q, KB_GPU_KEY_R,
    KB_GPU_KEY_P, KB_GPU_KEY_LEFT_BRACKET, KB_GPU_KEY_RIGHT_BRACKET,
    KB_GPU_KEY_TAB, KB_GPU_KEY_C, KB_GPU_KEY_V, KB_GPU_KEY_W, KB_GPU_KEY_S
} kb_gpu_key;
typedef struct kb_gpu_event {
    kb_gpu_key key;
    bool pressed;
    bool repeat;
} kb_gpu_event;

bool kb_gpu_window_create(uint32_t width,uint32_t height,const char *title,
                          kb_gpu_window **out,char *error,uint32_t error_size);
void kb_gpu_window_destroy(kb_gpu_window *window);
bool kb_gpu_window_dispatch(kb_gpu_window *window,int timeout_ms);
bool kb_gpu_window_next_event(kb_gpu_window *window,kb_gpu_event *event);
bool kb_gpu_window_should_close(const kb_gpu_window *window);
uint32_t kb_gpu_window_width(const kb_gpu_window *window);
uint32_t kb_gpu_window_height(const kb_gpu_window *window);
bool kb_gpu_window_swap(kb_gpu_window *window);

#endif
