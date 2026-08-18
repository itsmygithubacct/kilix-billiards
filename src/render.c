#include "kb_render.h"

#include "kr3d.h"
#include "kb_table.h"
#include "soft_raster.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define KB_PI_F 3.14159265358979323846f
#define SPHERE_SLICES 16u
#define SPHERE_STACKS 10u
#define SPHERE_VERTICES ((SPHERE_STACKS + 1u) * (SPHERE_SLICES + 1u))
#define SPHERE_INDICES (SPHERE_STACKS * SPHERE_SLICES * 6u)

typedef struct kb_render_resources {
    kr3d_device *device;
    kr3d_mesh_handle cube;
    kr3d_mesh_handle sphere;
    kr3d_material_handle cloth;
    kr3d_material_handle wood;
    kr3d_material_handle pocket, guide, cue;
    kr3d_material_handle cushion, ivory, shadow, diamond, cue_butt, cue_tip;
    kr3d_material_handle ball[KB_MAX_BALLS];
} kb_render_resources;

struct kb_renderer { kb_render_resources resources; unsigned max_width,max_height; };

static uint32_t rgba(unsigned r, unsigned g, unsigned b) {
    return (uint32_t)r | ((uint32_t)g << 8u) | ((uint32_t)b << 16u) |
           UINT32_C(0xff000000);
}

static bool create_material(kr3d_device *device, uint32_t color,
                            float roughness, float specular,
                            kr3d_material_handle *handle) {
    kr3d_material_desc desc = {.struct_size = sizeof(desc), .rgba = color,
        .alpha_mode = KR3D_ALPHA_OPAQUE, .alpha_cutoff = 0.5f,
        .roughness=roughness,.specular=specular};
    kr3d_error error;
    return kr3d_material_create(device, &desc, handle, &error);
}

static bool create_cube(kr3d_device *device, kr3d_mesh_handle *handle) {
    static const kr3d_vertex vertices[] = {
        {{-1,-1, 1},{0,0,1},{0,0},UINT32_MAX}, {{1,-1, 1},{0,0,1},{1,0},UINT32_MAX},
        {{1,1,1},{0,0,1},{1,1},UINT32_MAX}, {{-1,1,1},{0,0,1},{0,1},UINT32_MAX},
        {{-1,-1,-1},{0,0,-1},{0,0},UINT32_MAX}, {{-1,1,-1},{0,0,-1},{0,1},UINT32_MAX},
        {{1,1,-1},{0,0,-1},{1,1},UINT32_MAX}, {{1,-1,-1},{0,0,-1},{1,0},UINT32_MAX},
        {{-1,1,-1},{0,1,0},{0,0},UINT32_MAX}, {{-1,1,1},{0,1,0},{0,1},UINT32_MAX},
        {{1,1,1},{0,1,0},{1,1},UINT32_MAX}, {{1,1,-1},{0,1,0},{1,0},UINT32_MAX},
        {{-1,-1,-1},{0,-1,0},{0,0},UINT32_MAX}, {{1,-1,-1},{0,-1,0},{1,0},UINT32_MAX},
        {{1,-1,1},{0,-1,0},{1,1},UINT32_MAX}, {{-1,-1,1},{0,-1,0},{0,1},UINT32_MAX},
        {{1,-1,-1},{1,0,0},{0,0},UINT32_MAX}, {{1,1,-1},{1,0,0},{1,0},UINT32_MAX},
        {{1,1,1},{1,0,0},{1,1},UINT32_MAX}, {{1,-1,1},{1,0,0},{0,1},UINT32_MAX},
        {{-1,-1,-1},{-1,0,0},{0,0},UINT32_MAX}, {{-1,-1,1},{-1,0,0},{0,1},UINT32_MAX},
        {{-1,1,1},{-1,0,0},{1,1},UINT32_MAX}, {{-1,1,-1},{-1,0,0},{1,0},UINT32_MAX}
    };
    static const uint32_t indices[] = {
        0,1,2,0,2,3, 4,5,6,4,6,7, 8,9,10,8,10,11,
        12,13,14,12,14,15, 16,17,18,16,18,19, 20,21,22,20,22,23
    };
    kr3d_mesh_desc desc = {.struct_size=sizeof(desc), .vertices=vertices,
        .vertex_count=sizeof(vertices)/sizeof(vertices[0]), .indices=indices,
        .index_count=sizeof(indices)/sizeof(indices[0])};
    kr3d_error error;
    return kr3d_mesh_create(device, &desc, handle, &error);
}

