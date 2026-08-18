#include "kb_gpu_platform.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
#ifdef KB_HAVE_GPU
    const char *display=getenv("WAYLAND_DISPLAY");
    kb_gpu_window *window=NULL;char error[160]={0};
    if(!display||!*display){puts("native Wayland lifecycle skipped: WAYLAND_DISPLAY is unset");return 0;}
    assert(kb_gpu_window_create(641,359,"Kilix Billiards lifecycle test",&window,error,sizeof error));
    assert(window);
    assert(kb_gpu_window_width(window)>=KB_GPU_MIN_WIDTH&&kb_gpu_window_width(window)<=KB_GPU_MAX_WIDTH);
    assert(kb_gpu_window_height(window)>=KB_GPU_MIN_HEIGHT&&kb_gpu_window_height(window)<=KB_GPU_MAX_HEIGHT);
    assert(kb_gpu_window_dispatch(window,0));
    assert(!kb_gpu_window_should_close(window));
    assert(kb_gpu_window_renderable(window));
    assert(kb_gpu_window_frame_ready(window));
    assert(kb_gpu_window_request_frame(window));
    assert(!kb_gpu_window_frame_ready(window));
    assert(kb_gpu_window_swap(window));
    {unsigned attempts=0;while(!kb_gpu_window_frame_ready(window)&&attempts++<100u)assert(kb_gpu_window_dispatch(window,10));assert(kb_gpu_window_frame_ready(window));}
    kb_gpu_window_destroy(window);
    puts("native Wayland create/configure/dispatch/swap/destroy passed");
#else
    puts("native Wayland lifecycle skipped: GPU backend not built");
#endif
    return 0;
}
