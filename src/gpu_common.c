#include "kb_gpu.h"
#include "kb_gpu_platform.h"
#include <string.h>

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
