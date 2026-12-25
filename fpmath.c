/* fpmath: freestanding libm subset, strtod and exact shortest-digit formatting. */
#define FPMATH_PC 1
#include "fpmath.h"

typedef union { double d; uint64_t u; } du;
typedef union { float f; uint32_t u; } fu;
static uint64_t d2u(double d) { du x; x.d = d; return x.u; }
static double u2d(uint64_t u) { du x; x.u = u; return x.d; }

#define PI 3.141592653589793
#define PIO2 1.5707963267948966
#define INF u2d(0x7ff0000000000000ULL)
#define NANV u2d(0x7ff8000000000000ULL)

double fp_fabs(double x) { return u2d(d2u(x) & ~(1ULL << 63)); }
int fp_isnan(double x) { return (d2u(x) << 1) > 0xffe0000000000000ULL; }
int fp_isinf(double x) { return (d2u(x) << 1) == 0xffe0000000000000ULL; }
int fp_signbit(double x) { return (int)(d2u(x) >> 63); }

double fp_floor(double x) {
    uint64_t u = d2u(x);
    int e = (int)((u >> 52) & 0x7ff) - 1023;
    if (e >= 52) return x;
    if (e < 0) {
        if (x == 0) return x;
        return (u >> 63) ? -1.0 : 0.0;
    }
    uint64_t mask = (1ULL << (52 - e)) - 1;
    if (!(u & mask)) return x;
    if (u >> 63) u += mask;
    u &= ~mask;
    return u2d(u);
}
double fp_ceil(double x) { return -fp_floor(-x); }

static double scalb2(double x, int k) { /* x * 2^k, safe in two steps */
    while (k > 1000) { x *= u2d((uint64_t)(1023 + 1000) << 52); k -= 1000; }
    while (k < -1000) { x *= u2d((uint64_t)(1023 - 1000) << 52); k += 1000; }
    return x * u2d((uint64_t)(1023 + k) << 52);
}

/* split x = m * 2^e with m in [1,2); x must be finite, nonzero, positive */
static double split(double x, int *e) {
    uint64_t u = d2u(x);
    int be = (int)(u >> 52) & 0x7ff, adj = 0;
    if (!be) { x *= 18014398509481984.0; u = d2u(x); be = (int)(u >> 52) & 0x7ff; adj = -54; }
    *e = be - 1023 + adj;
    return u2d((u & 0xfffffffffffffULL) | (1023ULL << 52));
}

double fp_sqrt(double x) {
    if (x != x || x == 0 || fp_isinf(x)) return x < 0 ? NANV : x;
    if (x < 0) return NANV;
    int e; double m = split(x, &e), y;
    if (e & 1) { m *= 2; e--; }
    y = 0.5 * (1 + m);
    for (int i = 0; i < 6; i++) y = 0.5 * (y + m / y);
    return scalb2(y, e / 2);
}

static double sin_poly(double r) {
    double r2 = r * r;
    return r + r * r2 * (-0.16666666666666666 + r2 * (0.008333333333333333 + r2 * (-0.0001984126984126984 +
        r2 * (2.7557319223985893e-06 + r2 * (-2.505210838544172e-08 + r2 * (1.6059043836821613e-10 +
        r2 * (-7.647163731819816e-13 + r2 * (2.8114572543455206e-15 + r2 * -8.22063524662433e-18))))))));
}
static double cos_poly(double r) {
    double r2 = r * r;
    return 1 + r2 * (-0.5 + r2 * (0.041666666666666664 + r2 * (-0.001388888888888889 + r2 * (2.48015873015873e-05 +
        r2 * (-2.755731922398589e-07 + r2 * (2.08767569878681e-09 + r2 * (-1.1470745597729725e-11 +
        r2 * (4.779477332387385e-14 + r2 * (-1.5619206968586225e-16 + r2 * 4.110317623312165e-19)))))))));
}
/* reduce to |r|<=pi/4, return quadrant */
static int reduce(double x, double *r) {
    if (fp_fabs(x) < 0.7853981633974483) { *r = x; return 0; }
    if (fp_fabs(x) > 1.0e6) x = fp_fmod(x, 2 * PI);
    double k = fp_floor(x * 0.6366197723675814 + 0.5);
    *r = ((x - k * 1.57079632673412561417e+00) - k * 6.07710050630396597660e-11) - k * 2.02226624871116645580e-21;
    int q = (int)(k - 4.0 * fp_floor(k / 4.0));
    return q;
}
double fp_sin(double x) {
    if (x != x || fp_isinf(x)) return NANV;
    double r; int q = reduce(x, &r);
    switch (q) { case 0: return sin_poly(r); case 1: return cos_poly(r); case 2: return -sin_poly(r); }
    return -cos_poly(r);
}
double fp_cos(double x) {
    if (x != x || fp_isinf(x)) return NANV;
    double r; int q = reduce(x, &r);
    switch (q) { case 0: return cos_poly(r); case 1: return -sin_poly(r); case 2: return -cos_poly(r); }
    return sin_poly(r);
}
double fp_tan(double x) {
    if (x != x || fp_isinf(x)) return NANV;
    double r; int q = reduce(x, &r);
    double s = sin_poly(r), c = cos_poly(r);
    return (q & 1) ? -c / s : s / c;
}

