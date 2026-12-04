#include "kb_aim.h"

#include "kb_table.h"

#include "kb_detmath.h"
#include <math.h>
#include <string.h>

double kb_aim_rail_distance(const kb_physics_profile *p, const double from[2], const double dir[2], double normal[2])
{
    double xl = p->table_half_width - p->ball_radius, yl = p->table_half_length - p->ball_radius;
    double best = 1e9;
    double n[2] = {0, 0};
    if (dir[0] > 1e-12) {
        double t = (xl - from[0]) / dir[0];
        if (t < best) { best = t; n[0] = 1; n[1] = 0; }
    } else if (dir[0] < -1e-12) {
        double t = (-xl - from[0]) / dir[0];
        if (t < best) { best = t; n[0] = -1; n[1] = 0; }
    }
    if (dir[1] > 1e-12) {
        double t = (yl - from[1]) / dir[1];
        if (t < best) { best = t; n[0] = 0; n[1] = 1; }
    } else if (dir[1] < -1e-12) {
        double t = (-yl - from[1]) / dir[1];
        if (t < best) { best = t; n[0] = 0; n[1] = -1; }
    }
    if (best < 0) best = 0;
    if (normal) {
        normal[0] = n[0];
        normal[1] = n[1];
    }
    return best;
}

int kb_aim_pocket_along(const kb_physics_profile *p, const double from[2], const double dir[2], double max_distance)
{
    int best = -1;
    double best_t = 1e9;
    for (uint8_t i = 0; i < KB_POCKET_COUNT; ++i) {
        double px = 0, py = 0;
        if (!kb_table_pocket_center(i, p->table_half_width, p->table_half_length, &px, &py)) continue;
        double vx = px - from[0], vy = py - from[1];
        double t = vx * dir[0] + vy * dir[1];
        if (t <= 0 || t > max_distance + p->pocket_radius * 1.6) continue;
        double cx = from[0] + dir[0] * t - px, cy = from[1] + dir[1] * t - py;
        bool side = i == KB_POCKET_SIDE_LEFT || i == KB_POCKET_SIDE_RIGHT;
        double tolerance = p->pocket_radius * (side ? 0.62 : 0.80);
        if (cx * cx + cy * cy < tolerance * tolerance && t < best_t) {
            best_t = t;
            best = i;
        }
    }
    return best;
}

double kb_aim_sweep(const kb_physics_world *w, const double from[2], const double dir[2], double max_distance,
                    uint16_t ignore, uint8_t *hit_ball)
{
    double r2 = 2.0 * w->profile.ball_radius, best = -1;
    for (uint8_t i = 0; i < KB_MAX_BALLS; ++i) {
        const kb_ball *b = &w->balls[i];
        if (!b->active || b->pocketed || (ignore & (1u << i))) continue;
        double ox = b->position.x - from[0], oy = b->position.y - from[1];
        double along = ox * dir[0] + oy * dir[1];
        if (along <= 0) continue;
        double perp2 = ox * ox + oy * oy - along * along;
        if (perp2 >= r2 * r2) continue;
        double t = along - sqrt(r2 * r2 - perp2);
        if (t < 0 || t > max_distance) continue;
        if (best < 0 || t < best) {
            best = t;
            if (hit_ball) *hit_ball = i;
        }
    }
    return best;
}

