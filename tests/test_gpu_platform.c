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

int main(void)
{
    dimensions();
    queue_order_and_overflow();
    return 0;
}
