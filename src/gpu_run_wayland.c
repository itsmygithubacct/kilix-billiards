#include "kb_gpu.h"
#include "kb_gpu_platform.h"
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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PI_F 3.14159265358979323846f
#define SLICES 32u
#define STACKS 20u
#define BALL_TEXTURE_WIDTH 128u
#define BALL_TEXTURE_HEIGHT 64u
#define SPHERE_VERTS ((STACKS+1u)*(SLICES+1u))
#define SPHERE_INDEXES (STACKS*SLICES*6u)


typedef struct gpu_scene {
    kr3d_gl_device*d;kr3d_mesh_handle cube,sphere,quad;
    kr3d_texture_handle ball_texture[KB_MAX_BALLS],help_texture,hud_texture,settings_texture;
    kr3d_material_handle cloth,wood,pocket,guide,cue,shadow,balls[KB_MAX_BALLS],help,hud,settings,cursor_dark,cursor_light,pivot,drag;
    kb_ui_hud_model hud_model;bool hud_ready;kb_settings settings_model;unsigned setting_row;bool settings_ready;
} gpu_scene;

static const kb_camera *active_camera;
static bool camera_look_at(kr3d_vec3 ignored,kr3d_vec3 center,kr3d_vec3 up,kr3d_mat4 *out)
{kr3d_vec3 eye;(void)ignored;if(!active_camera)return false;
 eye=(kr3d_vec3){(float)active_camera->position[0],(float)active_camera->position[1],
                 (float)active_camera->position[2]};
 return kr3d_mat4_look_at(eye,center,up,out);}
#define kr3d_mat4_look_at camera_look_at

static uint32_t rgba(unsigned r,unsigned g,unsigned b){return(uint32_t)r|((uint32_t)g<<8u)|((uint32_t)b<<16u)|UINT32_C(0xff000000);}
static bool material(gpu_scene*s,uint32_t c,kr3d_material_handle*out){kr3d_material_desc d={sizeof d,0,c,0,KR3D_ALPHA_OPAQUE,.5f};kr3d_error e;return kr3d_gl_material_create(s->d,&d,out,&e);}
static bool textured_material(gpu_scene*s,kr3d_texture_handle texture,kr3d_material_handle*out){kr3d_material_desc d={sizeof d,texture,UINT32_MAX,0,KR3D_ALPHA_OPAQUE,.5f};kr3d_error e;return kr3d_gl_material_create(s->d,&d,out,&e);}
static bool cube(gpu_scene*s)
{
 static const kr3d_vertex v[]={{{-1,-1,1},{0,0,1},{0,0},UINT32_MAX},{{1,-1,1},{0,0,1},{1,0},UINT32_MAX},{{1,1,1},{0,0,1},{1,1},UINT32_MAX},{{-1,1,1},{0,0,1},{0,1},UINT32_MAX},{{-1,-1,-1},{0,0,-1},{0,0},UINT32_MAX},{{-1,1,-1},{0,0,-1},{0,1},UINT32_MAX},{{1,1,-1},{0,0,-1},{1,1},UINT32_MAX},{{1,-1,-1},{0,0,-1},{1,0},UINT32_MAX},{{-1,1,-1},{0,1,0},{0,0},UINT32_MAX},{{-1,1,1},{0,1,0},{0,1},UINT32_MAX},{{1,1,1},{0,1,0},{1,1},UINT32_MAX},{{1,1,-1},{0,1,0},{1,0},UINT32_MAX},{{-1,-1,-1},{0,-1,0},{0,0},UINT32_MAX},{{1,-1,-1},{0,-1,0},{1,0},UINT32_MAX},{{1,-1,1},{0,-1,0},{1,1},UINT32_MAX},{{-1,-1,1},{0,-1,0},{0,1},UINT32_MAX},{{1,-1,-1},{1,0,0},{0,0},UINT32_MAX},{{1,1,-1},{1,0,0},{1,0},UINT32_MAX},{{1,1,1},{1,0,0},{1,1},UINT32_MAX},{{1,-1,1},{1,0,0},{0,1},UINT32_MAX},{{-1,-1,-1},{-1,0,0},{0,0},UINT32_MAX},{{-1,-1,1},{-1,0,0},{0,1},UINT32_MAX},{{-1,1,1},{-1,0,0},{1,1},UINT32_MAX},{{-1,1,-1},{-1,0,0},{1,0},UINT32_MAX}};
 static const uint32_t i[]={0,1,2,0,2,3,4,5,6,4,6,7,8,9,10,8,10,11,12,13,14,12,14,15,16,17,18,16,18,19,20,21,22,20,22,23};kr3d_mesh_desc d={sizeof d,v,sizeof v/sizeof v[0],i,sizeof i/sizeof i[0]};kr3d_error e;return kr3d_gl_mesh_create(s->d,&d,&s->cube,&e);
}
static bool quad(gpu_scene*s)
{static const kr3d_vertex v[]={{{-1,-1,0},{0,0,1},{0,1},UINT32_MAX},{{1,-1,0},{0,0,1},{1,1},UINT32_MAX},
 {{1,1,0},{0,0,1},{1,0},UINT32_MAX},{{-1,1,0},{0,0,1},{0,0},UINT32_MAX}};static const uint32_t i[]={0,1,2,0,2,3};
 kr3d_mesh_desc d={sizeof d,v,4,i,6};kr3d_error e;return kr3d_gl_mesh_create(s->d,&d,&s->quad,&e);}
