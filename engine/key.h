// A key: all of it that doesn't depend on how hard it's struck or on chance,
// kept for every key and made again when the piano changes. An overtone is up to eight dying tones, a quick one, a
// slow one and as many as six more, and one against them all that's gone as they build, so it begins from nothing.
#pragma once
#include "small.h"
#include "params.h"
#include "random.h"
#include "tones.h"

typedef struct {
  int midi, sounding;                         // sounding: how many of its overtones lie low enough to be played
  double hz[OVERTONES], off[TONES_PER][OVERTONES];     // each overtone's pitch, and how far from it each of its tones is tuned, Hz
  double fall[A_TONES][OVERTONES];            // how fast each of its tones falls, the last being the one gone as they build, 1/s
  double beside[TONES_PER][OVERTONES];        // how loud each starts beside the quick one
  Z start[OVERTONES], lean[TONES_PER][2][OVERTONES];   // where each overtone starts, a point on the circle, and each of its tones' own size and turn at either side
  Z sample[TONES_PER][OVERTONES], block[TONES_PER][OVERTONES]; // how far a sample and a block turn each tone
  double damp[OVERTONES];                     // how fast the damper stops each overtone once it's down, 1/s, and 0 on a key without one
  double lf[OVERTONES], octaves[OVERTONES];   // its pitch in log2 Hz, and how many octaves it lies over 500 Hz, to 4
  double tilt_from[OVERTONES];                // what a blow of 2 m/s would add to it by the curve that slides and by its own bend
  int pitch_i[OVERTONES]; float pitch_w[OVERTONES];    // where each overtone sits among the PITCHES knots, for strike variation
  float less_start[OVERTONES], less_linger[OVERTONES]; // dB taken off to preserve mean power across varied strikes
  double lasts[2][OVERTONES];                 // how much each overtone sounds over its first half second for the size it starts at, by power, without move.linger and with it
} Key;

// A value at each of PITCHES read at a pitch, straight between them in log
static double at_pitch(const float *v, double hz) { return along(m_log2((hz > PITCH_LO ? hz : PITCH_LO) / PITCH_LO) / m_log2(PITCH_HI / PITCH_LO) * (PITCHES - 1), v, PITCHES); }
// What a strike's draws come to, held gently within the most its kind may move, `most` read at place i and w of the way to the next. 0 is no limit
enum { VARY_BURST, VARY_DIES, VARY_START, VARY_LINGER, VARY_FALL, VARY_BEAT, VARY_TURN };   // vary.limit's kinds
static double held_within(const Params *L, int kind, int i, double w, double v) { double most = L->vary.limit[kind][i] * (1 - w) + L->vary.limit[kind][i + 1] * w; return most > 0 ? most * m_tanh(v / most) : v; }
// s a tone at a pitch takes to build after a strike, as 1 - exp(-t / this)
static double builds(const Params *L, double hz) {
  double low = hz > PITCH_LO ? hz : PITCH_LO; return m_exp(clip(BUILD_AT + BUILD_OCTAVE * m_log2(low / 1000) + at_pitch(L->attack.build, low), -1.6, 3.7) + inside(L->move.build, PARAM_move_build)) / 1000;
}

