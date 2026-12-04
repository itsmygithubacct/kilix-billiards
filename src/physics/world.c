#include "kb_physics.h"
#include "kb_table.h"

#include <float.h>
#include "kb_detmath.h"
#include <math.h>
#include <string.h>

enum { KB_EVENT_LIMIT = 128, KB_SOLVER_PASSES = 8,
       KB_POSITION_PASSES = 64 };

typedef enum contact_kind { CONTACT_BALL = 1, CONTACT_CUSHION = 2, CONTACT_POCKET = 3 } contact_kind;
typedef struct contact {
    contact_kind kind;
    uint8_t a, b;
    double t;
    kb_vec3 n;
} contact;

static kb_vec3 add(kb_vec3 a, kb_vec3 b) { return (kb_vec3){a.x+b.x,a.y+b.y,a.z+b.z}; }
static kb_vec3 sub(kb_vec3 a, kb_vec3 b) { return (kb_vec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static kb_vec3 mul(kb_vec3 a, double s) { return (kb_vec3){a.x*s,a.y*s,a.z*s}; }
static double dot(kb_vec3 a, kb_vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static kb_vec3 cross(kb_vec3 a, kb_vec3 b) { return (kb_vec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
static double len(kb_vec3 a) { return sqrt(dot(a,a)); }
static kb_vec3 unit(kb_vec3 a) { double l=len(a); return l>DBL_MIN?mul(a,1.0/l):(kb_vec3){1,0,0}; }
static bool finite3(kb_vec3 a) { return isfinite(a.x)&&isfinite(a.y)&&isfinite(a.z); }

/* Version 1: the 0.2 profile.  Its rack contacts resolve strictly one pair at
 * a time, so break energy runs down the edges of the triangle to the corner
 * balls and the rest of the rack barely moves. */
kb_physics_profile kb_physics_profile_v1(void) {
    return (kb_physics_profile){.ball_radius=.028575,.ball_mass=.17,
        .table_half_width=.635,.table_half_length=1.27,.pocket_radius=.065,
        .gravity=9.80665,.ball_restitution=.93,.cushion_restitution=.78,
        .contact_friction=.06,.sliding_friction=.20,.rolling_friction=.012,
        .spinning_friction=.035,.slide_speed=.04,.sleep_linear_speed=.006,
        .sleep_angular_speed=.12,.sleep_ticks=30,.toi_epsilon=1e-9,
        .simultaneous_epsilon=1e-8,.collision_slop=1e-6,.correction_cap=.002};
}

/* Version 2: contacts that begin within 0.3 ms of each other (about the time
 * two balls stay compressed) are solved together, which spreads the break
 * through the whole rack.  Livelier balls and cushions and a slightly faster
 * cloth complete the tuning; see tests/test_break.c. */
kb_physics_profile kb_physics_profile_v2(void) {
    kb_physics_profile p = kb_physics_profile_v1();
    p.ball_restitution = .95;
    p.cushion_restitution = .80;
    p.rolling_friction = .010;
    p.simultaneous_epsilon = 3e-4;
    return p;
}

/* Version 3: pockets 5 mm wider in radius (still inside regulation mouth
 * widths) and a slightly faster cloth.  Over 200 test breaks, 25% pot nothing
 * instead of 35.5% and 1.2 balls drop on average instead of 0.94, with the
 * same 5% scratch rate; see tests/test_break.c. */
kb_physics_profile kb_physics_profile_v3(void) {
    kb_physics_profile p = kb_physics_profile_v2();
    p.pocket_radius = .070;
    p.rolling_friction = .008;
    return p;
}

kb_physics_profile kb_physics_default_profile(void) { return kb_physics_profile_v3(); }

bool kb_physics_profile_valid(const kb_physics_profile *p) {
    if (!p) return false;
    const double v[] = {p->ball_radius,p->ball_mass,p->table_half_width,
        p->table_half_length,p->pocket_radius,p->gravity,p->ball_restitution,
        p->cushion_restitution,p->contact_friction,p->sliding_friction,
        p->rolling_friction,p->spinning_friction,p->slide_speed,
        p->sleep_linear_speed,p->sleep_angular_speed,p->toi_epsilon,
        p->simultaneous_epsilon,p->collision_slop,p->correction_cap};
    for (size_t i=0;i<sizeof v/sizeof v[0];++i) if (!isfinite(v[i])||v[i]<0) return false;
    return p->ball_radius>0 && p->ball_mass>0 && p->table_half_width>2*p->ball_radius &&
        p->table_half_length>2*p->ball_radius && p->pocket_radius>p->ball_radius &&
        p->ball_restitution<=1 && p->cushion_restitution<=1 &&
        p->contact_friction<=1 && p->sleep_ticks>0 && p->toi_epsilon>0 &&
        p->correction_cap>0;
}

void kb_physics_world_init(kb_physics_world *w, const kb_physics_profile *p) {
    if (!w) return;
    memset(w,0,sizeof *w);
    w->profile = p && kb_physics_profile_valid(p) ? *p : kb_physics_default_profile();
    for (uint8_t i=0;i<KB_MAX_BALLS;++i) { w->balls[i].id=i; w->balls[i].orientation.w=1; }
}

void kb_physics_ball_set(kb_physics_world *w, uint8_t id, kb_vec3 p) {
    if (!w || id>=KB_MAX_BALLS) return;
    kb_ball *b=&w->balls[id]; memset(b,0,sizeof *b); b->id=id;b->active=true;
    b->position=p;b->position.z=w->profile.ball_radius;b->orientation.w=1;
}

static void emit(kb_physics_world *w, kb_physics_event_kind k,uint8_t a,uint8_t b,double t,double j) {
    if (w->event_count<KB_MAX_EVENTS) w->events[w->event_count++]=(kb_physics_event){k,a,b,t,j};
    else w->exhausted=true;
}

/* Stable quadratic: relative planar swept circles. */
static bool ball_toi(const kb_ball *a,const kb_ball *b,double r,double max,double eps,double *out) {
    kb_vec3 p=sub(b->position,a->position),v=sub(b->linear_velocity,a->linear_velocity);p.z=v.z=0;
    double c=dot(p,p)-r*r, av=dot(p,v), aa=dot(v,v);
    if (c<=eps) { if (av<0) {*out=0;return true;} return false; }
    if (aa<=eps || av>=0) return false;
    double d=av*av-aa*c; if (d < -eps) return false; if (d<0)d=0;
    double t=c/(-av+sqrt(d));
    if (t < -eps || t > max+eps) return false;
    *out=t<0?0:t;
    return true;
}

static bool point_toi(const kb_ball *b,kb_vec3 center,double r,double max,double eps,double*out) {
    kb_ball fixed={0};fixed.position=center;
    return ball_toi(&fixed,b,r,max,eps,out);
}

static bool in_pocket(const kb_physics_world *w,const kb_ball *b,uint8_t *id) {
    const double capture=kb_table_pocket_capture_radius(w->profile.ball_radius,
                                                         w->profile.pocket_radius);
    for(uint8_t i=0;i<KB_POCKET_COUNT;++i){double x,y;
        if(!kb_table_pocket_center(i,w->profile.table_half_width,w->profile.table_half_length,&x,&y))return false;
        double dx=b->position.x-x,dy=b->position.y-y;
        if(dx*dx+dy*dy<=capture*capture){*id=i;return true;}
        if(i==KB_POCKET_SIDE_LEFT && b->position.x < x && fabs(dy)<w->profile.pocket_radius){*id=i;return true;}
        if(i==KB_POCKET_SIDE_RIGHT && b->position.x > x && fabs(dy)<w->profile.pocket_radius){*id=i;return true;}
        if(i!=KB_POCKET_SIDE_LEFT && i!=KB_POCKET_SIDE_RIGHT &&
           (fabs(b->position.x)>w->profile.table_half_width ||
            fabs(b->position.y)>w->profile.table_half_length) &&
           dx*dx+dy*dy<=w->profile.pocket_radius*w->profile.pocket_radius){*id=i;return true;}
    }
    return false;
}

static void advance(kb_physics_world *w,double dt) {
    for(unsigned i=0;i<KB_MAX_BALLS;++i) if(w->balls[i].active)
        w->balls[i].position=add(w->balls[i].position,mul(w->balls[i].linear_velocity,dt));
}

/* Contacts are ordered by time with ties broken by kind and ids.  The tie
 * tolerance stays at most 1e-8 s even when the simultaneity window is wider,
 * so the order is a strict weak ordering and independent of insertion order. */
#define KB_ORDER_TIE 1e-8
static bool earlier(const contact *a,const contact *b,double eps) {
    eps=fmin(eps,KB_ORDER_TIE);
    if(a->t < b->t-eps)return true;
    if(a->t>b->t+eps)return false;
    if(a->kind!=b->kind)return a->kind<b->kind;
    if(a->a!=b->a)return a->a<b->a;
    return a->b<b->b;
}

static bool segment_toi(const kb_ball *ball,const kb_table_segment *segment,
                        double max,double eps,double *out,kb_vec3 *normal) {
    double d=(ball->position.x-segment->x0)*segment->nx+
             (ball->position.y-segment->y0)*segment->ny;
    double vn=ball->linear_velocity.x*segment->nx+
              ball->linear_velocity.y*segment->ny;
    double t,x,y,minx,maxx,miny,maxy;
    if(d < -eps)t=0.0;
    else {if(vn>=-eps)return false;t=-d/vn;}
    if(t < -eps || t > max+eps)return false;
    if(t<0)t=0;
    x=ball->position.x+ball->linear_velocity.x*t;
    y=ball->position.y+ball->linear_velocity.y*t;
    minx=fmin(segment->x0,segment->x1);maxx=fmax(segment->x0,segment->x1);
    miny=fmin(segment->y0,segment->y1);maxy=fmax(segment->y0,segment->y1);
    if(segment->x0!=segment->x1){if(x<=minx+eps||x>=maxx-eps)return false;}
    else if(y<=miny+eps||y>=maxy-eps)return false;
    *out=t;*normal=(kb_vec3){segment->nx,segment->ny,0};return true;
}

static bool jaw_toi(const kb_physics_world *w,const kb_ball *ball,uint8_t jaw_id,
                    double max,double *out,kb_vec3 *normal) {
    kb_table_jaw jaw;double t;kb_vec3 center,at;
    if(!kb_table_cushion_jaw(jaw_id,w->profile.table_half_width,
       w->profile.table_half_length,w->profile.pocket_radius,&jaw))return false;
    center=(kb_vec3){jaw.x,jaw.y,ball->position.z};
    if(!point_toi(ball,center,w->profile.ball_radius,max,w->profile.toi_epsilon,&t))return false;
    at=add(ball->position,mul(ball->linear_velocity,t));
    *normal=unit(sub(at,center));normal->z=0;*out=t;return true;
}

static bool deep_capture_toi(const kb_physics_world *w,const kb_ball *ball,
                             uint8_t pocket,double max,double *out) {
    double cx,cy,best=max+w->profile.toi_epsilon,t,other;
    bool hit=false;
    if(!kb_table_pocket_center(pocket,w->profile.table_half_width,
       w->profile.table_half_length,&cx,&cy))return false;
#define CAPTURE_AXIS(POS,VEL,BOUND,OTHER_POS,OTHER_VEL,OTHER_CENTER) do { \
    if((VEL)!=0.0){t=((BOUND)-(POS))/(VEL); \
      if(t>=-w->profile.toi_epsilon&&t<=best){other=(OTHER_POS)+(OTHER_VEL)*t; \
       if(fabs(other-(OTHER_CENTER))<=w->profile.pocket_radius){best=t<0?0:t;hit=true;}}} \
} while(0)
    if(pocket==KB_POCKET_SIDE_LEFT&&ball->linear_velocity.x<0)
        CAPTURE_AXIS(ball->position.x,ball->linear_velocity.x,cx,
                     ball->position.y,ball->linear_velocity.y,cy);
    else if(pocket==KB_POCKET_SIDE_RIGHT&&ball->linear_velocity.x>0)
        CAPTURE_AXIS(ball->position.x,ball->linear_velocity.x,cx,
                     ball->position.y,ball->linear_velocity.y,cy);
    else if(pocket!=KB_POCKET_SIDE_LEFT&&pocket!=KB_POCKET_SIDE_RIGHT){
        if(cx<0&&ball->linear_velocity.x<0)CAPTURE_AXIS(ball->position.x,ball->linear_velocity.x,cx,ball->position.y,ball->linear_velocity.y,cy);
        if(cx>0&&ball->linear_velocity.x>0)CAPTURE_AXIS(ball->position.x,ball->linear_velocity.x,cx,ball->position.y,ball->linear_velocity.y,cy);
        if(cy<0&&ball->linear_velocity.y<0)CAPTURE_AXIS(ball->position.y,ball->linear_velocity.y,cy,ball->position.x,ball->linear_velocity.x,cx);
        if(cy>0&&ball->linear_velocity.y>0)CAPTURE_AXIS(ball->position.y,ball->linear_velocity.y,cy,ball->position.x,ball->linear_velocity.x,cx);
    }
#undef CAPTURE_AXIS
    if(hit)*out=best;
    return hit;
}

static void candidate_add(contact *cs,size_t cap,size_t *n,bool *overflow,contact c)
{if(*n<cap)cs[(*n)++]=c;else *overflow=true;}

static size_t candidates(kb_physics_world *w,double max,contact *cs,size_t cap,
                         bool *overflow,bool reverse) {
    size_t n=0;double r=2*w->profile.ball_radius,eps=w->profile.toi_epsilon;
    *overflow=false;
    for(uint8_t i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active)
      for(uint8_t j=(uint8_t)(i+1);j<KB_MAX_BALLS;++j)if(w->balls[j].active){double t;
        if(ball_toi(&w->balls[i],&w->balls[j],r,max,eps,&t))candidate_add(cs,cap,&n,overflow,(contact){CONTACT_BALL,i,j,t,{0,0,0}});}
    for(uint8_t i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active){kb_ball*b=&w->balls[i];double t;
      for(uint8_t segment_id=0;segment_id<KB_CUSHION_SEGMENT_COUNT;++segment_id){kb_table_segment segment;kb_vec3 normal;
        if(kb_table_cushion_segment(segment_id,w->profile.table_half_width,w->profile.table_half_length,
           w->profile.ball_radius,w->profile.pocket_radius,&segment)&&
           segment_toi(b,&segment,max,eps,&t,&normal))
          candidate_add(cs,cap,&n,overflow,(contact){CONTACT_CUSHION,i,segment_id,t,normal});
      }
      for(uint8_t jaw_id=0;jaw_id<KB_CUSHION_JAW_COUNT;++jaw_id){kb_vec3 normal;
        if(jaw_toi(w,b,jaw_id,max,&t,&normal))
          candidate_add(cs,cap,&n,overflow,(contact){CONTACT_CUSHION,i,(uint8_t)(KB_CUSHION_SEGMENT_COUNT+jaw_id),t,normal});
      }
      for(uint8_t p=0;p<KB_POCKET_COUNT;++p){double x,y;
        if(kb_table_pocket_center(p,w->profile.table_half_width,w->profile.table_half_length,&x,&y)&&
           (point_toi(b,(kb_vec3){x,y,0},kb_table_pocket_capture_radius(w->profile.ball_radius,w->profile.pocket_radius),max,eps,&t)||
            deep_capture_toi(w,b,p,max,&t)))
          candidate_add(cs,cap,&n,overflow,(contact){CONTACT_POCKET,i,p,t,{0,0,0}});
      }
    }
    if(reverse)for(size_t i=0;i<n/2;++i){contact q=cs[i];cs[i]=cs[n-1-i];cs[n-1-i]=q;}
    for(size_t i=1;i<n;++i){contact q=cs[i];size_t j=i;while(j&&earlier(&q,&cs[j-1],w->profile.simultaneous_epsilon)){cs[j]=cs[j-1];--j;}cs[j]=q;}
    return n;
}

static bool correct_penetrations(kb_physics_world*w)
{
    const double diameter=2*w->profile.ball_radius,slop=w->profile.collision_slop;
    for(unsigned pass=0;pass<KB_POSITION_PASSES;++pass){bool corrected=false;
      for(uint8_t i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active)
       for(uint8_t j=(uint8_t)(i+1);j<KB_MAX_BALLS;++j)if(w->balls[j].active){
        kb_vec3 delta=sub(w->balls[j].position,w->balls[i].position);delta.z=0;
        double distance=len(delta),penetration=diameter-distance;
        if(penetration>slop){kb_vec3 n=distance>w->profile.toi_epsilon?mul(delta,1/distance):(kb_vec3){1,0,0};
          double amount=.5*fmin(penetration-slop,w->profile.correction_cap);
          w->balls[i].position=sub(w->balls[i].position,mul(n,amount));
          w->balls[j].position=add(w->balls[j].position,mul(n,amount));corrected=true;}}
      if(!corrected)return true;
    }
    return kb_physics_world_nonoverlapping(w,slop*1.01+w->profile.toi_epsilon);
}

static double resolve_ball(kb_physics_world*w,uint8_t ia,uint8_t ib) {
    kb_ball*a=&w->balls[ia],*b=&w->balls[ib];kb_vec3 n=unit(sub(b->position,a->position));n.z=0;
    const double radius=w->profile.ball_radius,mass=w->profile.ball_mass;
    const double inertia=.4*mass*radius*radius,inv_mass=1/mass;
    kb_vec3 ra=mul(n,radius),rb=mul(n,-radius);
    kb_vec3 va=add(a->linear_velocity,cross(a->angular_velocity,ra));
    kb_vec3 vb=add(b->linear_velocity,cross(b->angular_velocity,rb));
    kb_vec3 rv=sub(vb,va);double vn=dot(rv,n);if(vn>=0)return 0;
    double j=-(1+w->profile.ball_restitution)*vn/(2*inv_mass);
    kb_vec3 imp=mul(n,j);a->linear_velocity=sub(a->linear_velocity,mul(imp,inv_mass));b->linear_velocity=add(b->linear_velocity,mul(imp,inv_mass));
    kb_vec3 tangent=sub(rv,mul(n,vn));tangent.z=0;double tl=len(tangent);
    if(tl>1e-12){kb_vec3 direction=mul(tangent,1/tl);
      double effective=2*inv_mass+dot(cross(ra,direction),cross(ra,direction))/inertia+
                       dot(cross(rb,direction),cross(rb,direction))/inertia;
      double jt=fmin(w->profile.contact_friction*j,tl/effective);
      kb_vec3 ti=mul(direction,-jt);
      a->linear_velocity=sub(a->linear_velocity,mul(ti,inv_mass));b->linear_velocity=add(b->linear_velocity,mul(ti,inv_mass));
      a->angular_velocity=add(a->angular_velocity,mul(cross(ra,mul(ti,-1)),1/inertia));
      b->angular_velocity=add(b->angular_velocity,mul(cross(rb,ti),1/inertia));}
    a->sleep_ticks=b->sleep_ticks=0;return j;
}

static double resolve_wall(kb_physics_world*w,contact*c){kb_ball*b=&w->balls[c->a];
    if(c->b<KB_CUSHION_SEGMENT_COUNT){kb_table_segment segment;
      if(kb_table_cushion_segment(c->b,w->profile.table_half_width,w->profile.table_half_length,
         w->profile.ball_radius,w->profile.pocket_radius,&segment)){
        double d=(b->position.x-segment.x0)*segment.nx+(b->position.y-segment.y0)*segment.ny;
        if(d<0){b->position.x-=d*segment.nx;b->position.y-=d*segment.ny;}
      }
    }else{kb_table_jaw jaw;
      if(kb_table_cushion_jaw((uint8_t)(c->b-KB_CUSHION_SEGMENT_COUNT),w->profile.table_half_width,
         w->profile.table_half_length,w->profile.pocket_radius,&jaw)){
        double dx=b->position.x-jaw.x,dy=b->position.y-jaw.y,d=kb_det_hypot(dx,dy);
        if(d<w->profile.ball_radius&&d>DBL_MIN){b->position.x=jaw.x+dx*w->profile.ball_radius/d;b->position.y=jaw.y+dy*w->profile.ball_radius/d;}
      }
    }
    double radius=w->profile.ball_radius,mass=w->profile.ball_mass;
    double inertia=.4*mass*radius*radius;kb_vec3 arm=mul(c->n,-radius);
    kb_vec3 contact_velocity=add(b->linear_velocity,cross(b->angular_velocity,arm));
    double vn=dot(contact_velocity,c->n);if(vn>=0)return 0;
    double j=-(1+w->profile.cushion_restitution)*vn*mass;
    b->linear_velocity=add(b->linear_velocity,mul(c->n,j/mass));
    kb_vec3 tangent=sub(contact_velocity,mul(c->n,vn));tangent.z=0;double speed=len(tangent);
    if(speed>1e-12){kb_vec3 direction=mul(tangent,1/speed);double rotational=dot(cross(arm,direction),cross(arm,direction))/inertia;
      double jt=fmin(w->profile.contact_friction*j,speed/(1/mass+rotational));kb_vec3 impulse=mul(direction,-jt);
      b->linear_velocity=add(b->linear_velocity,mul(impulse,1/mass));
      b->angular_velocity=add(b->angular_velocity,mul(cross(arm,impulse),1/inertia));}
    b->sleep_ticks=0;return j;}

static void cloth(kb_physics_world*w,double dt) {
    const kb_physics_profile*p=&w->profile;
    for(unsigned i=0;i<KB_MAX_BALLS;++i){kb_ball*b=&w->balls[i];if(!b->active)continue;
      kb_vec3 r={0,0,-p->ball_radius};kb_vec3 slip=add(b->linear_velocity,cross(b->angular_velocity,r));slip.z=0;double s=len(slip);
      if(s>p->slide_speed){double dv=fmin(s,p->sliding_friction*p->gravity*dt);kb_vec3 d=mul(slip,-dv/s);b->linear_velocity=add(b->linear_velocity,d);
        double inertia=.4*p->ball_mass*p->ball_radius*p->ball_radius;
        b->angular_velocity=add(b->angular_velocity,mul(cross(r,mul(d,p->ball_mass)),1/inertia));}
      else {double inertia=.4*p->ball_mass*p->ball_radius*p->ball_radius;
        /* Project the residual contact slip onto the rolling constraint with a
           physically bounded static-friction impulse.  Directly overwriting
           omega from v can create rotational energy near the regime boundary. */
        kb_vec3 d=mul(slip,-1.0/(1.0+p->ball_mass*p->ball_radius*p->ball_radius/inertia));
        b->linear_velocity=add(b->linear_velocity,d);
        b->angular_velocity=add(b->angular_velocity,mul(cross(r,mul(d,p->ball_mass)),1/inertia));
        double v=kb_det_hypot(b->linear_velocity.x,b->linear_velocity.y),dv=p->rolling_friction*p->gravity*dt;
        if(v<=dv)b->linear_velocity.x=b->linear_velocity.y=0;else{double q=(v-dv)/v;b->linear_velocity.x*=q;b->linear_velocity.y*=q;}
        b->angular_velocity.x=-b->linear_velocity.y/p->ball_radius;b->angular_velocity.y=b->linear_velocity.x/p->ball_radius;}
      double wz=fabs(b->angular_velocity.z),dw=p->spinning_friction*p->gravity*dt/p->ball_radius;
      b->angular_velocity.z=copysign(fmax(0,wz-dw),b->angular_velocity.z);
      double om=len(b->angular_velocity),half=.5*dt;if(om>0){kb_quat q=b->orientation;
        kb_quat d={half*(b->angular_velocity.x*q.w+b->angular_velocity.y*q.z-b->angular_velocity.z*q.y),half*(-b->angular_velocity.x*q.z+b->angular_velocity.y*q.w+b->angular_velocity.z*q.x),half*(b->angular_velocity.x*q.y-b->angular_velocity.y*q.x+b->angular_velocity.z*q.w),half*(-b->angular_velocity.x*q.x-b->angular_velocity.y*q.y-b->angular_velocity.z*q.z)};
        q.x+=d.x;q.y+=d.y;q.z+=d.z;q.w+=d.w;double ql=sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);if(ql>0)b->orientation=(kb_quat){q.x/ql,q.y/ql,q.z/ql,q.w/ql};}
      if(kb_det_hypot(b->linear_velocity.x,b->linear_velocity.y)<p->sleep_linear_speed&&len(b->angular_velocity)<p->sleep_angular_speed){if(b->sleep_ticks<UINT16_MAX)++b->sleep_ticks;if(b->sleep_ticks>=p->sleep_ticks){b->linear_velocity=(kb_vec3){0};b->angular_velocity=(kb_vec3){0};}}
      else b->sleep_ticks=0;
    }
}

/* Contacts inside one simultaneity window happen within a single contact
 * duration, so their time order carries no meaning: solve them in a fixed
 * kind/ball order.  Members of a window no wider than the ordering tie are
 * already in this order, so version 1 behaviour is unchanged. */
static bool same_order_before(const contact *a,const contact *b){
    if(a->kind!=b->kind)return a->kind<b->kind;
    if(a->a!=b->a)return a->a<b->a;
    return a->b<b->b;
}
static void group_order(contact *cs,size_t n){
    for(size_t i=1;i<n;++i){contact q=cs[i];size_t j=i;while(j&&same_order_before(&q,&cs[j-1])){cs[j]=cs[j-1];--j;}cs[j]=q;}
}

static bool step_ordered(kb_physics_world*w,bool reverse){if(!w||!kb_physics_world_valid(w))return false;w->event_count=0;w->exhausted=false;double rem=KB_PHYSICS_DT,elapsed=0;
    if(!correct_penetrations(w)){w->exhausted=true;emit(w,KB_EVENT_EXHAUSTED,0,0,0,0);return false;}
    for(unsigned it=0;rem>w->profile.toi_epsilon&&it<KB_EVENT_LIMIT;++it){contact cs[KB_CONTACT_CANDIDATE_CAPACITY];bool overflow=false;size_t n=candidates(w,rem,cs,KB_CONTACT_CANDIDATE_CAPACITY,&overflow,reverse);if(overflow){w->exhausted=true;emit(w,KB_EVENT_EXHAUSTED,0,0,elapsed,0);return false;}if(!n){advance(w,rem);elapsed+=rem;rem=0;break;}
      double t=cs[0].t;advance(w,t);elapsed+=t;rem-=t;size_t simultaneous=0;while(simultaneous<n&&cs[simultaneous].t<=t+w->profile.simultaneous_epsilon)++simultaneous;
      group_order(cs,simultaneous);
      for(unsigned pass=0;pass<KB_SOLVER_PASSES;++pass)for(size_t k=0;k<simultaneous;++k){contact*c=&cs[k];double j=0;
        if(c->kind==CONTACT_POCKET){if(pass==0&&w->balls[c->a].active){kb_ball*b=&w->balls[c->a];b->active=false;b->pocketed=true;b->linear_velocity=(kb_vec3){0};b->angular_velocity=(kb_vec3){0};emit(w,KB_EVENT_POCKET,c->a,c->b,elapsed,0);}continue;}
        if(!w->balls[c->a].active||(c->kind==CONTACT_BALL&&!w->balls[c->b].active))continue;
        j=c->kind==CONTACT_BALL?resolve_ball(w,c->a,c->b):resolve_wall(w,c);if(pass==0&&j>0)emit(w,c->kind==CONTACT_BALL?KB_EVENT_BALL_BALL:KB_EVENT_CUSHION,c->a,c->b,elapsed,j);}
      if(!correct_penetrations(w)){w->exhausted=true;emit(w,KB_EVENT_EXHAUSTED,0,0,elapsed,0);return false;}
      double progress=fmin(rem,w->profile.toi_epsilon*4);if(t<=w->profile.toi_epsilon&&progress>0){advance(w,progress);rem-=progress;elapsed+=progress;}
      for(uint8_t i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active){uint8_t p;if(in_pocket(w,&w->balls[i],&p)){w->balls[i].active=false;w->balls[i].pocketed=true;w->balls[i].linear_velocity=(kb_vec3){0};w->balls[i].angular_velocity=(kb_vec3){0};emit(w,KB_EVENT_POCKET,i,p,elapsed,0);}}
    }
    if(rem>w->profile.toi_epsilon){w->exhausted=true;emit(w,KB_EVENT_EXHAUSTED,0,0,elapsed,0);advance(w,rem);elapsed+=rem;}
    for(uint8_t i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active){uint8_t p;if(in_pocket(w,&w->balls[i],&p)){w->balls[i].active=false;w->balls[i].pocketed=true;w->balls[i].linear_velocity=(kb_vec3){0};w->balls[i].angular_velocity=(kb_vec3){0};emit(w,KB_EVENT_POCKET,i,p,elapsed,0);}}
    if(!correct_penetrations(w)){w->exhausted=true;emit(w,KB_EVENT_EXHAUSTED,0,0,elapsed,0);return false;}
    cloth(w,KB_PHYSICS_DT);++w->tick;return kb_physics_world_valid(w)&&kb_physics_world_nonoverlapping(w,w->profile.collision_slop*1.01+w->profile.toi_epsilon)&&!w->exhausted;
}

bool kb_physics_step(kb_physics_world*w){return step_ordered(w,false);}
bool kb_physics_step_reverse_candidates(kb_physics_world*w){return step_ordered(w,true);}

bool kb_physics_world_valid(const kb_physics_world*w){if(!w||!kb_physics_profile_valid(&w->profile)||w->event_count>KB_MAX_EVENTS)return false;
 for(unsigned i=0;i<KB_MAX_BALLS;++i){const kb_ball*b=&w->balls[i];if(b->id!=i||!finite3(b->position)||!finite3(b->linear_velocity)||!finite3(b->angular_velocity)||!isfinite(b->orientation.x)||!isfinite(b->orientation.y)||!isfinite(b->orientation.z)||!isfinite(b->orientation.w)||b->position.z<0)return false;if(b->active&&(b->pocketed||fabs(b->position.x)>w->profile.table_half_width+w->profile.pocket_radius||fabs(b->position.y)>w->profile.table_half_length+w->profile.pocket_radius))return false;}return true;}
bool kb_physics_world_nonoverlapping(const kb_physics_world*w,double tolerance)
{if(!w||!isfinite(tolerance)||tolerance<0)return false;double minimum=2*w->profile.ball_radius-tolerance;if(minimum<=0)return true;double minimum2=minimum*minimum;for(uint8_t i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active)for(uint8_t j=(uint8_t)(i+1);j<KB_MAX_BALLS;++j)if(w->balls[j].active){double dx=w->balls[j].position.x-w->balls[i].position.x,dy=w->balls[j].position.y-w->balls[i].position.y;if(dx*dx+dy*dy<minimum2)return false;}return true;}
bool kb_physics_all_sleeping(const kb_physics_world*w){if(!w)return true;for(unsigned i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active&&(dot(w->balls[i].linear_velocity,w->balls[i].linear_velocity)>0||dot(w->balls[i].angular_velocity,w->balls[i].angular_velocity)>0))return false;return true;}
double kb_physics_kinetic_energy(const kb_physics_world*w){if(!w)return 0;double e=0,m=w->profile.ball_mass,I=.4*m*w->profile.ball_radius*w->profile.ball_radius;for(unsigned i=0;i<KB_MAX_BALLS;++i)if(w->balls[i].active)e+=.5*m*dot(w->balls[i].linear_velocity,w->balls[i].linear_velocity)+.5*I*dot(w->balls[i].angular_velocity,w->balls[i].angular_velocity);return e;}

static void hash_byte(uint64_t*h,uint8_t v){*h^=v;*h*=UINT64_C(1099511628211);}
static void hash_u64(uint64_t*h,uint64_t v){for(unsigned i=0;i<8;++i)hash_byte(h,(uint8_t)(v>>(8*i)));}
static void hash_double(uint64_t*h,double d){uint64_t u;if(d==0)d=0;memcpy(&u,&d,8);hash_u64(h,u);}
uint64_t kb_physics_hash(const kb_physics_world*w){if(!kb_physics_world_valid(w))return 0;uint64_t h=UINT64_C(1469598103934665603);const kb_physics_profile*p=&w->profile;
 hash_double(&h,p->ball_radius);hash_double(&h,p->ball_mass);hash_double(&h,p->table_half_width);hash_double(&h,p->table_half_length);hash_double(&h,p->pocket_radius);hash_double(&h,p->gravity);hash_double(&h,p->ball_restitution);hash_double(&h,p->cushion_restitution);hash_double(&h,p->contact_friction);hash_double(&h,p->sliding_friction);hash_double(&h,p->rolling_friction);hash_double(&h,p->spinning_friction);hash_double(&h,p->slide_speed);hash_double(&h,p->sleep_linear_speed);hash_double(&h,p->sleep_angular_speed);hash_u64(&h,p->sleep_ticks);hash_double(&h,p->toi_epsilon);hash_double(&h,p->simultaneous_epsilon);hash_double(&h,p->collision_slop);hash_double(&h,p->correction_cap);hash_u64(&h,w->tick);
 for(unsigned i=0;i<KB_MAX_BALLS;++i){const kb_ball*b=&w->balls[i];hash_byte(&h,b->id);hash_byte(&h,b->kind);hash_byte(&h,(uint8_t)b->active);hash_byte(&h,(uint8_t)b->pocketed);
   hash_double(&h,b->position.x);hash_double(&h,b->position.y);hash_double(&h,b->position.z);
   hash_double(&h,b->linear_velocity.x);hash_double(&h,b->linear_velocity.y);hash_double(&h,b->linear_velocity.z);
   hash_double(&h,b->angular_velocity.x);hash_double(&h,b->angular_velocity.y);hash_double(&h,b->angular_velocity.z);
   hash_double(&h,b->orientation.x);hash_double(&h,b->orientation.y);hash_double(&h,b->orientation.z);hash_double(&h,b->orientation.w);
   hash_u64(&h,b->sleep_ticks);}return h;}