static bool sphere(gpu_scene*s)
{kr3d_vertex v[SPHERE_VERTS];uint32_t idx[SPHERE_INDEXES];unsigned st,sl,at=0;for(st=0;st<=STACKS;++st){float tv=(float)st/(float)STACKS,p=tv*PI_F;for(sl=0;sl<=SLICES;++sl){float u=(float)sl/(float)SLICES,t=u*2*PI_F,x=sinf(p)*cosf(t),y=sinf(p)*sinf(t),z=cosf(p);v[st*(SLICES+1u)+sl]=(kr3d_vertex){{x,y,z},{x,y,z},{u,tv},UINT32_MAX};}}for(st=0;st<STACKS;++st)for(sl=0;sl<SLICES;++sl){uint32_t a=st*(SLICES+1u)+sl,b=a+SLICES+1u;idx[at++]=a;idx[at++]=b;idx[at++]=a+1u;idx[at++]=a+1u;idx[at++]=b;idx[at++]=b+1u;}kr3d_mesh_desc d={sizeof d,v,SPHERE_VERTS,idx,SPHERE_INDEXES};kr3d_error e;return kr3d_gl_mesh_create(s->d,&d,&s->sphere,&e);}
static bool scene_init(gpu_scene*s,unsigned w,unsigned h)
{uint32_t pixels[BALL_TEXTURE_WIDTH*BALL_TEXTURE_HEIGHT],*help_pixels=NULL;(void)w;(void)h;kr3d_device_desc d={sizeof d,4,20,32,8192,8192};
 kr3d_gl_options o={sizeof o,false,false};kr3d_error e;unsigned i;if(!kr3d_gl_device_create(&d,&o,&s->d,&e)||!cube(s)||!sphere(s)||!quad(s)||
 !material(s,rgba(20,94,62),&s->cloth)||!material(s,rgba(103,54,30),&s->wood)||!material(s,rgba(7,7,10),&s->pocket)||
 !material(s,rgba(240,225,137),&s->guide)||!material(s,rgba(188,139,73),&s->cue)||!material(s,rgba(8,25,18),&s->shadow)||
 !material(s,rgba(5,7,9),&s->cursor_dark)||!material(s,rgba(245,248,242),&s->cursor_light)||
 !material(s,rgba(245,192,45),&s->pivot)||!material(s,rgba(35,220,225),&s->drag))return false;
 for(i=0;i<KB_MAX_BALLS;++i){kr3d_texture_desc texture={sizeof texture,BALL_TEXTURE_WIDTH,BALL_TEXTURE_HEIGHT,pixels,KR3D_FILTER_BILINEAR,KR3D_ADDRESS_REPEAT,KR3D_ADDRESS_CLAMP};
  if(!kb_ball_texture_generate((uint8_t)i,pixels,BALL_TEXTURE_WIDTH,BALL_TEXTURE_HEIGHT)||!kr3d_gl_texture_create(s->d,&texture,&s->ball_texture[i],&e)||!textured_material(s,s->ball_texture[i],&s->balls[i]))return false;}
 help_pixels=malloc((size_t)KB_UI_HELP_WIDTH*KB_UI_HELP_HEIGHT*sizeof(*help_pixels));if(!help_pixels)return false;
 {kr3d_texture_desc texture={sizeof texture,KB_UI_HELP_WIDTH,KB_UI_HELP_HEIGHT,help_pixels,KR3D_FILTER_NEAREST,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP};
  bool ok=kb_ui_help_rgba(help_pixels,KB_UI_HELP_WIDTH,KB_UI_HELP_HEIGHT)&&kr3d_gl_texture_create(s->d,&texture,&s->help_texture,&e)&&textured_material(s,s->help_texture,&s->help);free(help_pixels);if(!ok)return false;}
 return true;}
static bool refresh_hud(gpu_scene*s,const kb_ui_hud_model*model)
{uint32_t*p;kr3d_error e;if(!s||!model)return false;if(s->hud_ready&&memcmp(&s->hud_model,model,sizeof(*model))==0)return true;
 p=malloc((size_t)KB_UI_HUD_WIDTH*KB_UI_HUD_HEIGHT*sizeof(*p));if(!p)return false;
 if(!kb_ui_hud_rgba(model,p,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT)){free(p);return false;}
 if(s->hud_ready){kr3d_texture_update_desc update={sizeof update,0,0,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT,p};
  bool ok=kr3d_gl_texture_update(s->d,s->hud_texture,&update,&e);free(p);if(!ok)return false;}
 else{kr3d_texture_desc texture={sizeof texture,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT,p,KR3D_FILTER_NEAREST,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP};
  bool ok=kr3d_gl_texture_create(s->d,&texture,&s->hud_texture,&e)&&textured_material(s,s->hud_texture,&s->hud);free(p);if(!ok)return false;}
 s->hud_model=*model;s->hud_ready=true;return true;}
static bool refresh_settings(gpu_scene*s,const kb_settings*settings,unsigned selected)
{uint32_t*p;kr3d_error e;bool ok;if(s->settings_ready&&s->setting_row==selected&&memcmp(&s->settings_model,settings,sizeof(*settings))==0)return true;p=malloc((size_t)KB_UI_SETTINGS_WIDTH*KB_UI_SETTINGS_HEIGHT*sizeof(*p));if(!p)return false;
 ok=kb_ui_settings_rgba(settings,selected,p,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT);if(ok&&s->settings_ready){kr3d_texture_update_desc update={sizeof update,0,0,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT,p};ok=kr3d_gl_texture_update(s->d,s->settings_texture,&update,&e);}
 else if(ok){kr3d_texture_desc texture={sizeof texture,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT,p,KR3D_FILTER_NEAREST,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP};ok=kr3d_gl_texture_create(s->d,&texture,&s->settings_texture,&e)&&textured_material(s,s->settings_texture,&s->settings);}
 free(p);if(ok){s->settings_model=*settings;s->setting_row=selected;s->settings_ready=true;}return ok;}
