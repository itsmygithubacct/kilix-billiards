#include "kb_app.h"

#include "kb_game.h"
#include "kb_audio_runtime.h"
#include "kb_match.h"
#include "kb_physics.h"
#include "kb_render.h"
#include "kb_profile.h"
#include "kb_content.h"
#include "kb_paths.h"
#include "kb_render_assets.h"
#include "kb_screenshot.h"
#include "kb_session.h"
#include "kb_store.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define KB_PI 3.14159265358979323846

static uint64_t random_next(uint64_t *state) {
    uint64_t x=*state;
    if(x==0) x=UINT64_C(0x9e3779b97f4a7c15);
    x^=x>>12; x^=x<<25; x^=x>>27; *state=x;
    return x*UINT64_C(2685821657736338717);
}

static void rack_world(kb_physics_world *world, uint64_t seed) {
    uint8_t order[15]; unsigned row, column, slot=0;
    double r=world->profile.ball_radius;
    double dx=sqrt(3.0)*r+0.0002;
    double dy=2.0*r+0.0002;
    kb_rack_order(seed,order);
    kb_physics_ball_set(world,0,(kb_vec3){0,-0.64,r});
    for(row=0;row<5;++row) for(column=0;column<=row;++column) {
        double x=((double)column-(double)row*0.5)*dy;
        double y=0.48+(double)row*dx;
        kb_physics_ball_set(world,order[slot++],(kb_vec3){x,y,r});
    }
}

bool kb_game_begin(kb_physics_world *world, kb_match *match, uint64_t seed) {
    kb_physics_profile profile=kb_physics_default_profile();
    return kb_game_begin_profile(world,match,seed,&profile);
}

bool kb_game_begin_profile(kb_physics_world *world,kb_match *match,uint64_t seed,
                           const kb_physics_profile *profile) {
    kb_physics_profile selected;
    if(!world||!match||!kb_physics_profile_valid(profile))return false;
    selected=*profile; /* profile may point into world, which init clears. */
    kb_physics_world_init(world,&selected); rack_world(world,seed);
    kb_match_init(match,seed);
    return kb_match_transition(match,KB_PHASE_BREAK_AIM);
}

bool kb_game_apply_shot(kb_physics_world *world, kb_match *match,
                        const kb_shot_command_v1 *command) {
    return kb_game_apply_called_shot(world,match,command,UINT8_MAX);
}

bool kb_game_apply_called_shot(kb_physics_world *world, kb_match *match,
                               const kb_shot_command_v1 *command,
                               uint8_t called_pocket) {
    double angle=(double)command->aim_turns*(2.0*KB_PI/65536.0);
    double elevation=(double)command->elevation/12000.0;
    double speed=(double)command->power*(4.8/65535.0)*cos(elevation*.35);
    double side=(double)command->tip_x/32767.0;
    double follow=(double)command->tip_y/32767.0;
    kb_ball *cue=&world->balls[0];
    if(!cue->active || cue->pocketed || !kb_shot_command_valid(command,12000) ||
       !kb_match_begin_shot(match,called_pocket)) return false;
    cue->linear_velocity=(kb_vec3){cos(angle)*speed,sin(angle)*speed,0};
    cue->angular_velocity=(kb_vec3){-sin(angle)*speed/world->profile.ball_radius+
        cos(angle)*follow*55.0, cos(angle)*speed/world->profile.ball_radius+
        sin(angle)*follow*55.0, side*70.0};
    cue->sleep_ticks=0;
    return true;
}

bool kb_game_forward_events(kb_physics_world *world,kb_match *match) {
    uint32_t i;
    if(world->exhausted) match->journal.solver_exhausted=true;
    for(i=0;i<world->event_count;++i) {
        const kb_physics_event *source=&world->events[i]; kb_journal_event event={0};
        if(source->kind==KB_EVENT_EXHAUSTED) continue;
        event.tick=(uint32_t)(world->tick>UINT32_MAX?UINT32_MAX:world->tick);
        event.subtick=(uint16_t)fmin(65535.0,fmax(0.0,
            source->substep_time/KB_PHYSICS_DT*65535.0));
        event.ball_a=source->ball_a; event.ball_b_or_static=source->ball_b;
        event.kind=source->kind==KB_EVENT_BALL_BALL?KB_JOURNAL_EVENT_BALL_CONTACT:
                   source->kind==KB_EVENT_CUSHION?KB_JOURNAL_EVENT_CUSHION:
                   KB_JOURNAL_EVENT_POCKET;
        if(!kb_match_record_event(match,event)) return false;
    }
    return true;
}

