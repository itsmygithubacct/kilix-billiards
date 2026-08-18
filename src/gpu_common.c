#include "kb_gpu.h"
#include "kb_gpu_platform.h"
#include <string.h>

static uint64_t add_saturate(uint64_t a,uint64_t b)
{return UINT64_MAX-a<b?UINT64_MAX:a+b;}

void kb_gpu_frame_pacer_init(kb_gpu_frame_pacer*p,uint32_t hz,uint64_t now)
{if(!p)return;*p=(kb_gpu_frame_pacer){0};if(hz){p->period_ns=UINT64_C(1000000000)/(uint64_t)hz;if(!p->period_ns)p->period_ns=1;p->last_now_ns=now;p->next_deadline_ns=add_saturate(now,p->period_ns);p->started=true;}}
void kb_gpu_frame_pacer_reset(kb_gpu_frame_pacer*p,uint64_t now)
{if(!p||!p->period_ns)return;p->last_now_ns=now;p->next_deadline_ns=add_saturate(now,p->period_ns);p->started=true;}
int kb_gpu_frame_pacer_timeout_ms(const kb_gpu_frame_pacer*p,uint64_t now,int idle)
{uint64_t delta,ms;if(idle<0)idle=0;if(!p||!p->started||!p->period_ns||now>=p->next_deadline_ns||now<p->last_now_ns)return 0;delta=p->next_deadline_ns-now;ms=delta/UINT64_C(1000000)+(delta%UINT64_C(1000000)!=0);if(ms>(uint64_t)(unsigned)idle)return idle;return(int)ms;}
bool kb_gpu_frame_pacer_consume(kb_gpu_frame_pacer*p,uint64_t now)
{uint64_t periods,advance;if(!p||!p->started||!p->period_ns)return false;if(now<p->last_now_ns){kb_gpu_frame_pacer_reset(p,now);return false;}p->last_now_ns=now;if(now<p->next_deadline_ns)return false;periods=(now-p->next_deadline_ns)/p->period_ns+1u;if(periods>UINT64_MAX/p->period_ns)p->next_deadline_ns=UINT64_MAX;else{advance=periods*p->period_ns;p->next_deadline_ns=add_saturate(p->next_deadline_ns,advance);}return true;}
kb_gpu_present_mode kb_gpu_present_mode_select(bool enabled)
{return enabled?KB_GPU_PRESENT_VSYNC:KB_GPU_PRESENT_DEADLINE;}

void kb_gpu_repeat_configure(kb_gpu_repeat_state*s,int32_t rate,int32_t delay)
{if(!s)return;s->rate_hz=rate>0?rate:0;s->delay_ms=delay>=0?delay:0;s->interval_ns=s->rate_hz?UINT64_C(1000000000)/(uint32_t)s->rate_hz:0;if(!s->rate_hz)s->active=false;}
void kb_gpu_repeat_cancel(kb_gpu_repeat_state*s){if(s){s->active=false;s->key=KB_GPU_KEY_NONE;s->next_ns=0;}}
void kb_gpu_repeat_key(kb_gpu_repeat_state*s,kb_gpu_key key,bool pressed,bool repeatable,uint64_t now)
{if(!s)return;if(!pressed){if(s->active&&s->key==key)kb_gpu_repeat_cancel(s);return;}if(!repeatable||!s->rate_hz||key==KB_GPU_KEY_NONE){kb_gpu_repeat_cancel(s);return;}s->key=key;s->active=true;s->next_ns=now+(uint64_t)(uint32_t)s->delay_ms*UINT64_C(1000000);}
bool kb_gpu_repeat_next(kb_gpu_repeat_state*s,uint64_t now,kb_gpu_event*event)
{if(!s||!event||!s->active||now<s->next_ns)return false;*event=(kb_gpu_event){.kind=KB_GPU_EVENT_KEY,.key=s->key,.pressed=true,.repeat=true};s->next_ns=now+s->interval_ns;return true;}

const char *kb_backend_name(kb_backend backend)
{
    switch(backend){case KB_BACKEND_AUTO:return "auto";case KB_BACKEND_OPENGL:return "gl";case KB_BACKEND_SCALAR:return "scalar";}
    return "invalid";
}

bool kb_backend_parse(const char *text,kb_backend *out)
{
    if(!text||!out)return false;
    if(strcmp(text,"auto")==0)*out=KB_BACKEND_AUTO;
    else if(strcmp(text,"gl")==0||strcmp(text,"opengl")==0)*out=KB_BACKEND_OPENGL;
    else if(strcmp(text,"scalar")==0||strcmp(text,"terminal")==0||
            strcmp(text,"headless")==0)*out=KB_BACKEND_SCALAR;
    else return false;
    return true;
}
