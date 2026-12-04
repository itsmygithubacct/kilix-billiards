#include "kb_match.h"
#include "kb_game.h"
#include "kb_table.h"
#include "kb_content.h"
#include "kb_profile.h"
#include "kb_aim.h"
#include "kb_game_record.h"

#include <math.h>
#include <string.h>

#define REPLAY_FORMAT_VERSION 2u
#define RECORD_SIZE KB_REPLAY_RECORD_SIZE
static void put16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p, uint32_t v) { for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i)); }
static void put64(uint8_t *p, uint64_t v) { for (unsigned i=0;i<8;i++) p[i]=(uint8_t)(v>>(8*i)); }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0]|((uint16_t)p[1]<<8)); }
static uint32_t get32(const uint8_t *p) { uint32_t v=0; for(unsigned i=0;i<4;i++)v|=(uint32_t)p[i]<<(8*i); return v; }
static uint64_t get64(const uint8_t *p) { uint64_t v=0; for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(8*i); return v; }
static void put_double(uint8_t *p,double value){uint64_t bits=0;memcpy(&bits,&value,sizeof bits);put64(p,bits);}
static double get_double(const uint8_t *p){uint64_t bits=get64(p);double value=0;memcpy(&value,&bits,sizeof value);return value;}
static void hash_byte(uint64_t *h, uint8_t b) { *h ^= b; *h *= UINT64_C(1099511628211); }
static void hash64(uint64_t *h, uint64_t v) { for(unsigned i=0;i<8;i++)hash_byte(h,(uint8_t)(v>>(8*i))); }

uint64_t kb_match_hash(const kb_match *m) {
    if (!m) return 0;
    uint64_t h=UINT64_C(14695981039346656037);
    hash64(&h,(uint64_t)m->phase); hash64(&h,(uint64_t)m->paused_phase); hash64(&h,m->current_player); hash64(&h,m->group[0]); hash64(&h,m->group[1]);
    hash64(&h,m->pocketed_mask); hash64(&h,m->shot_number); hash64(&h,m->authority_tick); hash64(&h,m->rack_seed);
    hash64(&h,m->last_resolution.foul); hash64(&h,m->last_resolution.legal); hash64(&h,m->last_resolution.continue_turn);
    hash64(&h,m->last_resolution.ball_in_hand); hash64(&h,m->last_resolution.game_over); hash64(&h,m->last_resolution.winner);
    return h;
}
bool kb_replay_header_valid(const kb_replay_header*h){return h&&h->physics_hash&&h->rules_hash&&h->table_hash&&h->compatibility_id==kb_content_compatibility_id(h->physics_hash,h->rules_hash,h->table_hash);}
bool kb_replay_record_valid(const kb_replay_record*x){if(!x||!kb_shot_command_valid(&x->command,12000)||(x->called_pocket!=UINT8_MAX&&x->called_pocket>=KB_POCKET_COUNT)||!isfinite(x->cue_x)||!isfinite(x->cue_y)||(!x->has_cue_placement&&(x->cue_x!=0||x->cue_y!=0))||!x->pre_hash||!x->post_hash||x->resolution.foul>KB_FOUL_INVALID_AUTHORITY||x->resolution.assigned_group>KB_GROUP_STRIPES||x->resolution.legal!=(x->resolution.foul==KB_FOUL_NONE)||(x->resolution.ball_in_hand&&x->resolution.legal))return false;if(x->resolution.game_over)return x->resolution.winner<=1&&!x->resolution.continue_turn;return x->resolution.winner==UINT8_MAX;}
bool kb_replay_append(kb_replay *r,const kb_replay_record *x){if(!r||!kb_replay_header_valid(&r->header)||r->count>=KB_MAX_REPLAY_SHOTS||!kb_replay_record_valid(x))return false;r->records[r->count++]=*x;return true;}
size_t kb_replay_encoded_size(const kb_replay *r){if(!r||r->count>KB_MAX_REPLAY_SHOTS||!kb_replay_header_valid(&r->header))return 0;for(uint32_t i=0;i<r->count;++i)if(!kb_replay_record_valid(&r->records[i]))return 0;return KB_REPLAY_HEADER_SIZE+(size_t)r->count*RECORD_SIZE;}
bool kb_replay_encode(const kb_replay *r,uint8_t *d,size_t cap,size_t *written){
    size_t n=kb_replay_encoded_size(r); if(!n||!d||cap<n)return false; memcpy(d,"KBRPLY1\0",8);put32(d+8,REPLAY_FORMAT_VERSION);put32(d+12,r->count);
    put64(d+16,r->header.compatibility_id);put64(d+24,r->header.physics_hash);put64(d+32,r->header.rules_hash);put64(d+40,r->header.table_hash);put64(d+48,r->header.rack_seed);
    uint8_t *p=d+KB_REPLAY_HEADER_SIZE; for(uint32_t i=0;i<r->count;i++,p+=RECORD_SIZE){const kb_replay_record*x=&r->records[i];
      put16(p,x->command.aim_turns);put16(p+2,x->command.power);put16(p+4,(uint16_t)x->command.tip_x);put16(p+6,(uint16_t)x->command.tip_y);put16(p+8,x->command.elevation);
      p[10]=x->called_pocket;p[11]=(uint8_t)x->has_cue_placement;put_double(p+12,x->cue_x);put_double(p+20,x->cue_y);
      put64(p+28,x->pre_hash);put64(p+36,x->post_hash);p[44]=(uint8_t)x->resolution.foul;p[45]=x->resolution.legal;p[46]=x->resolution.continue_turn;p[47]=x->resolution.ball_in_hand;p[48]=x->resolution.game_over;p[49]=x->resolution.winner;p[50]=(uint8_t)x->resolution.assigned_group;put16(p+51,x->resolution.pocketed_mask);memset(p+53,0,5);}
    if(written)*written=n;
    return true;}
