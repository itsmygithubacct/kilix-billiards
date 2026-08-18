#include "kb_physics.h"
#include "kb_physics_test.h"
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
    {kb_physics_world changed=w;changed.profile.rolling_friction*=1.01;
     CHECK(kb_physics_world_valid(&changed));CHECK(kb_physics_hash(&changed)!=kb_physics_hash(&w));}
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
    CHECK(kb_physics_step(&w));CHECK(w.events[0].kind==KB_EVENT_CUSHION);
    CHECK(w.events[0].ball_b<KB_CUSHION_SEGMENT_COUNT+KB_CUSHION_JAW_COUNT);
    CHECK(w.balls[2].linear_velocity.x<0);
}

static void test_cushion_spin_coupling(void) {
    kb_physics_world w=world();double edge=w.profile.table_half_width-w.profile.ball_radius;
    kb_physics_ball_set(&w,3,(kb_vec3){edge-.001, .35,0});
    w.balls[3].linear_velocity=(kb_vec3){1,.30,0};
    w.balls[3].angular_velocity.z=18;
    double before=kb_physics_kinetic_energy(&w),vy=w.balls[3].linear_velocity.y,
           wz=w.balls[3].angular_velocity.z;
    CHECK(kb_physics_step(&w));
    CHECK(w.balls[3].linear_velocity.x<0);
    CHECK(w.balls[3].linear_velocity.y<vy);
    CHECK(w.balls[3].angular_velocity.z<wz);
    CHECK(kb_physics_kinetic_energy(&w)<=before+1e-10);
}

static void test_ball_contact_spin_and_friction_bound(void) {
    kb_physics_world w=world();
    kb_physics_ball_set(&w,0,(kb_vec3){-.03,0,0});
    kb_physics_ball_set(&w,1,(kb_vec3){ .03,0,0});
    w.balls[0].linear_velocity.x=1;
    w.balls[0].angular_velocity.z=30;
    double before=kb_physics_kinetic_energy(&w);
    CHECK(kb_physics_step(&w));
    CHECK(w.balls[0].linear_velocity.y*w.balls[1].linear_velocity.y<0);
    CHECK(fabs(w.balls[0].angular_velocity.z-30)>1e-5);
    CHECK(fabs(w.balls[1].angular_velocity.z)>1e-5);
    {double normal_impulse=0;for(uint32_t i=0;i<w.event_count;++i)
      if(w.events[i].kind==KB_EVENT_BALL_BALL)normal_impulse=w.events[i].impulse;
     CHECK(w.profile.ball_mass*fabs(w.balls[1].linear_velocity.y)<=
           w.profile.contact_friction*normal_impulse+1e-10);}
    CHECK(kb_physics_kinetic_energy(&w)<=before+1e-10);
}

static void test_penetration_correction_and_overlap_invariant(void) {
    kb_physics_world a=world(),b=world();double diameter=2*a.profile.ball_radius;
    kb_physics_ball_set(&a,0,(kb_vec3){0,0,0});kb_physics_ball_set(&a,1,(kb_vec3){diameter*.2,0,0});
    b=a;
    CHECK(!kb_physics_world_nonoverlapping(&a,a.profile.collision_slop));
    CHECK(kb_physics_step(&a));CHECK(kb_physics_step(&b));
    CHECK(kb_physics_hash(&a)==kb_physics_hash(&b));
    CHECK(kb_physics_world_nonoverlapping(&a,a.profile.collision_slop*1.01+a.profile.toi_epsilon));
    NEAR((a.balls[0].position.x+a.balls[1].position.x)*.5,diameter*.1,1e-12);

    a=world();kb_physics_ball_set(&a,0,(kb_vec3){.1,.1,0});kb_physics_ball_set(&a,1,(kb_vec3){.1,.1,0});
    CHECK(kb_physics_step(&a));
    CHECK(kb_physics_world_nonoverlapping(&a,a.profile.collision_slop*1.01+a.profile.toi_epsilon));
    CHECK(a.balls[0].position.x<a.balls[1].position.x); /* Stable ID tie-break. */
}

