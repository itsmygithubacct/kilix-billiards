#ifndef KB_AUDIO_RUNTIME_H
#define KB_AUDIO_RUNTIME_H

#include "kb_audio.h"
#include "kb_physics.h"
#include "kilix_game_audio.h"

#include <stdbool.h>
#include <stddef.h>

extern const kilix_game_audio_cue_spec kb_audio_runtime_cues[];
extern const size_t kb_audio_runtime_cue_count;

void kb_audio_runtime_add_world_events(kb_audio_frame *frame,
                                       const kb_physics_world *world);
void kb_audio_runtime_add_strike(kb_audio_frame *frame,
                                 const kb_physics_world *world,bool is_break);
void kb_audio_runtime_flush(kilix_game_audio *audio,bool ready,
                            kb_audio_frame *frame);
void kb_audio_runtime_start_beds(kilix_game_audio *audio,bool ready);

#endif