bool kb_replay_decode(const uint8_t*s,size_t n,kb_replay*r){if(!s||!r||n<KB_REPLAY_HEADER_SIZE||memcmp(s,"KBRPLY1\0",8)||get32(s+8)!=REPLAY_FORMAT_VERSION)return false;uint32_t c=get32(s+12);if(c>KB_MAX_REPLAY_SHOTS||n!=KB_REPLAY_HEADER_SIZE+(size_t)c*RECORD_SIZE)return false;
 kb_replay decoded;memset(&decoded,0,sizeof(decoded));decoded.count=c;decoded.header.compatibility_id=get64(s+16);decoded.header.physics_hash=get64(s+24);decoded.header.rules_hash=get64(s+32);decoded.header.table_hash=get64(s+40);decoded.header.rack_seed=get64(s+48);
 const uint8_t*p=s+KB_REPLAY_HEADER_SIZE;for(uint32_t i=0;i<c;i++,p+=RECORD_SIZE){kb_replay_record*x=&decoded.records[i];x->command.aim_turns=get16(p);x->command.power=get16(p+2);x->command.tip_x=(int16_t)get16(p+4);x->command.tip_y=(int16_t)get16(p+6);x->command.elevation=get16(p+8);x->called_pocket=p[10];if(p[11]>1)return false;x->has_cue_placement=p[11]!=0;x->cue_x=get_double(p+12);x->cue_y=get_double(p+20);x->pre_hash=get64(p+28);x->post_hash=get64(p+36);if(p[45]>1||p[46]>1||p[47]>1||p[48]>1)return false;x->resolution.foul=(kb_foul)p[44];x->resolution.legal=p[45]!=0;x->resolution.continue_turn=p[46]!=0;x->resolution.ball_in_hand=p[47]!=0;x->resolution.game_over=p[48]!=0;x->resolution.winner=p[49];x->resolution.assigned_group=(kb_group)p[50];x->resolution.pocketed_mask=get16(p+51);for(unsigned z=53;z<58;z++)if(p[z])return false;if(!kb_replay_record_valid(x))return false;}if(!kb_replay_header_valid(&decoded.header))return false;*r=decoded;return true;}

