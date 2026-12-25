/* fpmath: freestanding libm subset + Java-style double formatting/parsing.
 * Used on the phone (no libm, printf without %f/%e, no strtod). On the PC the
 * same code can be built (-DFPMATH_PC) so tests exercise the exact code path. */
#ifndef FPMATH_H
#define FPMATH_H
#include <stdint.h>

double fp_fabs(double x);
int fp_isnan(double x);
int fp_isinf(double x);
int fp_signbit(double x);
double fp_floor(double x);
double fp_ceil(double x);
double fp_sqrt(double x);
double fp_sin(double x);
double fp_cos(double x);
double fp_tan(double x);
double fp_atan(double x);
double fp_atan2(double y, double x);
double fp_asin(double x);
double fp_acos(double x);
double fp_exp(double x);
double fp_log(double x);
double fp_pow(double x, double y);
double fp_fmod(double x, double y);
double fp_strtod(const char *s, char **end);

/* Shortest decimal digits that round-trip (isf: as a float). Writes NUL-
 * terminated digits (no dot) and the decimal exponent of the first digit.
 * ndig>0 requests exactly that many correctly rounded digits instead. */
int fp_digits(double v, int isf, int ndig, char *digits, int *e10);

#ifndef FPMATH_PC
#define fabs fp_fabs
#define isnan fp_isnan
#define isinf fp_isinf
#define signbit fp_signbit
#define floor fp_floor
#define ceil fp_ceil
#define sqrt fp_sqrt
#define sin fp_sin
#define cos fp_cos
#define tan fp_tan
#define atan fp_atan
#define atan2 fp_atan2
#define asin fp_asin
#define acos fp_acos
#define exp fp_exp
#define log fp_log
#define pow fp_pow
#define fmod fp_fmod
#define strtod fp_strtod
#define fmodf(a, b) ((float)fp_fmod((double)(a), (double)(b)))
#endif
#endif