static bool create_sphere(kr3d_device *device, kr3d_mesh_handle *handle) {
    kr3d_vertex vertices[SPHERE_VERTICES];
    uint32_t indices[SPHERE_INDICES];
    unsigned stack, slice, at = 0;
    for (stack = 0; stack <= SPHERE_STACKS; ++stack) {
        float v = (float)stack / (float)SPHERE_STACKS;
        float phi = v * KB_PI_F;
        for (slice = 0; slice <= SPHERE_SLICES; ++slice) {
            float u = (float)slice / (float)SPHERE_SLICES;
            float theta = u * 2.0f * KB_PI_F;
            float x = sinf(phi) * cosf(theta);
            float y = sinf(phi) * sinf(theta);
            float z = cosf(phi);
            unsigned i = stack * (SPHERE_SLICES + 1u) + slice;
            vertices[i] = (kr3d_vertex){{x,y,z},{x,y,z},{u,v},UINT32_MAX};
        }
    }
    for (stack = 0; stack < SPHERE_STACKS; ++stack) {
        for (slice = 0; slice < SPHERE_SLICES; ++slice) {
            uint32_t a = stack * (SPHERE_SLICES + 1u) + slice;
            uint32_t b = a + SPHERE_SLICES + 1u;
            indices[at++] = a; indices[at++] = b; indices[at++] = a + 1u;
            indices[at++] = a + 1u; indices[at++] = b; indices[at++] = b + 1u;
        }
    }
    {
        kr3d_mesh_desc desc = {.struct_size=sizeof(desc), .vertices=vertices,
            .vertex_count=SPHERE_VERTICES, .indices=indices,
            .index_count=SPHERE_INDICES};
        kr3d_error error;
        return kr3d_mesh_create(device, &desc, handle, &error);
    }
}

static bool resources_init(kb_render_resources *r, unsigned width, unsigned height) {
    static const uint32_t colors[KB_MAX_BALLS] = {
        0xf4f2e8,0xe4bd21,0x315bb5,0xc83c32,0x6c4297,0xe77924,0x278653,0x7c2025,
        0x202025,0xe4bd21,0x315bb5,0xc83c32,0x6c4297,0xe77924,0x278653,0x7c2025};
    kr3d_device_desc desc = {.struct_size=sizeof(desc), .max_meshes=4,
        .max_textures=1, .max_materials=32, .max_width=width, .max_height=height};
    kr3d_error error;
    unsigned i;
    if (!kr3d_device_create(&desc, &r->device, &error) ||
        !create_cube(r->device, &r->cube) || !create_sphere(r->device, &r->sphere) ||
        !create_material(r->device,rgba(23,112,72),.95f,.02f,&r->cloth)||
        !create_material(r->device,rgba(112,59,31),.55f,.22f,&r->wood)||
        !create_material(r->device,rgba(7,7,10),.9f,.02f,&r->pocket)||
        !create_material(r->device,rgba(246,220,92),.35f,.35f,&r->guide)||
        !create_material(r->device,rgba(220,183,112),.38f,.42f,&r->cue)||
        !create_material(r->device,rgba(14,76,48),.8f,.08f,&r->cushion)||
        !create_material(r->device,rgba(244,241,220),.2f,.7f,&r->ivory)||
        !create_material(r->device,rgba(8,27,20),1,0,&r->shadow)||
        !create_material(r->device,rgba(225,208,150),.25f,.55f,&r->diamond)||
        !create_material(r->device,rgba(75,28,18),.48f,.3f,&r->cue_butt)||
        !create_material(r->device,rgba(42,112,155),.6f,.18f,&r->cue_tip))return false;
    for (i=0; i<KB_MAX_BALLS; ++i) {
        uint32_t c=colors[i];
        if(!create_material(r->device,rgba(c>>16u,(c>>8u)&255u,c&255u),.18f,.72f,&r->ball[i]))
            return false;
    }
    return true;
}

static bool draw_scaled(kr3d_device *device, kr3d_mesh_handle mesh,
                        kr3d_material_handle material, float x,float y,float z,
                        float sx,float sy,float sz) {
    kr3d_draw_desc draw = {.struct_size=sizeof(draw), .mesh=mesh,
        .material=material, .model=kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),
        kr3d_mat4_scale((kr3d_vec3){sx,sy,sz}))};
    kr3d_error error;
    return kr3d_draw(device,&draw,&error);
}

static bool draw_posed(kr3d_device *device,kr3d_mesh_handle mesh,
                       kr3d_material_handle material,const kb_ball *ball,
                       float sx,float sy,float sz) {
    kr3d_quat q={(float)ball->orientation.x,(float)ball->orientation.y,
                 (float)ball->orientation.z,(float)ball->orientation.w};
    kr3d_draw_desc draw={.struct_size=sizeof(draw),.mesh=mesh,.material=material,
      .model=kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){(float)ball->position.x,
       (float)ball->position.y,(float)ball->position.z}),kr3d_mat4_mul(
       kr3d_mat4_from_quat(q),kr3d_mat4_scale((kr3d_vec3){sx,sy,sz})))};
    kr3d_error error;return kr3d_draw(device,&draw,&error);
}

static bool draw_rotated(kr3d_device *d,kr3d_mesh_handle mesh,kr3d_material_handle mat,
 float x,float y,float z,float sx,float sy,float sz,float angle) {
    float qz=sinf(angle*.5f),qw=cosf(angle*.5f);
    kr3d_draw_desc draw={.struct_size=sizeof(draw),.mesh=mesh,.material=mat,
      .model=kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),
       kr3d_mat4_mul(kr3d_mat4_from_quat((kr3d_quat){0,0,qz,qw}),
        kr3d_mat4_scale((kr3d_vec3){sx,sy,sz})))};
    kr3d_error error; return kr3d_draw(d,&draw,&error);
}