static void test_candidate_authority_bound(void) {
    const unsigned pairs=KB_MAX_BALLS*(KB_MAX_BALLS-1u)/2u;
    const unsigned per_ball=KB_CUSHION_SEGMENT_COUNT+KB_CUSHION_JAW_COUNT+
                            KB_POCKET_COUNT;
    CHECK(KB_CONTACT_CANDIDATE_CAPACITY>=pairs+KB_MAX_BALLS*per_ball);
}

static void test_contact_label_permutation(void) {
    kb_physics_world a=world(),b=world();
    kb_physics_ball_set(&a,0,(kb_vec3){-.03,.12,0});kb_physics_ball_set(&a,1,(kb_vec3){.03,.12,0});
    kb_physics_ball_set(&b,1,(kb_vec3){-.03,.12,0});kb_physics_ball_set(&b,0,(kb_vec3){.03,.12,0});
    a.balls[0].linear_velocity.x=b.balls[1].linear_velocity.x=1;
    a.balls[0].angular_velocity.z=b.balls[1].angular_velocity.z=20;
    CHECK(kb_physics_step(&a));CHECK(kb_physics_step(&b));
    NEAR(a.balls[0].linear_velocity.x,b.balls[1].linear_velocity.x,1e-12);
    NEAR(a.balls[0].linear_velocity.y,b.balls[1].linear_velocity.y,1e-12);
    NEAR(a.balls[1].linear_velocity.x,b.balls[0].linear_velocity.x,1e-12);
    NEAR(a.balls[1].linear_velocity.y,b.balls[0].linear_velocity.y,1e-12);
    NEAR(a.balls[0].angular_velocity.z,b.balls[1].angular_velocity.z,1e-12);
    NEAR(a.balls[1].angular_velocity.z,b.balls[0].angular_velocity.z,1e-12);
}

static void test_candidate_insertion_permutation(void) {
    kb_physics_world normal=world(),reverse=world();
    kb_physics_ball_set(&normal,0,(kb_vec3){-.08,0,normal.profile.ball_radius});
    kb_physics_ball_set(&normal,1,(kb_vec3){0,0,normal.profile.ball_radius});
    kb_physics_ball_set(&normal,2,(kb_vec3){.08,0,normal.profile.ball_radius});
    normal.balls[0].linear_velocity.x=2.0;normal.balls[2].linear_velocity.x=-2.0;
    reverse=normal;
    for(unsigned tick=0;tick<600;++tick) {
        CHECK(kb_physics_step(&normal));
        CHECK(kb_physics_step_reverse_candidates(&reverse));
        CHECK(kb_physics_hash(&normal)==kb_physics_hash(&reverse));
        if(kb_physics_all_sleeping(&normal))break;
    }
}