static void scene_destroy(gpu_scene*s){kr3d_gl_device_destroy(s->d);memset(s,0,sizeof*s);}
static bool scaled(gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle mat,float x,float y,float z,float sx,float sy,float sz)
{kr3d_draw_desc d={sizeof d,mesh,mat,kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),kr3d_mat4_scale((kr3d_vec3){sx,sy,sz}))};kr3d_error e;return kr3d_gl_draw(s->d,&d,&e);}
static bool rotated(gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle mat,float x,float y,float z,float sx,float sy,float sz,float angle)
{float qz=sinf(angle*.5f),qw=cosf(angle*.5f);kr3d_draw_desc d={sizeof d,mesh,mat,
 kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),kr3d_mat4_mul(
 kr3d_mat4_from_quat((kr3d_quat){0,0,qz,qw}),kr3d_mat4_scale((kr3d_vec3){sx,sy,sz})))};
 kr3d_error e;return kr3d_gl_draw(s->d,&d,&e);}
static bool posed(gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle mat,
                  kr3d_vec3 position,kr3d_quat rotation,float scale)
{kr3d_draw_desc d={sizeof d,mesh,mat,kr3d_mat4_mul(kr3d_mat4_translate(position),kr3d_mat4_mul(kr3d_mat4_from_quat(rotation),kr3d_mat4_scale((kr3d_vec3){scale,scale,scale})))};kr3d_error e;return kr3d_gl_draw(s->d,&d,&e);}
static bool cue_pose(gpu_scene*s,float x,float y,float aim,float elevation,float power)
{kr3d_vec3 forward,side,up,center,tip;kr3d_mat4 model={{0}};kr3d_draw_desc draw;kr3d_error error;
 float ce=cosf(elevation),se=sinf(elevation),back=.10f+power*.16f,half_length=.62f;
 forward=(kr3d_vec3){cosf(aim)*ce,sinf(aim)*ce,-se};side=(kr3d_vec3){-sinf(aim),cosf(aim),0};
 up=kr3d_vec3_cross(forward,side);tip=(kr3d_vec3){x-forward.x*(.075f+back),y-forward.y*(.075f+back),.075f-forward.z*(.075f+back)};
 center=kr3d_vec3_sub(tip,kr3d_vec3_scale(forward,half_length));
 model.m[0]=forward.x*half_length;model.m[1]=forward.y*half_length;model.m[2]=forward.z*half_length;
 model.m[4]=side.x*.010f;model.m[5]=side.y*.010f;model.m[6]=side.z*.010f;
 model.m[8]=up.x*.010f;model.m[9]=up.y*.010f;model.m[10]=up.z*.010f;
 model.m[12]=center.x;model.m[13]=center.y;model.m[14]=center.z;model.m[15]=1;
 draw=(kr3d_draw_desc){sizeof draw,s->cube,s->cue,model};if(!kr3d_gl_draw(s->d,&draw,&error))return false;
 return scaled(s,s->sphere,s->pocket,tip.x,tip.y,tip.z,.016f,.016f,.016f);}
static bool overlay(gpu_scene*s,kr3d_material_handle material,float sx,float sy,float up_offset)
{kr3d_vec3 eye,target,forward,right,up,pos;kr3d_mat4 model={{0}};kr3d_draw_desc d;kr3d_error e;if(!active_camera)return false;
 eye=(kr3d_vec3){(float)active_camera->position[0],(float)active_camera->position[1],(float)active_camera->position[2]};
 target=(kr3d_vec3){(float)active_camera->target[0],(float)active_camera->target[1],(float)active_camera->target[2]};
 if(!kr3d_vec3_normalize(kr3d_vec3_sub(target,eye),&forward)||!kr3d_vec3_normalize(kr3d_vec3_cross(forward,(kr3d_vec3){0,0,1}),&right)||
    !kr3d_vec3_normalize(kr3d_vec3_cross(right,forward),&up))return false;
 pos=kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,.75f)),kr3d_vec3_scale(up,up_offset));
 model.m[0]=right.x*sx;model.m[1]=right.y*sx;model.m[2]=right.z*sx;
 model.m[4]=up.x*sy;model.m[5]=up.y*sy;model.m[6]=up.z*sy;
 model.m[8]=-forward.x;model.m[9]=-forward.y;model.m[10]=-forward.z;
 model.m[12]=pos.x;model.m[13]=pos.y;model.m[14]=pos.z;model.m[15]=1;
 d=(kr3d_draw_desc){sizeof d,s->quad,material,model};return kr3d_gl_draw(s->d,&d,&e);}
static bool screen_rect(gpu_scene*s,kr3d_material_handle material,float nx,float ny,float half_w,float half_h,float aspect,float distance)
{kr3d_vec3 eye,target,forward,right,up,pos;kr3d_mat4 model={{0}};kr3d_draw_desc d;kr3d_error e;float half_y=tanf(.78f*.5f)*distance,half_x=half_y*aspect;if(!active_camera)return false;
 eye=(kr3d_vec3){(float)active_camera->position[0],(float)active_camera->position[1],(float)active_camera->position[2]};target=(kr3d_vec3){(float)active_camera->target[0],(float)active_camera->target[1],(float)active_camera->target[2]};
 if(!kr3d_vec3_normalize(kr3d_vec3_sub(target,eye),&forward)||!kr3d_vec3_normalize(kr3d_vec3_cross(forward,(kr3d_vec3){0,0,1}),&right)||!kr3d_vec3_normalize(kr3d_vec3_cross(right,forward),&up))return false;
 pos=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(nx*2-1)*half_x)),kr3d_vec3_scale(up,(1-ny*2)*half_y));
 model.m[0]=right.x*half_w*2*half_x;model.m[1]=right.y*half_w*2*half_x;model.m[2]=right.z*half_w*2*half_x;
 model.m[4]=up.x*half_h*2*half_y;model.m[5]=up.y*half_h*2*half_y;model.m[6]=up.z*half_h*2*half_y;model.m[8]=-forward.x;model.m[9]=-forward.y;model.m[10]=-forward.z;model.m[12]=pos.x;model.m[13]=pos.y;model.m[14]=pos.z;model.m[15]=1;
 d=(kr3d_draw_desc){sizeof d,s->quad,material,model};return kr3d_gl_draw(s->d,&d,&e);}
