#include "kb_png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static bool chunk(FILE *f, const char *type, const uint8_t *data, uint32_t size)
{
    uint8_t head[8], tail[4];
    be32(head, size);
    memcpy(head + 4, type, 4);
    uLong crc = crc32(0L, head + 4, 4);
    if (size) crc = crc32(crc, data, size);
    be32(tail, (uint32_t)crc);
    return fwrite(head, 1, 8, f) == 8 && (!size || fwrite(data, 1, size, f) == size) && fwrite(tail, 1, 4, f) == 4;
}

bool kb_png_write_rgb(const char *path, const uint32_t *rgba, unsigned w, unsigned h)
{
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (!path || !rgba || !w || !h || w > 16384 || h > 16384) return false;
    size_t stride = (size_t)w * 3 + 1, raw_size = stride * h;
    uint8_t *raw = malloc(raw_size);
    uLongf packed_size = compressBound((uLong)raw_size);
    uint8_t *packed = malloc(packed_size);
    bool ok = false;
    if (!raw || !packed) goto out;
    for (unsigned y = 0; y < h; ++y) {
        uint8_t *row = raw + stride * y;
        row[0] = 0;
        for (unsigned x = 0; x < w; ++x) {
            uint32_t p = rgba[(size_t)y * w + x];
            row[1 + x * 3] = (uint8_t)p;
            row[2 + x * 3] = (uint8_t)(p >> 8);
            row[3 + x * 3] = (uint8_t)(p >> 16);
        }
    }
    if (compress2(packed, &packed_size, raw, (uLong)raw_size, 9) != Z_OK) goto out;
    FILE *f = fopen(path, "wb");
    if (!f) goto out;
    uint8_t ihdr[13];
    be32(ihdr, w);
    be32(ihdr + 4, h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 2;  /* RGB */
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    ok = fwrite(sig, 1, 8, f) == 8 && chunk(f, "IHDR", ihdr, 13) && chunk(f, "IDAT", packed, (uint32_t)packed_size) &&
         chunk(f, "IEND", NULL, 0);
    ok = (fclose(f) == 0) && ok;
out:
    free(raw);
    free(packed);
    return ok;
}
