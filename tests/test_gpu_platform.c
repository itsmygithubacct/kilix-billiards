#include "kb_gpu_platform.h"

#include <assert.h>
#include <string.h>

static void dimensions(void)
{
    assert(kb_gpu_dimension_resolve(0,960,320,4096)==960);
    assert(kb_gpu_dimension_resolve(1,960,320,4096)==320);
    assert(kb_gpu_dimension_resolve(8192,960,320,4096)==4096);
    assert(kb_gpu_dimension_resolve(777,960,320,4096)==777);
    assert(kb_gpu_dimension_resolve(0,0,320,4096)==320);
    assert(kb_gpu_dimension_resolve(100,100,0,4096)==0);
    assert(kb_gpu_dimension_resolve(100,100,4096,320)==0);
}

static void queue_order_and_overflow(void)
{
    kb_gpu_event_buffer buffer;
    kb_gpu_event event;
    unsigned i;
    kb_gpu_event_buffer_reset(&buffer);
    for(i=0;i<KB_GPU_EVENT_CAPACITY-1u;++i)
        assert(kb_gpu_event_buffer_push(&buffer,(kb_gpu_event){
            .kind=KB_GPU_EVENT_KEY,.key=KB_GPU_KEY_A,.pressed=true,
            .repeat=(i&1u)!=0}));
    assert(!kb_gpu_event_buffer_push(&buffer,(kb_gpu_event){
        .kind=KB_GPU_EVENT_KEY,.key=KB_GPU_KEY_Q,.pressed=true}));
    assert(!kb_gpu_event_buffer_push(&buffer,(kb_gpu_event){
        .kind=KB_GPU_EVENT_KEY,.key=KB_GPU_KEY_R,.pressed=true}));
    for(i=0;i<KB_GPU_EVENT_CAPACITY-1u;++i){
        assert(kb_gpu_event_buffer_pop(&buffer,&event));
        assert(event.kind==KB_GPU_EVENT_KEY&&event.key==KB_GPU_KEY_A);
        assert(event.repeat==((i&1u)!=0));
    }
    assert(kb_gpu_event_buffer_pop(&buffer,&event));
    assert(event.kind==KB_GPU_EVENT_OVERFLOW);
    assert(!kb_gpu_event_buffer_pop(&buffer,&event));
    assert(kb_gpu_event_buffer_push(&buffer,(kb_gpu_event){
        .kind=KB_GPU_EVENT_FOCUS,.focused=false}));
    assert(kb_gpu_event_buffer_pop(&buffer,&event));
    assert(event.kind==KB_GPU_EVENT_FOCUS&&!event.focused);
    kb_gpu_event_buffer_reset(&buffer);
    assert(!kb_gpu_event_buffer_pop(&buffer,&event));
}

static void pointer_payload_and_order(void)
{
    kb_gpu_event_buffer buffer;
    kb_gpu_event event;
    kb_gpu_event_buffer_reset(&buffer);
    assert(kb_gpu_event_buffer_push(&buffer,(kb_gpu_event){
        .kind=KB_GPU_EVENT_POINTER_ENTER,.surface_x=12.25,.surface_y=7.5}));
    assert(kb_gpu_event_buffer_push(&buffer,(kb_gpu_event){
        .kind=KB_GPU_EVENT_POINTER_BUTTON,.button=KB_GPU_POINTER_BUTTON_LEFT,
        .pressed=true,.surface_x=12.25,.surface_y=7.5}));
    assert(kb_gpu_event_buffer_push(&buffer,(kb_gpu_event){
        .kind=KB_GPU_EVENT_POINTER_AXIS,.surface_x=12.25,.surface_y=7.5,
        .axis_x=-2.5,.axis_y=10.0,.axis_x120=-30,.axis_y120=120}));
    assert(kb_gpu_event_buffer_pop(&buffer,&event));
    assert(event.kind==KB_GPU_EVENT_POINTER_ENTER&&event.surface_x==12.25&&
           event.surface_y==7.5);
    assert(kb_gpu_event_buffer_pop(&buffer,&event));
    assert(event.kind==KB_GPU_EVENT_POINTER_BUTTON&&
           event.button==KB_GPU_POINTER_BUTTON_LEFT&&event.pressed);
    assert(kb_gpu_event_buffer_pop(&buffer,&event));
    assert(event.kind==KB_GPU_EVENT_POINTER_AXIS&&event.axis_x==-2.5&&
           event.axis_y==10.0&&event.axis_x120==-30&&event.axis_y120==120);
    assert(!kb_gpu_event_buffer_pop(&buffer,&event));
}

static void keyboard_repeat(void)
{
    kb_gpu_repeat_state repeat={0};kb_gpu_event event;
    kb_gpu_repeat_configure(&repeat,25,400);
    kb_gpu_repeat_key(&repeat,KB_GPU_KEY_A,true,true,UINT64_C(1000000000));
    assert(!kb_gpu_repeat_next(&repeat,UINT64_C(1399999999),&event));
    assert(kb_gpu_repeat_next(&repeat,UINT64_C(1400000000),&event));
    assert(event.kind==KB_GPU_EVENT_KEY&&event.key==KB_GPU_KEY_A&&
           event.pressed&&event.repeat);
    assert(!kb_gpu_repeat_next(&repeat,UINT64_C(1439999999),&event));
    assert(kb_gpu_repeat_next(&repeat,UINT64_C(1440000000),&event));
    kb_gpu_repeat_key(&repeat,KB_GPU_KEY_A,false,true,UINT64_C(1440000001));
    assert(!kb_gpu_repeat_next(&repeat,UINT64_MAX,&event));
    kb_gpu_repeat_key(&repeat,KB_GPU_KEY_ESCAPE,true,false,0);
    assert(!repeat.active);
    kb_gpu_repeat_configure(&repeat,0,400);
    kb_gpu_repeat_key(&repeat,KB_GPU_KEY_D,true,true,0);assert(!repeat.active);
}

int main(void)
{
    dimensions();
    queue_order_and_overflow();
    pointer_payload_and_order();
    keyboard_repeat();
    return 0;
}