static void test_adversarial_overlap_cluster(void) {
    kb_physics_world a=world(),b;double spacing=a.profile.ball_radius*1.35;
    for(uint8_t i=0;i<KB_MAX_BALLS;++i)
        kb_physics_ball_set(&a,i,(kb_vec3){((double)(i%4u)-1.5)*spacing,
                                           ((double)(i/4u)-1.5)*spacing,0});
    b=a;CHECK(kb_physics_step(&a));CHECK(kb_physics_step(&b));
    CHECK(kb_physics_world_nonoverlapping(&a,a.profile.collision_slop*1.01+
                                           a.profile.toi_epsilon));
    CHECK(kb_physics_hash(&a)==kb_physics_hash(&b));
    CHECK(!a.exhausted);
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

static bool pocket_event(const kb_physics_world *w,uint8_t ball,uint8_t pocket) {
    for(uint32_t i=0;i<w->event_count;++i)
        if(w->events[i].kind==KB_EVENT_POCKET&&w->events[i].ball_a==ball&&
           w->events[i].ball_b==pocket)return true;
    return false;
}

static void test_pocket_shelf_and_clean_captures(void) {
    kb_physics_world w=world();double capture=kb_table_pocket_capture_radius(
        w.profile.ball_radius,w.profile.pocket_radius);
    kb_physics_ball_set(&w,0,(kb_vec3){-w.profile.table_half_width+capture+.004,0,0});
    CHECK(kb_physics_step(&w));
    CHECK(w.balls[0].active&&!w.balls[0].pocketed); /* On the shelf, not over the drop boundary. */

    w=world();kb_physics_ball_set(&w,1,(kb_vec3){-.40,.015,0});
    w.balls[1].linear_velocity=(kb_vec3){-4.0,-.08,0};
    for(unsigned i=0;i<40&&w.balls[1].active;++i)CHECK(kb_physics_step(&w));
    CHECK(w.balls[1].pocketed);CHECK(pocket_event(&w,1,KB_POCKET_SIDE_LEFT));

    w=world();kb_physics_ball_set(&w,5,(kb_vec3){.40,-.012,0});
    w.balls[5].linear_velocity=(kb_vec3){1.5,.04,0};
    for(unsigned i=0;i<80&&w.balls[5].active;++i)CHECK(kb_physics_step(&w));
    CHECK(w.balls[5].pocketed);CHECK(pocket_event(&w,5,KB_POCKET_SIDE_RIGHT));

    w=world();kb_physics_ball_set(&w,2,(kb_vec3){-.43,-1.02,0});
    w.balls[2].linear_velocity=(kb_vec3){-2.0,-2.378,0};
    for(unsigned i=0;i<40&&w.balls[2].active;++i)CHECK(kb_physics_step(&w));
    CHECK(w.balls[2].pocketed);CHECK(pocket_event(&w,2,KB_POCKET_FOOT_LEFT));

    w=world();kb_physics_ball_set(&w,6,(kb_vec3){.43,1.02,0});
    w.balls[6].linear_velocity=(kb_vec3){1.3,1.585,0};
    for(unsigned i=0;i<80&&w.balls[6].active;++i)CHECK(kb_physics_step(&w));
    CHECK(w.balls[6].pocketed);CHECK(pocket_event(&w,6,KB_POCKET_HEAD_RIGHT));
}

static void test_jaw_rattle_and_mouth_containment(void) {
    kb_physics_world w=world();kb_table_jaw jaw;bool jaw_hit=false;
    CHECK(kb_table_cushion_jaw(5,w.profile.table_half_width,w.profile.table_half_length,
                              w.profile.pocket_radius,&jaw));
    kb_physics_ball_set(&w,3,(kb_vec3){jaw.x+.15,jaw.y,0});
    w.balls[3].linear_velocity.x=-3.0;
    for(unsigned tick=0;tick<30&&w.balls[3].active;++tick){
        CHECK(kb_physics_step(&w));
        for(uint32_t i=0;i<w.event_count;++i)
            if(w.events[i].kind==KB_EVENT_CUSHION&&w.events[i].ball_a==3&&
               w.events[i].ball_b==KB_CUSHION_SEGMENT_COUNT+5u)jaw_hit=true;
    }
    CHECK(jaw_hit);CHECK(w.balls[3].active&&!w.balls[3].pocketed);
    CHECK(w.balls[3].linear_velocity.x>0); /* Rounded jaw sends the near miss back to cloth. */

    w=world();kb_physics_ball_set(&w,4,(kb_vec3){-.20,.060,0});
    w.balls[4].linear_velocity.x=-80.0;
    for(unsigned i=0;i<4&&w.balls[4].active;++i)CHECK(kb_physics_step(&w));
    CHECK(w.balls[4].pocketed);CHECK(pocket_event(&w,4,KB_POCKET_SIDE_LEFT));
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
    test_profile_and_invariants();test_head_on_ccd();test_no_tunneling();test_cushion();
    test_cushion_spin_coupling();test_ball_contact_spin_and_friction_bound();
    test_penetration_correction_and_overlap_invariant();test_candidate_authority_bound();
    test_contact_label_permutation();test_candidate_insertion_permutation();
    test_adversarial_overlap_cluster();
    test_pocket();test_canonical_pocket_ids();test_pocket_shelf_and_clean_captures();
    test_jaw_rattle_and_mouth_containment();test_friction_sleep_orientation();
    test_determinism_and_negative_zero();test_stable_simultaneous_order();
    if(failures){fprintf(stderr,"%u physics checks failed\n",failures);return EXIT_FAILURE;}puts("physics: all checks passed");return EXIT_SUCCESS;
}
