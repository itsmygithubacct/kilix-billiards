#ifndef KB_GAME_H
#define KB_GAME_H

#include "kb_match.h"
#include "kb_physics.h"
#include "kb_content.h"
#include "kb_notice.h"

#include <stdbool.h>
#include <stdint.h>

bool kb_game_begin(kb_physics_world *world, kb_match *match, uint64_t seed);
bool kb_game_begin_profile(kb_physics_world *world, kb_match *match,
                           uint64_t seed,const kb_physics_profile *profile);
bool kb_game_apply_shot(kb_physics_world *world, kb_match *match,
                        const kb_shot_command_v1 *command);
bool kb_game_apply_called_shot(kb_physics_world *world, kb_match *match,
                               const kb_shot_command_v1 *command,
                               uint8_t called_pocket);
bool kb_game_forward_events(kb_physics_world *world, kb_match *match);
bool kb_game_simulate_until_sleep(kb_physics_world *world, kb_match *match,
                                  uint32_t max_ticks);
uint64_t kb_game_authority_hash(const kb_physics_world *world,
                                const kb_match *match);
uint64_t kb_game_authority_hash_content(const kb_physics_world *world,
                                        const kb_match *match,
                                        const kb_runtime_content *content);
void kb_game_replay_init(kb_replay *replay, uint64_t rack_seed);
bool kb_game_replay_init_content(kb_replay *replay,uint64_t rack_seed,
                                 const kb_runtime_content *content);
bool kb_game_replay_record_shot(kb_replay *replay, kb_physics_world *world,
                                kb_match *match,
                                const kb_shot_command_v1 *command,
                                uint8_t called_pocket, uint32_t max_ticks);
bool kb_game_replay_record_shot_content(kb_replay *replay,
                                        kb_physics_world *world,
                                        kb_match *match,
                                        const kb_shot_command_v1 *command,
                                        uint8_t called_pocket,
                                        const kb_runtime_content *content,
                                        uint32_t max_ticks);
bool kb_game_replay_verify(const kb_replay *replay,
                           kb_physics_world *final_world,
                           kb_match *final_match, uint32_t max_ticks,
                           uint32_t *failed_record);
bool kb_game_replay_verify_content(const kb_replay *replay,
                                   const kb_runtime_content *content,
                                   kb_physics_world *final_world,
                                   kb_match *final_match,uint32_t max_ticks,
                                   uint32_t *failed_record);
int kb_terminal_run(bool practice);
int kb_terminal_run_profile(bool practice,const kb_physics_profile *profile);
int kb_terminal_run_content(bool practice,const kb_runtime_content *content);
int kb_terminal_run_content_notice(bool practice,
                                   const kb_runtime_content *content,
                                   kb_notice_code initial_notice);
struct kb_session_options;
/* Runs the full game (title, menus, matches) in the terminal. */
int kb_terminal_run_session(const struct kb_session_options *options);

#endif
