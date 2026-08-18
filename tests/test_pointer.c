#include "kb_pointer.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void){kb_camera c;kb_pointer p;kb_ball cue={0};double hit[3],aim=0,old,x,y;
 kb_camera_init(&c);c.target[0]=0;c.target[1]=0;c.target[2]=0;kb_camera_update(&c,0);kb_pointer_init(&p);
 assert(kb_pointer_pick(&c,400,300,800,600,0,hit));assert(fabs(hit[0])<1e-8&&fabs(hit[1])<1e-8);
 p.x=600;p.y=300;assert(kb_pointer_button(&p,&c,1,true,800,600,0,&cue,&aim));assert(aim>=0&&aim<1);old=aim;
 assert(kb_pointer_move(&p,&c,650,360,800,600,0,&cue,&aim));assert(aim!=old);assert(kb_pointer_button(&p,&c,1,false,800,600,0,&cue,&aim)==false);
 p.x=400;p.y=300;assert(kb_pointer_button(&p,&c,3,true,800,600,0,&cue,&aim));old=c.yaw;assert(kb_pointer_move(&p,&c,430,315,800,600,0,&cue,&aim));assert(c.yaw!=old);
 {double final_yaw=c.yaw;c.yaw=p.right_origin_yaw;kb_camera_update(&c,0);assert(kb_pointer_move(&p,&c,415,308,800,600,0,&cue,&aim));assert(kb_pointer_move(&p,&c,430,315,800,600,0,&cue,&aim));assert(fabs(c.yaw-final_yaw)<1e-12);}
 p.right_down=false;p.x=0;p.y=0;old=c.yaw;assert(!kb_pointer_button(&p,&c,3,true,800,600,0,&cue,&aim));assert(!p.right_down&&c.yaw==old);
 old=c.distance;kb_pointer_wheel(&p,&c,-1);assert(c.distance<old);kb_pointer_focus_lost(&p);assert(!p.left_down&&!p.right_down);
 assert(kb_pointer_local_coordinates(125,80,25,30,640,400,&x,&y)&&x==100&&y==50);
 assert(kb_pointer_local_coordinates(5,999,25,30,640,400,&x,&y)&&x==0&&y==399);
 assert(!kb_pointer_pick(&c,0,0,0,600,0,hit));puts("pointer tests passed");return 0;}