static void rect(uint32_t *p,unsigned w,unsigned h,int x,int y,int rw,int rh,uint32_t c){
 int xx,yy; for(yy=y;yy<y+rh;++yy)if(yy>=0&&yy<(int)h)for(xx=x;xx<x+rw;++xx)
 if(xx>=0&&xx<(int)w)p[(unsigned)yy*w+(unsigned)xx]=c;
}

static void label(uint32_t *p,unsigned w,unsigned h,int x,int y,const char *s,uint32_t c,int z){
 int scale=z>=3?2:1;for(;*s;++s,x+=sr_font_advance(SR_FONT_COMPACT_7X14)*scale){const uint8_t*g=sr_font_glyph_in(SR_FONT_COMPACT_7X14,(unsigned char)*s);int a,b,xx,yy;
 if(!g)continue;
 for(b=0;b<sr_font_height(SR_FONT_COMPACT_7X14);++b)for(a=0;a<8;++a)if(g[b]&(uint8_t)(0x80u>>(unsigned)a))
 for(yy=0;yy<scale;++yy)for(xx=0;xx<scale;++xx)rect(p,w,h,x+a*scale+xx,y+b*scale+yy,1,1,c);}
}

static void overlay_line(uint32_t *p,unsigned w,unsigned h,int x0,int y0,int x1,int y1,uint32_t c){
 int dx=abs(x1-x0),sx=x0<x1?1:-1,dy=-abs(y1-y0),sy=y0<y1?1:-1,error=dx+dy;
 for(;;){rect(p,w,h,x0,y0,1,1,c);if(x0==x1&&y0==y1)break;
   {int twice=2*error;if(twice>=dy){error+=dy;x0+=sx;}if(twice<=dx){error+=dx;y0+=sy;}}}
}

static void overlay_ring(uint32_t *p,unsigned w,unsigned h,int x,int y,int inner,int outer,uint32_t c){
 int xx,yy;for(yy=-outer;yy<=outer;++yy)for(xx=-outer;xx<=outer;++xx){int d=xx*xx+yy*yy;
   if(d>=inner*inner&&d<=outer*outer)rect(p,w,h,x+xx,y+yy,1,1,c);}
}

static bool pointer_pixel(double nx,double ny,unsigned w,unsigned h,int *x,int *y){
 if(!isfinite(nx)||!isfinite(ny)||!x||!y||w==0||h==0)return false;
 if(nx<0)nx=0;else if(nx>1)nx=1;if(ny<0)ny=0;else if(ny>1)ny=1;
 *x=(int)floor(nx*(double)(w-1u)+.5);*y=(int)floor(ny*(double)(h-1u)+.5);return true;
}

static void pointer_feedback(uint32_t *p,unsigned w,unsigned h,const kb_render_state *s){
 const uint32_t black=rgba(3,5,8),white=rgba(255,255,255),cyan=rgba(52,235,255),gold=rgba(255,205,48);
 int x,y,px,py,ox,oy,i;if(!s||!s->pointer_visible||!pointer_pixel(s->pointer_x,s->pointer_y,w,h,&x,&y))return;
 if(s->pointer_aim_active&&pointer_pixel(s->pointer_aim_x,s->pointer_aim_y,w,h,&px,&py)){
   overlay_ring(p,w,h,px,py,9,11,black);overlay_ring(p,w,h,px,py,7,9,gold);
   rect(p,w,h,px-15,py-2,9,5,black);rect(p,w,h,px+7,py-2,9,5,black);
   rect(p,w,h,px-2,py-15,5,9,black);rect(p,w,h,px-2,py+7,5,9,black);
   rect(p,w,h,px-14,py-1,8,3,white);rect(p,w,h,px+7,py-1,8,3,white);
   rect(p,w,h,px-1,py-14,3,8,white);rect(p,w,h,px-1,py+7,3,8,white);rect(p,w,h,px-2,py-2,5,5,gold);
 }
 if(s->pointer_camera_drag&&pointer_pixel(s->pointer_drag_origin_x,s->pointer_drag_origin_y,w,h,&ox,&oy)){
   overlay_line(p,w,h,ox-1,oy-1,x-1,y-1,black);overlay_line(p,w,h,ox+1,oy+1,x+1,y+1,black);
   for(i=0;i<=10;++i){int tx=ox+(x-ox)*i/10,ty=oy+(y-oy)*i/10;if((i&1)==0)rect(p,w,h,tx-1,ty-1,3,3,cyan);}
   overlay_ring(p,w,h,ox,oy,7,10,black);overlay_ring(p,w,h,ox,oy,5,7,cyan);
   rect(p,w,h,ox-12,oy-1,25,3,cyan);rect(p,w,h,ox-1,oy-12,3,25,cyan);
   label(p,w,h,x+14,y+10,"CAMERA DRAG",black,1);label(p,w,h,x+13,y+9,"CAMERA DRAG",cyan,1);
 }
 /* A compact arrow with a dark silhouette remains legible over cloth, balls,
    modal panels, and either camera mode. */
 overlay_line(p,w,h,x,y,x,y+18,black);overlay_line(p,w,h,x+1,y,x+1,y+18,black);
 overlay_line(p,w,h,x,y,x+12,y+12,black);overlay_line(p,w,h,x+1,y,x+13,y+12,black);
 overlay_line(p,w,h,x,y+18,x+5,y+13,black);overlay_line(p,w,h,x+5,y+13,x+10,y+21,black);
 overlay_line(p,w,h,x+10,y+21,x+14,y+19,black);overlay_line(p,w,h,x+14,y+19,x+9,y+12,black);
 overlay_line(p,w,h,x+9,y+12,x+13,y+12,black);
 overlay_line(p,w,h,x+2,y+3,x+2,y+14,white);overlay_line(p,w,h,x+2,y+3,x+10,y+11,white);
 overlay_line(p,w,h,x+2,y+14,x+5,y+11,white);overlay_line(p,w,h,x+5,y+11,x+11,y+19,cyan);
}
static const char *foul_text(kb_foul f){switch(f){case KB_FOUL_NO_CONTACT:return"NO CONTACT";
 case KB_FOUL_WRONG_FIRST_BALL:return"WRONG BALL";case KB_FOUL_NO_RAIL_OR_POCKET:return"NO RAIL";
 case KB_FOUL_SCRATCH:return"SCRATCH";case KB_FOUL_ILLEGAL_BREAK:return"ILLEGAL BREAK";
 case KB_FOUL_INVALID_AUTHORITY:return"INVALID SHOT";default:return"";}}