uint64_t kb_game_authority_hash(const kb_physics_world*w,const kb_match*m){uint64_t h=UINT64_C(1469598103934665603),values[2]={kb_physics_hash(w),kb_match_hash(m)};if(!values[0]||!values[1])return 0;for(unsigned k=0;k<2;++k)for(unsigned i=0;i<8;++i)hash_byte(&h,(uint8_t)(values[k]>>(8*i)));return h;}
static bool content_valid(const kb_runtime_content*c){return c&&kb_physics_profile_valid(&c->physics)&&kb_rules_manifest_v1_matches_canonical(&c->rules_manifest)&&kb_table_manifest_v1_matches_canonical(&c->table_manifest)&&c->physics_id==kb_physics_profile_hash(&c->physics)&&c->rules_id==kb_rules_manifest_v1_identity(&c->rules_manifest)&&c->table_id==kb_table_manifest_v1_identity(&c->table_manifest)&&c->compatibility_id==kb_content_compatibility_id(c->physics_id,c->rules_id,c->table_id);}
static kb_runtime_content default_content(void){return kb_runtime_content_canonical(KB_PHYSICS_PROFILE_VERSION);}
uint64_t kb_game_authority_hash_content(const kb_physics_world*w,const kb_match*m,const kb_runtime_content*c){uint64_t state=kb_game_authority_hash(w,m),h=UINT64_C(1469598103934665603);if(!state||!content_valid(c)||kb_physics_profile_hash(&w->profile)!=c->physics_id)return 0;hash64(&h,UINT64_C(0x4b42415554480001));hash64(&h,c->compatibility_id);hash64(&h,c->physics_id);hash64(&h,c->rules_id);hash64(&h,c->table_id);hash64(&h,state);return h;}
bool kb_game_replay_init_content(kb_replay*r,uint64_t seed,const kb_runtime_content*c){if(!r||!content_valid(c))return false;memset(r,0,sizeof *r);r->header=(kb_replay_header){c->compatibility_id,c->physics_id,c->rules_id,c->table_id,seed};return true;}
void kb_game_replay_init(kb_replay*r,uint64_t seed){kb_runtime_content c=default_content();if(r)(void)kb_game_replay_init_content(r,seed,&c);}
static bool header_matches(const kb_replay_header*h,const kb_runtime_content*c){return kb_replay_header_valid(h)&&content_valid(c)&&h->compatibility_id==c->compatibility_id&&h->physics_hash==c->physics_id&&h->rules_hash==c->rules_id&&h->table_hash==c->table_id;}
static bool resolution_equal(const kb_shot_resolution*a,const kb_shot_resolution*b){return a->foul==b->foul&&a->legal==b->legal&&a->continue_turn==b->continue_turn&&a->ball_in_hand==b->ball_in_hand&&a->game_over==b->game_over&&a->winner==b->winner&&a->assigned_group==b->assigned_group&&a->pocketed_mask==b->pocketed_mask;}
static bool cue_placement_valid(const kb_physics_world*w,double x,double y){double xy[KB_BALL_COUNT][2]={{0}};uint16_t active=0;for(uint8_t id=1;id<KB_BALL_COUNT;++id)if(w->balls[id].active&&!w->balls[id].pocketed){xy[id][0]=w->balls[id].position.x;xy[id][1]=w->balls[id].position.y;active|=(uint16_t)(UINT16_C(1)<<id);}return kb_ball_in_hand_position_valid(x,y,w->profile.ball_radius,w->profile.table_half_width,w->profile.table_half_length,xy,active);}
static bool prepare_placement(kb_physics_world*w,kb_match*m,const kb_replay_record*x){if(m->phase!=KB_PHASE_BALL_IN_HAND)return !x->has_cue_placement;if(!x->has_cue_placement||!cue_placement_valid(w,x->cue_x,x->cue_y))return false;kb_physics_ball_set(w,0,(kb_vec3){x->cue_x,x->cue_y,w->profile.ball_radius});return kb_match_place_cue_ball(m);}
bool kb_game_replay_record_shot_content(kb_replay*r,kb_physics_world*w,kb_match*m,const kb_shot_command_v1*c,uint8_t called,const kb_runtime_content*content,uint32_t max_ticks){kb_replay_record x={0};if(!r||!w||!m||!c||!header_matches(&r->header,content)||r->header.rack_seed!=m->rack_seed||r->count>=KB_MAX_REPLAY_SHOTS)return false;x.command=*c;x.called_pocket=called;if(m->phase==KB_PHASE_BALL_IN_HAND||(m->phase==KB_PHASE_AIM&&m->shot_number>0&&m->last_resolution.ball_in_hand)){x.has_cue_placement=true;x.cue_x=w->balls[0].position.x;x.cue_y=w->balls[0].position.y;if(m->phase==KB_PHASE_BALL_IN_HAND){if(!prepare_placement(w,m,&x))return false;}else if(!cue_placement_valid(w,x.cue_x,x.cue_y))return false;}x.pre_hash=kb_game_authority_hash_content(w,m,content);if(!x.pre_hash||!kb_game_apply_called_shot(w,m,c,called)||!kb_game_simulate_until_sleep(w,m,max_ticks))return false;x.post_hash=kb_game_authority_hash_content(w,m,content);x.resolution=m->last_resolution;return x.post_hash&&kb_replay_append(r,&x);}
bool kb_game_replay_record_shot(kb_replay*r,kb_physics_world*w,kb_match*m,const kb_shot_command_v1*c,uint8_t called,uint32_t max_ticks){kb_runtime_content content=default_content();return kb_game_replay_record_shot_content(r,w,m,c,called,&content,max_ticks);}
bool kb_game_replay_verify_content(const kb_replay*r,const kb_runtime_content*c,kb_physics_world*outw,kb_match*outm,uint32_t max_ticks,uint32_t*failed){kb_physics_world w;kb_match m;if(failed)*failed=UINT32_MAX;if(!r||!header_matches(&r->header,c)||r->count>KB_MAX_REPLAY_SHOTS||!kb_game_begin_profile(&w,&m,r->header.rack_seed,&c->physics))return false;for(uint32_t i=0;i<r->count;++i){const kb_replay_record*x=&r->records[i];if(!kb_replay_record_valid(x)||!prepare_placement(&w,&m,x)||kb_game_authority_hash_content(&w,&m,c)!=x->pre_hash||!kb_game_apply_called_shot(&w,&m,&x->command,x->called_pocket)||!kb_game_simulate_until_sleep(&w,&m,max_ticks)||kb_game_authority_hash_content(&w,&m,c)!=x->post_hash||!resolution_equal(&m.last_resolution,&x->resolution)){if(failed)*failed=i;return false;}}if(outw)*outw=w;if(outm)*outm=m;return true;}
bool kb_game_replay_verify(const kb_replay*r,kb_physics_world*outw,kb_match*outm,uint32_t max_ticks,uint32_t*failed){kb_runtime_content c=default_content();return kb_game_replay_verify_content(r,&c,outw,outm,max_ticks,failed);}