// The curve every key brightens along: dB a blow of x dB adds at a pitch, lf in log2 Hz, over what it
// adds everywhere, on a key z two octaves from middle C. It slides up as the blow gets harder. slid is it at a blow, before
// what it is at one of 2 m/s is taken off.
static double slid(const float *by, double lf, double blow, double z) {   // by: SLIDE, or another laid out like it
  double b = clip(blow, -22, 14) / 10, u = lf - by[0] * b - by[1] * b * b - by[2] * z - by[3] * z * z, high = 0; int i = 0;
  while (i < 7 && u > SLIDE_AT[i + 1]) { high += by[4 + i] * ((double)SLIDE_AT[i + 1] - SLIDE_AT[i]); i++; }
  return high + by[4 + i] * (u - SLIDE_AT[i]);
}
static double key_z(int midi) { return (midi - 60) / 24.0; }
// The same for a piano whose overtones go blow.curve of the way from SLIDE to BY_BLOW
static double overtones_slid(const Params *L, double lf, double blow, double z) {
  double to = inside(L->blow.curve, PARAM_blow_curve), one = slid(SLIDE, lf, blow, z); return to > 0 ? one + to * (slid(BY_BLOW, lf, blow, z) - one) : one;
}
// dB that an overtone's own bend adds at a blow of x dB over 2 m/s, before what it is at one of 2 m/s is taken off. at: its place in the list
static double bends(const Params *L, int at, double x) { double v = clip(x, L->overtone.bend_from[at], L->overtone.bend_to[at]); return (L->overtone.bend[at] * v + L->overtone.bend_slope[at]) * v; }
// dB a blow adds to a key's strike's own sound at a pitch, its brightening taken at `hard` dB, over what it adds everywhere: by
// SLIDE as far as the key follows it, or where strike.apart says so by STRUCK
static double strike_brightens(const Params *L, int midi, double lf, double hard) {
  double apart = inside(L->strike.apart, PARAM_strike_apart), z = key_z(midi), by = apart < 1 ? (1 - apart) * L->strike.follows[midi - 21] * (slid(SLIDE, lf, hard, z) - slid(SLIDE, lf, 0, z)) : 0;
  if (apart > 0) by += apart * clip((STRUCK_NONE - midi) / (STRUCK_NONE - STRUCK_ALL), 0, 1.2) * (slid(STRUCK, lf, hard > STRUCK_FROM ? hard : STRUCK_FROM, z) - slid(STRUCK, lf, 0, z));
  if (apart > 0 && hard < STRUCK_FROM) by += apart * clip((120 - midi) / 84.0, 0, 1.2) * (slid(SLIDE, lf, hard, z) - slid(SLIDE, lf, STRUCK_FROM, z));
  return by;
}

#define HELD_OVER 0.5   // s, the start of a note whose loudness move.bright and move.linger leave as it was
static void key_make(const Params *L, int midi, Key *k) {
  int q = midi - 21; double slower = m_exp(inside(L->move.fall, PARAM_move_fall)), wider = m_exp(inside(L->move.apart, PARAM_move_apart)), linger = from_db(inside(L->move.linger, PARAM_move_linger));
  double vary = L->vary.width * inside(L->move.vary, PARAM_move_vary);
  double stops = m_exp(inside(L->damper.base, PARAM_damper_base)) * m_exp2(inside(L->damper.key_slope, PARAM_damper_key_slope) * (midi - 60)), steeper = inside(L->damper.hf_slope, PARAM_damper_hf_slope);
  k->midi = midi; k->sounding = 0;
  for (int n = FIRST[q + 1] - FIRST[q]; n < OVERTONES; n++) k->hz[n] = 1e9;   // it has none there
  for (int n = 0; n < FIRST[q + 1] - FIRST[q]; n++) {
    int at = FIRST[q] + n; double hz = L->overtone.hz[at];
    k->hz[n] = hz; if (hz < HEARD_TOP && k->sounding == n) k->sounding = n + 1;
    double quick = m_exp(L->overtone.quick[at]) * slower, slow = m_exp(L->overtone.slow[at]) * slower;
    k->fall[0][n] = quick; k->fall[1][n] = slow;
    k->fall[TONES_PER][n] = quick + 1 / (builds(L, hz) * m_exp(clip(L->overtone.comes[at], -2.5, 2.5)));
    k->off[0][n] = 0; k->off[1][n] = L->overtone.split[at] * wider;
    k->beside[0][n] = 1; k->beside[1][n] = linger * from_db(L->overtone.lingers[at]);
    for (int j = 2; j < TONES_PER; j++) {
      double beside = L->overtone.more[at][j - 2]; k->beside[j][n] = beside > -60 ? linger * from_db(beside) : 0;
      k->fall[j][n] = slow * m_exp(L->overtone.more_fall[at][j - 2]); k->off[j][n] = L->overtone.more_split[at][j - 2] * wider;
    }
    // A struck string's overtones start from rest, every other one turned over at the bridge
    k->start[n] = z_scale(z_turn(L->overtone.phase[at] - PI / 2), n % 2 ? -1 : 1);
    double side = L->overtone.side[at], turn = L->overtone.turn[at];
    for (int s = 0; s < 2; s++) {
      double way = s ? -1 : 1, one = from_db(way * side / 2), two = from_db(way * (side + L->overtone.side_slow[at]) / 2);
      k->lean[0][s][n] = z_scale(z_turn(way * turn / 2), one);
      k->lean[1][s][n] = z_scale(z_turn(way * turn / 2 + L->overtone.turn_slow[at][s]), two * k->beside[1][n]);
      for (int j = 2; j < TONES_PER; j++) k->lean[j][s][n] = z_scale(z_turn(way * turn / 2 + L->overtone.more_turn[at][j - 2][s]), two * k->beside[j][n]);
    }
    for (int j = 0; j < TONES_PER; j++) { double w = TAU * (hz + k->off[j][n]) / SR; k->sample[j][n] = z_turn(w); w *= BLOCK; k->block[j][n] = z_turn(w - TAU * (long)(w / TAU)); }
    k->lasts[0][n] = k->lasts[1][n] = 0;
    for (int j = 0; j < TONES_PER; j++) {
      double l = z_abs(k->lean[j][0][n]), r = z_abs(k->lean[j][1][n]), power = (l * l + r * r) * (1 - m_exp(-2 * HELD_OVER * k->fall[j][n])) / (2 * HELD_OVER * k->fall[j][n]);
      k->lasts[1][n] += power; k->lasts[0][n] += j ? power / (linger * linger) : power;
    }
    double up = m_log2((hz > 100 ? hz : 100) / 500); k->damp[n] = midi >= DAMPERS_END ? 0 : m_exp2(steeper * (up > 0 ? up : 0)) / stops;
    k->lf[n] = m_log2(hz > 30 ? hz : 30); k->octaves[n] = clip(k->lf[n] - m_log2(500), 0, 4);
    k->tilt_from[n] = overtones_slid(L, k->lf[n], 0, key_z(midi)) + bends(L, at, 0);
    double knot = clip(m_log2((hz > PITCH_LO ? hz : PITCH_LO) / PITCH_LO) / m_log2(PITCH_HI / PITCH_LO) * (PITCHES - 1), 0, PITCHES - 1);
    int pi = (int)knot; if (pi > PITCHES - 2) pi = PITCHES - 2; double pw = knot - pi;
    k->pitch_i[n] = pi; k->pitch_w[n] = (float)pw;
    if (vary > 0) {
      double vs = 0, vl = 0;
      for (int d = 0; d < VARY_FREE; d++) {
        double qs = (1 - pw) * L->vary.start[d][pi] + pw * L->vary.start[d][pi + 1] + (n < VARY_COUNTED ? L->vary.start_n[d][n] : 0);
        double ql = (1 - pw) * L->vary.linger[d][pi] + pw * L->vary.linger[d][pi + 1] + (n < VARY_COUNTED ? L->vary.linger_n[d][n] : 0);
        vs += qs * qs; vl += ql * ql;
      }
      k->less_start[n] = (float)(vary * vary * vs * LN10 / 20);
      k->less_linger[n] = (float)(vary * vary * vl * LN10 / 20);
    } else k->less_start[n] = k->less_linger[n] = 0;
  }
}

