#include "kb_game.h"
#include "kb_profile.h"
#include "kb_table.h"

#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIXTURE_COUNT 19u
#define MAX_TICKS (KB_PHYSICS_HZ * 30u)

typedef struct fixture {
    char name[32], setup[32];
    uint64_t profile_id, seed, final_hash;
    kb_shot_command_v1 command;
    uint8_t called_pocket, expected_foul, expected_first, expected_winner;
    uint16_t expected_pocketed;
    unsigned minimum_contacts, minimum_cushions, minimum_pockets;
    bool expected_game_over;
    double cue_x_min, cue_x_max;
    uint32_t seen;
} fixture;

static bool u64_value(const char *text, int base, uint64_t maximum, uint64_t *out) {
    char *end; unsigned long long value;
    if (!text || !*text || *text=='-' || *text=='+') return false;
    errno=0;value=strtoull(text,&end,base);
    if(errno||*end||value>maximum)return false;
    *out=(uint64_t)value;return true;
}
static bool signed_value(const char *text, int minimum, int maximum, int *out) {
    char *end;long value;if(!text||!*text)return false;errno=0;value=strtol(text,&end,10);
    if(errno||*end||value<minimum||value>maximum)return false;
    *out=(int)value;return true;
}
static bool real_value(const char *text,double *out){char*end;errno=0;*out=strtod(text,&end);return !errno&&end!=text&&!*end&&isfinite(*out);}
static bool field(fixture *f,const char *key,const char *value) {
    uint64_t u;int s;unsigned bit;
#define TEXT_FIELD(label,member,index) if(strcmp(key,label)==0){bit=index;if(strlen(value)>=sizeof f->member)return false;memcpy(f->member,value,strlen(value)+1u);}
    TEXT_FIELD("name",name,0u) else TEXT_FIELD("setup",setup,1u)
    else if(strcmp(key,"schema")==0){bit=2u;if(strcmp(value,"kilix-billiards-scenario"))return false;}
    else if(strcmp(key,"version")==0){bit=3u;if(strcmp(value,"1"))return false;}
    else if(strcmp(key,"profile_id")==0){bit=4u;if(!u64_value(value,16,UINT64_MAX,&f->profile_id))return false;}
    else if(strcmp(key,"seed")==0){bit=5u;if(!u64_value(value,10,UINT64_MAX,&f->seed))return false;}
    else if(strcmp(key,"aim_turns")==0){bit=6u;if(!u64_value(value,10,UINT16_MAX,&u))return false;f->command.aim_turns=(uint16_t)u;}
    else if(strcmp(key,"power")==0){bit=7u;if(!u64_value(value,10,UINT16_MAX,&u))return false;f->command.power=(uint16_t)u;}
    else if(strcmp(key,"tip_x")==0){bit=8u;if(!signed_value(value,-32767,32767,&s))return false;f->command.tip_x=(int16_t)s;}
    else if(strcmp(key,"tip_y")==0){bit=9u;if(!signed_value(value,-32767,32767,&s))return false;f->command.tip_y=(int16_t)s;}
    else if(strcmp(key,"elevation")==0){bit=10u;if(!u64_value(value,10,12000,&u))return false;f->command.elevation=(uint16_t)u;}
    else if(strcmp(key,"called_pocket")==0){bit=11u;if(!u64_value(value,10,UINT8_MAX,&u))return false;f->called_pocket=(uint8_t)u;}
    else if(strcmp(key,"expected_foul")==0){bit=12u;if(!u64_value(value,10,KB_FOUL_INVALID_AUTHORITY,&u))return false;f->expected_foul=(uint8_t)u;}
    else if(strcmp(key,"expected_first_object")==0){bit=13u;if(!u64_value(value,10,UINT8_MAX,&u))return false;f->expected_first=(uint8_t)u;}
    else if(strcmp(key,"expected_pocketed_mask")==0){bit=14u;if(!u64_value(value,16,UINT16_MAX,&u))return false;f->expected_pocketed=(uint16_t)u;}
    else if(strcmp(key,"expected_game_over")==0){bit=15u;if(!u64_value(value,10,1,&u))return false;f->expected_game_over=u!=0;}
    else if(strcmp(key,"expected_winner")==0){bit=16u;if(!u64_value(value,10,UINT8_MAX,&u))return false;f->expected_winner=(uint8_t)u;}
    else if(strcmp(key,"minimum_ball_contacts")==0){bit=17u;if(!u64_value(value,10,192,&u))return false;f->minimum_contacts=(unsigned)u;}
    else if(strcmp(key,"minimum_cushions")==0){bit=18u;if(!u64_value(value,10,192,&u))return false;f->minimum_cushions=(unsigned)u;}
    else if(strcmp(key,"minimum_pockets")==0){bit=19u;if(!u64_value(value,10,16,&u))return false;f->minimum_pockets=(unsigned)u;}
    else if(strcmp(key,"cue_x_min")==0){bit=20u;if(!real_value(value,&f->cue_x_min))return false;}
    else if(strcmp(key,"cue_x_max")==0){bit=21u;if(!real_value(value,&f->cue_x_max))return false;}
    else if(strcmp(key,"expected_final_hash")==0){bit=22u;if(!u64_value(value,16,UINT64_MAX,&f->final_hash))return false;}
    else return false;
#undef TEXT_FIELD
    if(f->seen&(UINT32_C(1)<<bit))return false;
    f->seen|=UINT32_C(1)<<bit;return true;
}

