#include "kb_notice.h"

#include <stdio.h>
#include <string.h>

typedef struct notice_descriptor {
    kb_notice_severity severity;
    const char *text;
} notice_descriptor;

static bool descriptor(kb_notice_code code,notice_descriptor *out)
{notice_descriptor d;switch(code){
 case KB_NOTICE_SAVE_FAILED:d=(notice_descriptor){KB_NOTICE_ERROR,"SAVE FAILED - CHANGES NOT SAVED"};break;
 case KB_NOTICE_SAVE_INCOMPATIBLE:d=(notice_descriptor){KB_NOTICE_WARNING,"SAVE INCOMPATIBLE - NOT OVERWRITING"};break;
 case KB_NOTICE_AUDIO_UNAVAILABLE:d=(notice_descriptor){KB_NOTICE_WARNING,"AUDIO UNAVAILABLE - PLAYING SILENTLY"};break;
 case KB_NOTICE_AUDIO_DEGRADED:d=(notice_descriptor){KB_NOTICE_WARNING,"AUDIO DEGRADED - SOME SOUNDS SKIPPED"};break;
 case KB_NOTICE_BACKEND_FALLBACK:d=(notice_descriptor){KB_NOTICE_INFO,"OPENGL UNAVAILABLE - USING SCALAR"};break;
 case KB_NOTICE_CONTENT_INVALID:d=(notice_descriptor){KB_NOTICE_FATAL,"CONTENT INVALID - CANNOT START"};break;
 case KB_NOTICE_RUNTIME_FATAL:d=(notice_descriptor){KB_NOTICE_FATAL,"RUNTIME ERROR - CANNOT CONTINUE"};break;
 default:return false;}
 if(out)*out=d;
 return true;}

void kb_notice_clear(kb_notice*n){if(n)*n=(kb_notice){0};}

bool kb_notice_post(kb_notice*n,kb_notice_code code,uint32_t lifetime_ms,bool latched)
{notice_descriptor d;if(!n||!descriptor(code,&d)||(!latched&&lifetime_ms==0))return false;
 if(n->active&&n->latched&&d.severity<=n->severity)return false;
 *n=(kb_notice){.code=code,.severity=d.severity,.remaining_ms=lifetime_ms,.active=true,.latched=latched};
 return snprintf(n->text,sizeof n->text,"%s",d.text)>0;}

void kb_notice_tick(kb_notice*n,uint32_t elapsed_ms)
{if(!n||!n->active||n->latched)return;if(elapsed_ms>=n->remaining_ms)kb_notice_clear(n);else n->remaining_ms-=elapsed_ms;}

void kb_notice_dismiss(kb_notice*n){kb_notice_clear(n);}

bool kb_notice_valid(const kb_notice*n)
{notice_descriptor d;return n&&n->active&&n->code!=KB_NOTICE_NONE&&descriptor(n->code,&d)&&
 n->severity==d.severity&&n->text[0]!='\0'&&memchr(n->text,'\0',sizeof n->text)!=NULL&&strcmp(n->text,d.text)==0&&
 (n->latched||n->remaining_ms>0);}

bool kb_notice_audio_diagnostics_changed(uint64_t ob,uint64_t pb,uint64_t lb,
 uint64_t oa,uint64_t pa,uint64_t la)
{(void)ob;(void)oa;return pa>pb||la>lb;}
