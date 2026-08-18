#include "kb_gpu_scene.h"
#include "kb_ball_texture.h"
#include "kb_game.h"
#include "kb_audio.h"
#include "kb_audio_runtime.h"
#include "kb_camera.h"
#include "kb_controller.h"
#include "kb_paths.h"
#include "kb_persist.h"
#include "kb_pointer.h"
#include "kb_ui.h"
#include "kb_table.h"
#include "kilix_game_audio.h"
#include "kr3d_gl.h"

#include <math.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>

#define PI_F 3.14159265358979323846f
#define SLICES 32u
#define STACKS 20u
#define BALL_TEXTURE_WIDTH 128u
#define BALL_TEXTURE_HEIGHT 64u
#define BALL_TEXTURE_MIPS 8u
#define BALL_TEXTURE_TEXELS 10923u
#define BALL_ATLAS_GUTTER 2u
static uint64_t scene_clock_ns(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t)!=0)return 0;return(uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;}
#define BALL_ATLAS_TILE_WIDTH (BALL_TEXTURE_WIDTH+BALL_ATLAS_GUTTER*2u)
#define BALL_ATLAS_WIDTH (BALL_ATLAS_TILE_WIDTH*KB_MAX_BALLS)
#define BALL_ATLAS_HEIGHT (BALL_TEXTURE_HEIGHT+BALL_ATLAS_GUTTER*2u)
#define BALL_ATLAS_MIPS 12u
#define BALL_ATLAS_TEXELS 191332u
#define SPHERE_VERTS ((STACKS+1u)*(SLICES+1u))
#define SPHERE_INDEXES (STACKS*SLICES*6u)

static bool scene_failure(kb_gpu_scene*s,kb_gpu_failure_stage stage,const kr3d_error*error,const char*fallback)
{if(s){s->failure=(kb_gpu_failure){.stage=stage,.technical_code=error?(int32_t)error->code:EINVAL};(void)snprintf(s->failure.message,sizeof s->failure.message,"%s",error&&error->message[0]?error->message:fallback);if(stage==KB_GPU_FAILURE_DRAW_SUBMIT&&s->d){kr3d_frame_result discarded={.struct_size=sizeof discarded};kr3d_error ignored;(void)kr3d_gl_frame_end(s->d,&discarded,&ignored);}}return false;}
static bool scene_abort(kb_gpu_scene*s,const char*message)
{return s&&s->failure.stage!=KB_GPU_FAILURE_NONE?false:scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,NULL,message);}

void kb_gpu_scene_set_camera(kb_gpu_scene*s,const kb_camera*camera)
{if(!s)return;if(camera){s->camera=*camera;s->camera_ready=true;}else{s->camera=(kb_camera){0};s->camera_ready=false;}}

