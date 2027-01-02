/* math.h, for the kit's page only. face.py builds a module to WebAssembly to show the face it draws, and there is no C library
 * there: what the processor can do itself the compiler does, and the rest the page lends from the browser (list.js). That is near
 * enough for a picture and is NOT what the app works out: never judge a sound by the page.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef KIT_WASM_MATH_H
#define KIT_WASM_MATH_H
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
#define HUGE_VALF __builtin_inff()
#define HUGE_VAL __builtin_inf()
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
typedef float float_t;
typedef double double_t;
#ifdef __cplusplus
extern "C" {
#endif
#define KIT_1(n) double n(double); float n##f(float);
#define KIT_2(n) double n(double, double); float n##f(float, float);
KIT_1(sin) KIT_1(cos) KIT_1(tan) KIT_1(asin) KIT_1(acos) KIT_1(atan) KIT_1(sinh) KIT_1(cosh) KIT_1(tanh) KIT_1(asinh) KIT_1(acosh) KIT_1(atanh)
KIT_1(exp) KIT_1(exp2) KIT_1(expm1) KIT_1(log) KIT_1(log2) KIT_1(log10) KIT_1(log1p) KIT_1(sqrt) KIT_1(cbrt) KIT_1(erf) KIT_1(erfc)
KIT_1(floor) KIT_1(ceil) KIT_1(round) KIT_1(trunc) KIT_1(rint) KIT_1(nearbyint) KIT_1(fabs)
KIT_2(atan2) KIT_2(pow) KIT_2(hypot) KIT_2(fmod) KIT_2(remainder) KIT_2(copysign) KIT_2(fmin) KIT_2(fmax) KIT_2(fdim)
#undef KIT_1
#undef KIT_2
double fma(double, double, double); float fmaf(float, float, float);
long lrint(double); long lrintf(float); long lround(double); long lroundf(float);
long long llrint(double); long long llrintf(float); long long llround(double); long long llroundf(float);
double ldexp(double, int); float ldexpf(float, int); double scalbn(double, int); float scalbnf(float, int);
double modf(double, double *); float modff(float, float *); double frexp(double, int *); float frexpf(float, int *);   /* (these four and sincos: page.c) */
void sincos(double, double *, double *); void sincosf(float, float *, float *);
#ifdef __cplusplus
}
#endif
#endif
