#include "kb_ui.h"

#include <stddef.h>

kb_ui_command kb_ui_command_from_key(uint32_t key)
{switch(key){case 27:return KB_UI_COMMAND_QUIT;case 'p':case 'P':return KB_UI_COMMAND_TOGGLE_PAUSE;
 case 'h':case 'H':return KB_UI_COMMAND_TOGGLE_HELP;default:return KB_UI_COMMAND_NONE;}}

static uint32_t color(unsigned r,unsigned g,unsigned b)
{return(uint32_t)r|((uint32_t)g<<8u)|((uint32_t)b<<16u)|UINT32_C(0xff000000);}

static uint16_t glyph(char c)
{static const uint16_t digits[10]={0x7b6f,0x2492,0x73e7,0x79e7,0x4bc9,0x79cf,0x7bcf,0x4927,0x7bef,0x79ef};
 if(c>='0'&&c<='9')return digits[c-'0'];
 if(c>='a'&&c<='z')c=(char)(c-32);
 switch(c){case'A':return 0x5bef;case'B':return 0x6bae;case'C':return 0x7247;case'D':return 0x6b6e;
 case'E':return 0x73cf;case'F':return 0x13cf;case'G':return 0x7a47;case'H':return 0x5bed;case'I':return 0x7497;
 case'J':return 0x3a49;case'K':return 0x5bad;case'L':return 0x7249;case'M':return 0x5ffd;case'N':return 0x5ffd;
 case'O':return 0x7b6f;case'P':return 0x13ef;case'Q':return 0x6f6f;case'R':return 0x5bef;case'S':return 0x79cf;
 case'T':return 0x2497;case'U':return 0x7b6d;case'V':return 0x2b6d;case'W':return 0x7fed;case'X':return 0x5aad;
 case'Y':return 0x24ad;case'Z':return 0x73a7;case'-':return 0x01c0;default:return 0;}}

static void text(uint32_t*p,uint32_t w,uint32_t h,int x,int y,const char*s,uint32_t c,int scale)
{for(;*s;++s,x+=4*scale){uint16_t g=glyph(*s);int gx,gy,xx,yy;for(gy=0;gy<5;++gy)for(gx=0;gx<3;++gx)
 if(g&(uint16_t)(1u<<(unsigned)(gy*3+gx)))for(yy=0;yy<scale;++yy)for(xx=0;xx<scale;++xx){int px=x+gx*scale+xx,py=y+gy*scale+yy;
 if(px>=0&&py>=0&&px<(int)w&&py<(int)h)p[(size_t)py*w+(size_t)px]=c;}}}

bool kb_ui_help_rgba(uint32_t*p,uint32_t w,uint32_t h)
{static const char*lines[]={"A D OR LEFT RIGHT   AIM","UP DOWN             POWER","SPACE OR ENTER      SHOOT",
 "I J K L             SPIN","LEFT RIGHT BRACKET  CALL POCKET","C V                 ORBIT CAMERA",
 "W S                 CAMERA HEIGHT","TAB OR O            OVERHEAD VIEW","G                   AIM GUIDE",
 "M                   MUTE","ARROWS ENTER        BALL IN HAND","P                   PAUSE","H                   CLOSE HELP",
 "ESC                 QUIT","Q                   UNUSED"};uint32_t x,y;unsigned i;if(!p||w<320||h<320)return false;
 for(y=0;y<h;++y)for(x=0;x<w;++x)p[(size_t)y*w+x]=color(8,12,18);
 for(x=14;x+14<w;++x){p[14u*w+x]=color(230,190,54);p[(size_t)(h-15u)*w+x]=color(230,190,54);}
 for(y=14;y+14<h;++y){p[(size_t)y*w+14u]=color(230,190,54);p[(size_t)y*w+w-15u]=color(230,190,54);}
 text(p,w,h,42,31,"KILIX BILLIARDS  HELP",color(255,222,82),3);
 text(p,w,h,42,67,"GAMEPLAY IS PAUSED",color(120,215,174),2);
 for(i=0;i<sizeof(lines)/sizeof(lines[0]);++i)text(p,w,h,42,103+(int)i*24,lines[i],color(238,240,230),2);
 return true;}