bool kb_aim_predict(const kb_physics_world *w, double angle, double follow, kb_aim_prediction *out)
{
    const kb_ball *cue = &w->balls[0];
    if (!out || !cue->active || cue->pocketed) return false;
    memset(out, 0, sizeof *out);
    out->object_pocket = -1;
    out->cue_pocket = -1;
    out->start[0] = cue->position.x;
    out->start[1] = cue->position.y;
    out->dir[0] = kb_det_cos(angle);
    out->dir[1] = kb_det_sin(angle);
    double normal[2];
    double rail = kb_aim_rail_distance(&w->profile, out->start, out->dir, normal);
    uint8_t ball = 0;
    double t = kb_aim_sweep(w, out->start, out->dir, rail, 1u, &ball);
    if (t < 0) {
        out->hits_cushion = true;
        out->contact[0] = out->start[0] + out->dir[0] * rail;
        out->contact[1] = out->start[1] + out->dir[1] * rail;
        out->cue_pocket = kb_aim_pocket_along(&w->profile, out->start, out->dir, rail);
        /* Mirror the travel direction in the rail that is struck. */
        double d = out->dir[0] * normal[0] + out->dir[1] * normal[1];
        out->bounce_dir[0] = out->dir[0] - 2 * d * normal[0];
        out->bounce_dir[1] = out->dir[1] - 2 * d * normal[1];
        double n2[2];
        double after = kb_aim_rail_distance(&w->profile, out->contact, out->bounce_dir, n2);
        uint8_t ignored = 0;
        double hit = kb_aim_sweep(w, out->contact, out->bounce_dir, after, 1u, &ignored);
        double len = hit >= 0 ? hit : after;
        if (len > 0.9) len = 0.9;
        out->bounce_end[0] = out->contact[0] + out->bounce_dir[0] * len;
        out->bounce_end[1] = out->contact[1] + out->bounce_dir[1] * len;
        return true;
    }
    out->hits_ball = true;
    out->ball = ball;
    out->contact[0] = out->start[0] + out->dir[0] * t;
    out->contact[1] = out->start[1] + out->dir[1] * t;
    const kb_ball *ob = &w->balls[ball];
    out->object_start[0] = ob->position.x;
    out->object_start[1] = ob->position.y;
    double nx = ob->position.x - out->contact[0], ny = ob->position.y - out->contact[1];
    double nl = sqrt(nx * nx + ny * ny);
    if (nl < 1e-9) return true;
    nx /= nl;
    ny /= nl;
    out->object_dir[0] = nx;
    out->object_dir[1] = ny;
    double cosine = out->dir[0] * nx + out->dir[1] * ny;
    out->object_speed = cosine > 0 ? cosine : 0;
    double orail = kb_aim_rail_distance(&w->profile, out->object_start, out->object_dir, normal);
    uint8_t next = 0;
    double ohit = kb_aim_sweep(w, out->object_start, out->object_dir, orail, (uint16_t)((1u << ball) | 1u), &next);
    double olen = ohit >= 0 ? ohit : orail;
    out->object_pocket = ohit >= 0 ? -1 : kb_aim_pocket_along(&w->profile, out->object_start, out->object_dir, orail);
    out->object_end[0] = out->object_start[0] + nx * olen;
    out->object_end[1] = out->object_start[1] + ny * olen;
    /* Cue ball leaves along the tangent line; follow bends it forward and
     * draw pulls it back, roughly in proportion to the impact fullness. */
    double tx = out->dir[0] - cosine * nx, ty = out->dir[1] - cosine * ny;
    double tl = sqrt(tx * tx + ty * ty);
    double cx, cy;
    if (tl > 1e-6) {
        tx /= tl;
        ty /= tl;
    } else {
        tx = 0;
        ty = 0;
    }
    double bend = follow * cosine * 0.9;
    cx = tx * tl + out->dir[0] * bend;
    cy = ty * tl + out->dir[1] * bend;
    double cl = sqrt(cx * cx + cy * cy);
    if (cl > 1e-6) {
        out->cue_dir[0] = cx / cl;
        out->cue_dir[1] = cy / cl;
        double crail = kb_aim_rail_distance(&w->profile, out->contact, out->cue_dir, normal);
        double reach = (cl * 0.75 + 0.05) * 1.2;
        if (reach > crail) reach = crail;
        out->cue_end[0] = out->contact[0] + out->cue_dir[0] * reach;
        out->cue_end[1] = out->contact[1] + out->cue_dir[1] * reach;
    } else {
        out->cue_end[0] = out->contact[0];
        out->cue_end[1] = out->contact[1];
    }
    return true;
}

static bool strike(kb_physics_world *w, double angle, double power, double tip_x, double tip_y, double elevation,
                   double max_speed)
{
    kb_ball *cue = &w->balls[0];
    if (!w || !cue->active || cue->pocketed || !isfinite(angle) || !(power > 0) || power > 1.0) return false;
    if (tip_x * tip_x + tip_y * tip_y > 1.0) {
        double l = sqrt(tip_x * tip_x + tip_y * tip_y);
        tip_x /= l;
        tip_y /= l;
    }
    if (elevation < 0) elevation = 0;
    if (elevation > 1) elevation = 1;
    double speed = power * max_speed * kb_det_cos(elevation * 0.35);
    double r = w->profile.ball_radius;
    double c = kb_det_cos(angle), s = kb_det_sin(angle);
    /* A tip offset of h (as a share of the half radius) gives spin
     * 5*v*h/(2*r^2); a centre hit starts as a pure slide. */
    double roll = 1.25 * tip_y * speed / r;
    double english = -1.25 * tip_x * speed / r;
    cue->linear_velocity = (kb_vec3){c * speed, s * speed, 0};
    cue->angular_velocity = (kb_vec3){-s * roll, c * roll, english};
    cue->sleep_ticks = 0;
    return true;
}

bool kb_strike(kb_physics_world *w, double angle, double power, double tip_x, double tip_y, double elevation)
{
    return strike(w, angle, power, tip_x, tip_y, elevation, 4.6);
}

bool kb_strike_break(kb_physics_world *w, double angle, double power, double tip_x, double tip_y, double elevation)
{
    return strike(w, angle, power, tip_x, tip_y, elevation, 8.5);
}
