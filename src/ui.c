#include "kb_ui.h"

#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "soft_raster.h"

kb_ui_command kb_ui_command_from_key(uint32_t key)
{switch(key){case 27:return KB_UI_COMMAND_QUIT;case 'p':case 'P':return KB_UI_COMMAND_TOGGLE_PAUSE;
 case 'h':case 'H':return KB_UI_COMMAND_TOGGLE_HELP;default:return KB_UI_COMMAND_NONE;}}
double kb_ui_aim_step(bool left){return left?0.01:-0.01;}

static uint32_t color(unsigned r,unsigned g,unsigned b)
{return(uint32_t)r|((uint32_t)g<<8u)|((uint32_t)b<<16u)|UINT32_C(0xff000000);}

static void text(uint32_t*p,uint32_t w,uint32_t h,int x,int y,const char*s,uint32_t c,int scale)
{for(;*s;++s,x+=sr_font_advance(SR_FONT_COMPACT_7X14)*scale){const uint8_t*g=sr_font_glyph_in(SR_FONT_COMPACT_7X14,(unsigned char)*s);int gx,gy,xx,yy;
 if(!g)continue;
 for(gy=0;gy<sr_font_height(SR_FONT_COMPACT_7X14);++gy)for(gx=0;gx<8;++gx)if(g[gy]&(uint8_t)(0x80u>>(unsigned)gx))
 for(yy=0;yy<scale;++yy)for(xx=0;xx<scale;++xx){int px=x+gx*scale+xx,py=y+gy*scale+yy;if(px>=0&&py>=0&&px<(int)w&&py<(int)h)p[(size_t)py*w+(size_t)px]=c;}}}

static unsigned bit_count(uint16_t value)
{unsigned n=0;while(value){n+=value&1u;value>>=1u;}return n;}

bool kb_ui_hud_from_match(kb_ui_hud_model*out,const kb_match*m,bool practice,
 double power,double spin_x,double spin_y,uint8_t called,bool ball_in_hand,bool paused)
{kb_ui_hud_model model={0};unsigned player;if(!out||!m||called>=6||!isfinite(power)||!isfinite(spin_x)||!isfinite(spin_y))return false;
 if(power<0)power=0;
 if(power>1)power=1;
 if(spin_x < -1)spin_x=-1;
 if(spin_x>1)spin_x=1;
 if(spin_y < -1)spin_y=-1;
 if(spin_y>1)spin_y=1;
 model.current_player=m->current_player;model.group[0]=m->group[0];model.group[1]=m->group[1];model.called_pocket=called;
 model.foul=m->last_resolution.foul;model.winner=m->last_resolution.winner;model.practice=practice;model.ball_in_hand=ball_in_hand;
 model.paused=paused;model.game_over=m->phase==KB_PHASE_GAME_OVER;model.power_percent=(uint8_t)(power*100.0+.5);
 model.spin_x=(int8_t)(spin_x*9.0);model.spin_y=(int8_t)(spin_y*9.0);
 for(player=0;player<2;++player){uint16_t mask=model.group[player]==KB_GROUP_SOLIDS?UINT16_C(0x00fe):
   model.group[player]==KB_GROUP_STRIPES?UINT16_C(0xfe00):0;model.remaining[player]=(uint8_t)(7u-bit_count(m->pocketed_mask&mask));}
 *out=model;return true;}

static const char *group_name(kb_group group)
{return group==KB_GROUP_SOLIDS?"SOLIDS":group==KB_GROUP_STRIPES?"STRIPES":"OPEN";}
static const char *foul_name(kb_foul foul)
{switch(foul){case KB_FOUL_NO_CONTACT:return"NO CONTACT";case KB_FOUL_WRONG_FIRST_BALL:return"WRONG BALL";
 case KB_FOUL_NO_RAIL_OR_POCKET:return"NO RAIL";case KB_FOUL_SCRATCH:return"SCRATCH";
 case KB_FOUL_ILLEGAL_BREAK:return"ILLEGAL BREAK";case KB_FOUL_INVALID_AUTHORITY:return"INVALID SHOT";default:return"";}}