bool kb_game_simulate_until_sleep(kb_physics_world *world,kb_match *match,
                                  uint32_t max_ticks) {
    uint32_t tick;
    for(tick=0;tick<max_ticks;++tick) {
        if(!kb_physics_step(world)||!kb_game_forward_events(world,match)) return false;
        if(kb_physics_all_sleeping(world)) return kb_match_finish_shot(match);
    }
    return false;
}

static int run_selftest(uint64_t seed,uint32_t shots) {
    kb_physics_world world; kb_match match; uint32_t shot;
    uint64_t rng=seed, combined=UINT64_C(1469598103934665603);
    for(shot=0;shot<shots;++shot) {
        kb_shot_command_v1 command;uint64_t rack_seed=random_next(&rng);
        if(!kb_game_begin(&world,&match,rack_seed)) {
            fprintf(stderr,"selftest shot=%" PRIu32 " rack=%" PRIu64 " begin failed\n",shot,rack_seed);return 1;
        }
        command=(kb_shot_command_v1){.aim_turns=(uint16_t)random_next(&rng),
            .power=(uint16_t)(18000u+(random_next(&rng)%42000u)),
            .tip_x=(int16_t)((int)(random_next(&rng)%20001u)-10000),
            .tip_y=(int16_t)((int)(random_next(&rng)%20001u)-10000),.elevation=0};
        if(!kb_game_apply_shot(&world,&match,&command)){
            fprintf(stderr,"selftest shot=%" PRIu32 " rack=%" PRIu64 " apply failed\n",shot,rack_seed);return 1;}
        if(!kb_game_simulate_until_sleep(&world,&match,KB_PHYSICS_HZ*30u)){
            unsigned ball_index;
            fprintf(stderr,"selftest shot=%" PRIu32 " rack=%" PRIu64 " aim=%u power=%u tip=%d,%d simulation failed tick=%" PRIu64 " exhausted=%u\n",shot,rack_seed,command.aim_turns,command.power,command.tip_x,command.tip_y,world.tick,world.exhausted?1u:0u);
            for(ball_index=0;ball_index<KB_MAX_BALLS;++ball_index){const kb_ball*b=&world.balls[ball_index];
                if(b->active)fprintf(stderr," ball=%u pos=%.9g,%.9g vel=%.9g,%.9g omega=%.9g,%.9g,%.9g sleep=%u\n",ball_index,b->position.x,b->position.y,b->linear_velocity.x,b->linear_velocity.y,b->angular_velocity.x,b->angular_velocity.y,b->angular_velocity.z,b->sleep_ticks);}
            return 1;}
        if(!kb_physics_world_valid(&world)){
            fprintf(stderr,"selftest shot=%" PRIu32 " rack=%" PRIu64 " invalid world\n",shot,rack_seed);return 1;}
        combined^=kb_physics_hash(&world); combined*=UINT64_C(1099511628211);
        combined^=kb_match_hash(&match); combined*=UINT64_C(1099511628211);
    }
    printf("selftest seed=%" PRIu64 " shots=%" PRIu32 " hash=%016" PRIx64 "\n",
           seed,shots,combined);
    return 0;
}