static bool load_fixture(const char *path,fixture *out) {
    FILE *file=fopen(path,"rb");char line[256];fixture f={0};
    if(!file)return false;
    while(fgets(line,sizeof line,file)){char *equal,*end=line;if(!strchr(line,'\n')&&!feof(file)){fclose(file);return false;}while(*end&&*end!='\r'&&*end!='\n')++end;*end=0;if(!line[0]||line[0]=='#')continue;equal=strchr(line,'=');if(!equal||equal==line){fclose(file);return false;}*equal=0;if(!field(&f,line,equal+1)){fclose(file);return false;}}
    if(ferror(file)||fclose(file)||f.seen!=(UINT32_C(1)<<23u)-1u||
       !kb_shot_command_valid(&f.command,12000)||f.cue_x_min>f.cue_x_max)return false;
    *out=f;return true;
}

/* Fixtures name the physics they were reviewed with: version 1 (0.2) or 2. */
static bool fixture_profile_known(const fixture *f){kb_physics_profile v1=kb_physics_profile_v1(),v2=kb_physics_profile_v2(),v3=kb_physics_profile_v3();return f->profile_id==kb_physics_profile_hash(&v1)||f->profile_id==kb_physics_profile_hash(&v2)||f->profile_id==kb_physics_profile_hash(&v3);}
static kb_physics_profile fixture_profile(const fixture *f){kb_physics_profile v1=kb_physics_profile_v1(),v2=kb_physics_profile_v2();return f->profile_id==kb_physics_profile_hash(&v1)?v1:f->profile_id==kb_physics_profile_hash(&v2)?v2:kb_physics_profile_v3();}
static void aim_match(kb_match *match,uint64_t seed){kb_match_init(match,seed);match->phase=KB_PHASE_AIM;match->shot_number=1;}
static bool setup(const fixture *f,kb_physics_world *world,kb_match *match) {
    kb_physics_profile profile=fixture_profile(f);double r=profile.ball_radius;
    kb_physics_world_init(world,&profile);aim_match(match,f->seed);
    if(strcmp(f->setup,"straight-stop")==0||strcmp(f->setup,"straight-follow")==0||strcmp(f->setup,"straight-draw")==0){kb_physics_ball_set(world,0,(kb_vec3){0,-.30,r});kb_physics_ball_set(world,1,(kb_vec3){0,0,r});return true;}
    if(strcmp(f->setup,"grazing")==0){kb_physics_ball_set(world,0,(kb_vec3){-.045,-.30,r});kb_physics_ball_set(world,1,(kb_vec3){0,0,r});return true;}
    if(strcmp(f->setup,"combination")==0){kb_physics_ball_set(world,0,(kb_vec3){0,-.40,r});kb_physics_ball_set(world,1,(kb_vec3){0,-.10,r});kb_physics_ball_set(world,2,(kb_vec3){0,-.0428,r});return true;}
    if(strcmp(f->setup,"side-spin-cushion")==0){kb_physics_ball_set(world,0,(kb_vec3){.35,.20,r});return true;}
    if(strcmp(f->setup,"scratch")==0){kb_physics_ball_set(world,0,(kb_vec3){-.30,0,r});return true;}
    if(strcmp(f->setup,"called-eight")==0){kb_physics_ball_set(world,0,(kb_vec3){-.30,0,r});kb_physics_ball_set(world,8,(kb_vec3){0,0,r});match->group[0]=KB_GROUP_SOLIDS;match->group[1]=KB_GROUP_STRIPES;match->pocketed_mask=UINT16_C(0x00fe);match->shot_number=8;return true;}
    return false;
}

