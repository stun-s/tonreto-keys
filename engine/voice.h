// A struck note: its overtones' tones, its strike's own sound, and what it pushes
// the strings that answer with. Its tones begin at the strike, each overtone from nothing. When its key's let go with the
// pedal up its damper comes down at the start of the next block, and from there each tone falls at its own rate and the
// damper's together. Put the pedal down again and the damper's lifted off. A tone is left out once it's QUIET of the loudest
// its own note began with, or in time of a louder one struck since. One struck before doesn't count, and one struck since counts for
// more only slowly, or a soft note would lose its high overtones to a loud chord just before it, or to a short one while it's held.
// A voice ends when it has no tones left.
#pragma once
#include "small.h"
#include "fft.h"
#include "params.h"
#include "random.h"
#include "tones.h"
#include "key.h"
#include "strike.h"
#include "answer.h"

#define QUIET 1e-4       // 80 dB
#define FADES (1 - 24.0 / SR)   // what's left after a block of how loud a loud note counts as, about 1.6 dB a second
#define RISES (1 + 88.0 / SR)   // and how much a voice's floor may rise by in one, 6 dB a second
#define COMES_IN (SR < 36000 ? 8 : 16)   // samples every tone's faded in over

typedef struct {
  int on, key, id;       // id is what the host calls the note
  int lead;              // how far into a block it was struck, which its own blocks keep behind the engine's
  long t;                // samples since it was struck
  int held;              // whether its key is still down
  int lands, lifts, damped;   // whether its damper comes down, or is lifted off, at the start of the next block, and whether it's down
  int gives; long gone, lasted;   // 1 from when it's damped until the strings that ring on with what they took from it have been given it, 2 once they have, the engine's clock as it was, and samples from its strike to then
  Tones tones;
  Strike *strike;        // its strike's own sound, while that lasts
  Drive drive;
  double floor, loudest; // how quiet a tone is when it's left out, and how loud the loudest began
  double since;          // how loud the loudest struck since began, coming down as FADES has it
  double now, top;       // how loud its tones are together at the end of the last block, and the loudest they've been
} Voice;