static uint32_t rgba(unsigned r,unsigned g,unsigned b){return(uint32_t)r|((uint32_t)g<<8u)|((uint32_t)b<<16u)|UINT32_C(0xff000000);}
static bool material(kb_gpu_scene*s,uint32_t c,kr3d_material_handle*out){kr3d_material_desc d={sizeof d,0,c,0,KR3D_ALPHA_OPAQUE,.5f,.55f,.25f};kr3d_error e;return kr3d_gl_material_create(s->d,&d,out,&e);}
static bool textured_material(kb_gpu_scene*s,kr3d_texture_handle texture,kr3d_material_handle*out){kr3d_material_desc d={sizeof d,texture,UINT32_MAX,0,KR3D_ALPHA_OPAQUE,.5f,.18f,.72f};kr3d_error e;return kr3d_gl_material_create(s->d,&d,out,&e);}
static bool cube(kb_gpu_scene*s)
{
 static const kr3d_vertex v[]={{{-1,-1,1},{0,0,1},{0,0},UINT32_MAX},{{1,-1,1},{0,0,1},{1,0},UINT32_MAX},{{1,1,1},{0,0,1},{1,1},UINT32_MAX},{{-1,1,1},{0,0,1},{0,1},UINT32_MAX},{{-1,-1,-1},{0,0,-1},{0,0},UINT32_MAX},{{-1,1,-1},{0,0,-1},{0,1},UINT32_MAX},{{1,1,-1},{0,0,-1},{1,1},UINT32_MAX},{{1,-1,-1},{0,0,-1},{1,0},UINT32_MAX},{{-1,1,-1},{0,1,0},{0,0},UINT32_MAX},{{-1,1,1},{0,1,0},{0,1},UINT32_MAX},{{1,1,1},{0,1,0},{1,1},UINT32_MAX},{{1,1,-1},{0,1,0},{1,0},UINT32_MAX},{{-1,-1,-1},{0,-1,0},{0,0},UINT32_MAX},{{1,-1,-1},{0,-1,0},{1,0},UINT32_MAX},{{1,-1,1},{0,-1,0},{1,1},UINT32_MAX},{{-1,-1,1},{0,-1,0},{0,1},UINT32_MAX},{{1,-1,-1},{1,0,0},{0,0},UINT32_MAX},{{1,1,-1},{1,0,0},{1,0},UINT32_MAX},{{1,1,1},{1,0,0},{1,1},UINT32_MAX},{{1,-1,1},{1,0,0},{0,1},UINT32_MAX},{{-1,-1,-1},{-1,0,0},{0,0},UINT32_MAX},{{-1,-1,1},{-1,0,0},{0,1},UINT32_MAX},{{-1,1,1},{-1,0,0},{1,1},UINT32_MAX},{{-1,1,-1},{-1,0,0},{1,0},UINT32_MAX}};
 static const uint32_t i[]={0,1,2,0,2,3,4,5,6,4,6,7,8,9,10,8,10,11,12,13,14,12,14,15,16,17,18,16,18,19,20,21,22,20,22,23};kr3d_mesh_desc d={sizeof d,v,sizeof v/sizeof v[0],i,sizeof i/sizeof i[0]};kr3d_error e;return kr3d_gl_mesh_create(s->d,&d,&s->cube,&e);
}
static bool quad(kb_gpu_scene*s)
{static const kr3d_vertex v[]={{{-1,-1,0},{0,0,1},{0,1},UINT32_MAX},{{1,-1,0},{0,0,1},{1,1},UINT32_MAX},
 {{1,1,0},{0,0,1},{1,0},UINT32_MAX},{{-1,1,0},{0,0,1},{0,0},UINT32_MAX}};static const uint32_t i[]={0,1,2,0,2,3};
 kr3d_mesh_desc d={sizeof d,v,4,i,6};kr3d_error e;return kr3d_gl_mesh_create(s->d,&d,&s->quad,&e);}