static bool screen_line(gpu_scene*s,kr3d_material_handle material,float x0,float y0,float x1,float y1,float aspect,float distance)
{kr3d_vec3 eye,target,forward,right,up,p0,p1,half,perp,pos;kr3d_mat4 model={{0}};kr3d_draw_desc draw;kr3d_error e;float half_y=tanf(.78f*.5f)*distance,half_x=half_y*aspect;if(!active_camera)return false;
 eye=(kr3d_vec3){(float)active_camera->position[0],(float)active_camera->position[1],(float)active_camera->position[2]};target=(kr3d_vec3){(float)active_camera->target[0],(float)active_camera->target[1],(float)active_camera->target[2]};if(!kr3d_vec3_normalize(kr3d_vec3_sub(target,eye),&forward)||!kr3d_vec3_normalize(kr3d_vec3_cross(forward,(kr3d_vec3){0,0,1}),&right)||!kr3d_vec3_normalize(kr3d_vec3_cross(right,forward),&up))return false;
 p0=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(x0*2-1)*half_x)),kr3d_vec3_scale(up,(1-y0*2)*half_y));p1=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(x1*2-1)*half_x)),kr3d_vec3_scale(up,(1-y1*2)*half_y));half=kr3d_vec3_scale(kr3d_vec3_sub(p1,p0),.5f);if(!kr3d_vec3_normalize(kr3d_vec3_cross(forward,half),&perp))return true;pos=kr3d_vec3_scale(kr3d_vec3_add(p0,p1),.5f);
 model.m[0]=half.x;model.m[1]=half.y;model.m[2]=half.z;model.m[4]=perp.x*half_y*.005f;model.m[5]=perp.y*half_y*.005f;model.m[6]=perp.z*half_y*.005f;model.m[8]=-forward.x;model.m[9]=-forward.y;model.m[10]=-forward.z;model.m[12]=pos.x;model.m[13]=pos.y;model.m[14]=pos.z;model.m[15]=1;draw=(kr3d_draw_desc){sizeof draw,s->quad,material,model};return kr3d_gl_draw(s->d,&draw,&e);}
static bool pointer_feedback_gl(gpu_scene*s,const kb_pointer*p,unsigned width,unsigned height)
{float aspect=(float)width/(float)height,nx,ny;if(!p||!p->visible||!width||!height)return true;nx=(float)(p->x/(double)width);ny=(float)(p->y/(double)height);if(nx<0)nx=0;if(nx>1)nx=1;if(ny<0)ny=0;if(ny>1)ny=1;
 if(p->left_down){float x=(float)(p->left_origin_x/(double)width),y=(float)(p->left_origin_y/(double)height);if(!screen_rect(s,s->pivot,x,y,.018f,.0025f,aspect,.58f)||!screen_rect(s,s->pivot,x,y,.0025f,.024f,aspect,.579f))return false;}
 if(p->right_down){float x=(float)(p->right_origin_x/(double)width),y=(float)(p->right_origin_y/(double)height);if(!screen_line(s,s->drag,x,y,nx,ny,aspect,.57f)||!screen_rect(s,s->drag,x,y,.018f,.0025f,aspect,.569f)||!screen_rect(s,s->drag,x,y,.0025f,.024f,aspect,.568f))return false;}
 return screen_rect(s,s->cursor_dark,nx,ny,.012f,.016f,aspect,.55f)&&screen_rect(s,s->cursor_light,nx,ny,.006f,.010f,aspect,.549f);}
