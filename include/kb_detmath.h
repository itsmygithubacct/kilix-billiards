#ifndef KB_DETMATH_H
#define KB_DETMATH_H

/*
 * Platform-independent sine and cosine for everything that feeds the
 * physics state (strikes, rack jitter, shot prediction).  C libraries do not
 * promise the same last bit for sin, cos or hypot, and replays, saves and the
 * reviewed scenario hashes need bit-identical simulations on every machine.
 * These use only IEEE add, multiply and rounding, which are exact by the
 * standard: Cody-Waite reduction to [-pi/4, pi/4] and Taylor series accurate
 * to well under one ulp of the result there.  The build passes
 * -ffp-contract=off so no compiler fuses these into FMA instructions.
 */

#include <math.h>

static inline double kb_det_sin_kernel(double r)
{
    double r2 = r * r;
    return r * (1.0 - r2 / 6.0 * (1.0 - r2 / 20.0 * (1.0 - r2 / 42.0 * (1.0 - r2 / 72.0 *
           (1.0 - r2 / 110.0 * (1.0 - r2 / 156.0 * (1.0 - r2 / 210.0 * (1.0 - r2 / 272.0))))))));
}

static inline double kb_det_cos_kernel(double r)
{
    double r2 = r * r;
    return 1.0 - r2 / 2.0 * (1.0 - r2 / 12.0 * (1.0 - r2 / 30.0 * (1.0 - r2 / 56.0 * (1.0 - r2 / 90.0 *
           (1.0 - r2 / 132.0 * (1.0 - r2 / 182.0 * (1.0 - r2 / 240.0 * (1.0 - r2 / 306.0))))))));
}

/* x = k*pi/2 + r with |r| <= pi/4; returns k mod 4. */
static inline int kb_det_reduce(double x, double *r)
{
    static const double pio2_1 = 1.57079632673412561417e+00;  /* first 33 bits of pi/2 */
    static const double pio2_2 = 6.07710050650619224932e-11;  /* next 33 bits */
    static const double pio2_3 = 2.02226624879595063154e-21;  /* the rest */
    double k = floor(x * 0.63661977236758134308 + 0.5);
    *r = ((x - k * pio2_1) - k * pio2_2) - k * pio2_3;
    double q = k - 4.0 * floor(k * 0.25);
    return (int)q;
}

static inline double kb_det_sin(double x)
{
    double r;
    switch (kb_det_reduce(x, &r)) {
    case 0: return kb_det_sin_kernel(r);
    case 1: return kb_det_cos_kernel(r);
    case 2: return -kb_det_sin_kernel(r);
    default: return -kb_det_cos_kernel(r);
    }
}

static inline double kb_det_cos(double x)
{
    double r;
    switch (kb_det_reduce(x, &r)) {
    case 0: return kb_det_cos_kernel(r);
    case 1: return -kb_det_sin_kernel(r);
    case 2: return -kb_det_cos_kernel(r);
    default: return kb_det_sin_kernel(r);
    }
}

/* Planar length without libm's hypot (sqrt is correctly rounded by IEEE). */
static inline double kb_det_hypot(double x, double y) { return sqrt(x * x + y * y); }

#endif
