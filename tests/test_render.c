#include "kb_render.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint64_t pixels_hash(const uint32_t *pixels,size_t count) {
    uint64_t hash=UINT64_C(1469598103934665603);
    size_t i;
    for(i=0;i<count;++i){hash^=pixels[i];hash*=UINT64_C(1099511628211);}
    return hash;
}

static void draw_state(kb_renderer *renderer,const kb_physics_world *world,
                       const kb_render_state *state,uint32_t *pixels,float *depth,
                       unsigned width,unsigned height,uint64_t *hash) {
    assert(kb_renderer_draw(renderer,world,state,pixels,depth,width,height));
    *hash=pixels_hash(pixels,(size_t)width*height);
}

int main(void) {
    enum { WIDTH=320, HEIGHT=200 };
    const uint32_t color_guard=UINT32_C(0x5aa55aa5);
    const uint32_t depth_guard=UINT32_C(0x7fc12345);
    const size_t count=(size_t)WIDTH*HEIGHT;
    uint32_t *storage=malloc((count+2u)*sizeof(*storage));
    float *depth_storage=malloc((count+2u)*sizeof(*depth_storage));
    uint32_t *pixels;
    float *depth;
    kb_physics_world world;
    kb_match match;
    kb_renderer *renderer;
    kb_render_state state={0};
    uint64_t normal_hash,called_hash,placing_hash,paused_hash,overhead_hash;
    uint64_t low_power_hash,solid_hash,stripe_hash,eight_hash,help_hash;
    uint64_t pointer_plain_hash,pointer_hash,aim_pointer_hash,drag_pointer_hash;
    uint64_t world_authority,match_authority;

    assert(storage&&depth_storage);
    pixels=storage+1;depth=depth_storage+1;
    storage[0]=storage[count+1u]=color_guard;
    memcpy(&depth_storage[0],&depth_guard,sizeof(depth_guard));
    memcpy(&depth_storage[count+1u],&depth_guard,sizeof(depth_guard));
    {kb_physics_profile profile=kb_physics_default_profile();unsigned i;
     kb_physics_world_init(&world,&profile);kb_match_init(&match,UINT64_C(1337));
     kb_physics_ball_set(&world,0,(kb_vec3){0,-.7,profile.ball_radius});
     for(i=1;i<KB_MAX_BALLS;++i)kb_physics_ball_set(&world,(uint8_t)i,
       (kb_vec3){((double)(i%5u)-2.0)*.08,.25+(double)(i/5u)*.08,profile.ball_radius});}
    world_authority=kb_physics_hash(&world);match_authority=kb_match_hash(&match);
    assert(world_authority&&match_authority);
    renderer=kb_renderer_create(WIDTH,HEIGHT);
    assert(renderer);
    assert(kb_renderer_create((unsigned)INT_MAX+1u,HEIGHT)==NULL);

    state.match=&match;state.aim_turns=.25;state.power=.62;
    state.show_aim_guide=true;
    state.spin_x=-.4;state.spin_y=.3;state.show_controls=true;
    state.status="LOCAL 8-BALL";
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&normal_hash);

    state.called_pocket=5;
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&called_hash);
    assert(called_hash!=normal_hash); /* Selected pocket has a visible table marker. */

    state.placing_cue=true;
    state.status="LOCAL 8-BALL  BALL IN HAND";
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&placing_hash);
    assert(placing_hash!=called_hash); /* Placement instructions are not status-only. */

    state.placing_cue=false;state.paused=true;state.status="LOCAL 8-BALL";
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&paused_hash);
    assert(paused_hash!=normal_hash); /* Pause overlay includes a resume affordance. */

    state.paused=false;state.camera=KB_RENDER_CAMERA_OVERHEAD;
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&overhead_hash);
    assert(overhead_hash!=normal_hash);

    state.camera=KB_RENDER_CAMERA_AIM;state.help=true;
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&help_hash);
    assert(help_hash!=normal_hash); /* Full modal visibly replaces gameplay UI. */
    state.help=false;

    state.power=.05;
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&low_power_hash);
    assert(low_power_hash!=normal_hash); /* Cue visibly draws back with power. */

    {kb_physics_world solids=world,stripes=world,eight=world;unsigned i;
     for(i=1;i<KB_MAX_BALLS;++i){solids.balls[i].active=false;stripes.balls[i].active=false;eight.balls[i].active=false;}
     solids.balls[1]=world.balls[1];
     stripes.balls[9]=world.balls[1];stripes.balls[9].id=9;
     eight.balls[8]=world.balls[1];eight.balls[8].id=8;
     solids.balls[1].linear_velocity=(kb_vec3){.3,.1,0};
     stripes.balls[9].linear_velocity=(kb_vec3){.3,.1,0};
     eight.balls[8].linear_velocity=(kb_vec3){.3,.1,0};
     assert(kb_physics_step(&solids)&&kb_physics_step(&stripes)&&kb_physics_step(&eight));
     state.show_controls=false;state.status=NULL;
     draw_state(renderer,&solids,&state,pixels,depth,WIDTH,HEIGHT,&solid_hash);
     draw_state(renderer,&stripes,&state,pixels,depth,WIDTH,HEIGHT,&stripe_hash);
     draw_state(renderer,&eight,&state,pixels,depth,WIDTH,HEIGHT,&eight_hash);
     assert(solid_hash!=stripe_hash&&solid_hash!=eight_hash&&stripe_hash!=eight_hash);
     /* Motion and orientation changes must not erase ball identity. */
    }

    state.pointer_visible=false;
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&pointer_plain_hash);
    state.pointer_visible=true;state.pointer_x=.72;state.pointer_y=.43;
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&pointer_hash);
    assert(pointer_hash!=pointer_plain_hash); /* Cursor is visible without native compositor help. */
    state.pointer_aim_active=true;state.pointer_aim_x=.38;state.pointer_aim_y=.56;
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&aim_pointer_hash);
    assert(aim_pointer_hash!=pointer_hash); /* Left-selected table pivot has its own crosshair. */
    state.pointer_camera_drag=true;state.pointer_drag_origin_x=.58;state.pointer_drag_origin_y=.61;
    draw_state(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT,&drag_pointer_hash);
    assert(drag_pointer_hash!=aim_pointer_hash); /* Right drag has an unambiguous camera affordance. */
    state.pointer_x=-2;state.pointer_y=3;state.pointer_aim_x=2;state.pointer_aim_y=-1;
    state.pointer_drag_origin_x=-4;state.pointer_drag_origin_y=5;
    assert(kb_renderer_draw(renderer,&world,&state,pixels,depth,WIDTH,HEIGHT)); /* Coordinates clamp at edges. */
    assert(kb_physics_hash(&world)==world_authority&&kb_match_hash(&match)==match_authority);

    assert(storage[0]==color_guard&&storage[count+1u]==color_guard);
    {uint32_t bits=0;memcpy(&bits,&depth_storage[0],sizeof(bits));assert(bits==depth_guard);
     memcpy(&bits,&depth_storage[count+1u],sizeof(bits));assert(bits==depth_guard);}
    assert(!kb_renderer_draw(renderer,&world,&state,pixels,depth,WIDTH+1u,HEIGHT));
    assert(!kb_renderer_draw(renderer,&world,&state,pixels,depth,63u,HEIGHT));
    assert(!kb_renderer_draw(NULL,&world,&state,pixels,depth,WIDTH,HEIGHT));

    {enum{WIDE_WIDTH=640,WIDE_HEIGHT=360};size_t wide_count=(size_t)WIDE_WIDTH*WIDE_HEIGHT;
     uint32_t*wide_pixels=malloc(wide_count*sizeof(*wide_pixels));float*wide_depth=malloc(wide_count*sizeof(*wide_depth));
     uint64_t wide_plain,wide_pointer;kb_renderer*wide_renderer=kb_renderer_create(WIDE_WIDTH,WIDE_HEIGHT);assert(wide_pixels&&wide_depth&&wide_renderer);
     state.pointer_visible=false;draw_state(wide_renderer,&world,&state,wide_pixels,wide_depth,WIDE_WIDTH,WIDE_HEIGHT,&wide_plain);
     state.pointer_visible=true;state.pointer_x=.5;state.pointer_y=.5;state.pointer_aim_x=.25;state.pointer_aim_y=.65;
     state.pointer_drag_origin_x=.8;state.pointer_drag_origin_y=.25;
     draw_state(wide_renderer,&world,&state,wide_pixels,wide_depth,WIDE_WIDTH,WIDE_HEIGHT,&wide_pointer);
     assert(wide_pointer!=wide_plain);
     assert(kb_renderer_draw(wide_renderer,&world,&state,wide_pixels,wide_depth,WIDE_WIDTH,WIDE_HEIGHT));
     kb_renderer_destroy(wide_renderer);free(wide_depth);free(wide_pixels);}

    assert(kb_physics_hash(&world)==world_authority&&kb_match_hash(&match)==match_authority);

    /* Intentional visual changes update these reviewed scalar goldens together. */
    assert(normal_hash==UINT64_C(0x245c55c745c94c83));
    assert(called_hash==UINT64_C(0xeb7f6f23a6ca3e0b));
    assert(placing_hash==UINT64_C(0x52f1bee2f4429df5));
    assert(paused_hash==UINT64_C(0x17294ffcd3e502bb));
    assert(overhead_hash==UINT64_C(0x42dba0d063a4f26d));
    assert(help_hash==UINT64_C(0x3a40ff9e1fa2a07c));

    kb_renderer_destroy(renderer);free(depth_storage);free(storage);
    return 0;
}