/* --- whole-game records (kb_game_record.h) ------------------------------ */

#define GAME_RECORD_VERSION 1u
static const uint8_t game_record_magic[8] = {'K', 'B', 'G', 'A', 'M', 'E', '1', 0};

uint64_t kb_game_record_state_hash(const kb_physics_world *w, const kb_pool_state *s)
{
    uint64_t world = kb_physics_hash(w), h = UINT64_C(1469598103934665603);
    if (!world || !s) return 0;
    hash64(&h, UINT64_C(0x4b4247414d450001));
    hash64(&h, world);
    hash64(&h, (uint64_t)s->type); hash64(&h, (uint64_t)s->phase); hash64(&h, s->player); hash64(&h, s->players);
    hash64(&h, (uint64_t)s->group[0]); hash64(&h, (uint64_t)s->group[1]); hash64(&h, s->kitchen);
    hash64(&h, s->fouls[0]); hash64(&h, s->fouls[1]); hash64(&h, s->winner); hash64(&h, s->shot_number);
    hash64(&h, s->visits[0]); hash64(&h, s->visits[1]); hash64(&h, s->pocketed);
    return h;
}

bool kb_game_record_begin(kb_game_record *r, kb_game_type type, uint64_t seed, uint8_t breaker,
                          const kb_physics_profile *profile)
{
    uint64_t id = kb_physics_profile_hash(profile);
    if (!r || !id || (type != KB_GAME_EIGHT_BALL && type != KB_GAME_NINE_BALL) || breaker > 1) return false;
    r->physics_id = id;
    r->rack_seed = seed;
    r->type = (uint8_t)type;
    r->breaker = breaker;
    r->count = 0;
    return true;
}

static bool game_shot_valid(const kb_game_record_shot *x)
{
    return isfinite(x->angle) && isfinite(x->power) && isfinite(x->tip_x) && isfinite(x->tip_y) &&
           isfinite(x->elevation) && isfinite(x->cue_x) && isfinite(x->cue_y) && fabs(x->angle) < 1e6 &&
           x->power >= 0.0 && x->power <= 1.0 && fabs(x->tip_x) <= 1.0 && fabs(x->tip_y) <= 1.0 &&
           x->elevation >= 0.0 && x->elevation <= 1.6 &&
           (x->called_pocket == KB_POOL_NO_POCKET || x->called_pocket < KB_POCKET_COUNT) &&
           (x->placed || (x->cue_x == 0.0 && x->cue_y == 0.0)) && x->ticks > 0 &&
           x->ticks <= KB_PHYSICS_HZ * 60u && x->foul <= KB_POOL_FOUL_ILLEGAL_BREAK &&
           (x->game_over ? x->winner <= 1 && !x->continue_turn : x->winner == KB_POOL_NO_PLAYER) &&
           (x->scored & 1u) == 0 && x->state_hash != 0;
}

