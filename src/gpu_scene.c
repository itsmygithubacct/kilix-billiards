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


static const kb_camera *active_camera;
void kb_gpu_scene_set_camera(const kb_camera*camera){active_camera=camera;}
static bool camera_look_at(kr3d_vec3 ignored,kr3d_vec3 center,kr3d_vec3 up,kr3d_mat4 *out)
{kr3d_vec3 eye;(void)ignored;if(!active_camera)return false;
 eye=(kr3d_vec3){(float)active_camera->position[0],(float)active_camera->position[1],
                 (float)active_camera->position[2]};
 return kr3d_mat4_look_at(eye,center,up,out);}
#define kr3d_mat4_look_at camera_look_at

static uint32_t rgba(unsigned r,unsigned g,unsigned b){return(uint32_t)r|((uint32_t)g<<8u)|((uint32_t)b<<16u)|UINT32_C(0xff000000);}
static bool material(kb_gpu_scene*s,uint32_t c,kr3d_material_handle*out){kr3d_material_desc d={sizeof d,0,c,0,KR3D_ALPHA_OPAQUE,.5f};kr3d_error e;return kr3d_gl_material_create(s->d,&d,out,&e);}
static bool textured_material(kb_gpu_scene*s,kr3d_texture_handle texture,kr3d_material_handle*out){kr3d_material_desc d={sizeof d,texture,UINT32_MAX,0,KR3D_ALPHA_OPAQUE,.5f};kr3d_error e;return kr3d_gl_material_create(s->d,&d,out,&e);}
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
bool kb_gpu_scene_init(kb_gpu_scene*s,unsigned w,unsigned h,bool readback)
{uint32_t pixels[BALL_TEXTURE_WIDTH*BALL_TEXTURE_HEIGHT],*help_pixels=NULL;(void)w;(void)h;kr3d_device_desc d={sizeof d,4,20,32,8192,8192};
 kr3d_gl_options o={sizeof o,readback,readback};kr3d_error e;unsigned i;if(!kr3d_gl_device_create(&d,&o,&s->d,&e)||!cube(s)||!sphere(s)||!quad(s)||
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
static bool refresh_hud(kb_gpu_scene*s,const kb_ui_hud_model*model)
{uint32_t*p;kr3d_error e;if(!s||!model)return false;if(s->hud_ready&&memcmp(&s->hud_model,model,sizeof(*model))==0)return true;
 p=malloc((size_t)KB_UI_HUD_WIDTH*KB_UI_HUD_HEIGHT*sizeof(*p));if(!p)return false;
 if(!kb_ui_hud_rgba(model,p,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT)){free(p);return false;}
 if(s->hud_ready){kr3d_texture_update_desc update={sizeof update,0,0,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT,p};
  bool ok=kr3d_gl_texture_update(s->d,s->hud_texture,&update,&e);free(p);if(!ok)return false;}
 else{kr3d_texture_desc texture={sizeof texture,KB_UI_HUD_WIDTH,KB_UI_HUD_HEIGHT,p,KR3D_FILTER_NEAREST,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP};
  bool ok=kr3d_gl_texture_create(s->d,&texture,&s->hud_texture,&e)&&textured_material(s,s->hud_texture,&s->hud);free(p);if(!ok)return false;}
 s->hud_model=*model;s->hud_ready=true;return true;}
static bool refresh_settings(kb_gpu_scene*s,const kb_settings*settings,unsigned selected)
{uint32_t*p;kr3d_error e;bool ok;if(s->settings_ready&&s->setting_row==selected&&memcmp(&s->settings_model,settings,sizeof(*settings))==0)return true;p=malloc((size_t)KB_UI_SETTINGS_WIDTH*KB_UI_SETTINGS_HEIGHT*sizeof(*p));if(!p)return false;
 ok=kb_ui_settings_rgba(settings,selected,p,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT);if(ok&&s->settings_ready){kr3d_texture_update_desc update={sizeof update,0,0,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT,p};ok=kr3d_gl_texture_update(s->d,s->settings_texture,&update,&e);}
 else if(ok){kr3d_texture_desc texture={sizeof texture,KB_UI_SETTINGS_WIDTH,KB_UI_SETTINGS_HEIGHT,p,KR3D_FILTER_NEAREST,KR3D_ADDRESS_CLAMP,KR3D_ADDRESS_CLAMP};ok=kr3d_gl_texture_create(s->d,&texture,&s->settings_texture,&e)&&textured_material(s,s->settings_texture,&s->settings);}
 free(p);if(ok){s->settings_model=*settings;s->setting_row=selected;s->settings_ready=true;}return ok;}
void kb_gpu_scene_destroy(kb_gpu_scene*s){kr3d_gl_device_destroy(s->d);memset(s,0,sizeof*s);}
static bool scaled(kb_gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle mat,float x,float y,float z,float sx,float sy,float sz)
{kr3d_draw_desc d={sizeof d,mesh,mat,kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),kr3d_mat4_scale((kr3d_vec3){sx,sy,sz}))};kr3d_error e;return kr3d_gl_draw(s->d,&d,&e);}
static bool rotated(kb_gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle mat,float x,float y,float z,float sx,float sy,float sz,float angle)
{float qz=sinf(angle*.5f),qw=cosf(angle*.5f);kr3d_draw_desc d={sizeof d,mesh,mat,
 kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),kr3d_mat4_mul(
 kr3d_mat4_from_quat((kr3d_quat){0,0,qz,qw}),kr3d_mat4_scale((kr3d_vec3){sx,sy,sz})))};
 kr3d_error e;return kr3d_gl_draw(s->d,&d,&e);}
