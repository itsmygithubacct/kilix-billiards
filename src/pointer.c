#include "kb_pointer.h"

#include <math.h>

#define KB_POINTER_FOV 0.78
#define KB_TAU 6.28318530717958647692

static double length3(const double v[3]){return sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
static bool normalize(double v[3]){double n=length3(v);if(!isfinite(n)||n<1e-9)return false;v[0]/=n;v[1]/=n;v[2]/=n;return true;}
static void cross(const double a[3],const double b[3],double out[3]){out[0]=a[1]*b[2]-a[2]*b[1];out[1]=a[2]*b[0]-a[0]*b[2];out[2]=a[0]*b[1]-a[1]*b[0];}

void kb_pointer_init(kb_pointer*p){if(p)*p=(kb_pointer){.table_half_width=.635,.table_half_length=1.27};}
void kb_pointer_set_table_bounds(kb_pointer*p,double half_width,double half_length)
{if(p&&isfinite(half_width)&&isfinite(half_length)&&half_width>0&&half_length>0){p->table_half_width=half_width;p->table_half_length=half_length;}}
bool kb_pointer_local_coordinates(int rx,int ry,int ox,int oy,unsigned w,unsigned h,double*x,double*y)
{int px,py;if(!x||!y||!w||!h)return false;px=rx-ox;py=ry-oy;if(px<0)px=0;else if(px>=(int)w)px=(int)w-1;if(py<0)py=0;else if(py>=(int)h)py=(int)h-1;*x=px;*y=py;return true;}
void kb_pointer_focus_lost(kb_pointer*p){if(p){p->left_down=false;p->right_down=false;}}

bool kb_pointer_pick(const kb_camera*c,double px,double py,double w,double h,double z,double out[3])
{double f[3],r[3],u[3],world_up[3]={0,0,1},d[3],nx,ny,scale,t;if(!c||!out||!isfinite(px)||!isfinite(py)||!isfinite(w)||!isfinite(h)||w<=0||h<=0)return false;
 f[0]=c->target[0]-c->position[0];f[1]=c->target[1]-c->position[1];f[2]=c->target[2]-c->position[2];if(!normalize(f))return false;cross(f,world_up,r);if(!normalize(r)){r[0]=1;r[1]=0;r[2]=0;}cross(r,f,u);if(!normalize(u))return false;
 nx=2.0*px/w-1.0;ny=1.0-2.0*py/h;scale=tan(KB_POINTER_FOV*.5);d[0]=f[0]+r[0]*nx*scale*w/h+u[0]*ny*scale;d[1]=f[1]+r[1]*nx*scale*w/h+u[1]*ny*scale;d[2]=f[2]+r[2]*nx*scale*w/h+u[2]*ny*scale;if(!normalize(d)||fabs(d[2])<1e-9)return false;t=(z-c->position[2])/d[2];if(t<=0)return false;out[0]=c->position[0]+d[0]*t;out[1]=c->position[1]+d[1]*t;out[2]=z;return isfinite(out[0])&&isfinite(out[1]);}

static bool set_aim(kb_pointer*p,const kb_ball*cue,double*aim){double dx,dy;if(!p->has_pick||!cue||!aim)return false;dx=p->picked[0]-cue->position.x;dy=p->picked[1]-cue->position.y;if(dx*dx+dy*dy<1e-8)return false;*aim=atan2(dy,dx)/KB_TAU;if(*aim<0)*aim+=1.0;return true;}

static bool bounded_pick(kb_pointer*p,const kb_camera*c,double x,double y,double w,double h,double z)
{if(!kb_pointer_pick(c,x,y,w,h,z,p->picked)||fabs(p->picked[0])>p->table_half_width||fabs(p->picked[1])>p->table_half_length){p->has_pick=false;return false;}p->has_pick=true;return true;}

bool kb_pointer_move(kb_pointer*p,kb_camera*c,double x,double y,double w,double h,double z,const kb_ball*cue,double*aim)
{if(!p||!c)return false;p->x=x;p->y=y;p->visible=true;(void)bounded_pick(p,c,x,y,w,h,z);if(p->right_down){double yaw=p->right_origin_yaw+(x-p->right_origin_x)*.006;double pitch=p->right_origin_pitch+(p->right_origin_y-y)*.006;c->yaw=remainder(yaw,KB_TAU);if(pitch<.12)pitch=.12;if(pitch>1.25)pitch=1.25;c->pitch=pitch;kb_camera_update(c,0);return true;}return p->left_down&&set_aim(p,cue,aim);}

bool kb_pointer_button(kb_pointer*p,kb_camera*c,unsigned button,bool pressed,double w,double h,double z,const kb_ball*cue,double*aim)
{if(!p||!c)return false;p->visible=true;(void)bounded_pick(p,c,p->x,p->y,w,h,z);if(button==1){p->left_down=pressed;if(pressed){p->left_origin_x=p->x;p->left_origin_y=p->y;}return pressed&&set_aim(p,cue,aim);}if(button==3){if(pressed&&!p->has_pick){p->right_down=false;return false;}p->right_down=pressed;if(pressed){p->right_origin_x=p->x;p->right_origin_y=p->y;p->right_origin_yaw=c->yaw;p->right_origin_pitch=c->pitch;kb_camera_set_target(c,p->picked);}return pressed;}return false;}

void kb_pointer_wheel(kb_pointer*p,kb_camera*c,int wheel_y)
{if(!p||!c||!wheel_y)return;c->distance*=pow(1.1,(double)wheel_y);if(c->distance<.55)c->distance=.55;if(c->distance>6.0)c->distance=6.0;kb_camera_update(c,0);}
