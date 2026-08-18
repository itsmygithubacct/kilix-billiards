#include "kb_match.h"

#include <math.h>

static uint16_t quantize_u16(double value) {
    if (value <= 0.0) return 0;
    if (value >= 1.0) return UINT16_MAX;
    return (uint16_t)floor(value * 65535.0 + 0.5);
}

static int16_t quantize_i16(double value) {
    if (value <= -1.0) return -32767;
    if (value >= 1.0) return 32767;
    const double scaled = value * 32767.0;
    return (int16_t)(scaled < 0.0 ? ceil(scaled - 0.5) : floor(scaled + 0.5));
}

bool kb_shot_command_valid(const kb_shot_command_v1 *c, uint16_t max_elevation) {
    if (c == NULL || c->power == 0 || c->elevation > max_elevation) return false;
    const int64_t x = c->tip_x;
    const int64_t y = c->tip_y;
    return x * x + y * y <= INT64_C(32767) * INT64_C(32767);
}

bool kb_shot_from_ui(double aim, double power, double tx, double ty,
                     double elevation, uint16_t max_elevation,
                     kb_shot_command_v1 *out) {
    if (out == NULL || !isfinite(aim) || !isfinite(power) || !isfinite(tx) ||
        !isfinite(ty) || !isfinite(elevation) || power <= 0.0 || power > 1.0 ||
        tx < -1.0 || tx > 1.0 || ty < -1.0 || ty > 1.0 || elevation < 0.0 ||
        elevation > 1.0 || tx * tx + ty * ty > 1.0) return false;
    double wrapped = aim - floor(aim);
    if (wrapped < 0.0) wrapped += 1.0;
    out->aim_turns = (uint16_t)floor(wrapped * 65536.0);
    out->power = quantize_u16(power);
    out->tip_x = quantize_i16(tx);
    out->tip_y = quantize_i16(ty);
    out->elevation = (uint16_t)floor(elevation * (double)max_elevation + 0.5);
    return kb_shot_command_valid(out, max_elevation);
}
