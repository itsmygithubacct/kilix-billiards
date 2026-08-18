#ifndef KB_PHYSICS_TEST_H
#define KB_PHYSICS_TEST_H

#include "kb_physics.h"

/* Verification seam: identical to kb_physics_step(), except raw collision
   candidates are generated in reverse order before the mandatory stable sort. */
bool kb_physics_step_reverse_candidates(kb_physics_world *world);

#endif