static double atan_poly(double x) {
    double x2 = x * x;
    return x + x * x2 * (-0.3333333333333333 + x2 * (0.2 + x2 * (-0.14285714285714285 + x2 * (0.1111111111111111 +
        x2 * (-0.09090909090909091 + x2 * (0.07692307692307693 + x2 * (-0.06666666666666667 +
        x2 * (0.058823529411764705 + x2 * (-0.05263157894736842 + x2 * (0.047619047619047616 +
        x2 * (-0.043478260869565216 + x2 * (0.04 + x2 * (-0.037037037037037035 + x2 * 0.034482758620689655)))))))))))));
}
double fp_atan(double x) {
    if (x != x) return x;
    int neg = x < 0; if (neg) x = -x;
    double r; int inv = x > 1;
    if (inv) x = 1 / x;
    if (x > 0.2679491924311227) r = 0.5235987755982988 + atan_poly((x * 1.7320508075688772 - 1) / (1.7320508075688772 + x));
    else r = atan_poly(x);
    if (inv) r = PIO2 - r;
    return neg ? -r : r;
}
double fp_atan2(double y, double x) {
    if (x != x || y != y) return NANV;
    if (y == 0) {
        if (x > 0 || (x == 0 && !fp_signbit(x))) return y;
        return fp_signbit(y) ? -PI : PI;
    }
    if (x == 0) return y > 0 ? PIO2 : -PIO2;
    if (fp_isinf(x)) {
        if (fp_isinf(y)) { double q = x > 0 ? PI / 4 : 3 * PI / 4; return y > 0 ? q : -q; }
        return x > 0 ? (y > 0 ? 0.0 : -0.0) : (y > 0 ? PI : -PI);
    }
    if (fp_isinf(y)) return y > 0 ? PIO2 : -PIO2;
    double a = fp_atan(y / x);
    if (x < 0) a += y >= 0 ? PI : -PI;
    return a;
}
double fp_asin(double x) {
    if (x != x || x > 1 || x < -1) return NANV;
    return fp_atan2(x, fp_sqrt((1 - x) * (1 + x)));
}
double fp_acos(double x) {
    if (x != x || x > 1 || x < -1) return NANV;
    return fp_atan2(fp_sqrt((1 - x) * (1 + x)), x);
}

double fp_exp(double x) {
    if (x != x) return x;
    if (x > 709.782712893384) return INF;
    if (x < -745.2) return 0.0;
    double k = fp_floor(x * 1.4426950408889634 + 0.5);
    double r = (x - k * 6.93147180369123816490e-01) - k * 1.90821492927058770002e-10;
    double p = 1 + r * (1 + r * (0.5 + r * (0.16666666666666666 + r * (0.041666666666666664 +
        r * (0.008333333333333333 + r * (0.001388888888888889 + r * (0.0001984126984126984 +
        r * (2.48015873015873e-05 + r * (2.7557319223985893e-06 + r * (2.755731922398589e-07 +
        r * (2.505210838544172e-08 + r * (2.08767569878681e-09 + r * (1.6059043836821613e-10 +
        r * 1.1470745597729725e-11)))))))))))));
    return scalb2(p, (int)k);
}
double fp_log(double x) {
    if (x != x || x < 0) return NANV;
    if (x == 0) return -INF;
    if (fp_isinf(x)) return x;
    int e; double m = split(x, &e);
    if (m > 1.4142135623730951) { m *= 0.5; e++; }
    double s = (m - 1) / (m + 1), s2 = s * s;
    double p = 1 + s2 * (0.3333333333333333 + s2 * (0.2 + s2 * (0.14285714285714285 + s2 * (0.1111111111111111 +
        s2 * (0.09090909090909091 + s2 * (0.07692307692307693 + s2 * (0.06666666666666667 +
        s2 * (0.058823529411764705 + s2 * (0.05263157894736842 + s2 * 0.047619047619047616)))))))));
    return e * 6.93147180369123816490e-01 + (e * 1.90821492927058770002e-10 + 2 * s * p);
}