static void hud(uint32_t *p,unsigned w,unsigned h,const kb_render_state *s){
 char b[96];const kb_match*m=s?s->match:NULL;const kb_ui_hud_model*u=s?s->hud:NULL;const kb_notice*notice=s&&kb_notice_valid(s->notice)?s->notice:u&&kb_notice_valid(&u->notice)?&u->notice:NULL;double power=s?s->power:0;int n;
 bool high_contrast=s&&s->settings&&s->settings->high_contrast;int title_style=s&&s->settings&&s->settings->render_scale>=150&&w>=480?3:2;
 int top_height=s&&s->settings?22+(int)s->settings->render_scale/25:26;if(high_contrast&&top_height<30)top_height=30;
 if(power<0)power=0;
 if(power>1)power=1;
 n=(int)(power*116);
 rect(p,w,h,0,0,(int)w,top_height,high_contrast?rgba(0,0,0):rgba(7,9,14));
 if(u)snprintf(b,sizeof(b),"%s  PLAYER %u",u->practice?"PRACTICE":"LOCAL 8 BALL",u->current_player+1u);
 else if(m)snprintf(b,sizeof(b),"PLAYER %u  SHOT %u",m->current_player+1u,m->shot_number+1u);
 else snprintf(b,sizeof(b),"KILIX BILLIARDS");
 label(p,w,h,10,7,b,high_contrast?rgba(255,255,255):rgba(244,242,222),title_style);
 rect(p,w,h,(int)w-132,7,120,13,rgba(38,42,48));rect(p,w,h,(int)w-130,9,n,9,
 s&&s->charging?rgba(242,175,45):rgba(55,190,108));label(p,w,h,(int)w-128,11,"POWER",rgba(255,255,255),1);
 if(s){snprintf(b,sizeof(b),"SPIN %d %d  ELEV %u%%  POCKET %u",(int)(s->spin_x*9),(int)(s->spin_y*9),(unsigned)(s->elevation*100.0+.5),s->called_pocket+1u);label(p,w,h,10,(int)h-14,b,rgba(235,235,220),1);}
 if(s&&s->show_controls){
   label(p,w,h,(int)w/2-118,(int)h-14,s->placing_cue?"ARROWS PLACE  ENTER CONFIRM  P PAUSE":"A D AIM  UP DOWN POWER  SPACE SHOOT  BRACKETS POCKET",rgba(225,225,212),1);
   if(!s->placing_cue)label(p,w,h,(int)w/2-64,(int)h-24,"C V ORBIT  W S HEIGHT  TAB TOP",rgba(168,205,196),1);
 }
 if(s&&s->status&&!u)label(p,w,h,10,33,s->status,rgba(255,220,80),1);
 if(u){const char*g0=u->group[0]==KB_GROUP_SOLIDS?"SOLIDS":u->group[0]==KB_GROUP_STRIPES?"STRIPES":"OPEN";
  const char*g1=u->group[1]==KB_GROUP_SOLIDS?"SOLIDS":u->group[1]==KB_GROUP_STRIPES?"STRIPES":"OPEN";
  snprintf(b,sizeof(b),"P1 %s %s  P2 %s %s",g0,u->group[0]!=KB_GROUP_OPEN&&u->remaining[0]==0?"ON THE 8":"",
    g1,u->group[1]!=KB_GROUP_OPEN&&u->remaining[1]==0?"ON THE 8":"");label(p,w,h,10,37,b,rgba(190,225,207),1);
  if(u->group[0]!=KB_GROUP_OPEN){snprintf(b,sizeof(b),"P1 LEFT %u  P2 LEFT %u  CALLED POCKET %u",u->remaining[0],u->remaining[1],u->called_pocket+1u);label(p,w,h,10,53,b,rgba(190,225,207),1);}}
 if(m&&m->last_resolution.foul){snprintf(b,sizeof(b),"FOUL %s  BALL IN HAND P%u",foul_text(m->last_resolution.foul),m->current_player+1u);
 rect(p,w,h,(int)w/2-118,33,236,18,rgba(105,22,27));label(p,w,h,(int)w/2-108,39,b,rgba(255,235,220),1);}
 if(u&&u->game_over){snprintf(b,sizeof(b),"PLAYER %u WINS",u->winner+1u);
 rect(p,w,h,(int)w/2-110,(int)h/2-26,220,52,rgba(7,9,14));label(p,w,h,(int)w/2-82,(int)h/2-10,b,rgba(255,220,65),2);}
 else if(m&&m->phase==KB_PHASE_GAME_OVER){snprintf(b,sizeof(b),"PLAYER %u WINS",m->last_resolution.winner+1u);
 rect(p,w,h,(int)w/2-110,(int)h/2-26,220,52,rgba(7,9,14));label(p,w,h,(int)w/2-82,(int)h/2-10,b,rgba(255,220,65),2);}
 if(s&&s->placing_cue){rect(p,w,h,(int)w/2-112,58,224,24,rgba(16,60,92));
 label(p,w,h,(int)w/2-94,66,"BALL IN HAND  PLACE CUE",rgba(235,247,255),1);}
 if(s&&s->paused){rect(p,w,h,(int)w/2-90,(int)h/2-22,180,44,rgba(7,9,14));
 label(p,w,h,(int)w/2-54,(int)h/2-12,"PAUSED",rgba(255,220,65),2);
 label(p,w,h,(int)w/2-42,(int)h/2+8,"P RESUME",rgba(240,240,225),1);}
 if(notice){uint32_t c=notice->severity>=KB_NOTICE_ERROR?rgba(255,120,110):notice->severity==KB_NOTICE_WARNING?rgba(255,205,70):rgba(115,205,255);
  rect(p,w,h,0,top_height,(int)w,22,high_contrast?rgba(0,0,0):rgba(28,24,22));label(p,w,h,10,top_height+7,notice->text,c,1);}
 if(s&&s->help){static const char*left[]={"A/D OR ARROWS AIM","F HOLD FINE AIM","E/B CUE ELEVATION","UP/DOWN POWER","SPACE/ENTER SHOOT",
  "I/J/K/L SPIN","[/] CALL POCKET","C/V ORBIT CAMERA","W/S CAMERA HEIGHT","TAB/O OVERHEAD"};
  static const char*right[]={"LEFT DRAG AIM","RIGHT DRAG ORBIT","WHEEL ZOOM","G AIM GUIDE","X REDUCED MOTION",
  "Z SETTINGS","ARROWS/ENTER BIH","P PAUSE","H CLOSE HELP","ESC QUIT  Q UNUSED"};
  int margin=w<480?6:24,top=h<300?6:24,bottom=(int)h-top-3,start=top+36;
  int large=s->settings&&s->settings->render_scale>=150&&w>=640&&h>=360;
  int step=(bottom-start-(large?28:14))/9;if(step<(large?28:14))step=large?28:14;if(step>(large?32:20))step=large?32:20;
  uint32_t border=high_contrast?rgba(255,255,255):rgba(240,196,50);unsigned i;rect(p,w,h,margin,top,(int)w-margin*2,(int)h-top*2,high_contrast?rgba(0,0,0):rgba(8,12,18));
  rect(p,w,h,margin,top,(int)w-margin*2,3,border);rect(p,w,h,margin,bottom,(int)w-margin*2,3,border);
  label(p,w,h,margin+8,top+8,"KILIX BILLIARDS HELP",rgba(255,222,82),2);
  label(p,w,h,(int)w-56,top+8,"PAUSED",rgba(120,215,174),1);
  for(i=0;i<10;++i){label(p,w,h,margin+8,start+(int)i*step,left[i],rgba(238,240,230),large?3:1);
   label(p,w,h,(int)w/2+4,start+(int)i*step,right[i],rgba(238,240,230),large?3:1);}}
 if(s&&s->settings_open&&s->settings){char line[80];static const char*names[]={"MASTER VOLUME","EFFECTS VOLUME","MUTE","AIM GUIDE","REDUCED MOTION","UI SCALE","HIGH CONTRAST"};unsigned i;
  int margin=w<480?6:24,top=h<300?6:24,bottom=(int)h-top-3,start=top+42;
  int large=s->settings->render_scale>=150&&w>=640&&h>=360;
  int step=(bottom-start-34)/7;if(step<(large?28:17))step=large?28:17;if(step>30)step=30;uint32_t border=high_contrast?rgba(255,255,255):rgba(240,196,50);
  rect(p,w,h,margin,top,(int)w-margin*2,(int)h-top*2,high_contrast?rgba(0,0,0):rgba(8,12,18));
  rect(p,w,h,margin,top,(int)w-margin*2,3,border);rect(p,w,h,margin,bottom,(int)w-margin*2,3,border);
  label(p,w,h,margin+8,top+9,"KILIX BILLIARDS SETTINGS",rgba(255,222,82),2);
  for(i=0;i<7;++i){if(i==0)snprintf(line,sizeof line,"%s  %u",names[i],s->settings->master_volume);else if(i==1)snprintf(line,sizeof line,"%s  %u",names[i],s->settings->effects_volume);else if(i==2)snprintf(line,sizeof line,"%s  %s",names[i],s->settings->muted?"ON":"OFF");else if(i==3)snprintf(line,sizeof line,"%s  %s",names[i],s->settings->show_aim_guide?"ON":"OFF");else if(i==4)snprintf(line,sizeof line,"%s  %s",names[i],s->settings->reduced_motion?"ON":"OFF");else if(i==5)snprintf(line,sizeof line,"%s  %u%%",names[i],s->settings->render_scale);else snprintf(line,sizeof line,"%s  %s",names[i],s->settings->high_contrast?"ON":"OFF");label(p,w,h,margin+16,start+(int)i*step,line,i==s->setting_row?rgba(255,222,82):rgba(238,240,230),large?3:1);}
  label(p,w,h,margin+8,bottom-20,"ARROWS CHANGE  ENTER TOGGLE  Z CLOSE",rgba(120,215,174),1);}
}

