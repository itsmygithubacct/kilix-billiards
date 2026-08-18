#include "kb_table.h"

#include <math.h>
#include <stddef.h>

bool kb_table_pocket_center(uint8_t pocket_id, double half_width,
                            double half_length, double *x, double *y) {
    static const int8_t coordinates[KB_POCKET_COUNT][2] = {
        {-1, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {1, 1}
    };
    if (pocket_id >= KB_POCKET_COUNT || x == NULL || y == NULL ||
        !isfinite(half_width) || !isfinite(half_length) ||
        half_width <= 0.0 || half_length <= 0.0) return false;
    *x = (double)coordinates[pocket_id][0] * half_width;
    *y = (double)coordinates[pocket_id][1] * half_length;
    return true;
}
