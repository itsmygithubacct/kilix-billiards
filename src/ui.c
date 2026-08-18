#include "kb_ui.h"

#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "soft_raster.h"

kb_ui_command kb_ui_command_from_key(uint32_t key)
{switch(key){case 27:return KB_UI_COMMAND_QUIT;case 'p':case 'P':return KB_UI_COMMAND_TOGGLE_PAUSE;
 case 'h':case 'H':return KB_UI_COMMAND_TOGGLE_HELP;case 'z':case 'Z':return KB_UI_COMMAND_TOGGLE_SETTINGS;default:return KB_UI_COMMAND_NONE;}}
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
 double power,double spin_x,double spin_y,double elevation,uint8_t called,bool ball_in_hand,bool paused)
{kb_ui_hud_model model={0};unsigned player;if(!out||!m||called>=6||!isfinite(power)||!isfinite(spin_x)||!isfinite(spin_y)||!isfinite(elevation))return false;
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
 if(elevation<0)elevation=0;
 if(elevation>1)elevation=1;
 model.elevation_percent=(uint8_t)(elevation*100.0+.5);
 for(player=0;player<2;++player){uint16_t mask=model.group[player]==KB_GROUP_SOLIDS?UINT16_C(0x00fe):
   model.group[player]==KB_GROUP_STRIPES?UINT16_C(0xfe00):0;model.remaining[player]=(uint8_t)(7u-bit_count(m->pocketed_mask&mask));}
 *out=model;return true;}

void kb_ui_hud_set_notice(kb_ui_hud_model*m,const kb_notice*n)
{if(!m)return;m->notice=n&&kb_notice_valid(n)?*n:(kb_notice){0};}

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
 if(m->group[0]==KB_GROUP_OPEN)snprintf(line,sizeof line,"OPEN  POWER %u  ELEV %u  SPIN %d %d  POCKET %u",m->power_percent,m->elevation_percent,m->spin_x,m->spin_y,m->called_pocket+1u);
 else snprintf(line,sizeof line,"P1 LEFT %u  P2 LEFT %u  POWER %u  ELEV %u  SPIN %d %d  POCKET %u",m->remaining[0],m->remaining[1],m->power_percent,m->elevation_percent,m->spin_x,m->spin_y,m->called_pocket+1u);
 text(p,w,h,14,60,line,color(150,220,190),1);
 if(kb_notice_valid(&m->notice)){uint32_t c=m->notice.severity>=KB_NOTICE_ERROR?color(255,125,112):m->notice.severity==KB_NOTICE_WARNING?color(255,196,58):color(115,195,255);text(p,w,h,14,84,m->notice.text,c,1);}
 else if(m->game_over){snprintf(line,sizeof line,"GAME OVER   PLAYER %u WINS",m->winner+1u);text(p,w,h,14,84,line,color(255,196,58),1);}
 else if(m->foul!=KB_FOUL_NONE){snprintf(line,sizeof line,"FOUL %s   BALL IN HAND PLAYER %u",foul_name(m->foul),m->current_player+1u);text(p,w,h,14,84,line,color(255,125,112),1);}
 else if(m->ball_in_hand){snprintf(line,sizeof line,"BALL IN HAND   PLAYER %u",m->current_player+1u);text(p,w,h,14,84,line,color(115,195,255),1);}
 else if(m->paused)text(p,w,h,14,84,"PAUSED   P RESUME",color(255,196,58),1);
 else text(p,w,h,14,84,"H HELP   P PAUSE   ESC QUIT",color(185,190,185),1);
 return true;}

