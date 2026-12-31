// A list of dying tones, worked four at a time. Each is a point turning and shrinking, heard at either side through a gain
// of its own. It's kept in double from block to block, so its pitch holds for as long as it sounds, and turned in float
// through a block. A tone is dropped once it's too quiet to keep, and the last one takes its place, so the list stays whole.
#pragma once
#include "small.h"
#include "fft.h"
#include "params.h"

#define ABREAST 3          // fours of tones worked side by side, so each sample needn't wait on the one before
#define TONES_PER 8        // an overtone's decaying tones: quick, slow, and as many as six more
#define A_TONES (TONES_PER + 1)   // plus the one against them all, gone as they build
#define LIST (A_TONES * OVERTONES)
_Static_assert(LIST % (4 * ABREAST) == 0, "the list is worked 4 * ABREAST tones at a time");

typedef struct {
  int n;
  double re[LIST], im[LIST], block_re[LIST], block_im[LIST];   // where each is, and what a block makes of it
  v4 less_re[LIST / 4], sample_im[LIST / 4];                   // and a sample, its real part less 1, which a float would lose the end of
  v4 way_re[2][LIST / 4], way_im[2][LIST / 4];                 // its gain at either side
  float size[LIST], damp[LIST];                                // the larger gain's size, and its damper's rate, 1/s
} Tones;

static inline float across(v4 x) { return x[0] + x[1] + x[2] + x[3]; }
static inline v4 all(float x) { return (v4){ x, x, x, x }; }

// A tone from now on, that a sample turns by `sample` and a block by `block` and that falls by `fall` nepers a second, at the size and turn its gains have
static void tones_add(Tones *T, Z sample, Z block, double fall, double damp, const Z *ways) {
  if (T->n == LIST) return;
  int j = T->n++, f = j / 4, l = j % 4; double s = m_exp(-fall / SR), b = m_exp(-fall * BLOCK / SR), left = z_abs(ways[0]), right = z_abs(ways[1]);
  T->re[j] = 1; T->im[j] = 0; T->block_re[j] = b * block.re; T->block_im[j] = b * block.im;
  T->less_re[f][l] = (float)(s * sample.re - 1); T->sample_im[f][l] = (float)(s * sample.im);
  for (int w = 0; w < 2; w++) { T->way_re[w][f][l] = (float)ways[w].re; T->way_im[w][f][l] = (float)ways[w].im; }
  T->size[j] = (float)(left > right ? left : right); T->damp[j] = (float)damp;
}
static void tones_drop(Tones *T, int j) {
  int last = --T->n, f = j / 4, l = j % 4, g = last / 4, m = last % 4;
  T->re[j] = T->re[last]; T->im[j] = T->im[last]; T->block_re[j] = T->block_re[last]; T->block_im[j] = T->block_im[last];
  T->less_re[f][l] = T->less_re[g][m]; T->sample_im[f][l] = T->sample_im[g][m];
  for (int w = 0; w < 2; w++) { T->way_re[w][f][l] = T->way_re[w][g][m]; T->way_im[w][f][l] = T->way_im[w][g][m]; }
  T->size[j] = T->size[last]; T->damp[j] = T->damp[last];
  T->re[last] = T->im[last] = 0;   // so the four it was in hear nothing of it
}
// Drops those too quiet to keep, and says how loud the rest are together, as the sum of their sizes heard, squared
static double tones_quiet(Tones *T, double floor) {
  double kept = 0;
  for (int j = T->n - 1; j >= 0; j--) { double s = T->size[j], p = (T->re[j] * T->re[j] + T->im[j] * T->im[j]) * s * s; if (p < floor * floor) tones_drop(T, j); else kept += p; }
  return kept;
}
// Their damper comes down, from the start of this block, or with `up` is lifted off again, so each falls at its own rate alone
static void tones_damp(Tones *T, int up) {
  for (int j = 0; j < T->n; j++) if (T->damp[j] > 0) {
    double by = up ? T->damp[j] : -T->damp[j], b = m_exp(by * BLOCK / SR); double s = m_exp(by / SR);
    T->block_re[j] *= b; T->block_im[j] *= b; T->less_re[j / 4][j % 4] = (float)(s * T->less_re[j / 4][j % 4] + (s - 1)); T->sample_im[j / 4][j % 4] = (float)(s * T->sample_im[j / 4][j % 4]);
  }
}
// ABREAST fours of tones as they're heard at either side, for a block. There a tone is x, and changes by d to the next sample.
// Its turn and its fall make the next change out of this one and x, by `keep` and `pull`, so neither side needs the point itself.
typedef struct { v4 x[2][ABREAST], d[2][ABREAST], keep[ABREAST], pull[ABREAST]; } Heard;
// Four of them from where they are, their step less 1, and their gains at either side
static inline void heard_from(Heard *h, int a, v4 zr, v4 zi, v4 cr, v4 ci, const v4 *way_re, const v4 *way_im) {
  v4 wr = zr * cr - zi * ci, wi = zr * ci + zi * cr;
  for (int s = 0; s < 2; s++) { h->x[s][a] = way_re[s] * zr - way_im[s] * zi; h->d[s][a] = way_re[s] * wr - way_im[s] * wi; }
  h->pull[a] = cr * cr + ci * ci; h->keep[a] = 1.0f + 2.0f * cr;
}
static inline void heard_added(const Heard *from, v4 (*heard)[BLOCK]) {
  Heard h = *from;
  for (int i = 0; i < BLOCK; i++) {
    v4 l = h.x[0][0], r = h.x[1][0];
    for (int a = 1; a < ABREAST; a++) { l += h.x[0][a]; r += h.x[1][a]; }
    heard[0][i] += l; heard[1][i] += r;
    for (int a = 0; a < ABREAST; a++) for (int s = 0; s < 2; s++) { v4 was = h.x[s][a]; h.x[s][a] = was + h.d[s][a]; h.d[s][a] = h.keep[a] * h.d[s][a] - h.pull[a] * was; }
  }
}
// A block of them added to out, each then carried on to the start of the next
static void tones_block(Tones *T, float (*out)[BLOCK]) {
  v4 heard[2][BLOCK];
  if (!T->n) return;
  for (int i = 0; i < BLOCK; i++) heard[0][i] = heard[1][i] = all(0);
  for (int f = 0; f < T->n; f += 4 * ABREAST) {
    Heard h;
    for (int a = 0; a < ABREAST; a++) {
      const double *re = T->re + f + 4 * a, *im = T->im + f + 4 * a; int g = f / 4 + a;
      heard_from(&h, a, (v4){ (float)re[0], (float)re[1], (float)re[2], (float)re[3] }, (v4){ (float)im[0], (float)im[1], (float)im[2], (float)im[3] }, T->less_re[g], T->sample_im[g], (v4[2]){ T->way_re[0][g], T->way_re[1][g] }, (v4[2]){ T->way_im[0][g], T->way_im[1][g] });
    }
    heard_added(&h, heard);
  }
  for (int i = 0; i < BLOCK; i++) { out[0][i] += across(heard[0][i]); out[1][i] += across(heard[1][i]); }
  for (int j = 0; j < T->n; j++) {
    double r = T->re[j] * T->block_re[j] - T->im[j] * T->block_im[j];
    T->im[j] = T->re[j] * T->block_im[j] + T->im[j] * T->block_re[j]; T->re[j] = r;
  }
}