static int is_int(double y) { return fp_floor(y) == y; }
static int is_odd(double y) { return is_int(y) && fp_fabs(y) < 9007199254740992.0 && ((long long)y & 1); }
double fp_pow(double x, double y) {
    if (y == 0) return 1.0;
    if (x != x || y != y) return NANV;
    double ax = fp_fabs(x);
    if (fp_isinf(y)) {
        if (ax == 1) return NANV;
        return (ax > 1) == (y > 0) ? INF : 0.0;
    }
    if (x == 0 || fp_isinf(x)) {
        int neg = fp_signbit(x) && is_odd(y);
        int big = (x == 0) ? (y < 0) : (y > 0);
        double r = big ? INF : 0.0;
        return neg ? -r : r;
    }
    int neg = 0;
    if (x < 0) { if (!is_int(y)) return NANV; neg = is_odd(y); }
    double r;
    if (is_int(y) && fp_fabs(y) <= 2147483647.0) {
        long long n = (long long)fp_fabs(y); double b = ax; r = 1;
        while (n) { if (n & 1) r *= b; b *= b; n >>= 1; }
        if (y < 0) r = 1 / r;
    } else r = fp_exp(y * fp_log(ax));
    return neg ? -r : r;
}

double fp_fmod(double x, double y) {
    if (x != x || y != y || fp_isinf(x) || y == 0) return NANV;
    if (fp_isinf(y)) return x;
    double r = fp_fabs(x), d = fp_fabs(y);
    if (r < d) return x;
    int er, ed; split(r, &er); split(d, &ed);
    for (int i = er - ed; i >= 0; i--) {
        double t = scalb2(d, i);
        if (r >= t) r -= t;
    }
    return fp_signbit(x) ? -r : r;
}

static const double p10[23] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12,
    1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };

double fp_strtod(const char *s, char **end) {
    const char *p = s; int neg = 0, any = 0, dexp = 0, nd = 0, dot = 0; uint64_t mant = 0;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '+' || *p == '-') neg = *p++ == '-';
    if (p[0] == 'N' && p[1] == 'a' && p[2] == 'N') { if (end) *end = (char*)p + 3; return NANV; }
    if (p[0] == 'I' && p[1] == 'n' && p[2] == 'f' && p[3] == 'i' && p[4] == 'n' && p[5] == 'i' && p[6] == 't' && p[7] == 'y') { if (end) *end = (char*)p + 8; return neg ? -INF : INF; }
    for (;; p++) {
        if (*p == '.' && !dot) { dot = 1; continue; }
        if (*p < '0' || *p > '9') break;
        any = 1;
        int d = *p - '0';
        if (nd < 19) { if (mant || d) { mant = mant * 10 + d; nd++; } if (dot) dexp--; }
        else if (!dot) dexp++;
    }
    if (!any) { if (end) *end = (char*)s; return 0; }
    if (*p == 'e' || *p == 'E') {
        const char *q = p + 1; int en = 0, ev = 0, eany = 0;
        if (*q == '+' || *q == '-') en = *q++ == '-';
        while (*q >= '0' && *q <= '9') { if (ev < 100000) ev = ev * 10 + (*q - '0'); q++; eany = 1; }
        if (eany) { dexp += en ? -ev : ev; p = q; }
    }
    if (end) *end = (char*)p;
    double r = (double)mant;
    if (mant == 0) return neg ? -0.0 : 0.0;
    int n = dexp;
    if (n < 0) { n = -n; while (n > 22) { r /= 1e22; n -= 22; if (r == 0) return neg ? -0.0 : 0.0; } r /= p10[n]; }
    else { while (n > 22) { r *= 1e22; n -= 22; if (fp_isinf(r)) return neg ? -r : r; } r *= p10[n]; }
    return neg ? -r : r;
}

