#include "kb_physics.h"
#include "kb_table.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static unsigned failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d: check failed: %s\n",__FILE__,__LINE__,#x); ++failures; } } while (0)
#define NEAR(a,b,e) CHECK(fabs((a)-(b)) <= (e))

static kb_physics_world world(void) { kb_physics_world w; kb_physics_world_init(&w, NULL); return w; }

static void test_profile_and_invariants(void) {
    kb_physics_profile p=kb_physics_default_profile(); CHECK(kb_physics_profile_valid(&p));
    p.ball_mass=0; CHECK(!kb_physics_profile_valid(&p));
    kb_physics_world w=world(); CHECK(kb_physics_world_valid(&w));
    w.balls[0].position.x=NAN; CHECK(!kb_physics_world_valid(&w)); CHECK(kb_physics_hash(&w)==0);
}

static void test_head_on_ccd(void) {
    kb_physics_world w=world(); kb_physics_ball_set(&w,0,(kb_vec3){-.03,0,0});kb_physics_ball_set(&w,1,(kb_vec3){.03,0,0});
    w.balls[0].linear_velocity.x=1; double before=kb_physics_kinetic_energy(&w);CHECK(kb_physics_step(&w));
    CHECK(w.event_count>=1);CHECK(w.events[0].kind==KB_EVENT_BALL_BALL);CHECK(w.events[0].ball_a==0&&w.events[0].ball_b==1);
    CHECK(w.balls[0].linear_velocity.x < .15);CHECK(w.balls[1].linear_velocity.x > .85);
    CHECK(kb_physics_kinetic_energy(&w)<=before+1e-10);
}

static void test_no_tunneling(void) {
    kb_physics_world w=world();kb_physics_ball_set(&w,0,(kb_vec3){-.12,0,0});kb_physics_ball_set(&w,1,(kb_vec3){.12,0,0});
    w.balls[0].linear_velocity.x=60;CHECK(kb_physics_step(&w));CHECK(w.events[0].kind==KB_EVENT_BALL_BALL);CHECK(w.balls[1].linear_velocity.x>40);
}

static void test_cushion(void) {
    kb_physics_world w=world();double edge=w.profile.table_half_width-w.profile.ball_radius;
    kb_physics_ball_set(&w,2,(kb_vec3){edge-.002,.3,0});w.balls[2].linear_velocity.x=1;
    CHECK(kb_physics_step(&w));CHECK(w.events[0].kind==KB_EVENT_CUSHION);CHECK(w.events[0].ball_b==1);CHECK(w.balls[2].linear_velocity.x<0);
}

static void test_pocket(void) {
    kb_physics_world w=world();kb_physics_ball_set(&w,4,(kb_vec3){-w.profile.table_half_width+.01,0,0});w.balls[4].linear_velocity.x=-1;
    CHECK(kb_physics_step(&w));CHECK(w.balls[4].pocketed);CHECK(!w.balls[4].active);
    bool found=false;for(uint32_t i=0;i<w.event_count;++i)if(w.events[i].kind==KB_EVENT_POCKET&&w.events[i].ball_a==4)found=true;CHECK(found);
    w=world();kb_physics_ball_set(&w,5,(kb_vec3){-w.profile.table_half_width+.20,0,0});w.balls[5].linear_velocity.x=-80;
    CHECK(kb_physics_step(&w));CHECK(w.balls[5].pocketed);
}

static void test_canonical_pocket_ids(void) {
    for (uint8_t pocket = 0; pocket < KB_POCKET_COUNT; ++pocket) {
        kb_physics_world w=world(); double x=0,y=0; bool found=false;
        CHECK(kb_table_pocket_center(pocket,w.profile.table_half_width,
                                    w.profile.table_half_length,&x,&y));
        kb_physics_ball_set(&w,pocket,(kb_vec3){x,y,0});
        CHECK(kb_physics_step(&w));
        CHECK(w.balls[pocket].pocketed && !w.balls[pocket].active);
        for(uint32_t i=0;i<w.event_count;++i)
            if(w.events[i].kind==KB_EVENT_POCKET&&w.events[i].ball_a==pocket&&
               w.events[i].ball_b==pocket)found=true;
        CHECK(found);
    }
    { double x,y; CHECK(!kb_table_pocket_center(KB_POCKET_COUNT,.635,1.27,&x,&y)); }
}

static void test_friction_sleep_orientation(void) {
    kb_physics_world w=world();kb_physics_ball_set(&w,0,(kb_vec3){0,0,0});w.balls[0].linear_velocity.x=.05;
    double v0=w.balls[0].linear_velocity.x;CHECK(kb_physics_step(&w));CHECK(w.balls[0].linear_velocity.x<v0);
    for(unsigned i=0;i<2000&&!kb_physics_all_sleeping(&w);++i)CHECK(kb_physics_step(&w));
    CHECK(kb_physics_all_sleeping(&w));double q=hypot(hypot(w.balls[0].orientation.x,w.balls[0].orientation.y),hypot(w.balls[0].orientation.z,w.balls[0].orientation.w));NEAR(q,1,1e-12);
}

static void test_determinism_and_negative_zero(void) {
    kb_physics_world a=world(),b=world();for(uint8_t i=0;i<5;++i){kb_physics_ball_set(&a,i,(kb_vec3){-.3+.07*i,.1,0});kb_physics_ball_set(&b,i,(kb_vec3){-.3+.07*i,.1,0});}
    a.balls[0].linear_velocity.x=b.balls[0].linear_velocity.x=2;
    for(unsigned t=0;t<300;++t){CHECK(kb_physics_step(&a));CHECK(kb_physics_step(&b));CHECK(kb_physics_hash(&a)==kb_physics_hash(&b));}
    kb_physics_world z=a;z.balls[15].position.x=-0.0;CHECK(kb_physics_hash(&a)==kb_physics_hash(&z));
}

static void test_stable_simultaneous_order(void) {
    kb_physics_world w=world();kb_physics_ball_set(&w,0,(kb_vec3){-.06,0,0});kb_physics_ball_set(&w,1,(kb_vec3){0,0,0});kb_physics_ball_set(&w,2,(kb_vec3){.06,0,0});
    w.balls[0].linear_velocity.x=1;w.balls[2].linear_velocity.x=-1;CHECK(kb_physics_step(&w));
    CHECK(w.event_count>=2);CHECK(w.events[0].kind==KB_EVENT_BALL_BALL);CHECK(w.events[0].ball_a==0);CHECK(w.events[1].kind==KB_EVENT_BALL_BALL);CHECK(w.events[1].ball_a==1);
}

int main(void) {
    test_profile_and_invariants();test_head_on_ccd();test_no_tunneling();test_cushion();test_pocket();test_canonical_pocket_ids();test_friction_sleep_orientation();test_determinism_and_negative_zero();test_stable_simultaneous_order();
    if(failures){fprintf(stderr,"%u physics checks failed\n",failures);return EXIT_FAILURE;}puts("physics: all checks passed");return EXIT_SUCCESS;
}