static bool run(const fixture *f,bool report) {
    kb_physics_world world;kb_match match;unsigned contacts=0,cushions=0,pockets=0;bool qualitative=true;
    if(!fixture_profile_known(f))return false;
    if(strcmp(f->setup,"untouched-rack")==0){uint8_t a[15],b[15];bool seen[16]={0};kb_physics_profile p=fixture_profile(f);kb_physics_world_init(&world,&p);kb_match_init(&match,f->seed);kb_rack_order(f->seed,a);kb_rack_order(f->seed,b);qualitative=memcmp(a,b,sizeof a)==0&&a[0]==1&&a[4]==8;for(unsigned i=0;i<15;++i)qualitative=qualitative&&a[i]>=1&&a[i]<=15&&!seen[a[i]],seen[a[i]]=true;}
    else if(strcmp(f->setup,"rules-legal-break")==0||strcmp(f->setup,"rules-illegal-break")==0){kb_physics_profile p=fixture_profile(f);kb_physics_world_init(&world,&p);kb_match_init(&match,f->seed);assert(kb_match_transition(&match,KB_PHASE_BREAK_AIM));if(!kb_match_begin_shot(&match,f->called_pocket))return false;{kb_journal_event contact={1,0,KB_JOURNAL_EVENT_BALL_CONTACT,0,1};if(!kb_match_record_event(&match,contact))return false;}unsigned rails=strcmp(f->setup,"rules-legal-break")==0?4u:1u;for(uint8_t ball=1;ball<=rails;++ball){kb_journal_event cushion={(uint32_t)ball+1u,0,KB_JOURNAL_EVENT_CUSHION,ball,0};if(!kb_match_record_event(&match,cushion))return false;}if(!kb_match_finish_shot(&match))return false;}
    else if(strcmp(f->setup,"rules-called-eight")==0){kb_physics_profile p=fixture_profile(f);kb_physics_world_init(&world,&p);aim_match(&match,f->seed);match.group[0]=KB_GROUP_SOLIDS;match.group[1]=KB_GROUP_STRIPES;match.pocketed_mask=UINT16_C(0x00fe);match.shot_number=8;if(!kb_match_begin_shot(&match,f->called_pocket))return false;{kb_journal_event contact={1,0,KB_JOURNAL_EVENT_BALL_CONTACT,0,8},pocket={2,0,KB_JOURNAL_EVENT_POCKET,8,f->called_pocket};if(!kb_match_record_event(&match,contact)||!kb_match_record_event(&match,pocket)||!kb_match_finish_shot(&match))return false;}}
    else if(strncmp(f->setup,"rules-",6)==0){kb_physics_profile p=fixture_profile(f);kb_physics_world_init(&world,&p);aim_match(&match,f->seed);if(strcmp(f->setup,"rules-group-assignment")&&strcmp(f->setup,"rules-bih")){match.group[0]=KB_GROUP_SOLIDS;match.group[1]=KB_GROUP_STRIPES;}if(strcmp(f->setup,"rules-early-eight")==0)match.shot_number=2;if(!kb_match_begin_shot(&match,f->called_pocket))return false;
      if(strcmp(f->setup,"rules-bih")==0){double xy[KB_BALL_COUNT][2]={{0}};xy[1][0]=.2;qualitative=kb_ball_in_hand_position_valid(0,0,.028575,.635,1.27,xy,2)&&!kb_ball_in_hand_position_valid(.2,0,.028575,.635,1.27,xy,2);match.phase=KB_PHASE_BALL_IN_HAND;if(!kb_match_place_cue_ball(&match))return false;}
      else{uint8_t first=strcmp(f->setup,"rules-wrong-first")==0?10u:strcmp(f->setup,"rules-early-eight")==0?8u:3u;kb_journal_event contact={1,0,KB_JOURNAL_EVENT_BALL_CONTACT,0,first};if(!kb_match_record_event(&match,contact))return false;if(strcmp(f->setup,"rules-no-rail")!=0){kb_journal_event next={2,0,strcmp(f->setup,"rules-group-assignment")==0||strcmp(f->setup,"rules-early-eight")==0?KB_JOURNAL_EVENT_POCKET:KB_JOURNAL_EVENT_CUSHION,first,strcmp(f->setup,"rules-early-eight")==0?f->called_pocket:0};if(!kb_match_record_event(&match,next))return false;}if(!kb_match_finish_shot(&match))return false;}}
    else if(strcmp(f->setup,"jaw-rattle")==0||strcmp(f->setup,"clean-pocket")==0||strcmp(f->setup,"simultaneous-order")==0){kb_physics_profile p=fixture_profile(f);double r=p.ball_radius;kb_physics_world_init(&world,&p);aim_match(&match,f->seed);if(strcmp(f->setup,"jaw-rattle")==0){kb_table_jaw jaw;if(!kb_table_cushion_jaw(5,p.table_half_width,p.table_half_length,p.pocket_radius,&jaw))return false;kb_physics_ball_set(&world,3,(kb_vec3){jaw.x+.15,jaw.y,r});world.balls[3].linear_velocity.x=-3;for(unsigned i=0;i<30&&world.balls[3].active;++i)if(!kb_physics_step(&world))return false;qualitative=world.balls[3].active&&!world.balls[3].pocketed&&world.balls[3].linear_velocity.x>0;}else if(strcmp(f->setup,"clean-pocket")==0){kb_physics_ball_set(&world,5,(kb_vec3){.40,-.012,r});world.balls[5].linear_velocity=(kb_vec3){1.5,.04,0};for(unsigned i=0;i<80&&world.balls[5].active;++i)if(!kb_physics_step(&world))return false;qualitative=world.balls[5].pocketed;}else{kb_physics_ball_set(&world,0,(kb_vec3){-.06,0,r});kb_physics_ball_set(&world,1,(kb_vec3){0,0,r});kb_physics_ball_set(&world,2,(kb_vec3){.06,0,r});world.balls[0].linear_velocity.x=1;world.balls[2].linear_velocity.x=-1;if(!kb_physics_step(&world))return false;qualitative=world.event_count>=2&&world.events[0].ball_a==0&&world.events[1].ball_a==1;}}
    else if(!setup(f,&world,&match)||!kb_game_apply_called_shot(&world,&match,&f->command,f->called_pocket)||
            !kb_game_simulate_until_sleep(&world,&match,MAX_TICKS))return false;
    for(uint16_t i=0;i<match.journal.event_count;++i){uint8_t kind=match.journal.events[i].kind;if(kind==KB_JOURNAL_EVENT_BALL_CONTACT)++contacts;else if(kind==KB_JOURNAL_EVENT_CUSHION)++cushions;else if(kind==KB_JOURNAL_EVENT_POCKET)++pockets;}
    uint64_t hash=kb_game_authority_hash(&world,&match);
    if(report)printf("%s hash=%016" PRIx64 " foul=%u first=%u mask=%04x game=%u winner=%u contacts=%u cushions=%u pockets=%u cue=(%.9f,%.9f)\n",f->name,hash,(unsigned)match.last_resolution.foul,(unsigned)match.journal.first_object,match.last_resolution.pocketed_mask,match.last_resolution.game_over?1u:0u,(unsigned)match.last_resolution.winner,contacts,cushions,pockets,world.balls[0].position.x,world.balls[0].position.y);
    if(!qualitative)return false;
    if(strcmp(f->setup,"combination")==0)qualitative=world.balls[2].position.y>0.01;
    else if(strcmp(f->setup,"grazing")==0)qualitative=fabs(world.balls[1].position.x)>0.01;
    else if(strcmp(f->setup,"side-spin-cushion")==0)qualitative=fabs(world.balls[0].position.y-.20)>0.10;
    return qualitative&&hash==f->final_hash&&match.last_resolution.foul==f->expected_foul&&
      match.journal.first_object==f->expected_first&&match.last_resolution.pocketed_mask==f->expected_pocketed&&
      match.last_resolution.game_over==f->expected_game_over&&match.last_resolution.winner==f->expected_winner&&
      contacts>=f->minimum_contacts&&cushions>=f->minimum_cushions&&pockets>=f->minimum_pockets&&
      world.balls[0].position.x>=f->cue_x_min&&world.balls[0].position.x<=f->cue_x_max;
}

int main(void){static const char*names[]={"straight-stop","straight-follow","straight-draw","grazing","combination","side-spin-cushion","legal-break","scratch","called-eight-finish","untouched-rack","illegal-break","jaw-rattle","clean-pocket","group-assignment","wrong-first","no-rail","bih-reject-accept","early-eight-loss","simultaneous-order"};
    /* tests/fixtures holds the reviewed physics-v1 set; tests/fixtures/v2 and v3 the same scenarios under those profiles. */
    static const char*sets[]={"tests/fixtures","tests/fixtures/v2","tests/fixtures/v3"};unsigned failed=0;
    for(size_t k=0;k<sizeof sets/sizeof sets[0];++k)for(size_t i=0;i<FIXTURE_COUNT;++i){char path[160];fixture f;assert(snprintf(path,sizeof path,"%s/%s.kbs",sets[k],names[i])>0);if(!load_fixture(path,&f)||!run(&f,true)){fprintf(stderr,"scenario failed: %s\n",path);++failed;}}
    if(failed){fprintf(stderr,"%u scenario fixtures failed\n",failed);return 1;}puts("scenario fixtures passed (physics v1, v2 and v3)");return 0;}