/* ---- exact digit generation (Burger & Dybvig free-format) ---- */
#define BN 40
typedef struct { uint32_t w[BN]; } bn;
static void bn_set(bn *a, uint64_t v) {
    for (int i = 0; i < BN; i++) a->w[i] = 0;
    a->w[0] = (uint32_t)v; a->w[1] = (uint32_t)(v >> 32);
}
static void bn_shl(bn *a, int n) {
    int ws = n >> 5, bs = n & 31;
    for (int i = BN - 1; i >= 0; i--) {
        uint32_t hi = i - ws >= 0 ? a->w[i - ws] : 0, lo = i - ws - 1 >= 0 ? a->w[i - ws - 1] : 0;
        a->w[i] = bs ? (hi << bs) | (lo >> (32 - bs)) : hi;
    }
}
static void bn_mul(bn *a, uint32_t m) {
    uint64_t c = 0;
    for (int i = 0; i < BN; i++) { c += (uint64_t)a->w[i] * m; a->w[i] = (uint32_t)c; c >>= 32; }
}
static void bn_add(bn *a, const bn *b) {
    uint64_t c = 0;
    for (int i = 0; i < BN; i++) { c += (uint64_t)a->w[i] + b->w[i]; a->w[i] = (uint32_t)c; c >>= 32; }
}
static void bn_sub(bn *a, const bn *b) {
    int64_t c = 0;
    for (int i = 0; i < BN; i++) { c += (int64_t)a->w[i] - b->w[i]; a->w[i] = (uint32_t)c; c >>= 32; }
}
static int bn_cmp(const bn *a, const bn *b) {
    for (int i = BN - 1; i >= 0; i--) if (a->w[i] != b->w[i]) return a->w[i] > b->w[i] ? 1 : -1;
    return 0;
}
static void bn_pow10(bn *a, int n) {
    while (n >= 9) { bn_mul(a, 1000000000u); n -= 9; }
    uint32_t m = 1; while (n-- > 0) m *= 10;
    bn_mul(a, m);
}

int fp_digits(double v, int isf, int ndig, char *digits, int *e10) {
    uint64_t f; int e, p, minE;
    v = fp_fabs(v);
    if (isf) {
        fu x; x.f = (float)v; int be = (int)(x.u >> 23) & 0xff; f = x.u & 0x7fffff;
        if (be) { f |= 0x800000; e = be - 150; } else e = -149;
        p = 24; minE = -149;
    } else {
        uint64_t u = d2u(v); int be = (int)(u >> 52) & 0x7ff; f = u & 0xfffffffffffffULL;
        if (be) { f |= 1ULL << 52; e = be - 1075; } else e = -1074;
        p = 53; minE = -1074;
    }
    int uneq = f == (1ULL << (p - 1)) && e > minE, even = !(f & 1);
    bn r, s, mp, mm;
    if (e >= 0) {
        bn_set(&r, f); bn_set(&s, 1); bn_set(&mp, 1);
        if (!uneq) { bn_shl(&r, e + 1); bn_shl(&s, 1); bn_shl(&mp, e); }
        else { bn_shl(&r, e + 2); bn_shl(&s, 2); bn_shl(&mp, e + 1); }
        bn_set(&mm, 1); bn_shl(&mm, e);
    } else {
        bn_set(&r, f); bn_set(&s, 1); bn_set(&mp, 1);
        if (!uneq) { bn_shl(&r, 1); bn_shl(&s, 1 - e); }
        else { bn_shl(&r, 2); bn_shl(&s, 2 - e); bn_set(&mp, 2); }
        bn_set(&mm, 1);
    }
    int bl = 0; for (uint64_t t = f; t; t >>= 1) bl++;
    int k = (((e + bl - 1) * 1233) >> 12) - 1;
    if (k >= 0) bn_pow10(&s, k);
    else { bn_pow10(&r, -k); bn_pow10(&mp, -k); bn_pow10(&mm, -k); }
    for (;;) {
        int c;
        if (ndig) c = bn_cmp(&r, &s) >= 0 ? 1 : -1;
        else { bn tmp = r; bn_add(&tmp, &mp); c = bn_cmp(&tmp, &s); if (c == 0 && even) c = 1; }
        if (c > 0) { bn_mul(&s, 10); k++; } else break;
    }
    int n = 0;
    for (;;) {
        bn_mul(&r, 10); bn_mul(&mp, 10); bn_mul(&mm, 10);
        int d = 0;
        while (bn_cmp(&r, &s) >= 0) { bn_sub(&r, &s); d++; }
        if (ndig) {
            digits[n++] = (char)('0' + d);
            if (n < ndig) continue;
            bn_shl(&r, 1);
            int c = bn_cmp(&r, &s);
            if (c > 0 || (c == 0 && (d & 1))) {
                int i = n - 1;
                while (i >= 0 && digits[i] == '9') digits[i--] = '0';
                if (i >= 0) digits[i]++;
                else { digits[0] = '1'; k++; }
            }
            break;
        }
        int c1 = bn_cmp(&r, &mm), tc1 = c1 < 0 || (c1 == 0 && even);
        bn tmp = r; bn_add(&tmp, &mp);
        int c2 = bn_cmp(&tmp, &s), tc2 = c2 > 0 || (c2 == 0 && even);
        if (!tc1 && !tc2) { digits[n++] = (char)('0' + d); continue; }
        if (!tc1 && tc2) d++;
        else if (tc1 && tc2) { bn_shl(&r, 1); if (bn_cmp(&r, &s) >= 0) d++; }
        digits[n++] = (char)('0' + d);
        break;
    }
    digits[n] = 0;
    *e10 = k - 1;
    return n;
}