static bool posed(kb_gpu_scene*s,kr3d_mesh_handle mesh,kr3d_material_handle mat,
                  kr3d_vec3 position,kr3d_quat rotation,float scale)
{kr3d_draw_desc d={sizeof d,mesh,mat,kr3d_mat4_mul(kr3d_mat4_translate(position),kr3d_mat4_mul(kr3d_mat4_from_quat(rotation),kr3d_mat4_scale((kr3d_vec3){scale,scale,scale})))};kr3d_error e;return kr3d_gl_draw(s->d,&d,&e);}
static bool cue_pose(kb_gpu_scene*s,float x,float y,float aim,float elevation,float power)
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
static bool overlay(kb_gpu_scene*s,kr3d_material_handle material,float sx,float sy,float up_offset)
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
static bool screen_rect(kb_gpu_scene*s,kr3d_material_handle material,float nx,float ny,float half_w,float half_h,float aspect,float distance)
{kr3d_vec3 eye,target,forward,right,up,pos;kr3d_mat4 model={{0}};kr3d_draw_desc d;kr3d_error e;float half_y=tanf(.78f*.5f)*distance,half_x=half_y*aspect;if(!active_camera)return false;
 eye=(kr3d_vec3){(float)active_camera->position[0],(float)active_camera->position[1],(float)active_camera->position[2]};target=(kr3d_vec3){(float)active_camera->target[0],(float)active_camera->target[1],(float)active_camera->target[2]};
 if(!kr3d_vec3_normalize(kr3d_vec3_sub(target,eye),&forward)||!kr3d_vec3_normalize(kr3d_vec3_cross(forward,(kr3d_vec3){0,0,1}),&right)||!kr3d_vec3_normalize(kr3d_vec3_cross(right,forward),&up))return false;
 pos=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(nx*2-1)*half_x)),kr3d_vec3_scale(up,(1-ny*2)*half_y));
 model.m[0]=right.x*half_w*2*half_x;model.m[1]=right.y*half_w*2*half_x;model.m[2]=right.z*half_w*2*half_x;
 model.m[4]=up.x*half_h*2*half_y;model.m[5]=up.y*half_h*2*half_y;model.m[6]=up.z*half_h*2*half_y;model.m[8]=-forward.x;model.m[9]=-forward.y;model.m[10]=-forward.z;model.m[12]=pos.x;model.m[13]=pos.y;model.m[14]=pos.z;model.m[15]=1;
 d=(kr3d_draw_desc){sizeof d,s->quad,material,model};return kr3d_gl_draw(s->d,&d,&e);}