static bool screen_point(kr3d_mat4 clip,kr3d_vec3 point,unsigned w,unsigned h,int *x,int *y){
 kr3d_vec3 q;if(!x||!y||!kr3d_mat4_transform_point(clip,point,&q)||q.z<0||q.z>1||
 q.x < -2.0f||q.x > 2.0f||q.y < -2.0f||q.y > 2.0f)return false;
 *x=(int)((q.x*.5f+.5f)*(float)w);*y=(int)((.5f-q.y*.5f)*(float)h);return true;
}

static void called_pocket_marker(uint32_t *p,unsigned w,unsigned h,const kb_physics_world *world,const kb_render_state *state,
                                 kr3d_mat4 view,kr3d_mat4 projection){
 kr3d_mat4 clip;int x,y,xx,yy;unsigned pocket;double pocket_x,pocket_y;if(!state||!world)return;pocket=state->called_pocket;
 if(!kb_table_pocket_center((uint8_t)pocket,world->profile.table_half_width,world->profile.table_half_length,&pocket_x,&pocket_y))return;
 clip=kr3d_mat4_mul(projection,view);
 if(!screen_point(clip,(kr3d_vec3){(float)pocket_x,(float)pocket_y,.08f},w,h,&x,&y))return;
 for(yy=-10;yy<=10;++yy)for(xx=-10;xx<=10;++xx){int d=xx*xx+yy*yy;
   if(d>=64&&d<=100)rect(p,w,h,x+xx,y+yy,1,1,rgba(255,205,48));}
}

