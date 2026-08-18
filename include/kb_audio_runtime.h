#ifndef KB_AUDIO_RUNTIME_H
#define KB_AUDIO_RUNTIME_H

#include "kb_audio.h"
#include "kb_physics.h"
#include "kilix_game_audio.h"

#include <stdbool.h>
#include <stddef.h>

extern const kilix_game_audio_cue_spec kb_audio_runtime_cues[];
extern const size_t kb_audio_runtime_cue_count;
typedef enum kb_audio_music_scene {
    KB_AUDIO_MUSIC_TITLE=1,
    KB_AUDIO_MUSIC_MATCH=2
} kb_audio_music_scene;
extern const kilix_game_music_scene_spec kb_audio_runtime_scenes[];
extern const size_t kb_audio_runtime_scene_count;

typedef struct kb_audio_runtime_diagnostics {
    uint64_t submitted;
    uint64_t coalesced;
    uint64_t dropped;
    uint64_t overflow;
    uint64_t playback_failed;
    uint64_t loop_failed;
} kb_audio_runtime_diagnostics;

/* Process-lifetime, saturating counters shared by both runtime backends. */
kb_audio_runtime_diagnostics kb_audio_runtime_get_diagnostics(void);

void kb_audio_runtime_add_world_events(kb_audio_frame *frame,
                                       const kb_physics_world *world);
void kb_audio_runtime_add_strike(kb_audio_frame *frame,
                                 const kb_physics_world *world,bool is_break);
void kb_audio_runtime_flush(kilix_game_audio *audio,bool ready,
                            kb_audio_frame *frame);
void kb_audio_runtime_start_beds(kilix_game_audio *audio,bool ready);
bool kb_audio_runtime_set_music(kilix_game_audio *audio,bool ready,
                                kb_audio_music_scene scene);
kb_audio_cue kb_audio_runtime_toggle_cue(bool closing);

#endif
