#ifndef KB_PERSIST_H
#define KB_PERSIST_H

#include "kb_match.h"
#include "kb_physics.h"
#include "kb_content.h"
#include "kilix_state.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_SETTINGS_VERSION 3u
#define KB_MATCH_SAVE_VERSION 2u
#define KB_SETTINGS_ENCODED_SIZE 20u
#define KB_MATCH_SAVE_MAX_SIZE 4096u

typedef struct kb_settings {
    uint8_t master_volume; /* 0..100 */
    uint8_t effects_volume; /* 0..100 */
    bool muted;
    bool show_aim_guide;
    uint16_t render_scale; /* 50..200 percent */
    bool reduced_motion;
    bool high_contrast;
} kb_settings;

void kb_settings_default(kb_settings *settings);
bool kb_settings_valid(const kb_settings *settings);
bool kb_settings_encode(const kb_settings *settings, uint8_t *dst,
                        size_t capacity, size_t *written);
bool kb_settings_decode(const uint8_t *src, size_t size, kb_settings *out);

bool kb_match_save_encode(const kb_match *match, const kb_physics_world *world,
                          uint8_t *dst, size_t capacity, size_t *written);
bool kb_match_save_decode(const uint8_t *src, size_t size, kb_match *match,
                          kb_physics_world *world);
bool kb_match_save_encode_content(const kb_match *match,
                                  const kb_physics_world *world,
                                  const kb_runtime_content *content,
                                  uint8_t *dst, size_t capacity,
                                  size_t *written);
bool kb_match_save_decode_content(const uint8_t *src, size_t size,
                                  const kb_runtime_content *expected_content,
                                  kb_match *match, kb_physics_world *world);

/* Crash-safe convenience stores. base_directory may be NULL for XDG storage. */
kilixstate_result kb_settings_store_open(kilixstate_store *store,
                                         const char *base_directory);
kilixstate_result kb_match_store_open(kilixstate_store *store,
                                      const char *base_directory);

#endif
