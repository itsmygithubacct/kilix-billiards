#include "kb_ui.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

int main(void)
{size_t n=(size_t)KB_UI_HELP_WIDTH*KB_UI_HELP_HEIGHT;uint32_t*p=malloc(n*sizeof(*p));size_t i;uint32_t first;bool changed=false;
 assert(kb_ui_command_from_key(27)==KB_UI_COMMAND_QUIT);
 assert(kb_ui_command_from_key('p')==KB_UI_COMMAND_TOGGLE_PAUSE);
 assert(kb_ui_command_from_key('P')==KB_UI_COMMAND_TOGGLE_PAUSE);
 assert(kb_ui_command_from_key('h')==KB_UI_COMMAND_TOGGLE_HELP);
 assert(kb_ui_command_from_key('H')==KB_UI_COMMAND_TOGGLE_HELP);
 assert(kb_ui_command_from_key('q')==KB_UI_COMMAND_NONE);
 assert(kb_ui_command_from_key('Q')==KB_UI_COMMAND_NONE);
 assert(p);assert(kb_ui_help_rgba(p,KB_UI_HELP_WIDTH,KB_UI_HELP_HEIGHT));first=p[0];
 for(i=1;i<n;++i)if(p[i]!=first){changed=true;break;}
 assert(changed);
 assert(!kb_ui_help_rgba(NULL,KB_UI_HELP_WIDTH,KB_UI_HELP_HEIGHT));assert(!kb_ui_help_rgba(p,100,100));free(p);return 0;}