static bool render_scene(const char *id,kb_physics_world *world,kb_match *match,kb_render_state *state,
                         kb_ui_hud_model *hud) {
    bool ball_in_hand=false,paused=false;
    if(strcmp(id,"aim")==0) {}
    else if(strcmp(id,"transform")==0) state->camera=KB_RENDER_CAMERA_OVERHEAD;
    else if(strcmp(id,"clipping")==0) {state->aim_turns=.98;state->power=1;state->called_pocket=1;}
    else if(strcmp(id,"depth")==0) {state->camera=KB_RENDER_CAMERA_OVERHEAD;state->show_aim_guide=false;}
    else if(strcmp(id,"uv")==0||strcmp(id,"ball-orientation-livery")==0) {
        kb_physics_profile profile=world->profile;for(unsigned i=0;i<KB_MAX_BALLS;++i)world->balls[i].active=false;
        kb_physics_ball_set(world,1,(kb_vec3){-.22,0,profile.ball_radius});
        kb_physics_ball_set(world,8,(kb_vec3){0,0,profile.ball_radius});
        kb_physics_ball_set(world,9,(kb_vec3){.22,0,profile.ball_radius});
        if(strcmp(id,"ball-orientation-livery")==0){world->balls[1].orientation=(kb_quat){.24,.31,.11,.91};world->balls[8].orientation=(kb_quat){-.18,.42,.09,.88};world->balls[9].orientation=(kb_quat){.35,-.16,.21,.90};}
        state->show_aim_guide=false;
    }
    else if(strcmp(id,"lighting-material")==0) state->show_controls=false;
    else if(strcmp(id,"shadow")==0) {for(unsigned i=1;i<KB_MAX_BALLS;++i)world->balls[i].active=false;state->show_aim_guide=false;}
    else if(strcmp(id,"ui")==0) state->help=true;
    else if(strcmp(id,"overhead")==0) state->camera=KB_RENDER_CAMERA_OVERHEAD;
    else if(strcmp(id,"ball-in-hand")==0) {
        match->phase=KB_PHASE_BALL_IN_HAND;ball_in_hand=true;state->placing_cue=true;
    } else if(strcmp(id,"foul")==0) {
        match->last_resolution.foul=KB_FOUL_SCRATCH;ball_in_hand=true;
    } else if(strcmp(id,"pause")==0) {
        match->phase=KB_PHASE_PAUSED;paused=true;state->paused=true;
    } else if(strcmp(id,"game-over")==0) {
        match->phase=KB_PHASE_GAME_OVER;match->last_resolution.winner=0;
    } else if(strcmp(id,"help")==0) state->help=true;
    else return false;
    if(!kb_ui_hud_from_match(hud,match,false,state->power,state->spin_x,
                             state->spin_y,state->elevation,state->called_pocket,
                             ball_in_hand,paused)) return false;
    state->hud=hud;return true;
}

static int render_test(const char *directory,const char *scene_id) {
    kb_physics_world world;kb_match match;kb_render_state state={0};
    kb_ui_hud_model hud;struct stat info;char path[4096];int length;
    if(!directory||!scene_id||stat(directory,&info)!=0||!S_ISDIR(info.st_mode)) {
        fputs("render-test: OUTPUT_DIR must be an existing directory\n",stderr);return 2;
    }
    length=snprintf(path,sizeof path,"%s/%s.ppm",directory,scene_id);
    state.power=.55;state.spin_x=.2;state.spin_y=-.1;state.elevation=.15;
    state.called_pocket=5;state.show_aim_guide=true;state.camera=KB_RENDER_CAMERA_AIM;
    state.match=&match;
    if(length<0||(size_t)length>=sizeof path||strchr(scene_id,'/')||strchr(scene_id,'\\')||
       !kb_game_begin(&world,&match,UINT64_C(1337))||
       !render_scene(scene_id,&world,&match,&state,&hud)||
       !kb_render_table_state_ppm(&world,&state,path,640,400)) {
        fputs("render-test: invalid scene or output path\n",stderr);return 2;
    }
    printf("wrote %s scene=%s hash=%016" PRIx64 "\n",path,scene_id,kb_physics_hash(&world));
    return 0;
}

static kb_journal_event rules_event(uint8_t kind,uint8_t a,uint8_t b,uint32_t tick)
{return (kb_journal_event){tick,0,kind,a,b};}

static int rules_test(void) {
    kb_match match;uint64_t combined=UINT64_C(1469598103934665603);
    kb_match_init(&match,UINT64_C(7));
    if(!kb_match_transition(&match,KB_PHASE_BREAK_AIM)||
       !kb_match_begin_shot(&match,UINT8_MAX)||
       !kb_match_record_event(&match,rules_event(KB_JOURNAL_EVENT_BALL_CONTACT,0,1,1))||
       !kb_match_record_event(&match,rules_event(KB_JOURNAL_EVENT_CUSHION,1,0,2))||
       !kb_match_finish_shot(&match)||match.last_resolution.foul!=KB_FOUL_ILLEGAL_BREAK||
       match.phase!=KB_PHASE_BALL_IN_HAND||match.current_player!=1){
        fputs("rules-test: illegal-break fixture failed\n",stderr);return 1;
    }
    combined^=kb_match_hash(&match);combined*=UINT64_C(1099511628211);
    kb_match_init(&match,UINT64_C(7));match.phase=KB_PHASE_AIM;match.shot_number=8;
    match.group[0]=KB_GROUP_SOLIDS;match.group[1]=KB_GROUP_STRIPES;
    match.pocketed_mask=UINT16_C(0x00fe);
    if(!kb_match_begin_shot(&match,3)||
       !kb_match_record_event(&match,rules_event(KB_JOURNAL_EVENT_BALL_CONTACT,0,8,1))||
       !kb_match_record_event(&match,rules_event(KB_JOURNAL_EVENT_POCKET,8,3,2))||
       !kb_match_finish_shot(&match)||match.phase!=KB_PHASE_GAME_OVER||
       !match.last_resolution.game_over||match.last_resolution.winner!=0){
        fputs("rules-test: called-eight fixture failed\n",stderr);return 1;
    }
    combined^=kb_match_hash(&match);combined*=UINT64_C(1099511628211);
    printf("rules-test fixtures=2 hash=%016" PRIx64 " status=ok\n",combined);
    return 0;
}