static void ball_badges(uint32_t *p,unsigned w,unsigned h,const kb_physics_world *world,
                         kr3d_mat4 view,kr3d_mat4 projection){
 kr3d_mat4 clip=kr3d_mat4_mul(projection,view);unsigned i,j;int px[KB_MAX_BALLS],py[KB_MAX_BALLS];bool visible[KB_MAX_BALLS]={false};
 for(i=1;i<KB_MAX_BALLS;++i)if(world->balls[i].active&&!world->balls[i].pocketed)
   visible[i]=screen_point(clip,(kr3d_vec3){(float)world->balls[i].position.x,
     (float)world->balls[i].position.y,(float)(world->balls[i].position.z+world->profile.ball_radius*.55)},w,h,&px[i],&py[i]);
 for(i=1;i<KB_MAX_BALLS;++i)if(world->balls[i].active&&!world->balls[i].pocketed){
   int x=px[i],y=py[i];char b[3];bool crowded=false;if(!visible[i])continue;
   for(j=1;j<KB_MAX_BALLS;++j)if(j!=i&&visible[j]){int dx=x-px[j],dy=y-py[j];if(dx*dx+dy*dy<100){crowded=true;break;}}
   if(crowded)continue;
   snprintf(b,sizeof(b),"%u",i);label(p,w,h,x+4,y-8,b,rgba(247,245,230),1);
 }
}

static bool write_ppm(const char *path, const uint32_t *pixels,
                      unsigned width, unsigned height) {
    FILE *file = fopen(path,"wb"); size_t i,count=(size_t)width*height;
    if (file == NULL) return false;
    if (fprintf(file,"P6\n%u %u\n255\n",width,height) < 0) { fclose(file); return false; }
    for (i=0; i<count; ++i) {
        unsigned char rgb[3]={(unsigned char)pixels[i],(unsigned char)(pixels[i]>>8u),
                              (unsigned char)(pixels[i]>>16u)};
        if (fwrite(rgb,1,3,file)!=3) { fclose(file); return false; }
    }
    return fclose(file)==0;
}

