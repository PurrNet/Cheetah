#pragma once

// Portable binary64 subset of musl 1.1.18 (Sun fdlibm / FreeBSD kernels).
// Source: https://musl.libc.org/releases/musl-1.1.18.tar.gz
// Local adaptation: namespacing, memcpy word access and strict IEEE binary64.
// Original notices are retained per file; musl's notice is in COPYRIGHT.h.
// No platform libm, FMA, extended precision or floating exception dependency.
#include "purr/math.h"
#include "COPYRIGHT.h"
#include <float.h>

_Static_assert(DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024 && FLT_EVAL_METHOD == 0,
               "Purr double math requires IEEE binary64 without excess precision");

#pragma STDC FP_CONTRACT OFF
typedef double double_t;
#define FORCE_EVAL(x) do { volatile double purr_eval = (x); (void)purr_eval; } while (0)
#define EXTRACT_WORDS(hi, lo, d) do { const uint64_t purr_words = purr_d_bits(d); (hi) = purr_words >> 32; (lo) = (uint32_t)purr_words; } while (0)
#define GET_HIGH_WORD(hi, d) do { (hi) = (uint32_t)(purr_d_bits(d) >> 32); } while (0)
#define GET_LOW_WORD(lo, d) do { (lo) = (uint32_t)purr_d_bits(d); } while (0)
#define INSERT_WORDS(d, hi, lo) do { (d) = purr_d_from_bits(((uint64_t)(uint32_t)(hi) << 32) | (uint32_t)(lo)); } while (0)
#define SET_HIGH_WORD(d, hi) do { (d) = purr_d_from_bits((purr_d_bits(d) & UINT64_C(0xFFFFFFFF)) | ((uint64_t)(uint32_t)(hi) << 32)); } while (0)
#define SET_LOW_WORD(d, lo) do { (d) = purr_d_from_bits((purr_d_bits(d) & UINT64_C(0xFFFFFFFF00000000)) | (uint32_t)(lo)); } while (0)
#define fabs purr_abs_d
#define sqrt purr_sqrt_d
#define floor purr_floor_d
#define isnan(x) ((x) != (x))
#define sin purr_sin_d
#define cos purr_cos_d
#define tan purr_tan_d
#define asin purr_asin_d
#define acos purr_acos_d
#define atan purr_atan_d
#define atan2 purr_atan2_d
#define exp purr_exp_d
#define exp2 purr_exp2_d
#define log purr_log_d
#define log2 purr_log2_d
#define log10 purr_log10_d
#define pow purr_pow_d
#define __sin purr_kernel_sin_d
#define __cos purr_kernel_cos_d
#define __tan purr_kernel_tan_d
#define __rem_pio2 purr_kernel_rem_pio2_d
#define __rem_pio2_large purr_kernel_rem_pio2_large_d
#define scalbn purr_math_scalbn_d

int __rem_pio2_large(double *, double *, int, int, int);
int __rem_pio2(double, double *);
double __sin(double, double, int);
double __cos(double, double);
double __tan(double, double, int);
double scalbn(double, int);