static int profile_check(const char*path){kb_physics_profile p;char error[128];if(!kb_physics_profile_load(path,&p,error,sizeof error)){fprintf(stderr,"physics profile: %s\n",error);return 1;}unsigned canonical=kb_physics_profile_canonical_version(&p);if(canonical)printf("physics-profile version=%u units=SI hash=%016" PRIx64 "\n",canonical,kb_physics_profile_hash(&p));else printf("physics-profile version=custom units=SI hash=%016" PRIx64 "\n",kb_physics_profile_hash(&p));return 0;}
static bool parse_command(const char*s,kb_shot_command_v1*c){unsigned a,p,e;int x,y,n=0;if(!s||sscanf(s,"%u,%u,%d,%d,%u%n",&a,&p,&x,&y,&e,&n)!=5||s[n]||a>65535||p==0||p>65535||x<-32767||x>32767||y<-32767||y>32767||e>12000)return false;*c=(kb_shot_command_v1){(uint16_t)a,(uint16_t)p,(int16_t)x,(int16_t)y,(uint16_t)e};return kb_shot_command_valid(c,12000);}
static bool fixture_seed(const char*fixture,uint64_t*seed){if(!fixture||!seed)return false;if(strcmp(fixture,"break-v1")==0)*seed=7;else if(strcmp(fixture,"rack-1337")==0)*seed=1337;else return false;return true;}
static int simulate_shot(const char*fixture,const char*text){kb_physics_world w;kb_match m;kb_shot_command_v1 c;uint64_t seed;if(!fixture_seed(fixture,&seed)){fputs("simulate-shot: unknown fixture (use break-v1 or rack-1337)\n",stderr);return 2;}if(!parse_command(text,&c)){fputs("simulate-shot: invalid command\n",stderr);return 2;}if(!kb_game_begin(&w,&m,seed)||!kb_game_apply_shot(&w,&m,&c)||!kb_game_simulate_until_sleep(&w,&m,KB_PHYSICS_HZ*30u)){fputs("simulate-shot: simulation failed\n",stderr);return 1;}printf("simulate-shot fixture=%s seed=%" PRIu64 " ticks=%" PRIu64 " world=%016" PRIx64 " authority=%016" PRIx64 " foul=%u\n",fixture,seed,w.tick,kb_physics_hash(&w),kb_game_authority_hash(&w,&m),(unsigned)m.last_resolution.foul);return 0;}
static bool read_bounded(const char*path,uint8_t**out,size_t*size){FILE*f;long n;uint8_t*p;if(!path||!*path||(f=fopen(path,"rb"))==NULL)return false;if(fseek(f,0,SEEK_END)||(n=ftell(f))<=0||n>65536||fseek(f,0,SEEK_SET)){fclose(f);return false;}p=malloc((size_t)n);if(!p){fclose(f);return false;}if(fread(p,1,(size_t)n,f)!=(size_t)n||ferror(f)){free(p);fclose(f);return false;}fclose(f);*out=p;*size=(size_t)n;return true;}
/* New games use physics-v3.  physics-v1 and v2 stay installed so replays
 * recorded with older physics still verify. */
static bool content_paths_version(unsigned version,char physics[4096],char rules[4096],char table[4096])
{char name[64];(void)snprintf(name,sizeof name,"content/physics-v%u.json",version);return kb_data_path(name,physics,4096)&&kb_data_path("content/rules-8ball-v1.json",rules,4096)&&kb_data_path("content/table-standard-v1.json",table,4096);}
static bool content_paths(char physics[4096],char rules[4096],char table[4096])
{return content_paths_version(KB_PHYSICS_PROFILE_VERSION,physics,rules,table);}
static bool runtime_content(kb_runtime_content*out);
static bool runtime_content_version(unsigned version,kb_runtime_content*out);
/* The content a replay was recorded with: current physics, else an older
 * installed version whose identity matches the replay header. */
