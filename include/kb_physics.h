#ifndef KB_PHYSICS_H
#define KB_PHYSICS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_MAX_BALLS 16u
#define KB_MAX_EVENTS 128u
#define KB_CONTACT_CANDIDATE_CAPACITY 512u
#define KB_PHYSICS_HZ 240u
#define KB_PHYSICS_DT (1.0 / 240.0)

typedef struct kb_vec3 { double x, y, z; } kb_vec3;
typedef struct kb_quat { double x, y, z, w; } kb_quat;

typedef enum kb_physics_event_kind {
    KB_EVENT_BALL_BALL = 1,
    KB_EVENT_CUSHION = 2,
    KB_EVENT_POCKET = 3,
    KB_EVENT_EXHAUSTED = 4
} kb_physics_event_kind;

typedef struct kb_physics_event {
    kb_physics_event_kind kind;
    uint8_t ball_a;
    uint8_t ball_b; /* ball id, cushion id, or pocket id */
    double substep_time;
    double impulse;
} kb_physics_event;

typedef struct kb_ball {
    uint8_t id;
    uint8_t kind;
    bool active;
    bool pocketed;
    kb_vec3 position;
    kb_vec3 linear_velocity;
    kb_vec3 angular_velocity;
    kb_quat orientation;
    uint16_t sleep_ticks;
} kb_ball;

typedef struct kb_physics_profile {
    double ball_radius;
    double ball_mass;
    double table_half_width;
    double table_half_length;
    double pocket_radius;
    double gravity;
    double ball_restitution;
    double cushion_restitution;
    double contact_friction;
    double sliding_friction;
    double rolling_friction;
    double spinning_friction;
    double slide_speed;
    double sleep_linear_speed;
    double sleep_angular_speed;
    uint16_t sleep_ticks;
    double toi_epsilon;
    double simultaneous_epsilon;
    double collision_slop;
    double correction_cap;
} kb_physics_profile;

typedef struct kb_physics_world {
    kb_ball balls[KB_MAX_BALLS];
    kb_physics_profile profile;
    uint64_t tick;
    kb_physics_event events[KB_MAX_EVENTS];
    uint32_t event_count;
    bool exhausted;
} kb_physics_world;

/* Canonical profiles.  The default is the current one (version 3); versions
 * 1 and 2 stay available for older replays, saves and scenario fixtures. */
kb_physics_profile kb_physics_profile_v1(void);
kb_physics_profile kb_physics_profile_v2(void);
kb_physics_profile kb_physics_profile_v3(void);
kb_physics_profile kb_physics_default_profile(void);
bool kb_physics_profile_valid(const kb_physics_profile *profile);
void kb_physics_world_init(kb_physics_world *world,
                           const kb_physics_profile *profile);
void kb_physics_ball_set(kb_physics_world *world, uint8_t id, kb_vec3 position);
bool kb_physics_step(kb_physics_world *world);
bool kb_physics_world_valid(const kb_physics_world *world);
bool kb_physics_world_nonoverlapping(const kb_physics_world *world,
                                     double tolerance);
bool kb_physics_all_sleeping(const kb_physics_world *world);
uint64_t kb_physics_hash(const kb_physics_world *world);
double kb_physics_kinetic_energy(const kb_physics_world *world);

#endif