static bool sphere(kb_gpu_scene*s)
{kr3d_vertex v[SPHERE_VERTS];uint32_t idx[SPHERE_INDEXES];unsigned st,sl,at=0;for(st=0;st<=STACKS;++st){float tv=(float)st/(float)STACKS,p=tv*PI_F;for(sl=0;sl<=SLICES;++sl){float u=(float)sl/(float)SLICES,t=u*2*PI_F,x=sinf(p)*cosf(t),y=sinf(p)*sinf(t),z=cosf(p);v[st*(SLICES+1u)+sl]=(kr3d_vertex){{x,y,z},{x,y,z},{u,tv},UINT32_MAX};}}for(st=0;st<STACKS;++st)for(sl=0;sl<SLICES;++sl){uint32_t a=st*(SLICES+1u)+sl,b=a+SLICES+1u;idx[at++]=a;idx[at++]=b;idx[at++]=a+1u;idx[at++]=a+1u;idx[at++]=b;idx[at++]=b+1u;}kr3d_mesh_desc d={sizeof d,v,SPHERE_VERTS,idx,SPHERE_INDEXES};kr3d_error e;return kr3d_gl_mesh_create(s->d,&d,&s->sphere,&e);}
static void ball_mips(uint32_t*p){uint32_t sw=BALL_TEXTURE_WIDTH,sh=BALL_TEXTURE_HEIGHT;size_t source=0,target=(size_t)sw*sh;for(unsigned level=1;level<BALL_TEXTURE_MIPS;++level){uint32_t dw=sw>1?sw/2:1,dh=sh>1?sh/2:1;for(uint32_t y=0;y<dh;++y)for(uint32_t x=0;x<dw;++x){uint32_t sum[4]={0};for(uint32_t yy=0;yy<2&&y*2+yy<sh;++yy)for(uint32_t xx=0;xx<2&&x*2+xx<sw;++xx){uint32_t v=p[source+(size_t)(y*2+yy)*sw+x*2+xx];for(unsigned c=0;c<4;++c)sum[c]+=(v>>(c*8u))&255u;}uint32_t count=(sw>1?2u:1u)*(sh>1?2u:1u),v=0;for(unsigned c=0;c<4;++c)v|=((sum[c]+count/2u)/count)<<(c*8u);p[target+(size_t)y*dw+x]=v;}source=target;target+=(size_t)dw*dh;sw=dw;sh=dh;}}
static void atlas_mips(uint32_t*p){uint32_t sw=BALL_ATLAS_WIDTH,sh=BALL_ATLAS_HEIGHT;size_t source=0,target=(size_t)sw*sh;for(unsigned level=1;level<BALL_ATLAS_MIPS;++level){uint32_t dw=sw>1?sw/2:1,dh=sh>1?sh/2:1;for(uint32_t y=0;y<dh;++y)for(uint32_t x=0;x<dw;++x){uint32_t sum[4]={0};for(uint32_t yy=0;yy<2&&y*2+yy<sh;++yy)for(uint32_t xx=0;xx<2&&x*2+xx<sw;++xx){uint32_t v=p[source+(size_t)(y*2+yy)*sw+x*2+xx];for(unsigned c=0;c<4;++c)sum[c]+=(v>>(c*8u))&255u;}uint32_t count=(sw>1?2u:1u)*(sh>1?2u:1u),v=0;for(unsigned c=0;c<4;++c)v|=((sum[c]+count/2u)/count)<<(c*8u);p[target+(size_t)y*dw+x]=v;}source=target;target+=(size_t)dw*dh;sw=dw;sh=dh;}}
bool kb_gpu_scene_init_fault(kb_gpu_scene*s,unsigned w,unsigned h,bool readback,
                             kr3d_gl_fault fault)
{uint32_t pixels[BALL_TEXTURE_TEXELS],*ball_atlas=NULL,*help_pixels=NULL;kr3d_device_desc d={sizeof d,4,20,32,8192,8192};
 kr3d_gl_options o={sizeof o,readback,readback,fault};kr3d_error e={0};unsigned i;if(!s)return false;*s=(kb_gpu_scene){0};if(!w||!h)return scene_failure(s,KB_GPU_FAILURE_SCENE_INIT,NULL,"invalid scene dimensions");
 s->hud_staging=malloc((size_t)KB_UI_HUD_WIDTH*KB_UI_HUD_HEIGHT*sizeof(*s->hud_staging));
 s->settings_staging=malloc((size_t)KB_UI_SETTINGS_WIDTH*KB_UI_SETTINGS_HEIGHT*sizeof(*s->settings_staging));
 if(!s->hud_staging||!s->settings_staging)goto fail;
 if(!kr3d_gl_device_create(&d,&o,&s->d,&e)||!cube(s)||!sphere(s)||!quad(s)||
 !material(s,rgba(20,94,62),&s->cloth)||!material(s,rgba(103,54,30),&s->wood)||!material(s,rgba(7,7,10),&s->pocket)||
 !material(s,rgba(240,225,137),&s->guide)||!material(s,rgba(188,139,73),&s->cue)||!material(s,rgba(8,25,18),&s->shadow)||
 !material(s,rgba(5,7,9),&s->cursor_dark)||!material(s,rgba(245,248,242),&s->cursor_light)||
 !material(s,rgba(245,192,45),&s->pivot)||!material(s,rgba(35,220,225),&s->drag))goto fail;
 ball_atlas=malloc((size_t)BALL_ATLAS_TEXELS*sizeof(*ball_atlas));if(!ball_atlas)goto fail;
 for(i=0;i<KB_MAX_BALLS;++i){if(!kb_ball_texture_generate((uint8_t)i,pixels,BALL_TEXTURE_WIDTH,BALL_TEXTURE_HEIGHT))goto fail;ball_mips(pixels);
  for(uint32_t y=0;y<BALL_ATLAS_HEIGHT;++y)for(uint32_t x=0;x<BALL_ATLAS_TILE_WIDTH;++x){uint32_t sx=x<BALL_ATLAS_GUTTER?0:x>=BALL_ATLAS_GUTTER+BALL_TEXTURE_WIDTH?BALL_TEXTURE_WIDTH-1:x-BALL_ATLAS_GUTTER;uint32_t sy=y<BALL_ATLAS_GUTTER?0:y>=BALL_ATLAS_GUTTER+BALL_TEXTURE_HEIGHT?BALL_TEXTURE_HEIGHT-1:y-BALL_ATLAS_GUTTER;ball_atlas[(size_t)y*BALL_ATLAS_WIDTH+(size_t)i*BALL_ATLAS_TILE_WIDTH+x]=pixels[(size_t)sy*BALL_TEXTURE_WIDTH+sx];}}
 atlas_mips(ball_atlas);{kr3d_texture_desc texture={sizeof texture,BALL_ATLAS_WIDTH,BALL_ATLAS_HEIGHT,ball_atlas,KR3D_FILTER_BILINEAR,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP,BALL_ATLAS_MIPS,ball_atlas};
  if(!kr3d_gl_texture_create(s->d,&texture,&s->ball_texture[0],&e)||!textured_material(s,s->ball_texture[0],&s->balls[0]))goto fail;}free(ball_atlas);ball_atlas=NULL;
 help_pixels=malloc((size_t)KB_UI_HELP_WIDTH*KB_UI_HELP_HEIGHT*sizeof(*help_pixels));if(!help_pixels)goto fail;
 {kr3d_texture_desc texture={sizeof texture,KB_UI_HELP_WIDTH,KB_UI_HELP_HEIGHT,help_pixels,KR3D_FILTER_NEAREST,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP,0,NULL};
  bool ok=kb_ui_help_rgba(help_pixels,KB_UI_HELP_WIDTH,KB_UI_HELP_HEIGHT)&&kr3d_gl_texture_create(s->d,&texture,&s->help_texture,&e)&&textured_material(s,s->help_texture,&s->help);free(help_pixels);help_pixels=NULL;if(!ok)goto fail;}
 s->failure=(kb_gpu_failure){0};return true;
fail:{kb_gpu_failure failure={.stage=KB_GPU_FAILURE_SCENE_INIT,.technical_code=(int32_t)e.code};(void)snprintf(failure.message,sizeof failure.message,"%s",e.message[0]?e.message:"scene resource creation failed");free(ball_atlas);free(help_pixels);kb_gpu_scene_destroy(s);s->failure=failure;return false;}}
bool kb_gpu_scene_init(kb_gpu_scene*s,unsigned w,unsigned h,bool readback)
{return kb_gpu_scene_init_fault(s,w,h,readback,KR3D_GL_FAULT_NONE);}
static bool refresh_hud(kb_gpu_scene*s,const kb_ui_hud_model*model)
{uint32_t*p;kr3d_error e={0};if(!s||!model||!s->hud_staging)return scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,NULL,"invalid HUD state");if(s->hud_ready&&memcmp(&s->hud_model,model,sizeof(*model))==0)return true;
 p=s->hud_staging;
 if(!kb_ui_hud_rgba(model,p,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT))return scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,NULL,"HUD rasterization failed");
 if(s->hud_ready){kr3d_texture_update_desc update={sizeof update,0,0,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT,p,0};
  if(!kr3d_gl_texture_update(s->d,s->hud_texture,&update,&e))return scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&e,"HUD texture update failed");
  ++s->stats.texture_updates;}
 else{kr3d_texture_desc texture={sizeof texture,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT,p,KR3D_FILTER_NEAREST,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP,0,NULL};
  if(!kr3d_gl_texture_create(s->d,&texture,&s->hud_texture,&e)||!textured_material(s,s->hud_texture,&s->hud))return scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&e,"HUD texture creation failed");
  ++s->stats.texture_creates;}
 s->hud_model=*model;s->hud_ready=true;return true;}
