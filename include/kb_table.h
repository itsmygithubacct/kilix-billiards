#ifndef KB_TABLE_H
#define KB_TABLE_H

#include <stdbool.h>
#include <stdint.h>

#define KB_POCKET_COUNT 6u

/* Stable pocket IDs, viewed with negative Y at the foot of the table. */
typedef enum kb_pocket_id {
    KB_POCKET_FOOT_LEFT = 0,
    KB_POCKET_FOOT_RIGHT = 1,
    KB_POCKET_SIDE_LEFT = 2,
    KB_POCKET_SIDE_RIGHT = 3,
    KB_POCKET_HEAD_LEFT = 4,
    KB_POCKET_HEAD_RIGHT = 5
} kb_pocket_id;

bool kb_table_pocket_center(uint8_t pocket_id, double table_half_width,
                            double table_half_length, double *x, double *y);

#endif
