#ifndef KB_PROFILE_H
#define KB_PROFILE_H

#include "kb_physics.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_PHYSICS_PROFILE_VERSION 1u

bool kb_physics_profile_parse_json(const char *json,size_t length,
                                   kb_physics_profile *out,char *error,size_t error_size);
bool kb_physics_profile_load(const char *path,kb_physics_profile *out,
                             char *error,size_t error_size);
uint64_t kb_physics_profile_hash(const kb_physics_profile *profile);

#endif
