#ifndef KB_GAME_H
#define KB_GAME_H

#include "kb_match.h"
#include "kb_physics.h"

#include <stdbool.h>
#include <stdint.h>

bool kb_game_begin(kb_physics_world *world, kb_match *match, uint64_t seed);
bool kb_game_apply_shot(kb_physics_world *world, kb_match *match,
                        const kb_shot_command_v1 *command);
bool kb_game_apply_called_shot(kb_physics_world *world, kb_match *match,
                               const kb_shot_command_v1 *command,
                               uint8_t called_pocket);
bool kb_game_forward_events(kb_physics_world *world, kb_match *match);
bool kb_game_simulate_until_sleep(kb_physics_world *world, kb_match *match,
                                  uint32_t max_ticks);
int kb_terminal_run(bool practice);

#endif