static bool refresh_settings(kb_gpu_scene*s,const kb_settings*settings,unsigned selected)
{uint32_t*p;kr3d_error e={0};bool ok;if(!s||!settings||!s->settings_staging)return scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,NULL,"invalid settings panel state");if(s->settings_ready&&s->setting_row==selected&&memcmp(&s->settings_model,settings,sizeof(*settings))==0)return true;p=s->settings_staging;
 ok=kb_ui_settings_rgba(settings,selected,p,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT);if(ok&&s->settings_ready){kr3d_texture_update_desc update={sizeof update,0,0,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT,p,0};ok=kr3d_gl_texture_update(s->d,s->settings_texture,&update,&e);}
 else if(ok){kr3d_texture_desc texture={sizeof texture,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT,p,KR3D_FILTER_NEAREST,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP,0,NULL};ok=kr3d_gl_texture_create(s->d,&texture,&s->settings_texture,&e)&&textured_material(s,s->settings_texture,&s->settings);}
 if(ok){if(s->settings_ready)++s->stats.texture_updates;else ++s->stats.texture_creates;s->settings_model=*settings;s->setting_row=selected;s->settings_ready=true;return true;}return scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&e,"settings texture update failed");}
void kb_gpu_scene_destroy(kb_gpu_scene*s){if(!s)return;kr3d_gl_device_destroy(s->d);free(s->hud_staging);free(s->settings_staging);memset(s,0,sizeof*s);}
static bool scaled(kb_gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle mat,float x,float y,float z,float sx,float sy,float sz)
{kr3d_draw_desc d={sizeof d,mesh,mat,kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),kr3d_mat4_scale((kr3d_vec3){sx,sy,sz}))};kr3d_error e={0};return kr3d_gl_draw(s->d,&d,&e)||scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&e,"draw submission failed");}
static bool rotated(kb_gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle mat,float x,float y,float z,float sx,float sy,float sz,float angle)
{float qz=sinf(angle*.5f),qw=cosf(angle*.5f);kr3d_draw_desc d={sizeof d,mesh,mat,
 kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),kr3d_mat4_mul(
 kr3d_mat4_from_quat((kr3d_quat){0,0,qz,qw}),kr3d_mat4_scale((kr3d_vec3){sx,sy,sz})))};
 kr3d_error e={0};return kr3d_gl_draw(s->d,&d,&e)||scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&e,"draw submission failed");}
