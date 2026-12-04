#ifndef KB_AUDIO_RUNTIME_H
#define KB_AUDIO_RUNTIME_H

#include "kb_audio.h"
#include "kb_physics.h"
#include "kilix_game_audio.h"

#include <stdbool.h>
#include <stddef.h>

extern const kilix_game_audio_cue_spec kb_audio_runtime_cues[];
extern const size_t kb_audio_runtime_cue_count;
/* Mixer settings matching the bank: 44.1 kHz stereo, enough voices for a
 * break plus the beds. */
pcmmix_options kb_audio_runtime_mixer_options(void);
/* True when every cue file the runtime names was loaded into the bank. */
bool kb_audio_runtime_bank_complete(const kilix_game_audio *audio);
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
/* Playback rate for an event: impacts and pockets vary by up to +-4%. */
float kb_audio_runtime_pitch(const kb_audio_event *event,uint32_t serial);
/* 0..1 loudness of balls rolling on the cloth (speed of the moving rack). */
double kb_audio_runtime_roll_level(const kb_physics_world *world);
/* Drives the rolling loop: starts it on demand in *voice (-1 = none) and
 * sets its gain and pitch from level through the master and effects buses. */
bool kb_audio_runtime_roll(kilix_game_audio *audio,bool ready,int *voice,double level);

#endif