static bool scene_draw(gpu_scene*s,const kb_physics_world*w,unsigned width,unsigned height,double aim,bool overhead,bool aiming,uint8_t called,bool show_guide,const kb_ui_hud_model*h,bool help,const kb_settings*settings,unsigned setting_row,bool settings_open,const kb_pointer*pointer)
{kr3d_mat4 view,proj;kr3d_vec3 eye=overhead?(kr3d_vec3){0,-.01f,3.25f}:(kr3d_vec3){1.65f,-2.15f,1.65f};
 if(!kr3d_mat4_look_at(eye,(kr3d_vec3){0,0,0},(kr3d_vec3){0,0,1},&view)||!kr3d_mat4_perspective(.78f,(float)width/(float)height,.05f,20,&proj))return false;
 kr3d_frame_desc f={sizeof f,width,height,NULL,NULL,rgba(11,12,18),view,proj,{-0.35f,-0.55f,-1},.42f,.78f};kr3d_error e;
 if(!kr3d_gl_frame_begin(s->d,&f,&e))return false;
 if(!scaled(s,s->cube,s->wood,0,0,-.07f,.82f,1.46f,.09f)||
    !scaled(s,s->cube,s->cloth,0,0,0,.635f,1.27f,.012f)||
    !scaled(s,s->sphere,s->wood,-.70f,0,.065f,.075f,1.40f,.085f)||
    !scaled(s,s->sphere,s->wood,.70f,0,.065f,.075f,1.40f,.085f)||
    !scaled(s,s->sphere,s->wood,0,-1.34f,.065f,.70f,.065f,.085f)||
    !scaled(s,s->sphere,s->wood,0,1.34f,.065f,.70f,.065f,.085f))return false;
 unsigned i;for(i=0;i<KB_POCKET_COUNT;++i){double pocket_x,pocket_y;
  if(!kb_table_pocket_center((uint8_t)i,w->profile.table_half_width,w->profile.table_half_length,&pocket_x,&pocket_y)||
     !scaled(s,s->sphere,s->wood,(float)pocket_x,(float)pocket_y,.018f,.105f,.105f,.025f)||
     !scaled(s,s->sphere,i==called?s->guide:s->pocket,(float)pocket_x,(float)pocket_y,.025f,.080f,.080f,.028f))return false;}
 for(i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active&&!w->balls[i].pocketed)if(!scaled(s,s->sphere,s->shadow,(float)w->balls[i].position.x+.012f,(float)w->balls[i].position.y+.018f,.017f,.036f,.028f,.003f))return false;
 for(i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active&&!w->balls[i].pocketed){float r=(float)w->profile.ball_radius;kr3d_quat q={(float)w->balls[i].orientation.x,(float)w->balls[i].orientation.y,(float)w->balls[i].orientation.z,(float)w->balls[i].orientation.w};if(!posed(s,s->sphere,s->balls[i],(kr3d_vec3){(float)w->balls[i].position.x,(float)w->balls[i].position.y,(float)w->balls[i].position.z},q,r))return false;}
 if(aiming&&w->balls[0].active&&!w->balls[0].pocketed){float a=(float)(aim*2*PI_F),x=(float)w->balls[0].position.x,y=(float)w->balls[0].position.y,dx=cosf(a),dy=sinf(a);
  float cue_elevation=h?(float)h->elevation_percent*.01f:0,cue_power=h?(float)h->power_percent*.01f:0;
  if((show_guide&&!rotated(s,s->cube,s->guide,x+dx*.50f,y+dy*.50f,.030f,.48f,.003f,.003f,a))||
     !cue_pose(s,x,y,a,cue_elevation,cue_power))return false;}
 if(help){if(!overlay(s,s->help,.45f,.45f,0))return false;}
 else if(settings_open){if(!refresh_settings(s,settings,setting_row)||!overlay(s,s->settings,.45f,.38f,0))return false;}
 else if((!refresh_hud(s,h))||!overlay(s,s->hud,.46f,.115f,.20f))return false;
 if(!pointer_feedback_gl(s,pointer,width,height))return false;
 {kr3d_frame_result result={.struct_size=sizeof result};return kr3d_gl_frame_end(s->d,&result,&e);}}
static uint64_t now_ns(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t)!=0)return 0;return(uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;}
static kb_ui_command gpu_ui_command(kb_gpu_key key)
{if(key==KB_GPU_KEY_ESCAPE)return kb_ui_command_from_key(27);if(key==KB_GPU_KEY_P)return kb_ui_command_from_key('P');
 if(key==KB_GPU_KEY_H)return kb_ui_command_from_key('H');
 if(key==KB_GPU_KEY_Z)return kb_ui_command_from_key('Z');
 if(key==KB_GPU_KEY_Q)return kb_ui_command_from_key('Q');
 return KB_UI_COMMAND_NONE;}

static bool cue_valid(const kb_physics_world*w,kb_vec3 p){double xy[KB_BALL_COUNT][2]={{0}};uint16_t mask=0;unsigned i;
 for(i=1;i<KB_BALL_COUNT;++i)if(w->balls[i].active&&!w->balls[i].pocketed){xy[i][0]=w->balls[i].position.x;xy[i][1]=w->balls[i].position.y;mask|=(uint16_t)(UINT16_C(1)<<i);}
 return kb_ball_in_hand_position_valid(p.x,p.y,w->profile.ball_radius,w->profile.table_half_width,w->profile.table_half_length,xy,mask);}
static void gpu_track_camera(kb_camera*c,const kb_physics_world*w,double dt){double target[3]={0,0,0};unsigned count=0,i;
 for(i=0;i<KB_BALL_COUNT;++i){const kb_ball*b=&w->balls[i];if(b->active&&!b->pocketed&&(fabs(b->linear_velocity.x)+fabs(b->linear_velocity.y)+fabs(b->linear_velocity.z)>.001)){target[0]+=b->position.x;target[1]+=b->position.y;target[2]+=b->position.z;++count;}}
 if(count){target[0]/=count;target[1]/=count;target[2]/=count;kb_camera_track_action(c,target,dt);}}
static void gpu_audio_settings(kilix_game_audio*a,bool ready,const kb_settings*s){if(ready){float effects=(float)s->effects_volume/100.0f;kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_MASTER,s->muted?0.0f:(float)s->master_volume/100.0f);kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_SFX,effects);kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_UI,effects);kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_AMBIENCE,effects*.45f);kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_MUSIC,effects*.35f);}}
static void gpu_queue(kb_audio_frame*f,kb_audio_cue cue,uint16_t gain){(void)kb_audio_frame_add_cue(f,cue,gain,0);}
static void gpu_save_settings(kilixstate_store*store,bool ready,const kb_settings*settings){uint8_t bytes[KB_SETTINGS_ENCODED_SIZE];size_t size=0;if(ready&&kb_settings_encode(settings,bytes,sizeof bytes,&size))(void)kilixstate_save(store,bytes,size);}
static void gpu_save_match(kilixstate_store*store,bool ready,bool blocked,bool practice,const kb_match*m,const kb_physics_world*w){uint8_t bytes[KB_MATCH_SAVE_MAX_SIZE];size_t size=0;if(ready&&!blocked&&!practice&&m->phase!=KB_PHASE_SHOT_IN_MOTION&&m->phase!=KB_PHASE_RESOLVE_SHOT&&kb_match_save_encode(m,w,bytes,sizeof bytes,&size))(void)kilixstate_save(store,bytes,size);}