kb_renderer *kb_renderer_create(unsigned max_width,unsigned max_height){
    kb_renderer *r;if(max_width<64||max_height<64||max_width>(unsigned)INT_MAX||
      max_height>(unsigned)INT_MAX||(size_t)max_width>SIZE_MAX/(size_t)max_height)return NULL;
    r=calloc(1,sizeof(*r));
    if(r==NULL)return NULL;
    r->max_width=max_width;r->max_height=max_height;
    if(!resources_init(&r->resources,max_width,max_height)){if(r->resources.device)kr3d_device_destroy(r->resources.device);free(r);return NULL;}return r;
}
void kb_renderer_destroy(kb_renderer *r){if(r){if(r->resources.device)kr3d_device_destroy(r->resources.device);free(r);}}

bool kb_renderer_draw(kb_renderer *renderer,const kb_physics_world *world,const kb_render_state *state,
                          uint32_t *color,float *depth,unsigned width,unsigned height) {
    kb_render_resources *r; kr3d_frame_desc frame={0}; kr3d_frame_result result={0};
    kr3d_mat4 view, projection; kr3d_error error; unsigned i; bool ok=false;
    kr3d_vec3 eye;
    if(renderer==NULL||world==NULL||color==NULL||depth==NULL||width<64||height<64||width>renderer->max_width||height>renderer->max_height)return false;
    r=&renderer->resources;
    if(state&&state->camera_view)eye=(kr3d_vec3){(float)state->camera_view->position[0],
        (float)state->camera_view->position[1],(float)state->camera_view->position[2]};
    else eye=state&&state->camera==KB_RENDER_CAMERA_OVERHEAD?(kr3d_vec3){0,-0.01f,3.25f}:(kr3d_vec3){1.65f,-2.15f,1.65f};
    if (!kr3d_mat4_look_at(eye,(kr3d_vec3){0,0,0},
                           (kr3d_vec3){0,0,1},&view) ||
        !kr3d_mat4_perspective(0.78f,(float)width/(float)height,0.05f,20.0f,&projection)) goto done;
    frame=(kr3d_frame_desc){.struct_size=sizeof(frame),.width=width,.height=height,
        .color=color,.depth=depth,
        .clear_rgba=rgba(14,13,20),.view=view,.projection=projection,
        .light_direction={-0.35f,-0.55f,-1.0f},.ambient=0.46f,.directional=0.78f};
    if (!kr3d_frame_begin(r->device,&frame,&error)) goto done;
    /* A deep cabinet, bright slate and inset rubber give the table a readable
       silhouette even at the terminal's modest framebuffer resolution. */
    if (!draw_scaled(r->device,r->cube,r->shadow,.03f,.05f,-.17f,.84f,1.48f,.025f) ||
        !draw_scaled(r->device,r->cube,r->wood,0,0,-0.07f,0.82f,1.46f,0.09f) ||
        /* CCW front-face rendering exposes the physical top faces.  Keep the
           cloth above the cabinet top instead of relying on back faces. */
        !draw_scaled(r->device,r->cube,r->cloth,0,0,.03f,.635f,1.27f,.012f) ||
        !draw_scaled(r->device,r->cube,r->wood,-0.70f,0,0.06f,0.06f,1.40f,0.08f) ||
        !draw_scaled(r->device,r->cube,r->wood,0.70f,0,0.06f,0.06f,1.40f,0.08f) ||
        !draw_scaled(r->device,r->cube,r->wood,0,-1.34f,0.06f,0.70f,0.05f,0.08f) ||
        !draw_scaled(r->device,r->cube,r->wood,0,1.34f,0.06f,0.70f,0.05f,0.08f) ||
        !draw_scaled(r->device,r->cube,r->cushion,-.655f,0,.055f,.018f,1.19f,.055f) ||
        !draw_scaled(r->device,r->cube,r->cushion,.655f,0,.055f,.018f,1.19f,.055f) ||
        !draw_scaled(r->device,r->cube,r->cushion,0,-1.29f,.055f,.56f,.018f,.055f) ||
        !draw_scaled(r->device,r->cube,r->cushion,0,1.29f,.055f,.56f,.018f,.055f)) goto done;
    /* Rail sights. */
    for(i=0;i<3;++i){float y=-.67f+(float)i*.67f;
      if(!draw_scaled(r->device,r->cube,r->diamond,-.704f,y,.148f,.012f,.022f,.004f)||
         !draw_scaled(r->device,r->cube,r->diamond,.704f,y,.148f,.012f,.022f,.004f))goto done;}
    for(i=0;i<5;++i){float x=-.46f+(float)i*.23f;
      if(!draw_scaled(r->device,r->cube,r->diamond,x,-1.345f,.148f,.018f,.009f,.004f)||
         !draw_scaled(r->device,r->cube,r->diamond,x,1.345f,.148f,.018f,.009f,.004f))goto done;}
    for(i=0;i<KB_POCKET_COUNT;++i){double pocket_x,pocket_y;
     if(!kb_table_pocket_center((uint8_t)i,world->profile.table_half_width,world->profile.table_half_length,&pocket_x,&pocket_y)||
        !draw_scaled(r->device,r->sphere,r->pocket,(float)pocket_x,(float)pocket_y,-.025f,.085f,.085f,.035f))goto done;}
    if(state&&world->balls[0].active&&!world->balls[0].pocketed&&(!state->match||state->match->phase!=KB_PHASE_SHOT_IN_MOTION)){
      float a=(float)(state->aim_turns*2*KB_PI_F),x=(float)world->balls[0].position.x,y=(float)world->balls[0].position.y,dx=cosf(a),dy=sinf(a);
      float pull=.08f+(float)fmax(0.0,fmin(1.0,state->power))*.16f;
      if(state->show_aim_guide){unsigned segment;for(segment=0;segment<7;++segment){float d=.10f+(float)segment*.14f;
        if(!draw_rotated(r->device,r->cube,r->guide,x+dx*d,y+dy*d,.038f,.045f,.006f,.004f,a))goto done;}}
      if(!draw_rotated(r->device,r->cube,r->cue,x-dx*(.31f+pull),y-dy*(.31f+pull),.072f,.27f,.010f,.010f,a)||
         !draw_rotated(r->device,r->cube,r->cue_butt,x-dx*(.72f+pull),y-dy*(.72f+pull),.074f,.15f,.018f,.018f,a)||
         !draw_rotated(r->device,r->cube,r->cue_tip,x-dx*(.035f+pull),y-dy*(.035f+pull),.071f,.018f,.014f,.014f,a))goto done;}
    /* Contact shadows anchor balls to the cloth. */
    for(i=0;i<KB_MAX_BALLS;++i)if(world->balls[i].active&&!world->balls[i].pocketed){
      float radius=(float)world->profile.ball_radius;
      if(!draw_scaled(r->device,r->sphere,r->shadow,(float)world->balls[i].position.x+.006f,
        (float)world->balls[i].position.y+.008f,.014f,radius*.88f,radius*.64f,.002f))goto done;}
    for(i=0;i<KB_MAX_BALLS;++i) if(world->balls[i].active&&!world->balls[i].pocketed) {
        float radius=(float)world->profile.ball_radius;
        kr3d_material_handle base=i>=9?r->ivory:r->ball[i];
        if(!draw_posed(r->device,r->sphere,base,&world->balls[i],radius,radius,radius)) goto done;
        /* Stripes are a slightly wider colored equatorial ellipsoid piercing
           an ivory sphere, giving a genuine white/color/white profile. */
        if(i>=9&&!draw_posed(r->device,r->sphere,r->ball[i],&world->balls[i],
             radius*1.012f,radius*1.012f,radius*.48f))goto done;
    }
    result.struct_size=sizeof(result);
    if(!kr3d_frame_end(r->device,&result,&error)) goto done;
    ok=result.color==color && result.depth==depth;
    if(ok){ball_badges(color,width,height,world,view,projection);
           called_pocket_marker(color,width,height,world,state,view,projection);hud(color,width,height,state);
           pointer_feedback(color,width,height,state);}
done:
    return ok;
}