static bool instanced(kb_gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle material,
                      const kr3d_gl_instance_desc*instances,uint32_t count)
{kr3d_draw_desc draw={sizeof draw,mesh,material,kr3d_mat4_identity()};kr3d_error e={0};return !count||kr3d_gl_draw_instanced(s->d,&draw,instances,count,&e)||scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&e,"instanced draw failed");}
static bool cue_pose(kb_gpu_scene*s,float x,float y,float aim,float elevation,float power)
{kr3d_vec3 forward,side,up,center,tip;kr3d_mat4 model={{0}};kr3d_draw_desc draw;kr3d_error error={0};
 if(!isfinite(x)||!isfinite(y)||!isfinite(aim)||!isfinite(elevation)||!isfinite(power))return scene_abort(s,"invalid cue pose");
 float ce=cosf(elevation),se=sinf(elevation),back=.10f+power*.16f,half_length=.62f;
 forward=(kr3d_vec3){cosf(aim)*ce,sinf(aim)*ce,-se};side=(kr3d_vec3){-sinf(aim),cosf(aim),0};
 up=kr3d_vec3_cross(forward,side);tip=(kr3d_vec3){x-forward.x*(.075f+back),y-forward.y*(.075f+back),.075f-forward.z*(.075f+back)};
 center=kr3d_vec3_sub(tip,kr3d_vec3_scale(forward,half_length));
 model.m[0]=forward.x*half_length;model.m[1]=forward.y*half_length;model.m[2]=forward.z*half_length;
 model.m[4]=side.x*.010f;model.m[5]=side.y*.010f;model.m[6]=side.z*.010f;
 model.m[8]=up.x*.010f;model.m[9]=up.y*.010f;model.m[10]=up.z*.010f;
 model.m[12]=center.x;model.m[13]=center.y;model.m[14]=center.z;model.m[15]=1;
 draw=(kr3d_draw_desc){sizeof draw,s->cube,s->cue,model};if(!kr3d_gl_draw(s->d,&draw,&error))return scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&error,"cue draw failed");
 return scaled(s,s->sphere,s->pocket,tip.x,tip.y,tip.z,.016f,.016f,.016f);}
