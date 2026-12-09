#ifndef _Util_H
#define _Util_H

//$Id

#ifndef PI
#define PI	3.1415926535897932
#endif

#ifndef ARC
//#define ARC  PI/180.0
#define ARC	0.0174532925199433
#endif

#ifndef DEG
//#define DEG  180.0/PI
#define DEG	57.2957795130823
#endif

#define Cos(th) cos(ARC*(th))
#define Sin(th) sin(ARC*(th))

// 1/(hi-lo) for mapping values to [0,1] texture coordinates. A constant (or NaN)
// range gives 0 instead of inf/NaN, so a uniform field maps to the first colour (R14).
inline double inv_range(double lo, double hi)
{
    double range = hi - lo;
    return (range > 0.0) ? 1.0 / range : 0.0;
}

// float overload: subtract in float exactly like the old "1.0 / (_valmax - _valmin)"
// with float members, so non-degenerate ranges give bit-identical results.
inline double inv_range(float lo, float hi)
{
    float range = hi - lo;
    return (range > 0.0f) ? 1.0 / range : 0.0;
}

#endif