bool kb_ui_help_rgba(uint32_t*p,uint32_t w,uint32_t h)
{static const char*lines[]={"A D OR LEFT RIGHT   AIM","F HOLD              FINE AIM","E B                 CUE ELEVATION","UP DOWN             POWER","SPACE OR ENTER      SHOOT",
 "I J K L             SPIN","LEFT RIGHT BRACKET  CALL POCKET","C V                 ORBIT CAMERA",
 "LEFT DRAG            POINT CUE","RIGHT DRAG / WHEEL  ORBIT / ZOOM",
 "W S                 CAMERA HEIGHT","TAB OR O            OVERHEAD VIEW","G                   AIM GUIDE",
 "X                   REDUCED MOTION",
 "Z                   SETTINGS","ARROWS ENTER        BALL IN HAND","P                   PAUSE","H                   CLOSE HELP",
 "ESC                 QUIT","Q                   UNUSED"};uint32_t x,y;unsigned i;if(!p||w<320||h<320)return false;
 for(y=0;y<h;++y)for(x=0;x<w;++x)p[(size_t)y*w+x]=color(8,12,18);
 for(x=14;x+14<w;++x){p[14u*w+x]=color(230,190,54);p[(size_t)(h-15u)*w+x]=color(230,190,54);}
 for(y=14;y+14<h;++y){p[(size_t)y*w+14u]=color(230,190,54);p[(size_t)y*w+w-15u]=color(230,190,54);}
 text(p,w,h,42,25,"KILIX BILLIARDS  HELP",color(255,222,82),2);
 text(p,w,h,42,58,"GAMEPLAY IS PAUSED",color(120,215,174),1);
 for(i=0;i<sizeof(lines)/sizeof(lines[0]);++i)text(p,w,h,42,88+(int)i*19,lines[i],color(238,240,230),1);
 return true;}

bool kb_ui_settings_adjust(kb_settings*s,unsigned row,int direction)
{if(!s||row>6||direction==0)return false;switch(row){
 case 0:s->master_volume=(uint8_t)(direction>0?(s->master_volume<95?s->master_volume+5:100):(s->master_volume>5?s->master_volume-5:0));break;
 case 1:s->effects_volume=(uint8_t)(direction>0?(s->effects_volume<95?s->effects_volume+5:100):(s->effects_volume>5?s->effects_volume-5:0));break;
 case 2:s->muted=!s->muted;break;case 3:s->show_aim_guide=!s->show_aim_guide;break;
 case 4:s->reduced_motion=!s->reduced_motion;break;
 case 5:s->render_scale=(uint16_t)(direction>0?(s->render_scale<200?s->render_scale+25:200):(s->render_scale>50?s->render_scale-25:50));break;
 case 6:s->high_contrast=!s->high_contrast;break;default:return false;}return true;}

bool kb_ui_settings_rgba(const kb_settings*s,unsigned selected,uint32_t*p,uint32_t w,uint32_t h)
{char line[80];static const char*names[]={"MASTER VOLUME","EFFECTS VOLUME","MUTE","AIM GUIDE","REDUCED MOTION","UI SCALE","HIGH CONTRAST"};unsigned i;uint32_t x,y;if(!s||!p||selected>6||w<320||h<300)return false;
 for(y=0;y<h;++y)for(x=0;x<w;++x)p[(size_t)y*w+x]=color(8,12,18);
 text(p,w,h,42,30,"KILIX BILLIARDS SETTINGS",color(255,222,82),2);
 for(i=0;i<7;++i){const char*value="";if(i==0)snprintf(line,sizeof line,"%s   %u",names[i],s->master_volume);else if(i==1)snprintf(line,sizeof line,"%s   %u",names[i],s->effects_volume);else if(i==5)snprintf(line,sizeof line,"%s   %u%%",names[i],s->render_scale);else {if(i==2)value=s->muted?"ON":"OFF";else if(i==3)value=s->show_aim_guide?"ON":"OFF";else if(i==4)value=s->reduced_motion?"ON":"OFF";else value=s->high_contrast?"ON":"OFF";snprintf(line,sizeof line,"%s   %s",names[i],value);}text(p,w,h,55,78+(int)i*34,line,i==selected?color(255,222,82):color(235,238,228),1);}
 text(p,w,h,42,330,"UP DOWN SELECT   LEFT RIGHT CHANGE",color(120,215,174),1);text(p,w,h,42,352,"ENTER TOGGLE   Z CLOSE",color(185,190,185),1);return true;}
