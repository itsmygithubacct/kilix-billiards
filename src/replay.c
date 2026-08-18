#include "kb_match.h"

#include <string.h>

#define RECORD_SIZE 41u
static void put16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p, uint32_t v) { for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i)); }
static void put64(uint8_t *p, uint64_t v) { for (unsigned i=0;i<8;i++) p[i]=(uint8_t)(v>>(8*i)); }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0]|((uint16_t)p[1]<<8)); }
static uint32_t get32(const uint8_t *p) { uint32_t v=0; for(unsigned i=0;i<4;i++)v|=(uint32_t)p[i]<<(8*i); return v; }
static uint64_t get64(const uint8_t *p) { uint64_t v=0; for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(8*i); return v; }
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
bool kb_replay_append(kb_replay *r,const kb_replay_record *x){if(!r||!x||r->count>=KB_MAX_REPLAY_SHOTS||!kb_shot_command_valid(&x->command,UINT16_MAX))return false;r->records[r->count++]=*x;return true;}
size_t kb_replay_encoded_size(const kb_replay *r){return !r||r->count>KB_MAX_REPLAY_SHOTS?0:KB_REPLAY_HEADER_SIZE+(size_t)r->count*RECORD_SIZE;}
bool kb_replay_encode(const kb_replay *r,uint8_t *d,size_t cap,size_t *written){
    size_t n=kb_replay_encoded_size(r); if(!n||!d||cap<n)return false; memcpy(d,"KBRPLY1\0",8);put32(d+8,1);put32(d+12,r->count);
    put64(d+16,r->header.compatibility_id);put64(d+24,r->header.physics_hash);put64(d+32,r->header.rules_hash);put64(d+40,r->header.table_hash);put64(d+48,r->header.rack_seed);
    uint8_t *p=d+KB_REPLAY_HEADER_SIZE; for(uint32_t i=0;i<r->count;i++,p+=RECORD_SIZE){const kb_replay_record*x=&r->records[i];
      put16(p,x->command.aim_turns);put16(p+2,x->command.power);put16(p+4,(uint16_t)x->command.tip_x);put16(p+6,(uint16_t)x->command.tip_y);put16(p+8,x->command.elevation);
      put64(p+10,x->pre_hash);put64(p+18,x->post_hash);p[26]=(uint8_t)x->resolution.foul;p[27]=x->resolution.legal;p[28]=x->resolution.continue_turn;p[29]=x->resolution.ball_in_hand;p[30]=x->resolution.game_over;p[31]=x->resolution.winner;p[32]=(uint8_t)x->resolution.assigned_group;put16(p+33,x->resolution.pocketed_mask);memset(p+35,0,6);}
    if(written)*written=n;
    return true;}
bool kb_replay_decode(const uint8_t*s,size_t n,kb_replay*r){if(!s||!r||n<KB_REPLAY_HEADER_SIZE||memcmp(s,"KBRPLY1\0",8)||get32(s+8)!=1)return false;uint32_t c=get32(s+12);if(c>KB_MAX_REPLAY_SHOTS||n!=KB_REPLAY_HEADER_SIZE+(size_t)c*RECORD_SIZE)return false;
 kb_replay decoded;memset(&decoded,0,sizeof(decoded));decoded.count=c;decoded.header.compatibility_id=get64(s+16);decoded.header.physics_hash=get64(s+24);decoded.header.rules_hash=get64(s+32);decoded.header.table_hash=get64(s+40);decoded.header.rack_seed=get64(s+48);
 const uint8_t*p=s+KB_REPLAY_HEADER_SIZE;for(uint32_t i=0;i<c;i++,p+=RECORD_SIZE){kb_replay_record*x=&decoded.records[i];x->command.aim_turns=get16(p);x->command.power=get16(p+2);x->command.tip_x=(int16_t)get16(p+4);x->command.tip_y=(int16_t)get16(p+6);x->command.elevation=get16(p+8);x->pre_hash=get64(p+10);x->post_hash=get64(p+18);if(p[26]>KB_FOUL_INVALID_AUTHORITY||p[27]>1||p[28]>1||p[29]>1||p[30]>1||p[32]>KB_GROUP_STRIPES||!kb_shot_command_valid(&x->command,UINT16_MAX))return false;x->resolution.foul=(kb_foul)p[26];x->resolution.legal=p[27];x->resolution.continue_turn=p[28];x->resolution.ball_in_hand=p[29];x->resolution.game_over=p[30];x->resolution.winner=p[31];x->resolution.assigned_group=(kb_group)p[32];x->resolution.pocketed_mask=get16(p+33);for(unsigned z=35;z<41;z++)if(p[z])return false;}*r=decoded;return true;}
