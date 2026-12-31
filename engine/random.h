// Chance. A strike's draws come from a generator that starts alike whenever the engine's reset, so a piece rendered twice
// is the same twice, and what's a key's own pattern comes from numbers mixed from the key's.
#pragma once
#include "small.h"

#define NORMALS 4096
#define WAVE 1024
static float normals[NORMALS];        // the bell curve at evenly likely places, so a draw is a look and none lies past 3.7
static float wave_cos[WAVE], wave_sin[WAVE];   // a turn, for phases no ear needs finely
#define BELL_TOP 0.3989422804014327   // how high a bell curve stands, 1 over the root of 2 pi
static double bell_under(double x) {   // how much of a bell curve lies under x, by Abramowitz and Stegun's 26.2.17, to 1e-7
  double t = 1 / (1 + 0.2316419 * m_abs(x)), tail = BELL_TOP * m_exp(-x * x / 2) * t * (0.319381530 + t * (-0.356563782 + t * (1.781477937 + t * (-1.821255978 + t * 1.330274429))));
  return x > 0 ? 1 - tail : tail;
}
static void random_begin(void) {
  double x = -3.7;
  for (int i = 0; i < NORMALS; i++) {   // each place found from the one before by Newton's steps
    double p = (i + 0.5) / NORMALS;
    for (int n = 0; n < 12; n++) { double d = BELL_TOP * m_exp(-x * x / 2), step = (p - bell_under(x)) / (d + 1e-9); x += step > 0.3 ? 0.3 : step < -0.3 ? -0.3 : step; }
    normals[i] = (float)x;
  }
  for (int i = 0; i < WAVE; i++) { wave_cos[i] = (float)m_cos(TAU * i / WAVE); wave_sin[i] = (float)m_sin(TAU * i / WAVE); }
}
static inline unsigned mixed(unsigned a, unsigned b) {   // two numbers as one with nothing of either left to see
  unsigned x = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u) * 0x85ebca77u;
  x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x | 1;
}
static inline unsigned roll(unsigned *s) { unsigned x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static inline float normal(unsigned *s) { return normals[roll(s) >> 20]; }
static inline double evenly(unsigned *s) { return (roll(s) >> 8) * (1.0 / 16777216); }   // from 0 up to 1