// How loud an overtone starts, dB, at a blow of x dB over 2 m/s whose brightening is taken at `hard` dB, before anything's held
static double overtone_db(const Params *L, const Key *k, int n, double x, double hard) {
  int at = FIRST[k->midi - 21] + n; return L->overtone.level[at] + x + overtones_slid(L, k->lf[n], hard, key_z(k->midi)) + bends(L, at, x) - k->tilt_from[n] + L->overtone.grow[at] * x;
}
// How many times as fast as after a blow of 2 m/s an overtone's tones fall after one of x dB over it, in log. A blow under .5 m/s slows them no more
static double key_fades(const Params *L, const Key *k, int n, double x) { double low = m_log(0.25), blow = x * LN10 / 20; return inside(L->blow.fades, PARAM_blow_fades) * k->octaves[n] * (blow > low ? blow : low); }
// What every size of a note is times so that move.bright and move.linger leave it as loud as it was: its tones', and its
// strike's own sound's, which goes with the brightening alone, since what lingers is no part of it
typedef struct { double tones, strike; } Hold;
static Hold key_hold(const Params *L, const Key *k, double x) {
  double bright = inside(L->move.bright, PARAM_move_bright), was = 0, bent = 0, all = 0;
  if (bright == 0 && L->move.linger == 0) return (Hold){ 1, 1 };
  for (int n = 0; n < k->sounding; n++) {
    double plain = power_db(overtone_db(L, k, n, x, x)), moved = bright == 0 ? plain : power_db(overtone_db(L, k, n, x, x + bright));
    was += plain * k->lasts[0][n]; bent += moved * k->lasts[0][n]; all += moved * k->lasts[1][n];
  }
  return was > 0 ? (Hold){ m_sqrt(was / all), m_sqrt(was / bent) } : (Hold){ 1, 1 };
}