static bool screen_rect(kb_gpu_scene*s,kr3d_material_handle material,float nx,float ny,float half_w,float half_h,float aspect,float distance)
{kr3d_vec3 eye,target,forward,right,up,pos;kr3d_mat4 model={{0}};kr3d_draw_desc d;kr3d_error e={0};float half_y=tanf(.78f*.5f)*distance,half_x=half_y*aspect;if(!s->camera_ready)return scene_abort(s,"panel camera unavailable");
 eye=(kr3d_vec3){(float)s->camera.position[0],(float)s->camera.position[1],(float)s->camera.position[2]};target=(kr3d_vec3){(float)s->camera.target[0],(float)s->camera.target[1],(float)s->camera.target[2]};
 if(!kr3d_vec3_normalize(kr3d_vec3_sub(target,eye),&forward)||!kr3d_vec3_normalize(kr3d_vec3_cross(forward,(kr3d_vec3){0,0,1}),&right)||!kr3d_vec3_normalize(kr3d_vec3_cross(right,forward),&up))return scene_abort(s,"degenerate panel camera basis");
 pos=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(nx*2-1)*half_x)),kr3d_vec3_scale(up,(1-ny*2)*half_y));
 model.m[0]=right.x*half_w*2*half_x;model.m[1]=right.y*half_w*2*half_x;model.m[2]=right.z*half_w*2*half_x;
 model.m[4]=up.x*half_h*2*half_y;model.m[5]=up.y*half_h*2*half_y;model.m[6]=up.z*half_h*2*half_y;model.m[8]=-forward.x;model.m[9]=-forward.y;model.m[10]=-forward.z;model.m[12]=pos.x;model.m[13]=pos.y;model.m[14]=pos.z;model.m[15]=1;
 d=(kr3d_draw_desc){sizeof d,s->quad,material,model};return kr3d_gl_draw(s->d,&d,&e)||scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&e,"panel draw failed");}
static bool accessible_panel(kb_gpu_scene*s,kr3d_material_handle material,float nx,float ny,
                             float base_w,float base_h,float aspect,const kb_settings*settings)
{float factor=settings?(float)settings->render_scale/100.0f:1.0f;
 float half_w=fminf(.49f,base_w*factor),half_h=fminf(.49f,base_h*factor);
 if(settings&&settings->high_contrast&&!screen_rect(s,s->cursor_light,nx,ny,
    fminf(.495f,half_w+.008f),fminf(.495f,half_h+.008f),aspect,.751f))return scene_abort(s,"contrast panel draw failed");
 return screen_rect(s,material,nx,ny,half_w,half_h,aspect,.75f);}
static bool screen_line(kb_gpu_scene*s,kr3d_material_handle material,float x0,float y0,float x1,float y1,float aspect,float distance)
{kr3d_vec3 eye,target,forward,right,up,p0,p1,half,perp,pos;kr3d_mat4 model={{0}};kr3d_draw_desc draw;kr3d_error e={0};float half_y=tanf(.78f*.5f)*distance,half_x=half_y*aspect;if(!s->camera_ready)return scene_abort(s,"line camera unavailable");
 eye=(kr3d_vec3){(float)s->camera.position[0],(float)s->camera.position[1],(float)s->camera.position[2]};target=(kr3d_vec3){(float)s->camera.target[0],(float)s->camera.target[1],(float)s->camera.target[2]};if(!kr3d_vec3_normalize(kr3d_vec3_sub(target,eye),&forward)||!kr3d_vec3_normalize(kr3d_vec3_cross(forward,(kr3d_vec3){0,0,1}),&right)||!kr3d_vec3_normalize(kr3d_vec3_cross(right,forward),&up))return scene_abort(s,"degenerate line camera basis");
 p0=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(x0*2-1)*half_x)),kr3d_vec3_scale(up,(1-y0*2)*half_y));p1=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(x1*2-1)*half_x)),kr3d_vec3_scale(up,(1-y1*2)*half_y));half=kr3d_vec3_scale(kr3d_vec3_sub(p1,p0),.5f);if(!kr3d_vec3_normalize(kr3d_vec3_cross(forward,half),&perp))return true;pos=kr3d_vec3_scale(kr3d_vec3_add(p0,p1),.5f);
 model.m[0]=half.x;model.m[1]=half.y;model.m[2]=half.z;model.m[4]=perp.x*half_y*.005f;model.m[5]=perp.y*half_y*.005f;model.m[6]=perp.z*half_y*.005f;model.m[8]=-forward.x;model.m[9]=-forward.y;model.m[10]=-forward.z;model.m[12]=pos.x;model.m[13]=pos.y;model.m[14]=pos.z;model.m[15]=1;draw=(kr3d_draw_desc){sizeof draw,s->quad,material,model};return kr3d_gl_draw(s->d,&draw,&e)||scene_failure(s,KB_GPU_FAILURE_DRAW_SUBMIT,&e,"line draw failed");}
