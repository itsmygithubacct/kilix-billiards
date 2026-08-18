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

static void frame_pacing(void)
{
    kb_gpu_frame_pacer p={0};uint64_t period=UINT64_C(1000000000)/60u;
    kb_gpu_frame_pacer_init(&p,60,UINT64_C(1000000000));
    assert(p.period_ns==period);
    assert(kb_gpu_frame_pacer_timeout_ms(&p,UINT64_C(1000000000),100)==17);
    assert(!kb_gpu_frame_pacer_consume(&p,UINT64_C(1000000000)+period-1u));
    assert(kb_gpu_frame_pacer_consume(&p,UINT64_C(1000000000)+period));
    assert(!kb_gpu_frame_pacer_consume(&p,UINT64_C(1000000000)+period));
    assert(kb_gpu_frame_pacer_consume(&p,UINT64_C(1000000000)+period*5u));
    assert(p.next_deadline_ns==UINT64_C(1000000000)+period*6u);
    assert(!kb_gpu_frame_pacer_consume(&p,42));
    assert(p.next_deadline_ns==42u+period);
    kb_gpu_frame_pacer_reset(&p,UINT64_MAX-5u);
    assert(p.next_deadline_ns==UINT64_MAX);
    assert(kb_gpu_frame_pacer_consume(&p,UINT64_MAX));
    assert(p.next_deadline_ns==UINT64_MAX);
    assert(kb_gpu_present_mode_select(true)==KB_GPU_PRESENT_VSYNC);
    assert(kb_gpu_present_mode_select(false)==KB_GPU_PRESENT_DEADLINE);
    assert(kb_gpu_surface_renderable(true,false));
    assert(!kb_gpu_surface_renderable(false,false));
    assert(!kb_gpu_surface_renderable(true,true));
}

static void bounded_loop_policy(void)
{
    kb_gpu_frame_pacer p;uint64_t now=0,accum=0,step=UINT64_C(1000000000)/240u;unsigned frames=0,ticks=0,i;bool active=true;
    kb_gpu_frame_pacer_init(&p,60,0);
    for(i=1;i<=1000u;++i){now=(uint64_t)i*UINT64_C(1000000);accum+=UINT64_C(1000000);while(accum>=step){accum-=step;++ticks;}if(kb_gpu_frame_pacer_consume(&p,now))++frames;}
    assert(frames>=59u&&frames<=60u);assert(ticks>=239u&&ticks<=240u);
    frames=0;ticks=0;accum=0;kb_gpu_frame_pacer_reset(&p,0);
    for(i=1;i<=1000u;++i){bool next=!(i>=401u&&i<=600u);now=(uint64_t)i*UINT64_C(1000000);if(next!=active){active=next;accum=0;kb_gpu_frame_pacer_reset(&p,now);}if(!active)continue;accum+=UINT64_C(1000000);while(accum>=step){accum-=step;++ticks;}if(kb_gpu_frame_pacer_consume(&p,now))++frames;}
    assert(frames>=47u&&frames<=49u);assert(ticks>=190u&&ticks<=192u);
}

static void idle_input_wake_is_bounded(void)
{
    kb_gpu_frame_pacer p;uint64_t period=UINT64_C(1000000000)/60u;
    uint64_t now=0,input_ns=UINT64_C(5000000000)+period/3u,visible_ns=0;
    kb_gpu_frame_pacer_init(&p,60,now);
    /* A visible GPU surface keeps committing even when simulation state is
     * idle, so a newly dirty input never encounters a cold buffer queue. */
    for(now=period;now<=input_ns+period;now+=period)
        if(kb_gpu_frame_pacer_consume(&p,now)&&now>=input_ns&&!visible_ns)
            visible_ns=now;
    assert(visible_ns>=input_ns);
    assert(visible_ns-input_ns<period);
}

int main(void)
{
    dimensions();
    queue_order_and_overflow();
    pointer_payload_and_order();
    keyboard_repeat();
    frame_pacing();
    bounded_loop_policy();
    idle_input_wake_is_bounded();
#ifdef KB_HAVE_GPU
    {kb_gpu_failure failure;kb_gpu_window*window=NULL;char error[32];
     assert(!kb_gpu_window_create_diagnostic(1u,1u,"bad",&window,error,sizeof error,&failure));
     assert(!window&&failure.stage==KB_GPU_FAILURE_PLATFORM_CREATE&&failure.message[0]);
     assert(!kb_gpu_window_swap_diagnostic(NULL,&failure));
     assert(failure.stage==KB_GPU_FAILURE_SWAP&&failure.technical_code!=0&&failure.message[0]);}
#endif
    return 0;
}