static bool screen_line(kb_gpu_scene*s,kr3d_material_handle material,float x0,float y0,float x1,float y1,float aspect,float distance)
{kr3d_vec3 eye,target,forward,right,up,p0,p1,half,perp,pos;kr3d_mat4 model={{0}};kr3d_draw_desc draw;kr3d_error e;float half_y=tanf(.78f*.5f)*distance,half_x=half_y*aspect;if(!active_camera)return false;
 eye=(kr3d_vec3){(float)active_camera->position[0],(float)active_camera->position[1],(float)active_camera->position[2]};target=(kr3d_vec3){(float)active_camera->target[0],(float)active_camera->target[1],(float)active_camera->target[2]};if(!kr3d_vec3_normalize(kr3d_vec3_sub(target,eye),&forward)||!kr3d_vec3_normalize(kr3d_vec3_cross(forward,(kr3d_vec3){0,0,1}),&right)||!kr3d_vec3_normalize(kr3d_vec3_cross(right,forward),&up))return false;
 p0=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(x0*2-1)*half_x)),kr3d_vec3_scale(up,(1-y0*2)*half_y));p1=kr3d_vec3_add(kr3d_vec3_add(kr3d_vec3_add(eye,kr3d_vec3_scale(forward,distance)),kr3d_vec3_scale(right,(x1*2-1)*half_x)),kr3d_vec3_scale(up,(1-y1*2)*half_y));half=kr3d_vec3_scale(kr3d_vec3_sub(p1,p0),.5f);if(!kr3d_vec3_normalize(kr3d_vec3_cross(forward,half),&perp))return true;pos=kr3d_vec3_scale(kr3d_vec3_add(p0,p1),.5f);
 model.m[0]=half.x;model.m[1]=half.y;model.m[2]=half.z;model.m[4]=perp.x*half_y*.005f;model.m[5]=perp.y*half_y*.005f;model.m[6]=perp.z*half_y*.005f;model.m[8]=-forward.x;model.m[9]=-forward.y;model.m[10]=-forward.z;model.m[12]=pos.x;model.m[13]=pos.y;model.m[14]=pos.z;model.m[15]=1;draw=(kr3d_draw_desc){sizeof draw,s->quad,material,model};return kr3d_gl_draw(s->d,&draw,&e);}
static bool pointer_feedback_gl(kb_gpu_scene*s,const kb_pointer*p,unsigned width,unsigned height)
{float aspect=(float)width/(float)height,nx,ny;if(!p||!p->visible||!width||!height)return true;nx=(float)(p->x/(double)width);ny=(float)(p->y/(double)height);if(nx<0)nx=0;if(nx>1)nx=1;if(ny<0)ny=0;if(ny>1)ny=1;
 if(p->left_down){float x=(float)(p->left_origin_x/(double)width),y=(float)(p->left_origin_y/(double)height);if(!screen_rect(s,s->pivot,x,y,.018f,.0025f,aspect,.58f)||!screen_rect(s,s->pivot,x,y,.0025f,.024f,aspect,.579f))return false;}
 if(p->right_down){float x=(float)(p->right_origin_x/(double)width),y=(float)(p->right_origin_y/(double)height);if(!screen_line(s,s->drag,x,y,nx,ny,aspect,.57f)||!screen_rect(s,s->drag,x,y,.018f,.0025f,aspect,.569f)||!screen_rect(s,s->drag,x,y,.0025f,.024f,aspect,.568f))return false;}
 return screen_rect(s,s->cursor_dark,nx,ny,.012f,.016f,aspect,.55f)&&screen_rect(s,s->cursor_light,nx,ny,.006f,.010f,aspect,.549f);}
bool kb_gpu_scene_draw(kb_gpu_scene*s,const kb_physics_world*w,unsigned width,unsigned height,double aim,bool overhead,bool aiming,uint8_t called,bool show_guide,const kb_ui_hud_model*h,bool help,const kb_settings*settings,unsigned setting_row,bool settings_open,const kb_pointer*pointer)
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
 {s->last_result=(kr3d_frame_result){.struct_size=sizeof s->last_result};return kr3d_gl_frame_end(s->d,&s->last_result,&e);}}
const kr3d_frame_result *kb_gpu_scene_result(const kb_gpu_scene*s){return s?&s->last_result:NULL;}



