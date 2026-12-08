/* WP10: the two libm functions the pitch engines need that the pedal's minimal math (firmware/px_math.c) does not have: floor and atan2. Original, from textbook identities
 * (atan(x) = pi/6 + atan((x sqrt3 - 1) / (sqrt3 + x)) to bring the argument under tan(15 degrees), then the Maclaurin series; error < 1e-7). */
#ifndef PX_WP10_MATH_H
#define PX_WP10_MATH_H
#include <stddef.h>
static inline float wp_floorf(float x) { const int i = (int)x; return (float)(i - (x < (float)i)); }     /* |x| < 2^31 */
static inline float wp_atanf(float x)
{
    float a = x < 0.0f ? -x : x, off = 0.0f; int inv = 0;
    if (a > 1.0f) { a = 1.0f / a; inv = 1; }
    if (a > 0.2679492f) { a = (a * 1.7320508f - 1.0f) / (1.7320508f + a); off = 0.5235988f; }
    const float a2 = a * a;
    float r = off + a * (1.0f - a2 * (0.33333333f - a2 * (0.2f - a2 * (0.14285714f - a2 * (0.11111111f - a2 * 0.09090909f)))));
    if (inv) r = 1.5707964f - r;
    return x < 0.0f ? -r : r;
}
static inline float wp_atan2f(float y, float x)
{
    const float ax = x < 0.0f ? -x : x, ay = y < 0.0f ? -y : y;
    if (ax == 0.0f && ay == 0.0f) return 0.0f;
    float r = ay > ax ? 1.5707964f - wp_atanf(ax / ay) : wp_atanf(ay / ax);
    if (x < 0.0f) r = 3.1415927f - r;
    return y < 0.0f ? -r : r;
}
#endif
