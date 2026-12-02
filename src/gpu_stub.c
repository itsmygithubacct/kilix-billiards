#include "kb_gpu.h"

bool kb_gpu_available(void){return false;}
int kb_gpu_run(bool practice){(void)practice;return 2;}
int kb_gpu_run_profile(bool practice,const kb_physics_profile*profile)
{(void)practice;(void)profile;return 2;}
int kb_gpu_run_content(bool practice,const kb_runtime_content*content)
{(void)practice;(void)content;return 2;}
int kb_gpu_run_session(const struct kb_session_options*options){(void)options;return 2;}
