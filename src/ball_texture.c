#include "kb_ball_texture.h"

#include <stddef.h>

static uint32_t color(unsigned r,unsigned g,unsigned b)
{return(uint32_t)r|((uint32_t)g<<8u)|((uint32_t)b<<16u)|UINT32_C(0xff000000);}

static uint16_t digit(unsigned d)
{static const uint16_t shapes[10]={0x7b6f,0x2492,0x73e7,0x79e7,0x4bc9,0x79cf,0x7bcf,0x4927,0x7bef,0x79ef};return d<10u?shapes[d]:0;}

static void draw_digit(uint32_t*p,uint32_t w,uint32_t h,int cx,int cy,
                       unsigned d,int scale)
{uint16_t shape=digit(d);int x,y;for(y=0;y<5;++y)for(x=0;x<3;++x)if(shape&(uint16_t)(1u<<(unsigned)(y*3+x))){int xx,yy;for(yy=0;yy<scale;++yy)for(xx=0;xx<scale;++xx){int px=cx+(x-1)*scale+xx,py=cy+(y-2)*scale+yy;if(px>=0&&py>=0&&px<(int)w&&py<(int)h)p[(size_t)py*w+(size_t)px]=color(12,12,15);}}}

bool kb_ball_texture_generate(uint8_t id,uint32_t*p,uint32_t w,uint32_t h)
{
 static const uint32_t palette[8]={0,0xe4bd21,0x315bb5,0xc83c32,0x6c4297,0xe77924,0x278653,0x7c2025};
 uint32_t base,white=color(244,242,232);uint32_t x,y;if(!p||id>=16u||w<32u||h<16u)return false;
 if(id==0u)base=white;else if(id==8u)base=color(28,29,34);else{uint32_t c=palette[id&7u];base=color(c>>16u,(c>>8u)&255u,c&255u);}
 for(y=0;y<h;++y)for(x=0;x<w;++x){bool stripe=id>=9u&&id<=15u;p[(size_t)y*w+x]=(stripe&&(y<h*3u/10u||y>h*7u/10u))?white:base;}
 if(id==0u){p[(size_t)(h/2u)*w+w/4u]=color(190,35,35);return true;}
 for(unsigned face=0;face<2u;++face){int cx=(int)((face?3u:1u)*w/4u),cy=(int)(h/2u),radius=(int)(h/5u);for(int yy=-radius;yy<=radius;++yy)for(int xx=-radius;xx<=radius;++xx)if(xx*xx+yy*yy<=radius*radius){int px=cx+xx,py=cy+yy;if(px>=0&&py>=0&&px<(int)w&&py<(int)h)p[(size_t)py*w+(size_t)px]=white;}int scale=(int)(h/16u);if(scale<1)scale=1;if(id>=10u){draw_digit(p,w,h,cx-scale*2,cy,id/10u,scale);draw_digit(p,w,h,cx+scale*2,cy,id%10u,scale);}else draw_digit(p,w,h,cx,cy,id,scale);}
 return true;
}