static bool pointer_feedback_gl(kb_gpu_scene*s,const kb_pointer*p,unsigned width,unsigned height)
{float aspect=(float)width/(float)height,nx,ny;if(!p||!p->visible||!width||!height)return true;nx=(float)(p->x/(double)width);ny=(float)(p->y/(double)height);if(nx<0)nx=0;if(nx>1)nx=1;if(ny<0)ny=0;if(ny>1)ny=1;
 if(p->left_down){float x=(float)(p->left_origin_x/(double)width),y=(float)(p->left_origin_y/(double)height);if(!screen_rect(s,s->pivot,x,y,.018f,.0025f,aspect,.58f)||!screen_rect(s,s->pivot,x,y,.0025f,.024f,aspect,.579f))return false;}
 if(p->right_down){float x=(float)(p->right_origin_x/(double)width),y=(float)(p->right_origin_y/(double)height);if(!screen_line(s,s->drag,x,y,nx,ny,aspect,.57f)||!screen_rect(s,s->drag,x,y,.018f,.0025f,aspect,.569f)||!screen_rect(s,s->drag,x,y,.0025f,.024f,aspect,.568f))return false;}
 return screen_rect(s,s->cursor_dark,nx,ny,.012f,.016f,aspect,.55f)&&screen_rect(s,s->cursor_light,nx,ny,.006f,.010f,aspect,.549f);}
