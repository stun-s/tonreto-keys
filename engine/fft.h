// Transforms of a power of two points, in place and without the 1/N, in float for the sound as it's made and in
// double for working out the room's answer.
#pragma once
#include "small.h"

// The audio's rate, unless a build sets another with -DSR, or a file does, as lite.c. Everything else the engine works
// with follows from it.
#ifndef SR
#define SR 48000
#endif
#define BLOCK 128     // sound is made this many samples at a time
#define BINS (BLOCK + 1)
#define FFT_SIZE (2 * BLOCK)
#define FFT_MOST 2048           // the most points a float transform has
// The highest an overtone is played at, a little under half the rate, past which it would fold back
#define HEARD_TOP (14500 < 0.47 * SR ? 14500.0 : 0.47 * SR)
#define POW2_AT_LEAST(n) ((n) <= 1 << 15 ? 1 << 15 : (n) <= 1 << 16 ? 1 << 16 : (n) <= 1 << 17 ? 1 << 17 : (n) <= 1 << 18 ? 1 << 18 : (n) <= 1 << 19 ? 1 << 19 : 1 << 20)
#define LONG POW2_AT_LEAST(SR * 27 / 10 + 1024)   // the most points a double transform has, enough for the room's answer of 2.4 s and its color

// The tables are the same for every engine, so a program holding several has one set, made once, as piano.c says.
// random.h's, strike.h's and room.h's are made and shared the same way.
static float fft_cos[FFT_MOST], fft_sin[FFT_MOST];   // the turns of the step that joins halves of h points, from h on
static unsigned short fft_place[FFT_MOST];           // each place with its bits the other way round
static double long_cos[LONG / 2], long_sin[LONG / 2];
// The tables, in TABLE_PARTS parts so a host can spread them over several blocks: the float ones with the first part.
#define TABLE_PARTS 8
static void fft_begin(int part) {
  if (part == 0) {
    for (int half = 1; half < FFT_MOST; half <<= 1) for (int j = 0; j < half; j++) { fft_cos[half + j] = (float)m_cos(PI * j / half); fft_sin[half + j] = (float)m_sin(PI * j / half); }
    for (int i = 1; i < FFT_MOST; i++) fft_place[i] = (unsigned short)(fft_place[i >> 1] >> 1 | (i & 1 ? FFT_MOST / 2 : 0));
  }
  for (int i = part * (LONG / 2 / TABLE_PARTS); i < (part + 1) * (LONG / 2 / TABLE_PARTS); i++) { long_cos[i] = m_cos(TAU * i / LONG); long_sin[i] = m_sin(TAU * i / LONG); }
}

// n is 8 or more. Two real sounds go through as one, the second in im, and `parted` tells their halves apart.
static void fft(float *re, float *im, int n, int back) {
  int over = __builtin_ctz(FFT_MOST / n); float way = back ? 1 : -1;
  for (int i = 1; i < n; i++) {
    int j = fft_place[i] >> over;
    if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int i = 0; i < n; i += 4) {   // the first two steps, whose turns are none and a quarter
    float *r = re + i, *m = im + i, ar = r[0] + r[1], ai = m[0] + m[1], br = r[0] - r[1], bi = m[0] - m[1], cr = r[2] + r[3], ci = m[2] + m[3], dr = way * (r[2] - r[3]), di = way * (m[2] - m[3]);
    r[0] = ar + cr; m[0] = ai + ci; r[2] = ar - cr; m[2] = ai - ci; r[1] = br - di; m[1] = bi + dr; r[3] = br + di; m[3] = bi - dr;
  }
  for (int half = 4; half < n; half <<= 1) for (int i = 0; i < n; i += 2 * half) for (int j = 0; j < half; j += 4) {
    v4 c = *(const v4u *)(fft_cos + half + j), s = way * *(const v4u *)(fft_sin + half + j); v4u *ar = (v4u *)(re + i + j), *ai = (v4u *)(im + i + j), *br = (v4u *)(re + i + half + j), *bi = (v4u *)(im + i + half + j);
    v4 xr = *ar, xi = *ai, yr = *br, yi = *bi, tr = yr * c - yi * s, ti = yr * s + yi * c;
    *ar = xr + tr; *ai = xi + ti; *br = xr - tr; *bi = xi - ti;
  }
}
// The half of what fft made of two real sounds together that's each one's own, n / 2 + 1 places of it
static void parted(const float *re, const float *im, int n, float *ar, float *ai, float *br, float *bi) {
  for (int b = 0; b <= n / 2; b++) { int k = (n - b) & (n - 1); ar[b] = 0.5f * (re[b] + re[k]); ai[b] = 0.5f * (im[b] - im[k]); br[b] = 0.5f * (im[b] + im[k]); bi[b] = 0.5f * (re[k] - re[b]); }
}
// y plus x times h, place by place
static void times_added(float *restrict yr, float *restrict yi, const float *restrict xr, const float *restrict xi, const float *restrict hr, const float *restrict hi, int n) {
  for (int b = 0; b < n; b++) { yr[b] += xr[b] * hr[b] - xi[b] * hi[b]; yi[b] += xr[b] * hi[b] + xi[b] * hr[b]; }
}
// The same in double, for the room's answer.
static void fft_long(double *re, double *im, int n, int back) {
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int size = 2; size <= n; size <<= 1) {
    int half = size >> 1, stride = LONG / size;
    for (int i = 0; i < n; i += size) for (int j = 0; j < half; j++) {
      double c = long_cos[j * stride], s = back ? long_sin[j * stride] : -long_sin[j * stride];
      int a = i + j, b = a + half;
      double tr = re[b] * c - im[b] * s, ti = re[b] * s + im[b] * c;
      re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
    }
  }
}