bool kb_game_record_add(kb_game_record *r, const kb_game_record_shot *x)
{
    if (!r || !x || r->count >= KB_GAME_RECORD_MAX_SHOTS || kb_game_record_finished(r) || !game_shot_valid(x))
        return false;
    r->shots[r->count++] = *x;
    return true;
}

bool kb_game_record_finished(const kb_game_record *r)
{
    return r && r->count > 0 && r->shots[r->count - 1].game_over;
}

static bool game_header_valid(const kb_game_record *r)
{
    return r && r->physics_id && (r->type == KB_GAME_EIGHT_BALL || r->type == KB_GAME_NINE_BALL) &&
           r->breaker <= 1 && r->count <= KB_GAME_RECORD_MAX_SHOTS;
}

size_t kb_game_record_encoded_size(const kb_game_record *r)
{
    if (!game_header_valid(r)) return 0;
    for (uint32_t i = 0; i < r->count; ++i)
        if (!game_shot_valid(&r->shots[i]) || (r->shots[i].game_over && i + 1 != r->count)) return 0;
    return KB_GAME_RECORD_HEADER_SIZE + (size_t)r->count * KB_GAME_RECORD_SHOT_SIZE;
}

bool kb_game_record_encode(const kb_game_record *r, uint8_t *d, size_t cap, size_t *written)
{
    size_t n = kb_game_record_encoded_size(r);
    if (written) *written = 0;
    if (!n || !d || cap < n) return false;
    memset(d, 0, KB_GAME_RECORD_HEADER_SIZE);
    memcpy(d, game_record_magic, 8);
    put32(d + 8, GAME_RECORD_VERSION);
    put32(d + 12, r->count);
    put64(d + 16, r->physics_id);
    put64(d + 24, r->rack_seed);
    d[32] = r->type;
    d[33] = r->breaker;
    uint8_t *p = d + KB_GAME_RECORD_HEADER_SIZE;
    for (uint32_t i = 0; i < r->count; ++i, p += KB_GAME_RECORD_SHOT_SIZE) {
        const kb_game_record_shot *x = &r->shots[i];
        put_double(p, x->angle); put_double(p + 8, x->power); put_double(p + 16, x->tip_x);
        put_double(p + 24, x->tip_y); put_double(p + 32, x->elevation);
        put_double(p + 40, x->cue_x); put_double(p + 48, x->cue_y);
        put32(p + 56, x->ticks);
        put64(p + 60, x->state_hash);
        p[68] = x->called_pocket;
        p[69] = (uint8_t)((x->placed ? 1u : 0u) | (x->is_break ? 2u : 0u) | (x->continue_turn ? 4u : 0u) |
                          (x->game_over ? 8u : 0u));
        p[70] = x->winner;
        p[71] = x->foul;
        put16(p + 72, x->scored);
        p[74] = p[75] = 0;
    }
    if (written) *written = n;
    return true;
}

bool kb_game_record_is_encoded(const uint8_t *s, size_t n)
{
    return s && n >= 8 && memcmp(s, game_record_magic, 8) == 0;
}

