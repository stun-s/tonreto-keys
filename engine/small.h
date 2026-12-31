// The small things every part of the engine uses: the bits of math a host gives, a number held inside
// bounds, reading a curve between its points, and complex numbers.
//
// What's worked every sample is float. What's worked out once, or once a block, may be double where that's simpler,
// since a wasm scalar costs the same either way.
#pragma once

#ifdef __wasm__
__attribute__((import_module("env"), import_name("sin"))) double host_sin(double);
__attribute__((import_module("env"), import_name("exp2"))) double host_exp2(double);
__attribute__((import_module("env"), import_name("log2"))) double host_log2(double);
#define EXPORT(name) __attribute__((export_name(#name)))
#else
double host_sin(double), host_exp2(double), host_log2(double);   // native.c gives them
#ifdef ENGINE_INSIDE   // built into a program of its own, such as a plugin, which shows a host none of the engine's calls
#define EXPORT(name)
#else
#define EXPORT(name) __attribute__((visibility("default")))
#endif
#endif

#define PI 3.141592653589793
#define TAU 6.283185307179586
static inline double m_sqrt(double x) { return __builtin_sqrt(x); }
static inline double m_abs(double x) { return x < 0 ? -x : x; }
static inline double m_sin(double x) { return host_sin(x); }
static inline double m_cos(double x) { return host_sin(x + PI / 2); }
static inline double m_exp(double x) { return host_exp2(x * 1.4426950408889634); }   // 1 / ln 2
static inline double m_log(double x) { return host_log2(x) * 0.6931471805599453; }   // ln 2
static inline double m_log2(double x) { return host_log2(x); }
static inline double m_exp2(double x) { return host_exp2(x); }
static inline double m_pow(double a, double b) { return host_exp2(b * host_log2(a)); }

// x held inside a param's bounds
#define inside(x, param) clip(x, PARAM_PLACES[param].lo, PARAM_PLACES[param].hi)
#define none(x, param) ((x) <= PARAM_PLACES[param].lo)   // for a level whose lowest is no sound at all
static inline double clip(double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; }

// A curve's value at x, straight between the points either side of it and level past either end.
static double interp(double x, const float *xs, const float *ys, int n) {
  if (x <= xs[0]) return ys[0];
  for (int i = 1; i < n; i++) if (x <= xs[i]) return ys[i - 1] + ((double)ys[i] - ys[i - 1]) * (x - xs[i - 1]) / ((double)xs[i] - xs[i - 1]);
  return ys[n - 1];
}

static inline double m_tanh(double x) { if (x > 20) return 1; if (x < -20) return -1; double e = m_exp(2 * x); return (e - 1) / (e + 1); }
// The angle whose tangent is x, by halving it three times and then summing its series.
static double m_atan(double x) {
  int neg = x < 0, inv; if (neg) x = -x;
  if ((inv = x > 1)) x = 1 / x;
  for (int i = 0; i < 3; i++) x = x / (1 + m_sqrt(1 + x * x));
  double x2 = x * x, term = x, sum = 0;
  for (int k = 0; k < 12; k++) { sum += term / (2 * k + 1); term *= -x2; }
  sum *= 8;
  if (inv) sum = PI / 2 - sum;
  return neg ? -sum : sum;
}
static double m_atan2(double y, double x) {
  if (x > 0) return m_atan(y / x);
  if (x < 0) return y >= 0 ? m_atan(y / x) + PI : m_atan(y / x) - PI;
  return y > 0 ? PI / 2 : y < 0 ? -PI / 2 : 0;
}

// A low-pass of `taps` taps passing up to `cut` of the half rate, under a Kaiser window of 5, scaled to pass a steady
// level at one, as scipy's firwin(taps, cut, window=('kaiser', 5.0)) makes it.
static double bessel0(double x) { double sum = 1, term = 1; for (int k = 1; k < 40; k++) { term *= x / (2 * k) * (x / (2 * k)); sum += term; } return sum; }
static void kaiser_lowpass(double cut, long taps, double *h) {
  double sum = 0;
  for (long n = 0; n < taps; n++) {
    double m = n - (taps - 1) / 2.0, x = cut * m, r = 2.0 * n / (taps - 1) - 1;
    h[n] = cut * (x == 0 ? 1 : m_sin(PI * x) / (PI * x)) * bessel0(5 * m_sqrt(1 - r * r)) / bessel0(5); sum += h[n];
  }
  for (long n = 0; n < taps; n++) h[n] /= sum;
}

// A curve whose points are at 0, 1, 2 and so on, straight between them and level past either end.
static double along(double x, const float *ys, int n) {
  if (x <= 0) return ys[0];
  if (x >= n - 1) return ys[n - 1];
  int i = (int)x; return ys[i] + ((double)ys[i + 1] - ys[i]) * (x - i);
}
#define LN10 2.302585092994046
#define LN1000 6.907755278982137   // how many times over a sound falls by e as it falls 60 dB
static inline double from_db(double db) { return m_exp(db * (LN10 / 20)); }   // decibels as a factor on size
static inline double power_db(double db) { return m_exp2(db * 0.33219280948873623); }   // and on power, 10^(db / 10), by the log of 10 to base 2 over 10

typedef float v4 __attribute__((vector_size(16)));
typedef int v4i __attribute__((vector_size(16)));     // and which of them something's true of
typedef float v4u __attribute__((vector_size(16), aligned(4), may_alias));   // four floats that may start anywhere
typedef struct { double re, im; } Z;    // a complex number as it's worked out once
static inline Z z_add(Z a, Z b) { return (Z){ a.re + b.re, a.im + b.im }; }
static inline Z z_sub(Z a, Z b) { return (Z){ a.re - b.re, a.im - b.im }; }
static inline Z z_mul(Z a, Z b) { return (Z){ a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re }; }
static inline Z z_div(Z a, Z b) { double d = b.re * b.re + b.im * b.im; return (Z){ (a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d }; }
static inline Z z_scale(Z a, double s) { return (Z){ a.re * s, a.im * s }; }
static inline double z_abs(Z a) { return m_sqrt(a.re * a.re + a.im * a.im); }
static inline Z z_turn(double angle) { return (Z){ m_cos(angle), m_sin(angle) }; }   // a point on the circle
static inline Z z_exp(Z a) { return z_scale(z_turn(a.im), m_exp(a.re)); }
static inline Z z_log(Z a) { return (Z){ m_log(z_abs(a)), m_atan2(a.im, a.re) }; }
static inline Z z_sqrt(Z a) {   // the principal root, as numpy takes it
  double r = z_abs(a), re = m_sqrt((r + a.re) / 2), im = m_sqrt((r - a.re) / 2 > 0 ? (r - a.re) / 2 : 0);
  return (Z){ re, a.im < 0 ? -im : im };
}