static bool replay_content(const kb_replay*r,kb_runtime_content*out)
{if(!runtime_content(out))return false;if(r->header.physics_hash==out->physics_id)return true;for(unsigned v=1u;v<KB_PHYSICS_PROFILE_VERSION;++v){kb_runtime_content old;if(runtime_content_version(v,&old)&&r->header.physics_hash==old.physics_id){*out=old;break;}}return true;}
static int verify_replay(const char*path){uint8_t*data;size_t size;kb_replay r;kb_runtime_content content;uint32_t failed;if(!read_bounded(path,&data,&size)){fputs("verify-replay: cannot read bounded replay\n",stderr);return 1;}bool decoded=kb_replay_decode(data,size,&r);free(data);if(!decoded){fputs("verify-replay: invalid replay\n",stderr);return 1;}if(!replay_content(&r,&content)){return 1;}if(!kb_game_replay_verify_content(&r,&content,NULL,NULL,KB_PHYSICS_HZ*30u,&failed)){if(failed==UINT32_MAX)fputs("verify-replay: runtime content mismatch\n",stderr);else fprintf(stderr,"verify-replay: divergence at record %" PRIu32 "\n",failed);return 1;}printf("verify-replay records=%" PRIu32 " compatibility=%016" PRIx64 " status=ok\n",r.count,content.compatibility_id);return 0;}
static int asset_check(void){static const char*required[]={"content/physics-v1.json","content/physics-v2.json","content/physics-v3.json","content/rules-8ball-v1.json","content/table-standard-v1.json","content/render-assets-v1.json","assets/graphics/PROVENANCE.md"};char path[4096],physics[4096],rules[4096],table[4096],error[128];kb_runtime_content content;size_t i;for(i=0;i<sizeof required/sizeof required[0];++i){FILE*f;if(!kb_data_path(required[i],path,sizeof path)||(f=fopen(path,"rb"))==NULL){fprintf(stderr,"asset-check: missing %s\n",required[i]);return 1;}fclose(f);}if(!kb_data_path("content/render-assets-v1.json",path,sizeof path)||!kb_render_assets_v1_load(path)){fputs("asset-check: invalid render asset manifest\n",stderr);return 1;}for(i=0;i<kb_audio_runtime_cue_count;++i){FILE*f;const char*asset=kb_audio_runtime_cues[i].relative_path;if(!asset||!kb_data_path(asset,path,sizeof path)||(f=fopen(path,"rb"))==NULL){fprintf(stderr,"asset-check: missing %s\n",asset?asset:"audio cue");return 1;}fclose(f);}{kilix_game_audio audio;kilix_game_audio_options ao;char root[4096]={0},aerr[160]={0};memset(&audio,0,sizeof audio);kilix_game_audio_options_init(&ao);ao.cue_count=KB_AUDIO_CUE_COUNT;if(kb_data_root(root,sizeof root))ao.data.local_root=root;ao.data.environment_variable="KILIX_BILLIARDS_DATA_DIR";ao.cues=kb_audio_runtime_cues;ao.cue_spec_count=kb_audio_runtime_cue_count;ao.mixer=kb_audio_runtime_mixer_options();ao.mixer.offline=true;bool loaded=kilix_game_audio_init(&audio,&ao,aerr,sizeof aerr)&&kb_audio_runtime_bank_complete(&audio);size_t got=audio.loaded_variants;kilix_game_audio_shutdown(&audio);if(!loaded){fprintf(stderr,"asset-check: audio bank loaded %zu of %zu cues %s\n",got,kb_audio_runtime_cue_count,aerr);return 1;}}for(unsigned v=1u;v<KB_PHYSICS_PROFILE_VERSION;++v){kb_runtime_content legacy;if(!runtime_content_version(v,&legacy)||kb_physics_profile_canonical_version(&legacy.physics)!=v){fprintf(stderr,"asset-check: invalid physics-v%u content\n",v);return 1;}}if(!content_paths(physics,rules,table)||!kb_runtime_content_load_canonical(physics,rules,table,&content,error,sizeof error)||kb_physics_profile_canonical_version(&content.physics)!=KB_PHYSICS_PROFILE_VERSION){fprintf(stderr,"asset-check: invalid runtime content: %s\n",error);return 1;}printf("asset-check files=%zu physics=%016" PRIx64 " rules-manifest=%016" PRIx64 " table-manifest=%016" PRIx64 " compatibility=%016" PRIx64 " status=ok\n",sizeof required/sizeof required[0]+kb_audio_runtime_cue_count,kb_physics_profile_hash(&content.physics),content.rules_id,content.table_id,content.compatibility_id);return 0;}