// A key struck at speed m/s, its every pitch moved by ratio and its every size by gain, as a host asks for a note. What's a
// strike's own is drawn from dice as VARY_FREE normals through the piano's variation matrix. ways [WAYS], if there's a
// strike, is given its power as it pushes the strings that answer.
static void voice_strike(Voice *v, const Params *L, const Key *k, double speed, double ratio, double gain, unsigned *dice, Strike *strike, float *ways) {
  double x = 20 / LN10 * m_log(clip(speed, m_exp(LOG_SPEED_LO), m_exp(LOG_SPEED_HI)) / 2), hard = x + inside(L->move.bright, PARAM_move_bright), loudest = 0; Drive *d = &v->drive; int q = k->midi - 21; const Hold hold = key_hold(L, k, x);
  double vary = L->vary.width * inside(L->move.vary, PARAM_move_vary);
  float u[VARY_FREE], start_p[PITCHES] = { 0 }, linger_p[PITCHES] = { 0 }, fall_p[PITCHES] = { 0 }, beat_p[PITCHES] = { 0 }, turn_p[PITCHES] = { 0 };
  float start_n[VARY_COUNTED] = { 0 }, linger_n[VARY_COUNTED] = { 0 }, fall_n[VARY_COUNTED] = { 0 }, beat_n[VARY_COUNTED] = { 0 }, turn_n[VARY_COUNTED] = { 0 };
  for (int i = 0; i < VARY_FREE; i++) u[i] = (float)(vary * normal(dice));
  if (vary > 0) {
    for (int i = 0; i < VARY_FREE; i++) {
      float ui = u[i];
      for (int p = 0; p < PITCHES; p++) {
        start_p[p] += ui * L->vary.start[i][p]; linger_p[p] += ui * L->vary.linger[i][p]; fall_p[p] += ui * L->vary.fall[i][p];
        beat_p[p] += ui * L->vary.beat[i][p]; turn_p[p] += ui * L->vary.turn[i][p];
      }
      for (int n = 0; n < VARY_COUNTED; n++) {
        start_n[n] += ui * L->vary.start_n[i][n]; linger_n[n] += ui * L->vary.linger_n[i][n]; fall_n[n] += ui * L->vary.fall_n[i][n];
        beat_n[n] += ui * L->vary.beat_n[i][n]; turn_n[n] += ui * L->vary.turn_n[i][n];
      }
    }
  }
  __builtin_memset(v, 0, sizeof *v);
  v->on = 1; v->key = q; v->held = 1; v->strike = strike; d->key = q; d->tones = A_TONES;
  for (int n = 0; n < k->sounding; n++) {
    double hz = k->hz[n] * ratio; if (hz >= HEARD_TOP) continue;
    d->sounding = n + 1; d->stop[n] = (float)k->damp[n];
    int pi = k->pitch_i[n]; double pw = k->pitch_w[n], pm = 1 - pw;
    double start = held_within(L, VARY_START, pi, pw, start_p[pi] * pm + start_p[pi + 1] * pw + (n < VARY_COUNTED ? start_n[n] : 0));
    double linger = held_within(L, VARY_LINGER, pi, pw, linger_p[pi] * pm + linger_p[pi + 1] * pw + (n < VARY_COUNTED ? linger_n[n] : 0));
    double fall = m_exp(held_within(L, VARY_FALL, pi, pw, fall_p[pi] * pm + fall_p[pi + 1] * pw + (n < VARY_COUNTED ? fall_n[n] : 0)) + key_fades(L, k, n, x));
    double beat = held_within(L, VARY_BEAT, pi, pw, beat_p[pi] * pm + beat_p[pi + 1] * pw + (n < VARY_COUNTED ? beat_n[n] : 0));
    double turn = held_within(L, VARY_TURN, pi, pw, turn_p[pi] * pm + turn_p[pi + 1] * pw + (n < VARY_COUNTED ? turn_n[n] : 0));
    double size = gain * hold.tones * from_db(clip(overtone_db(L, k, n, x, hard) + start - k->less_start[n], -160, 20)), lingers = from_db(linger - k->less_linger[n]); Z at = z_scale(z_mul(k->start[n], z_turn(turn)), size), later = z_scale(z_mul(at, z_turn(beat)), lingers), sum[2] = { { 0, 0 }, { 0, 0 } }; double whole = 0;
    for (int j = 0; j < TONES_PER; j++) {
      Z ways_[2]; if (k->beside[j][n] == 0) { d->re[j][n] = d->im[j][n] = 0; d->fall[j][n] = 1; d->hz[j][n] = (float)hz; continue; }
      for (int s = 0; s < 2; s++) { ways_[s] = z_mul(j ? later : at, k->lean[j][s][n]); sum[s] = z_add(sum[s], ways_[s]); }
      double off = (hz + k->off[j][n]) / SR, far = off * BLOCK, beside = k->beside[j][n] * (j ? lingers : 1); double a = z_abs(ways_[0]), b = z_abs(ways_[1]); if (a < b) a = b; if (a > loudest) loudest = a;
      tones_add(&v->tones, ratio == 1 ? k->sample[j][n] : z_turn(TAU * off), ratio == 1 ? k->block[j][n] : z_turn(TAU * (far - (long)far)), k->fall[j][n] * fall, k->damp[n], ways_);
      whole += beside; d->re[j][n] = (float)(at.re * beside); d->im[j][n] = (float)(at.im * beside); d->fall[j][n] = (float)(k->fall[j][n] * fall); d->hz[j][n] = (float)(hz + k->off[j][n]);
    }
    double up = k->fall[0][n] * fall + k->fall[TONES_PER][n] - k->fall[0][n], off = hz / SR, far = off * BLOCK; Z gone[2] = { z_scale(sum[0], -1), z_scale(sum[1], -1) };   // against them all, gone as they build
    tones_add(&v->tones, ratio == 1 ? k->sample[0][n] : z_turn(TAU * off), ratio == 1 ? k->block[0][n] : z_turn(TAU * (far - (long)far)), up, k->damp[n], gone);
    d->re[TONES_PER][n] = (float)(-at.re * whole); d->im[TONES_PER][n] = (float)(-at.im * whole); d->fall[TONES_PER][n] = (float)up; d->hz[TONES_PER][n] = (float)hz;
  }
  v->loudest = v->since = loudest; v->floor = QUIET * loudest; tones_quiet(&v->tones, v->floor);
  if (strike) {
    strike_start(strike, L, k->midi, x, hard, gain * hold.strike, u, dice);
    double apart = m_exp2(m_log2(WAYS_HI / WAYS_LO) / (WAYS - 1)) - 1;
    for (int w = 0; w < WAYS; w++) ways[w] = (float)((double)strike->size[w] * strike->size[w] / (way_hz[w] * apart) / (2 * m_exp(L->strike.fall[w])));   // power a Hz, over twice its fall
  } else roll(dice);   // as a strike does, so what's drawn after it is the same with one and without
}