bool kb_render_table_state_rgba(const kb_physics_world *world,const kb_render_state *state,uint32_t *color,float *depth,unsigned width,unsigned height){
 kb_renderer*r=kb_renderer_create(width,height);bool ok;if(!r)return false;ok=kb_renderer_draw(r,world,state,color,depth,width,height);kb_renderer_destroy(r);return ok;}
bool kb_render_table_rgba(const kb_physics_world *world,uint32_t *color,float *depth,unsigned width,unsigned height){
 return kb_render_table_state_rgba(world,NULL,color,depth,width,height);}

bool kb_render_table_state_ppm(const kb_physics_world *world,
                               const kb_render_state *state,const char *path,
                               unsigned width,unsigned height) {
    size_t count;
    uint32_t *color;
    float *depth;
    bool ok;
    if(world==NULL||path==NULL||width<64||height<64||
       (size_t)width>SIZE_MAX/(size_t)height) return false;
    count=(size_t)width*(size_t)height;
    if(count>SIZE_MAX/sizeof(*color)||count>SIZE_MAX/sizeof(*depth)) return false;
    color=malloc(count*sizeof(*color)); depth=malloc(count*sizeof(*depth));
    if(color==NULL||depth==NULL){free(color);free(depth);return false;}
    ok=kb_render_table_state_rgba(world,state,color,depth,width,height)&&
       write_ppm(path,color,width,height);
    free(depth); free(color); return ok;
}

bool kb_render_table_ppm(const kb_physics_world *world,const char *path,
                         unsigned width,unsigned height) {
    return kb_render_table_state_ppm(world,NULL,path,width,height);
}