int kb_gpu_run_profile(bool practice,const kb_physics_profile *profile)
{kb_gpu_window*window=NULL;gpu_scene scene={0};kb_physics_world world;kb_match match;char error[128];
 double aim=.25,power=.25,spin_x=0,spin_y=0,elevation=0;bool shot=false,overhead=false,placing=false,show_guide=true;
 kb_controller controller;
 kb_pointer pointer;
 kb_camera camera;
 uint8_t called=0,save_bytes[KB_MATCH_SAVE_MAX_SIZE];kb_vec3 candidate={0};uint64_t previous,accum=0;int status=1;
 kb_settings settings;kilixstate_store settings_store={0},match_store={0};bool settings_store_ready=false,match_store_ready=false,save_blocked=false;
 kilix_game_audio audio={0};kb_audio_frame audio_frame;bool audio_ready=false;size_t loaded=0;char data_root[4096]={0};
 if(!kb_physics_profile_valid(profile))return 2;
 if(!kb_gpu_window_create(960,600,"Kilix Billiards",&window,error,sizeof error)){fprintf(stderr,"GPU backend unavailable: %s\n",error);return 2;}
 if(!scene_init(&scene,kb_gpu_window_width(window),kb_gpu_window_height(window))||!kb_game_begin_profile(&world,&match,UINT64_C(1337),profile))goto done;
 kb_controller_init(&controller);
 kb_pointer_init(&pointer);
 kb_pointer_set_table_bounds(&pointer,profile->table_half_width,profile->table_half_length);
 kb_camera_init(&camera);camera.target[0]=0;camera.target[1]=0;camera.target[2]=0;
 camera.distance=3.18;camera.yaw=2.225;camera.pitch=.546;kb_camera_update(&camera,0);
 active_camera=&camera;
 kb_settings_default(&settings);settings_store_ready=kb_settings_store_open(&settings_store,NULL)==KILIXSTATE_OK;
 if(settings_store_ready){kilixstate_result load=kilixstate_load(&settings_store,save_bytes,sizeof save_bytes,&loaded);if(load==KILIXSTATE_OK)(void)kb_settings_decode(save_bytes,loaded,&settings);}
 show_guide=settings.show_aim_guide;
 kb_camera_set_reduced_motion(&camera,settings.reduced_motion);
 match_store_ready=kb_match_store_open(&match_store,NULL)==KILIXSTATE_OK;
 if(!practice&&match_store_ready){kilixstate_result load=kilixstate_load(&match_store,save_bytes,sizeof save_bytes,&loaded);
  if(load==KILIXSTATE_OK){if(!kb_match_save_decode(save_bytes,loaded,&match,&world))save_blocked=true;}else if(load!=KILIXSTATE_NOT_FOUND)save_blocked=true;}
 {kilix_game_audio_options options;kilix_game_audio_options_init(&options);options.cue_count=KB_AUDIO_CUE_COUNT;
  if(kb_data_root(data_root,sizeof data_root))options.data.local_root=data_root;
  options.data.environment_variable="KILIX_BILLIARDS_DATA_DIR";
  options.cues=kb_audio_runtime_cues;options.cue_spec_count=kb_audio_runtime_cue_count;options.require_mixer=false;
  audio_ready=kilix_game_audio_init(&audio,&options,error,sizeof error);}
 kb_audio_frame_reset(&audio_frame);gpu_audio_settings(&audio,audio_ready,&settings);kb_audio_runtime_start_beds(&audio,audio_ready);
 previous=now_ns();while(!kb_gpu_window_should_close(window)){kb_gpu_event ev;if(!kb_gpu_window_dispatch(window,1))goto done;
  while(kb_gpu_window_next_event(window,&ev)){kb_ui_command ui_command;
   if(ev.kind==KB_GPU_EVENT_FOCUS){if(!ev.focused){kb_controller_focus_lost(&controller,&match);kb_pointer_focus_lost(&pointer);}continue;}
   if(ev.kind==KB_GPU_EVENT_OVERFLOW){kb_controller_focus_lost(&controller,&match);kb_pointer_focus_lost(&pointer);continue;}
   if(ev.kind==KB_GPU_EVENT_POINTER_LEAVE){pointer.visible=false;kb_pointer_focus_lost(&pointer);continue;}
   if(ev.kind==KB_GPU_EVENT_POINTER_ENTER||ev.kind==KB_GPU_EVENT_POINTER_MOTION||ev.kind==KB_GPU_EVENT_POINTER_BUTTON||ev.kind==KB_GPU_EVENT_POINTER_AXIS){bool interactive=!controller.help&&!controller.settings&&!shot&&!placing&&match.phase!=KB_PHASE_PAUSED;double width=(double)kb_gpu_window_width(window),height=(double)kb_gpu_window_height(window);if(ev.kind!=KB_GPU_EVENT_POINTER_AXIS){pointer.x=ev.surface_x;pointer.y=ev.surface_y;pointer.visible=true;}if(!interactive){kb_pointer_focus_lost(&pointer);continue;}if(ev.kind==KB_GPU_EVENT_POINTER_MOTION||ev.kind==KB_GPU_EVENT_POINTER_ENTER)(void)kb_pointer_move(&pointer,&camera,ev.surface_x,ev.surface_y,width,height,0,&world.balls[0],&aim);else if(ev.kind==KB_GPU_EVENT_POINTER_BUTTON){unsigned button=ev.button==KB_GPU_POINTER_BUTTON_LEFT?1u:ev.button==KB_GPU_POINTER_BUTTON_RIGHT?3u:0u;if(button)(void)kb_pointer_button(&pointer,&camera,button,ev.pressed,width,height,0,&world.balls[0],&aim);}else if(ev.kind==KB_GPU_EVENT_POINTER_AXIS){int wheel=ev.axis_y120?(ev.axis_y120/120):(ev.axis_y>0?1:ev.axis_y<0?-1:0);kb_pointer_wheel(&pointer,&camera,wheel);}continue;}
   if(ev.kind!=KB_GPU_EVENT_KEY)continue;
   if(!ev.pressed){if(ev.key==KB_GPU_KEY_F)kb_controller_set_aim_fine(&controller,false);if(ev.key==KB_GPU_KEY_SPACE&&kb_controller_space(&controller,&match,false)==KB_CONTROLLER_FIRE){kb_shot_command_v1 cmd;bool is_break=match.shot_number==0;if(kb_shot_from_ui(aim,power,spin_x,spin_y,elevation,12000,&cmd)&&kb_game_apply_called_shot(&world,&match,&cmd,called)){shot=true;if(!overhead)kb_camera_set_mode(&camera,KB_CAMERA_MOTION);kb_audio_runtime_add_strike(&audio_frame,&world,is_break);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);}}continue;}
   ui_command=gpu_ui_command(ev.key);
   if(ui_command==KB_UI_COMMAND_QUIT){status=0;goto done;}
   if(ui_command==KB_UI_COMMAND_TOGGLE_SETTINGS){(void)kb_controller_toggle_settings(&controller);gpu_queue(&audio_frame,KB_AUDIO_CUE_UI_CONFIRM,900);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);continue;}
   if(controller.settings){bool changed=false;if(ev.key==KB_GPU_KEY_UP)changed=kb_controller_settings_input(&controller,&settings,-1,0,false);else if(ev.key==KB_GPU_KEY_DOWN)changed=kb_controller_settings_input(&controller,&settings,1,0,false);else if(ev.key==KB_GPU_KEY_LEFT)changed=kb_controller_settings_input(&controller,&settings,0,-1,false);else if(ev.key==KB_GPU_KEY_RIGHT)changed=kb_controller_settings_input(&controller,&settings,0,1,false);else if(ev.key==KB_GPU_KEY_ENTER)changed=kb_controller_settings_input(&controller,&settings,0,0,true);if(changed){show_guide=settings.show_aim_guide;kb_camera_set_reduced_motion(&camera,settings.reduced_motion);gpu_audio_settings(&audio,audio_ready,&settings);gpu_save_settings(&settings_store,settings_store_ready,&settings);gpu_queue(&audio_frame,ev.key==KB_GPU_KEY_ENTER?KB_AUDIO_CUE_UI_CONFIRM:KB_AUDIO_CUE_UI_MOVE,850);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);}continue;}
   if(ui_command==KB_UI_COMMAND_TOGGLE_HELP){(void)kb_controller_toggle_help(&controller);gpu_queue(&audio_frame,KB_AUDIO_CUE_UI_CONFIRM,900);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);continue;}
   if(controller.help)continue;
   if(ui_command==KB_UI_COMMAND_TOGGLE_PAUSE){(void)kb_controller_toggle_pause(&controller,&match);gpu_queue(&audio_frame,KB_AUDIO_CUE_UI_CONFIRM,900);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);continue;}
   if(match.phase==KB_PHASE_PAUSED)continue;
   if(ev.key==KB_GPU_KEY_Q)continue;
   if(ev.key==KB_GPU_KEY_TAB||ev.key==KB_GPU_KEY_O){overhead=!overhead;
    kb_camera_set_mode(&camera,overhead?KB_CAMERA_OVERHEAD:KB_CAMERA_AIM);}
   if(shot)continue;
   if(placing){kb_vec3 next=candidate;
    if(ev.key==KB_GPU_KEY_LEFT)next.x-=.025;else if(ev.key==KB_GPU_KEY_RIGHT)next.x+=.025;
    else if(ev.key==KB_GPU_KEY_UP)next.y+=.025;else if(ev.key==KB_GPU_KEY_DOWN)next.y-=.025;
    else if(ev.key==KB_GPU_KEY_ENTER&&cue_valid(&world,candidate)){placing=false;(void)kb_match_place_cue_ball(&match);gpu_queue(&audio_frame,KB_AUDIO_CUE_UI_CONFIRM,900);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);continue;}
    if(cue_valid(&world,next)){candidate=next;kb_physics_ball_set(&world,0,candidate);}continue;}
   if(ev.key==KB_GPU_KEY_F)kb_controller_set_aim_fine(&controller,true);
   else if(ev.key==KB_GPU_KEY_E)(void)kb_controller_adjust_elevation(&controller,&elevation,true);
   else if(ev.key==KB_GPU_KEY_B)(void)kb_controller_adjust_elevation(&controller,&elevation,false);
   else if(ev.key==KB_GPU_KEY_C)kb_camera_orbit(&camera,-.10,0);
   else if(ev.key==KB_GPU_KEY_V)kb_camera_orbit(&camera,.10,0);
   else if(ev.key==KB_GPU_KEY_W)kb_camera_orbit(&camera,0,.07);
   else if(ev.key==KB_GPU_KEY_S)kb_camera_orbit(&camera,0,-.07);
   else if(ev.key==KB_GPU_KEY_LEFT||ev.key==KB_GPU_KEY_A)aim+=kb_controller_aim_delta(&controller,true);
   else if(ev.key==KB_GPU_KEY_RIGHT||ev.key==KB_GPU_KEY_D)aim+=kb_controller_aim_delta(&controller,false);
   else if(ev.key==KB_GPU_KEY_UP)power=fmin(1,power+.05);
   else if(ev.key==KB_GPU_KEY_DOWN)power=fmax(.05,power-.05);
   else if(ev.key==KB_GPU_KEY_J)spin_x=fmax(-.9,spin_x-.1);else if(ev.key==KB_GPU_KEY_L)spin_x=fmin(.9,spin_x+.1);
   else if(ev.key==KB_GPU_KEY_I)spin_y=fmin(.9,spin_y+.1);else if(ev.key==KB_GPU_KEY_K)spin_y=fmax(-.9,spin_y-.1);
   else if(ev.key==KB_GPU_KEY_LEFT_BRACKET)called=(uint8_t)((called+5u)%6u);
   else if(ev.key==KB_GPU_KEY_RIGHT_BRACKET)called=(uint8_t)((called+1u)%6u);
   else if(ev.key==KB_GPU_KEY_G){show_guide=!show_guide;settings.show_aim_guide=show_guide;gpu_save_settings(&settings_store,settings_store_ready,&settings);}
   else if(ev.key==KB_GPU_KEY_X){settings.reduced_motion=!settings.reduced_motion;kb_camera_set_reduced_motion(&camera,settings.reduced_motion);gpu_save_settings(&settings_store,settings_store_ready,&settings);}
   else if(ev.key==KB_GPU_KEY_SPACE)(void)kb_controller_space(&controller,&match,true);
   else if(ev.key==KB_GPU_KEY_ENTER&&kb_controller_enter(&controller,&match)==KB_CONTROLLER_FIRE){kb_shot_command_v1 cmd;bool is_break=match.shot_number==0;if(kb_shot_from_ui(aim,power,spin_x,spin_y,elevation,12000,&cmd)&&kb_game_apply_called_shot(&world,&match,&cmd,called)){shot=true;if(!overhead)kb_camera_set_mode(&camera,KB_CAMERA_MOTION);kb_audio_runtime_add_strike(&audio_frame,&world,is_break);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);}}
   else if((practice||match.phase==KB_PHASE_GAME_OVER)&&ev.key==KB_GPU_KEY_R){(void)kb_game_begin_profile(&world,&match,match.rack_seed+1u,profile);placing=false;}}
  {uint64_t current=now_ns(),elapsed=current-previous;previous=current;if(elapsed>UINT64_C(250000000))elapsed=UINT64_C(250000000);if(audio_ready)kilix_game_audio_update(&audio,(float)((double)elapsed/1000000000.0));if(match.phase!=KB_PHASE_PAUSED&&!controller.help&&!controller.settings)accum+=elapsed;}
  {unsigned steps=0;while(accum>=UINT64_C(1000000000)/KB_PHYSICS_HZ&&steps++<16u){kb_controller_step(&controller,&match,.004,&power);if(shot&&!kb_physics_step(&world))goto done;if(shot&&!overhead)gpu_track_camera(&camera,&world,1.0/(double)KB_PHYSICS_HZ);
   if(shot){kb_audio_runtime_add_world_events(&audio_frame,&world);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);if(!kb_game_forward_events(&world,&match))goto done;}
   if(shot&&kb_physics_all_sleeping(&world)){uint8_t previous_player=match.current_player;if(!kb_match_finish_shot(&match))goto done;shot=false;power=.25;if(practice){match.current_player=0;match.phase=KB_PHASE_AIM;}
    if(match.last_resolution.foul!=KB_FOUL_NONE)gpu_queue(&audio_frame,match.last_resolution.foul==KB_FOUL_SCRATCH?KB_AUDIO_CUE_SCRATCH:KB_AUDIO_CUE_FOUL,1000);
    if(match.phase==KB_PHASE_GAME_OVER)gpu_queue(&audio_frame,match.last_resolution.winner==0?KB_AUDIO_CUE_WIN:KB_AUDIO_CUE_LOSS,1000);else if(match.current_player!=previous_player)gpu_queue(&audio_frame,KB_AUDIO_CUE_TURN,900);kb_audio_runtime_flush(&audio,audio_ready,&audio_frame);
    if(match.phase==KB_PHASE_BALL_IN_HAND){candidate=(kb_vec3){0,-.64,world.profile.ball_radius};if(!cue_valid(&world,candidate))candidate=(kb_vec3){0,0,world.profile.ball_radius};kb_physics_ball_set(&world,0,candidate);placing=true;}else gpu_save_match(&match_store,match_store_ready,save_blocked,practice,&match,&world);
    if(!overhead){double target[3]={world.balls[0].position.x,world.balls[0].position.y,world.balls[0].position.z};kb_camera_set_mode(&camera,KB_CAMERA_AIM);kb_camera_set_target(&camera,target);}}
   accum-=UINT64_C(1000000000)/KB_PHYSICS_HZ;}}
  {kb_ui_hud_model hud;if(!kb_ui_hud_from_match(&hud,&match,practice,power,spin_x,spin_y,elevation,called,placing,match.phase==KB_PHASE_PAUSED)||
    !scene_draw(&scene,&world,kb_gpu_window_width(window),kb_gpu_window_height(window),aim,overhead,!shot,called,show_guide,&hud,controller.help,&settings,controller.setting_row,controller.settings,&pointer)||!kb_gpu_window_swap(window))goto done;}}
    status=0;
done:active_camera=NULL;gpu_save_settings(&settings_store,settings_store_ready,&settings);gpu_save_match(&match_store,match_store_ready,save_blocked,practice,&match,&world);if(audio_ready)kilix_game_audio_shutdown(&audio);if(settings_store_ready)kilixstate_store_close(&settings_store);if(match_store_ready)kilixstate_store_close(&match_store);scene_destroy(&scene);kb_gpu_window_destroy(window);return status;}

int kb_gpu_run(bool practice)
{kb_physics_profile profile=kb_physics_default_profile();return kb_gpu_run_profile(practice,&profile);}