// One block of a voice added to out
static void voice_block(Voice *v, float (*out)[BLOCK]) {
  if (v->lifts) { tones_damp(&v->tones, 1); v->damped = v->lifts = 0; }
  if (v->lands) { tones_damp(&v->tones, 0); v->damped = 1; v->lands = 0; }
  if (v->t == 0) {
    float first[2][BLOCK] = { { 0 } }; tones_block(&v->tones, first);
    for (int i = 0; i < BLOCK; i++) { float r = i < COMES_IN ? (float)i / COMES_IN : 1; r = r * r * r * (10 + r * (6 * r - 15)); out[0][i] += r * first[0][i]; out[1][i] += r * first[1][i]; }
  } else tones_block(&v->tones, out);
  if (v->strike && !strike_block(v->strike, out)) v->strike = 0;
  v->now = tones_quiet(&v->tones, v->floor); if (v->now > v->top) v->top = v->now;
  v->t += BLOCK;
  if (!v->tones.n && !v->strike) v->on = 0;
}
// The note's tones as they stand t samples on, those over `least`, for the strings to be pushed with
static void push_with(Push *p, const Drive *d, long t, float least) {
  double at = (double)t / SR; int count = 0, o = 0; p->key = d->key; p->damped = 0;
  for (int n = 0; n < d->sounding; n++) {
    double size = 0, fall = 0, hz = 0; p->first[o] = count; p->gone[o].fall = 0;
    for (int j = 0; j < d->tones; j++) {
      double re = d->re[j][n], im = d->im[j][n], loud = m_abs(re) + m_abs(im), left = loud > least ? m_exp(-d->fall[j][n] * at) : 0; loud *= left; if (loud <= least) continue;
      double cycles = d->hz[j][n] * at; Z z = t ? z_mul((Z){ re, im }, z_scale(z_turn(TAU * (cycles - (long)cycles)), left)) : (Z){ re, im };
      if (j == TONES_PER) { p->gone[o].re = (float)z.re; p->gone[o].im = (float)z.im; p->gone[o].fall = d->fall[j][n]; p->gone[o].hz = d->hz[j][n]; continue; }
      p->re[count] = (float)z.re; p->im[count] = (float)z.im; p->fall[count] = d->fall[j][n]; p->hz[count++] = d->hz[j][n]; size += loud; fall += loud * d->fall[j][n]; hz += loud * d->hz[j][n];
    }
    if (count == p->first[o] && p->gone[o].fall == 0) continue;
    double re = 0, im = 0, more_re = 0, more_im = 0; if (size > 0) { fall /= size; hz /= size; }
    for (int k = p->first[o]; k < count; k++) { double a = p->fall[k] - fall, b = TAU * (p->hz[k] - hz); re += p->re[k]; im += p->im[k]; more_re += a * p->re[k] + b * p->im[k]; more_im += a * p->im[k] - b * p->re[k]; }
    p->stop[o] = (float)(d->stop[n] > 1 ? d->stop[n] : 1); p->all[o].re = (float)re; p->all[o].im = (float)im; p->all[o].more_re = (float)more_re; p->all[o].more_im = (float)more_im; p->all[o].fall = (float)fall; p->all[o].hz = (float)hz; o++;
  }
  p->overtones = o; p->first[o] = count; p->count = count;
}