bool kb_ui_hud_rgba(const kb_ui_hud_model*m,uint32_t*p,uint32_t w,uint32_t h)
{char line[96];uint32_t x,y;if(!m||!p||w<320||h<96||m->current_player>1||m->called_pocket>=6)return false;
 for(y=0;y<h;++y)for(x=0;x<w;++x)p[(size_t)y*w+x]=color(7,11,17);
 snprintf(line,sizeof line,"%s   PLAYER %u",m->practice?"PRACTICE":"LOCAL 8 BALL",m->current_player+1u);
 text(p,w,h,14,8,line,color(255,222,82),2);
 snprintf(line,sizeof line,"P1 %s %s   P2 %s %s",group_name(m->group[0]),m->group[0]!=KB_GROUP_OPEN&&m->remaining[0]==0?"ON THE 8":"",
   group_name(m->group[1]),m->group[1]!=KB_GROUP_OPEN&&m->remaining[1]==0?"ON THE 8":"");text(p,w,h,14,40,line,color(230,234,222),1);
 if(m->group[0]==KB_GROUP_OPEN)snprintf(line,sizeof line,"TABLE OPEN   POWER %u   SPIN %d %d   POCKET %u",m->power_percent,m->spin_x,m->spin_y,m->called_pocket+1u);
 else snprintf(line,sizeof line,"REMAINING %u %u   POWER %u   SPIN %d %d   POCKET %u",m->remaining[0],m->remaining[1],m->power_percent,m->spin_x,m->spin_y,m->called_pocket+1u);
 text(p,w,h,14,60,line,color(150,220,190),1);
 if(m->game_over){snprintf(line,sizeof line,"GAME OVER   PLAYER %u WINS",m->winner+1u);text(p,w,h,14,84,line,color(255,196,58),1);}
 else if(m->foul!=KB_FOUL_NONE){snprintf(line,sizeof line,"FOUL %s   BALL IN HAND PLAYER %u",foul_name(m->foul),m->current_player+1u);text(p,w,h,14,84,line,color(255,125,112),1);}
 else if(m->ball_in_hand){snprintf(line,sizeof line,"BALL IN HAND   PLAYER %u",m->current_player+1u);text(p,w,h,14,84,line,color(115,195,255),1);}
 else if(m->paused)text(p,w,h,14,84,"PAUSED   P RESUME",color(255,196,58),1);
 else text(p,w,h,14,84,"H HELP   P PAUSE   ESC QUIT",color(185,190,185),1);
 return true;}

bool kb_ui_help_rgba(uint32_t*p,uint32_t w,uint32_t h)
{static const char*lines[]={"A D OR LEFT RIGHT   AIM","UP DOWN             POWER","SPACE OR ENTER      SHOOT",
 "I J K L             SPIN","LEFT RIGHT BRACKET  CALL POCKET","C V                 ORBIT CAMERA",
 "W S                 CAMERA HEIGHT","TAB OR O            OVERHEAD VIEW","G                   AIM GUIDE",
 "X                   REDUCED MOTION",
 "M                   MUTE","ARROWS ENTER        BALL IN HAND","P                   PAUSE","H                   CLOSE HELP",
 "ESC                 QUIT","Q                   UNUSED"};uint32_t x,y;unsigned i;if(!p||w<320||h<320)return false;
 for(y=0;y<h;++y)for(x=0;x<w;++x)p[(size_t)y*w+x]=color(8,12,18);
 for(x=14;x+14<w;++x){p[14u*w+x]=color(230,190,54);p[(size_t)(h-15u)*w+x]=color(230,190,54);}
 for(y=14;y+14<h;++y){p[(size_t)y*w+14u]=color(230,190,54);p[(size_t)y*w+w-15u]=color(230,190,54);}
 text(p,w,h,42,31,"KILIX BILLIARDS  HELP",color(255,222,82),2);
 text(p,w,h,42,67,"GAMEPLAY IS PAUSED",color(120,215,174),2);
 for(i=0;i<sizeof(lines)/sizeof(lines[0]);++i)text(p,w,h,42,103+(int)i*24,lines[i],color(238,240,230),1);
 return true;}
