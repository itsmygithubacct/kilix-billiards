#include "kb_ui.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

static uint64_t image_hash(const uint32_t*p,size_t n)
{uint64_t h=UINT64_C(1469598103934665603);size_t i;for(i=0;i<n;++i){h^=p[i];h*=UINT64_C(1099511628211);}return h;}

int main(void)
{size_t n=(size_t)KB_UI_HELP_WIDTH*KB_UI_HELP_HEIGHT;uint32_t*p=malloc(n*sizeof(*p));size_t i;uint32_t first;bool changed=false;
 assert(kb_ui_command_from_key(27)==KB_UI_COMMAND_QUIT);
 assert(kb_ui_command_from_key('p')==KB_UI_COMMAND_TOGGLE_PAUSE);
 assert(kb_ui_command_from_key('P')==KB_UI_COMMAND_TOGGLE_PAUSE);
 assert(kb_ui_command_from_key('h')==KB_UI_COMMAND_TOGGLE_HELP);
 assert(kb_ui_command_from_key('H')==KB_UI_COMMAND_TOGGLE_HELP);
 assert(kb_ui_command_from_key('Z')==KB_UI_COMMAND_TOGGLE_SETTINGS);
 assert(kb_ui_command_from_key('q')==KB_UI_COMMAND_NONE);
 assert(kb_ui_command_from_key('Q')==KB_UI_COMMAND_NONE);
 assert(kb_ui_aim_step(true)>=.01&&kb_ui_aim_step(false)<=-.01);
 assert(p);assert(kb_ui_help_rgba(p,KB_UI_HELP_WIDTH,KB_UI_HELP_HEIGHT));first=p[0];
 for(i=1;i<n;++i)if(p[i]!=first){changed=true;break;}
 assert(changed);
 {kb_settings settings;uint64_t before,after;kb_settings_default(&settings);assert(kb_ui_settings_rgba(&settings,0,p,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT));before=image_hash(p,(size_t)KB_UI_SETTINGS_WIDTH*KB_UI_SETTINGS_HEIGHT);assert(kb_ui_settings_adjust(&settings,0,-1));assert(settings.master_volume<100);assert(kb_ui_settings_adjust(&settings,4,1)&&settings.reduced_motion);assert(kb_ui_settings_adjust(&settings,5,1)&&settings.render_scale==125);assert(kb_ui_settings_adjust(&settings,6,1)&&settings.high_contrast);assert(kb_ui_settings_rgba(&settings,6,p,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT));after=image_hash(p,(size_t)KB_UI_SETTINGS_WIDTH*KB_UI_SETTINGS_HEIGHT);assert(before!=after);}
 assert(!kb_ui_help_rgba(NULL,KB_UI_HELP_WIDTH,KB_UI_HELP_HEIGHT));assert(!kb_ui_help_rgba(p,100,100));free(p);
 {size_t hn=(size_t)KB_UI_HUD_WIDTH*KB_UI_HUD_HEIGHT;uint32_t*hudp=malloc(hn*sizeof(*hudp));kb_match match;kb_ui_hud_model model;
  uint64_t open_hash,groups_hash,foul_hash,pause_hash,win_hash,practice_hash,notice_hash[6];assert(hudp);kb_match_init(&match,7);
  assert(kb_ui_hud_from_match(&model,&match,false,.55,-.2,.4,.2,3,false,false));assert(model.elevation_percent==20);assert(kb_ui_hud_rgba(&model,hudp,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT));open_hash=image_hash(hudp,hn);
  match.group[0]=KB_GROUP_SOLIDS;match.group[1]=KB_GROUP_STRIPES;match.pocketed_mask=UINT16_C(0x00fe);
  assert(kb_ui_hud_from_match(&model,&match,false,.55,-.2,.4,.2,3,false,false));assert(model.remaining[0]==0&&model.remaining[1]==7);
  assert(kb_ui_hud_rgba(&model,hudp,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT));groups_hash=image_hash(hudp,hn);
  match.last_resolution.foul=KB_FOUL_SCRATCH;match.current_player=1;
  assert(kb_ui_hud_from_match(&model,&match,false,.55,-.2,.4,.2,3,true,false));assert(kb_ui_hud_rgba(&model,hudp,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT));foul_hash=image_hash(hudp,hn);
  match.last_resolution.foul=KB_FOUL_NONE;assert(kb_ui_hud_from_match(&model,&match,false,.55,-.2,.4,.2,3,false,true));assert(kb_ui_hud_rgba(&model,hudp,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT));pause_hash=image_hash(hudp,hn);
  match.phase=KB_PHASE_GAME_OVER;match.last_resolution.winner=1;assert(kb_ui_hud_from_match(&model,&match,false,.55,-.2,.4,.2,3,false,false));assert(kb_ui_hud_rgba(&model,hudp,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT));win_hash=image_hash(hudp,hn);
  match.phase=KB_PHASE_AIM;assert(kb_ui_hud_from_match(&model,&match,true,.55,-.2,.4,.2,3,false,false));assert(kb_ui_hud_rgba(&model,hudp,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT));practice_hash=image_hash(hudp,hn);
  {static const kb_notice_code codes[]={KB_NOTICE_SAVE_FAILED,KB_NOTICE_SAVE_INCOMPATIBLE,KB_NOTICE_AUDIO_UNAVAILABLE,KB_NOTICE_BACKEND_FALLBACK,KB_NOTICE_CONTENT_INVALID,KB_NOTICE_RUNTIME_FATAL};size_t j;
   for(j=0;j<6;++j){kb_notice notice={0};assert(kb_notice_post(&notice,codes[j],0,true));kb_ui_hud_set_notice(&model,&notice);assert(kb_ui_hud_rgba(&model,hudp,320,96));notice_hash[j]=image_hash(hudp,(size_t)320*96);if(j)assert(notice_hash[j]!=notice_hash[j-1]);}
   kb_ui_hud_set_notice(&model,NULL);assert(!model.notice.active);}
  assert(open_hash!=groups_hash&&groups_hash!=foul_hash&&foul_hash!=pause_hash&&pause_hash!=win_hash&&win_hash!=practice_hash);free(hudp);}
 return 0;}
