#ifndef KB_AIM_H
#define KB_AIM_H

/* Geometric shot prediction used by the aim guide and the CPU player. */

#include "kb_physics.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum kb_aim_assist {
    KB_AIM_ASSIST_OFF = 0, /* cue line only */
    KB_AIM_ASSIST_BASIC,   /* line to first contact and the ghost ball */
    KB_AIM_ASSIST_FULL,    /* plus object-ball path, cue deflection, bounce */
    KB_AIM_ASSIST_COUNT
} kb_aim_assist;

typedef struct kb_aim_prediction {
    double start[2];          /* cue-ball centre */
    double dir[2];            /* unit shot direction */
    double contact[2];        /* cue-ball centre at first contact (ghost) */
    bool hits_ball;
    uint8_t ball;
    double object_start[2];
    double object_dir[2];     /* direction the object ball will travel */
    double object_end[2];
    double object_speed;      /* 0..1 share of the cue ball speed */
    int object_pocket;        /* -1 when not heading for a pocket */
    double cue_dir[2];        /* cue-ball direction after contact */
    double cue_end[2];
    bool hits_cushion;        /* the cue ball meets a rail before any ball */
    double bounce_dir[2];
    double bounce_end[2];
    int cue_pocket;           /* cue ball heading for a pocket, -1 when not */
} kb_aim_prediction;

/* Unit-direction travel to the first rail of the playing area.  Returns
 * the distance and writes the outward normal of the rail that is hit. */
double kb_aim_rail_distance(const kb_physics_profile *profile, const double from[2], const double dir[2],
                            double normal[2]);
/* Pocket that a ball rolling from `from` along `dir` drops into before its
 * first rail contact, or -1. */
int kb_aim_pocket_along(const kb_physics_profile *profile, const double from[2], const double dir[2],
                        double max_distance);
/* Sweeps the cue ball along `angle` (radians) and predicts the first
 * collision.  follow is the -1..1 vertical tip offset (draw..follow). */
bool kb_aim_predict(const kb_physics_world *world, double angle, double follow, kb_aim_prediction *out);
/* Distance along dir to the first ball touched by a ball of radius r moving
 * from `from`; `ignore` is a mask of balls to skip.  Returns <0 for none. */
double kb_aim_sweep(const kb_physics_world *world, const double from[2], const double dir[2], double max_distance,
                    uint16_t ignore, uint8_t *hit_ball);

/* Applies a cue strike to the cue ball: angle in radians, power 0..1, tip
 * offsets -1..1 (side, follow) and elevation 0..1. */
bool kb_strike(kb_physics_world *world, double angle, double power, double tip_x, double tip_y, double elevation);
/* Same, for the opening break: a full break stroke is faster than any
 * normal shot (power 1 = 8.5 m/s rather than 4.6 m/s). */
bool kb_strike_break(kb_physics_world *world, double angle, double power, double tip_x, double tip_y,
                     double elevation);

#endif
