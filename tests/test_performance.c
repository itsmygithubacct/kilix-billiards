#include "kb_game.h"
#include "kb_scene.h"

#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { SAMPLE_COUNT=257, FRAME_COUNT=41 };

static uint64_t ns(void)
{
    struct timespec value;
    /* CPU work is the gate; wall time is polluted by unrelated scheduler
       preemption on shared release builders and is captured separately by
       hardware frame-pacing qualification. */
    assert(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&value)==0);
    return (uint64_t)value.tv_sec*UINT64_C(1000000000)+(uint64_t)value.tv_nsec;
}

static int compare_u64(const void *left,const void *right)
{
    const uint64_t a=*(const uint64_t *)left,b=*(const uint64_t *)right;
    return a<b?-1:a>b?1:0;
}

static uint64_t percentile95(uint64_t *samples,size_t count)
{
    qsort(samples,count,sizeof *samples,compare_u64);
    return samples[((count*95u)+99u)/100u-1u];
}

int main(void)
{
    uint64_t ordinary[SAMPLE_COUNT],break_ticks[4096],frames[FRAME_COUNT];
    uint64_t ordinary_p95,break_max=0,break_p95,frame_p95,authority;
    size_t break_count=0;
    kb_physics_world simple,world;kb_match match;kb_physics_profile profile=kb_physics_default_profile();
    kb_gfx *gfx;kb_scene *scene;kb_scene_view view;uint32_t *color;float *depth;
    enum { WIDTH=320,HEIGHT=200 };

    kb_physics_world_init(&simple,&profile);
    kb_physics_ball_set(&simple,0,(kb_vec3){0,0,profile.ball_radius});
    simple.balls[0].linear_velocity.x=.25;
    for(size_t i=0;i<SAMPLE_COUNT;++i){uint64_t start=ns();assert(kb_physics_step(&simple));ordinary[i]=ns()-start;}
    ordinary_p95=percentile95(ordinary,SAMPLE_COUNT);

    assert(kb_game_begin(&world,&match,UINT64_C(1337)));
    {kb_shot_command_v1 shot={.aim_turns=16384,.power=65535};
     assert(kb_game_apply_shot(&world,&match,&shot));}
    while(!kb_physics_all_sleeping(&world)&&break_count<sizeof break_ticks/sizeof break_ticks[0]){
        uint64_t start=ns();assert(kb_physics_step(&world));break_ticks[break_count]=ns()-start;
        if(break_ticks[break_count]>break_max)break_max=break_ticks[break_count];
        ++break_count;
    }
    assert(break_count>0&&break_count<sizeof break_ticks/sizeof break_ticks[0]&&!world.exhausted);
    break_p95=percentile95(break_ticks,break_count);
    authority=kb_physics_hash(&world);assert(authority);

    color=malloc((size_t)WIDTH*HEIGHT*sizeof *color);depth=malloc((size_t)WIDTH*HEIGHT*sizeof *depth);
    /* One software band, so this thread's CPU time is the whole frame. */
    assert(setenv("KILIX_BILLIARDS_THREADS","1",1)==0);
    gfx=kb_gfx_create_soft(WIDTH,HEIGHT);assert(color&&depth&&gfx);
    scene=kb_scene_create(gfx,&world.profile);assert(scene);
    view=kb_scene_view_default(&world);
    view.eye[0]=0;view.eye[1]=0;view.eye[2]=3.4;view.up[0]=-1;view.up[1]=0;view.up[2]=0;
    kb_scene_add_line(&view,0.f,-.64f,0.f,.4f,.004f,KB_SCENE_WHITE,true);
    for(size_t i=0;i<FRAME_COUNT;++i){kr3d_frame_result result={.struct_size=sizeof result};uint64_t start=ns();
        assert(kb_scene_render(scene,&view,WIDTH,HEIGHT,color,depth,NULL,&result));frames[i]=ns()-start;}
    frame_p95=percentile95(frames,FRAME_COUNT);
    assert(kb_physics_hash(&world)==authority); /* Render telemetry is never authority. */

    printf("performance evidence: ordinary_tick_p95_ns=%" PRIu64
           " break_tick_p95_ns=%" PRIu64 " break_tick_max_ns=%" PRIu64
           " break_ticks=%zu scalar_frame_p95_ns=%" PRIu64
           " resolution=%ux%u authority=%016" PRIx64 "\n",
           ordinary_p95,break_p95,break_max,break_count,frame_p95,WIDTH,HEIGHT,authority);
    /* Release-document budgets: 1 ms ordinary, 4 ms worst break, and 100 ms
       of one thread's CPU for a 320x200 software frame of the production
       scene (about 50 ms on a loaded developer machine; the terminal splits
       frames into up to 8 bands and adapts its resolution).
       Instrumented builds retain correctness coverage but cannot represent the
       optimized release timing contract. */
#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_UNDEFINED__)
    assert(ordinary_p95<UINT64_C(1000000));
    assert(break_max<UINT64_C(4000000));
    assert(frame_p95<UINT64_C(100000000));
#else
    puts("performance budgets=not-enforced-instrumented");
#endif

    kb_scene_destroy(scene);kb_gfx_destroy(gfx);free(depth);free(color);
    return 0;
}