bool kb_game_record_decode(const uint8_t *s, size_t n, kb_game_record *out)
{
    static kb_game_record t;
    if (!out || !kb_game_record_is_encoded(s, n) || n < KB_GAME_RECORD_HEADER_SIZE ||
        get32(s + 8) != GAME_RECORD_VERSION)
        return false;
    uint32_t count = get32(s + 12);
    if (count > KB_GAME_RECORD_MAX_SHOTS || n != KB_GAME_RECORD_HEADER_SIZE + (size_t)count * KB_GAME_RECORD_SHOT_SIZE)
        return false;
    for (unsigned z = 34; z < KB_GAME_RECORD_HEADER_SIZE; ++z)
        if (s[z]) return false;
    memset(&t, 0, sizeof t);
    t.count = count;
    t.physics_id = get64(s + 16);
    t.rack_seed = get64(s + 24);
    t.type = s[32];
    t.breaker = s[33];
    if (!game_header_valid(&t)) return false;
    const uint8_t *p = s + KB_GAME_RECORD_HEADER_SIZE;
    for (uint32_t i = 0; i < count; ++i, p += KB_GAME_RECORD_SHOT_SIZE) {
        kb_game_record_shot *x = &t.shots[i];
        if (p[69] > 15u || p[74] || p[75]) return false;
        x->angle = get_double(p); x->power = get_double(p + 8); x->tip_x = get_double(p + 16);
        x->tip_y = get_double(p + 24); x->elevation = get_double(p + 32);
        x->cue_x = get_double(p + 40); x->cue_y = get_double(p + 48);
        x->ticks = get32(p + 56);
        x->state_hash = get64(p + 60);
        x->called_pocket = p[68];
        x->placed = (p[69] & 1u) != 0;
        x->is_break = (p[69] & 2u) != 0;
        x->continue_turn = (p[69] & 4u) != 0;
        x->game_over = (p[69] & 8u) != 0;
        x->winner = p[70];
        x->foul = p[71];
        x->scored = get16(p + 72);
        if (!game_shot_valid(x) || (x->game_over && i + 1 != count)) return false;
    }
    *out = t;
    return true;
}

bool kb_game_record_rack(const kb_game_record *r, const kb_physics_profile *profile, kb_physics_world *w,
                         kb_pool_state *st)
{
    if (!game_header_valid(r) || !w || !st || kb_physics_profile_hash(profile) != r->physics_id) return false;
    kb_physics_profile copy = *profile;
    kb_physics_world_init(w, &copy);
    kb_pool_init(st, (kb_game_type)r->type);
    kb_pool_rack(w, (kb_game_type)r->type, r->rack_seed);
    st->player = r->breaker;
    return true;
}

bool kb_game_record_play_shot(const kb_game_record_shot *x, kb_physics_world *w, kb_pool_state *st)
{
    kb_pool_shot rec;
    kb_pool_result res;
    if (!x || !w || !st || !game_shot_valid(x) || st->phase == KB_POOL_GAME_OVER) return false;
    /* The session leaves ball in hand once the cue ball is down. */
    if (st->phase == KB_POOL_BALL_IN_HAND) st->phase = KB_POOL_AIM;
    if (x->placed) {
        double hw = w->profile.table_half_width, hl = w->profile.table_half_length;
        if (fabs(x->cue_x) >= hw || fabs(x->cue_y) >= hl) return false;
        kb_physics_ball_set(w, 0, (kb_vec3){x->cue_x, x->cue_y, 0});
    }
    if (!w->balls[0].active || w->balls[0].pocketed) return false;
    kb_pool_shot_begin(&rec, st, w, x->called_pocket);
    if (rec.is_break != x->is_break) return false;
    double power = x->power < 0.02 ? 0.02 : x->power;
    if (!(rec.is_break ? kb_strike_break : kb_strike)(w, x->angle, power, x->tip_x, x->tip_y, x->elevation))
        return false;
    for (uint32_t t = 0; t < x->ticks; ++t)
        if (kb_physics_step(w)) kb_pool_shot_record(&rec, w);
    if (!kb_pool_resolve(st, &rec, &res)) return false;
    if (res.respot_ball != KB_POOL_NO_BALL) (void)kb_pool_spot_ball(w, res.respot_ball);
    return (uint8_t)res.foul == x->foul && res.continue_turn == x->continue_turn && res.game_over == x->game_over &&
           res.winner == x->winner && res.scored == x->scored && kb_game_record_state_hash(w, st) == x->state_hash;
}

bool kb_game_record_verify(const kb_game_record *r, const kb_physics_profile *profile, kb_physics_world *out_world,
                           kb_pool_state *out_state, uint32_t *failed)
{
    static kb_physics_world w;
    kb_pool_state st;
    if (failed) *failed = UINT32_MAX;
    if (!kb_game_record_rack(r, profile, &w, &st)) return false;
    for (uint32_t i = 0; i < r->count; ++i)
        if (!kb_game_record_play_shot(&r->shots[i], &w, &st)) {
            if (failed) *failed = i;
            return false;
        }
    if (out_world) *out_world = w;
    if (out_state) *out_state = st;
    return true;
}
