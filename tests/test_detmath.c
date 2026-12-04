#include "kb_detmath.h"

#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint64_t bits(double v) { uint64_t b; memcpy(&b, &v, sizeof b); return b; }

int main(void)
{
    /* Close to the C library everywhere the game uses it. */
    for (int i = -20000; i <= 20000; ++i) {
        double x = (double)i * 0.00157;
        assert(fabs(kb_det_sin(x) - sin(x)) < 4e-16 * (1.0 + fabs(x)));
        assert(fabs(kb_det_cos(x) - cos(x)) < 4e-16 * (1.0 + fabs(x)));
    }
    assert(kb_det_sin(0.0) == 0.0 && kb_det_cos(0.0) == 1.0);
    assert(kb_det_hypot(3.0, 4.0) == 5.0);
    /* Pinned bit patterns: a platform where these differ would also break the
     * reviewed scenario and replay hashes, so fail here with a clear message. */
    {
        static const double in[] = {0.3, 1.0, 2.5, -4.0, 6.283185307179586};
        uint64_t got[10];
        for (size_t i = 0; i < 5; ++i) {
            got[2 * i] = bits(kb_det_sin(in[i]));
            got[2 * i + 1] = bits(kb_det_cos(in[i]));
        }
        uint64_t h = UINT64_C(1469598103934665603);
        for (size_t i = 0; i < 10; ++i) { h ^= got[i]; h *= UINT64_C(1099511628211); }
        printf("detmath hash=%016" PRIx64 "\n", h);
        fflush(stdout);
        assert(h == UINT64_C(0xb21010cdf6d7006d));
    }
    puts("detmath tests passed");
    return 0;
}