static bool runtime_content_version(unsigned version,kb_runtime_content*out)
{char physics[4096],rules[4096],table[4096],error[128]={0};if(content_paths_version(version,physics,rules,table)&&kb_runtime_content_load_canonical(physics,rules,table,out,error,sizeof error)){if(kb_physics_profile_canonical_version(&out->physics)==version)return true;(void)snprintf(error,sizeof error,"physics-v%u.json is not the canonical version %u profile",version,version);}fprintf(stderr,"startup: invalid runtime content: %s\n",error);return false;}
static bool runtime_content(kb_runtime_content*out){return runtime_content_version(KB_PHYSICS_PROFILE_VERSION,out);}

/* The renderer preference applies when no --renderer/--backend is given. */
static kb_backend preferred_backend(const kb_options*o){
    kb_storage st;kb_prefs prefs;bool missing=false;kb_backend b=o->backend;
    if(o->backend_explicit)return b;
    kb_storage_open(&st,NULL);
    if(kb_storage_load_prefs(&st,&prefs,&missing)&&!missing){
        if(prefs.renderer==KB_RENDERER_PREF_GPU)b=KB_BACKEND_OPENGL;
        else if(prefs.renderer==KB_RENDERER_PREF_TERMINAL)b=KB_BACKEND_SCALAR;
    }
    kb_storage_close(&st);
    return b;
}

static int run_interactive(const kb_options*options){
    kb_runtime_content content;kb_session_options so;kb_backend backend;bool fallback=false;
    if(!runtime_content(&content))return 1;
    kb_session_options_default(&so);
    so.content=&content;
    so.opponent=options->opponent;
    so.difficulty=options->difficulty;
    so.game=options->game==1?KB_GAME_NINE_BALL:KB_GAME_EIGHT_BALL;
    if(options->practice)so.launch=KB_LAUNCH_PRACTICE;
    else if(options->game>=0||options->opponent>=0||options->difficulty>=0)so.launch=KB_LAUNCH_NEW_GAME;
    else if(options->match)so.launch=KB_LAUNCH_MATCH;
    else so.launch=KB_LAUNCH_TITLE;
    backend=preferred_backend(options);
    if(backend==KB_BACKEND_OPENGL&&options->backend_explicit){
        int result=kb_gpu_run_session(&so);
        if(result==2)fputs("kilix-billiards: the native GPU window is unavailable here (it needs a Wayland "
                           "session with EGL and OpenGL 3.3); run it in Kilix or kitty with --renderer=scalar\n",stderr);
        return result;
    }
    /* A saved GPU preference is a wish, not a requirement: where no GPU window
     * can open it falls back to the terminal like --renderer=auto does. */
    if(backend==KB_BACKEND_OPENGL)backend=KB_BACKEND_AUTO;
    if(backend==KB_BACKEND_AUTO&&kb_gpu_available()){
        int result=kb_gpu_run_session(&so);
        if(result!=2)return result;
        fallback=true;
    }
    else if(backend==KB_BACKEND_AUTO)fallback=true;
    so.initial_notice=fallback?KB_NOTICE_BACKEND_FALLBACK:KB_NOTICE_NONE;
    return kb_terminal_run_session(&so);
}

int kb_app_run(const kb_options *options) {
    if(options==NULL) return 2;
    switch(options->mode) {
    case KB_RUN_SELFTEST: return run_selftest(options->seed,options->shots);
    case KB_RUN_RENDER_TEST:return render_test(options->output_path,options->scene_id);
    case KB_RUN_RULES_TEST: return rules_test();
    case KB_RUN_PROFILE_CHECK:return profile_check(options->input_path);
    case KB_RUN_SIMULATE_SHOT:return simulate_shot(options->input_path,options->command_text);
    case KB_RUN_VERIFY_REPLAY:return verify_replay(options->input_path);
    case KB_RUN_ASSET_CHECK:return asset_check();
    case KB_RUN_SCREENSHOT:{kb_runtime_content content;if(!runtime_content(&content))return 1;
        return kb_screenshot_run(options->output_path,options->scene_id,options->width,options->height,
                                 options->backend==KB_BACKEND_OPENGL,&content);}
    case KB_RUN_INTERACTIVE:return run_interactive(options);
    }
    return 2;
}