bool kb_gpu_scene_draw(kb_gpu_scene*s,const kb_physics_world*w,unsigned width,unsigned height,double aim,bool overhead,bool aiming,uint8_t called,bool show_guide,const kb_ui_hud_model*h,bool help,const kb_settings*settings,unsigned setting_row,bool settings_open,const kb_pointer*pointer)
{kr3d_mat4 view,proj;kr3d_vec3 eye,target;if(!s)return false;s->failure=(kb_gpu_failure){0};if(!s->camera_ready||!s->d||!w||!width||!height)return scene_failure(s,KB_GPU_FAILURE_FRAME_BEGIN,NULL,"invalid scene frame state");
 eye=(kr3d_vec3){(float)s->camera.position[0],(float)s->camera.position[1],(float)s->camera.position[2]};target=(kr3d_vec3){(float)s->camera.target[0],(float)s->camera.target[1],(float)s->camera.target[2]};(void)overhead;
 if(!kr3d_mat4_look_at(eye,target,(kr3d_vec3){0,0,1},&view)||!kr3d_mat4_perspective(.78f,(float)width/(float)height,.05f,20,&proj))return scene_failure(s,KB_GPU_FAILURE_FRAME_BEGIN,NULL,"invalid camera projection");
 kr3d_frame_desc f={sizeof f,width,height,NULL,NULL,rgba(11,12,18),view,proj,{-0.35f,-0.55f,-1},.42f,.78f};kr3d_error e={0};
 {uint64_t begin_ns=scene_clock_ns();if(!kr3d_gl_frame_begin(s->d,&f,&e))return scene_failure(s,KB_GPU_FAILURE_FRAME_BEGIN,&e,"frame begin failed");if(getenv("KILIX_GPU_FRAME_TRACE")){uint64_t end_ns=scene_clock_ns();fprintf(stderr,"kilix-billiards: scene-stage frame_begin_ns=%" PRIu64 "\n",end_ns-begin_ns);}}
 if(!scaled(s,s->cube,s->wood,0,0,-.07f,.82f,1.46f,.09f)||
    !scaled(s,s->cube,s->cloth,0,0,0,.635f,1.27f,.012f)||
    !scaled(s,s->sphere,s->wood,-.70f,0,.065f,.075f,1.40f,.085f)||
    !scaled(s,s->sphere,s->wood,.70f,0,.065f,.075f,1.40f,.085f)||
    !scaled(s,s->sphere,s->wood,0,-1.34f,.065f,.70f,.065f,.085f)||
    !scaled(s,s->sphere,s->wood,0,1.34f,.065f,.70f,.065f,.085f))return scene_abort(s,"table draw failed");
 unsigned i;for(i=0;i<KB_POCKET_COUNT;++i){double pocket_x,pocket_y;
  if(!kb_table_pocket_center((uint8_t)i,w->profile.table_half_width,w->profile.table_half_length,&pocket_x,&pocket_y)||
     !scaled(s,s->sphere,s->wood,(float)pocket_x,(float)pocket_y,.018f,.105f,.105f,.025f)||
     !scaled(s,s->sphere,i==called?s->guide:s->pocket,(float)pocket_x,(float)pocket_y,.025f,.080f,.080f,.028f))return scene_abort(s,"pocket draw failed");}
 {kr3d_gl_instance_desc shadows[KB_MAX_BALLS],balls[KB_MAX_BALLS];uint32_t active=0;
  for(i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active&&!w->balls[i].pocketed){float r=(float)w->profile.ball_radius;kr3d_quat q={(float)w->balls[i].orientation.x,(float)w->balls[i].orientation.y,(float)w->balls[i].orientation.z,(float)w->balls[i].orientation.w};
   shadows[active]=(kr3d_gl_instance_desc){sizeof shadows[active],kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){(float)w->balls[i].position.x+.012f,(float)w->balls[i].position.y+.018f,.017f}),kr3d_mat4_scale((kr3d_vec3){.036f,.028f,.003f})),{1,1},{0,0}};
   balls[active]=(kr3d_gl_instance_desc){sizeof balls[active],kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){(float)w->balls[i].position.x,(float)w->balls[i].position.y,(float)w->balls[i].position.z}),kr3d_mat4_mul(kr3d_mat4_from_quat(q),kr3d_mat4_scale((kr3d_vec3){r,r,r}))),{(float)BALL_TEXTURE_WIDTH/(float)BALL_ATLAS_WIDTH,(float)BALL_TEXTURE_HEIGHT/(float)BALL_ATLAS_HEIGHT},{((float)i*(float)BALL_ATLAS_TILE_WIDTH+(float)BALL_ATLAS_GUTTER)/(float)BALL_ATLAS_WIDTH,(float)BALL_ATLAS_GUTTER/(float)BALL_ATLAS_HEIGHT}};active++;}
  if(!instanced(s,s->sphere,s->shadow,shadows,active)||!instanced(s,s->sphere,s->balls[0],balls,active))return scene_abort(s,"ball batch draw failed");}
 if(aiming&&w->balls[0].active&&!w->balls[0].pocketed){float a=(float)(aim*2*PI_F),x=(float)w->balls[0].position.x,y=(float)w->balls[0].position.y,dx=cosf(a),dy=sinf(a);
  float cue_elevation=h?(float)h->elevation_percent*.01f:0,cue_power=h?(float)h->power_percent*.01f:0;
  if((show_guide&&!rotated(s,s->cube,s->guide,x+dx*.50f,y+dy*.50f,.030f,.48f,.003f,.003f,a))||
     !cue_pose(s,x,y,a,cue_elevation,cue_power))return scene_abort(s,"aim draw failed");}
 {float aspect=(float)width/(float)height;
  if(help){if(!accessible_panel(s,s->help,.5f,.5f,.45f,.45f,aspect,settings))return scene_abort(s,"help panel draw failed");}
  else if(settings_open){if(!refresh_settings(s,settings,setting_row)||!accessible_panel(s,s->settings,.5f,.5f,.45f,.38f,aspect,settings))return scene_abort(s,"settings panel draw failed");}
  else if((!refresh_hud(s,h))||!accessible_panel(s,s->hud,.5f,.20f,.46f,.115f,aspect,settings))return scene_abort(s,"HUD draw failed");}
 if(!pointer_feedback_gl(s,pointer,width,height))return scene_abort(s,"pointer feedback draw failed");
 {s->last_result=(kr3d_frame_result){.struct_size=sizeof s->last_result};if(!kr3d_gl_frame_end(s->d,&s->last_result,&e))return scene_failure(s,KB_GPU_FAILURE_FRAME_END,&e,"frame end failed");s->failure=(kb_gpu_failure){0};return true;}}
const kr3d_frame_result *kb_gpu_scene_result(const kb_gpu_scene*s){return s?&s->last_result:NULL;}
kb_gpu_scene_stats kb_gpu_scene_get_stats(const kb_gpu_scene*s){return s?s->stats:(kb_gpu_scene_stats){0};}
kb_gpu_failure kb_gpu_scene_get_failure(const kb_gpu_scene*s){return s?s->failure:(kb_gpu_failure){0};}
