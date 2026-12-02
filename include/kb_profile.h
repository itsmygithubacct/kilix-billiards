#ifndef KB_PROFILE_H
#define KB_PROFILE_H

#include "kb_physics.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Newest profile schema.  Documents with version 1 or 2 are accepted; the
 * identity (kb_physics_profile_hash) depends only on the values. */
#define KB_PHYSICS_PROFILE_VERSION 2u

bool kb_physics_profile_parse_json(const char *json,size_t length,
                                   kb_physics_profile *out,char *error,size_t error_size);
bool kb_physics_profile_load(const char *path,kb_physics_profile *out,
                             char *error,size_t error_size);
uint64_t kb_physics_profile_hash(const kb_physics_profile *profile);
/* 1 or 2 when the profile equals a canonical version, otherwise 0. */
unsigned kb_physics_profile_canonical_version(const kb_physics_profile *profile);

#endif
