#include "kb_notice.h"

#include <assert.h>
#include <string.h>

int main(void)
 {static const kb_notice_code codes[]={KB_NOTICE_SAVE_FAILED,KB_NOTICE_SAVE_INCOMPATIBLE,
 KB_NOTICE_AUDIO_UNAVAILABLE,KB_NOTICE_AUDIO_DEGRADED,KB_NOTICE_BACKEND_FALLBACK,KB_NOTICE_CONTENT_INVALID,KB_NOTICE_RUNTIME_FATAL};kb_notice n={0};size_t i;
 assert(!kb_notice_valid(&n));assert(!kb_notice_post(NULL,KB_NOTICE_SAVE_FAILED,1,false));
 for(i=0;i<sizeof codes/sizeof codes[0];++i){assert(kb_notice_post(&n,codes[i],2500,false));assert(kb_notice_valid(&n));assert(strlen(n.text)<KB_NOTICE_TEXT_CAPACITY);kb_notice_tick(&n,2499);assert(n.active&&n.remaining_ms==1);kb_notice_tick(&n,1);assert(!n.active);}
 assert(kb_notice_post(&n,KB_NOTICE_SAVE_FAILED,0,true));kb_notice_tick(&n,UINT32_MAX);assert(n.active&&n.latched);kb_notice_dismiss(&n);assert(!n.active);
 assert(kb_notice_post(&n,KB_NOTICE_SAVE_FAILED,0,true));assert(!kb_notice_post(&n,KB_NOTICE_AUDIO_DEGRADED,8000,false));assert(n.code==KB_NOTICE_SAVE_FAILED);assert(kb_notice_post(&n,KB_NOTICE_RUNTIME_FATAL,0,true));
 assert(!kb_notice_audio_diagnostics_changed(1,2,3,1,2,3));assert(!kb_notice_audio_diagnostics_changed(1,2,3,2,2,3));assert(kb_notice_audio_diagnostics_changed(1,2,3,1,3,3));assert(kb_notice_audio_diagnostics_changed(1,2,3,1,2,4));kb_notice_clear(&n);
 assert(kb_notice_post(&n,KB_NOTICE_AUDIO_UNAVAILABLE,100,false));n.text[0]='X';assert(!kb_notice_valid(&n));kb_notice_clear(&n);
 assert(!kb_notice_post(&n,KB_NOTICE_NONE,100,false));assert(!kb_notice_post(&n,KB_NOTICE_AUDIO_UNAVAILABLE,0,false));return 0;}
