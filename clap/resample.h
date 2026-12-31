// Brings the engine's rate to a host's, a sample at a time, by a windowed sinc. Each sample out is read at its
// own moment in the engine's time, from the TAPS engine samples around it, through the sinc for that moment's fraction
// of a sample. The sinc is worked out once for PHASES fractions and read between the two nearest. Its cutoff is CUT of
// the lower rate's half, under a Kaiser window, so going down nothing over the host's half folds back, and going up
// nothing between the engine's samples is made up. The engine has nothing over 20 kHz to begin with.
//
// A sample out at a moment needs the engine's samples up to TAPS / 2 past it, so it asks for those first. Played
// against the host's time, a note is heard that much later, which latency() counts.
#pragma once
#include <math.h>
#include <string.h>

#define TAPS 96
#define PHASES 512
#define CUT 0.96
#define KAISER 8.6

typedef struct {
  double step;                       // the engine's samples a sample out moves on by
  double at;                         // the moment of the next sample out, in the engine's samples
  long have;                         // how many of the engine's samples have been put in
  float x[2][2 * TAPS];              // the last TAPS of them on either side, written twice so they're always in a row
  float table[PHASES + 1][TAPS];
} Resampler;

static double bessel0(double x) { double sum = 1, term = 1; for (int k = 1; k < 40; k++) { term *= x / (2 * k) * (x / (2 * k)); sum += term; } return sum; }

static void resampler_start(Resampler *r, double from, double to) {
  memset(r, 0, sizeof *r);
  r->step = from / to;
  double cut = 0.5 * CUT * (to < from ? to / from : 1);   // in cycles an engine sample
  for (int p = 0; p <= PHASES; p++) for (int i = 0; i < TAPS; i++) {
    double d = i - TAPS / 2 + 1 - (double)p / PHASES, edge = d / (TAPS / 2), x = 2 * cut * d;
    double sinc = x == 0 ? 1 : sin(M_PI * x) / (M_PI * x), window = fabs(edge) >= 1 ? 0 : bessel0(KAISER * sqrt(1 - edge * edge)) / bessel0(KAISER);
    r->table[p][i] = (float)(2 * cut * sinc * window);
  }
}
// Whether the next sample out needs another of the engine's first.
static int resampler_wants(const Resampler *r) { return (long)r->at + TAPS / 2 > r->have - 1; }
static void resampler_put(Resampler *r, float left, float right) {
  int k = (int)(r->have % TAPS);
  r->x[0][k] = r->x[0][k + TAPS] = left; r->x[1][k] = r->x[1][k + TAPS] = right;
  r->have++;
}
static void resampler_take(Resampler *r, float *left, float *right) {
  long n = (long)r->at; double phase = (r->at - n) * PHASES; int p = (int)phase; float w = (float)(phase - p);
  const float *a = r->table[p], *b = r->table[p + 1], *l = r->x[0] + (r->have % TAPS), *g = r->x[1] + (r->have % TAPS);
  float sl[4] = { 0 }, sr[4] = { 0 };   // four sums side by side, which a compiler works at once, as it may not one long one
  for (int i = 0; i < TAPS; i += 4) for (int k = 0; k < 4; k++) { float c = a[i + k] + w * (b[i + k] - a[i + k]); sl[k] += c * l[i + k]; sr[k] += c * g[i + k]; }
  *left = sl[0] + sl[1] + sl[2] + sl[3]; *right = sr[0] + sr[1] + sr[2] + sr[3];
  r->at += r->step;
}
// How far behind the host's time a sample out is read, in the engine's samples.
static int resampler_lag(void) { return TAPS / 2; }
