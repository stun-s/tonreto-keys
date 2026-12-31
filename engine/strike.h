// The strike's own sound, beside its note's overtones: noise, at a level of its own for each key in each of WAYS stretches of
// pitch, that builds as a tone there does and is gone in STRIKE_LASTS. It stands for tones 2.5 Hz apart, each begun at
// a turn of chance, which would take one long transform a fall. Here it's drawn as it goes, a short transform at a time, at the
// power those tones have, so a strike costs next to nothing as it lands: the lows in long pieces, which tell their pitches
// apart, and the highs in short ones, which follow how fast they come and go. Every piece overlaps the next by half.
//
// The chance is the key's own, so a key's strikes have a pattern in common. A share of it, vary.fresh, is new each time, and
// the rest turns with how hard the blow is, as vary.parts says.
#pragma once
#include "small.h"
#include "fft.h"
#include "params.h"
#include "random.h"
#include "key.h"

#define GRID 2.5                        // Hz apart those tones lie, 1 over STRIKE_LASTS
#define LOTS 3                          // lows, middles and highs, each in pieces of its own length
#define PIECE_MOST FFT_MOST
#define SHORTER (SR < 36000 ? 2 : 1)     // so a piece lasts about as long at half the rate, but for the highs', which can't be under two blocks
static const int PIECE[LOTS] = { 2048 / SHORTER, 512 / SHORTER, 256 };
static const double LOT_EDGE[LOTS + 1][2] = { { 0, 1 }, { 180, 260 }, { 1400, 2000 }, { 1e6, 2e6 } };   // Hz one gives way to the next over
static const double LOT_MIDDLE[LOTS] = { 110, 600, 4500 };   // Hz, whose rise a lot is shaped by, sample by sample, with the slowest fall in it, so nothing outlasts what it's shaped by
#define SHARES 24000
typedef struct { unsigned short way; float share; } Share;
static Share shares[SHARES];            // how much of each way's power falls in each of a lot's bins, bin after bin
static int share_from[LOTS][PIECE_MOST / 2 + 1], bins_from[LOTS], bins_to[LOTS];
static float pieces[LOTS][PIECE_MOST], drift[LOTS][PIECE_MOST / 2];   // each lot's window, and how far each bin turns for a dB of blow and a kHz
static double way_hz[WAYS], falls[FALLS];
static float trail_mix[2]; static unsigned char trail_at;   // the slow part's fall, a mix of two of `falls`
static int nearest_way[LOTS], ways_from[LOTS], ways_to[LOTS];   // the way nearest a lot's middle, and which ways reach into it
#define SWELLS 65
static float swell[SWELLS];             // how much louder a sound comes out on the mean for falling by a quarter of its place here, in ln of its power, over half a piece

static double way_at(double hz) { return m_log2(hz / WAYS_LO) / m_log2(WAYS_HI / WAYS_LO) * (WAYS - 1); }
static double into(double hz, const double *edge) { return clip((hz - edge[0]) / (edge[1] - edge[0]), 0, 1); }
static void mix_of(double rate, unsigned char *at, float *mix) {   // how much of the two falls either side of a rate makes it
  double r = clip(rate, falls[0], falls[FALLS - 1] * 0.999); int i = 0; while (i < FALLS - 2 && falls[i + 1] <= r) i++;
  *at = (unsigned char)i; mix[0] = (float)((falls[i + 1] - r) / (falls[i + 1] - falls[i])); mix[1] = 1 - mix[0];
}
static void strike_begin(void) {
  double whole[WAYS] = { 0 }; int used = 0, tones = (int)(WAYS_TOP / GRID);
  for (int w = 0; w < WAYS; w++) way_hz[w] = WAYS_LO * m_exp2(m_log2(WAYS_HI / WAYS_LO) * w / (WAYS - 1));
  for (int r = 0; r < FALLS; r++) falls[r] = r ? falls[r - 1] * FALL_STEP : 1;
  mix_of(1 / TRAIL_LASTS, &trail_at, trail_mix);
  for (int d = 0; d < SWELLS; d++) {
    double sum = 0; for (int i = 0; i < 256; i++) { double u = (i + 0.5) / 128 - 1, c = m_cos(PI * u / 2), w = m_sin(PI / 2 * c * c); sum += w * w * m_exp(d * 0.25 * u) / 128; }
    swell[d] = (float)sum;
  }
  for (int j = 1; j <= tones; j++) { double x = clip(way_at(j * GRID), -1, WAYS); int lo = (int)(x + 1) - 1; if (lo >= 0 && lo < WAYS) whole[lo] += 1 - (x - lo); if (lo + 1 < WAYS && lo + 1 >= 0) whole[lo + 1] += x - lo; }
  for (int l = 0; l < LOTS; l++) {
    int size = PIECE[l], last = 0; double wide = (double)SR / size; unsigned dice = mixed(12, l);
    for (int i = 0; i < size; i++) { double u = m_sin(PI * (i + 0.5) / size); pieces[l][i] = (float)m_sin(PI / 2 * u * u); }   // Vorbis's window, whose two halves' squares add up to one and which keeps the lows out of the highs
    for (int b = 0; b < size / 2; b++) { double u = PI * (evenly(&dice) - 0.5); drift[l][b] = (float)clip(m_sin(u) / (m_cos(u) + 1e-9), -1000, 1000); }   // Cauchy's, so two blows of a key have e^(-kHz x dB / parts) in common
    nearest_way[l] = (int)(way_at(LOT_MIDDLE[l]) + 0.5); bins_from[l] = size; ways_from[l] = WAYS;
    for (int b = 0; b <= size / 2; b++) {
      share_from[l][b] = used;
      if (b == 0 || b == size / 2) continue;
      for (int j = (int)((b - 0.5) * wide / GRID) + 1; j <= tones && j * GRID <= (b + 0.5) * wide; j++) {   // each of those tones that lies nearest this bin
        double hz = j * GRID, x = clip(way_at(hz), -1, WAYS), in = into(hz, LOT_EDGE[l]) * (1 - into(hz, LOT_EDGE[l + 1])); int lo = (int)(x + 1) - 1;
        if (in <= 0 || hz > 0.47 * SR) continue;
        for (int e = 0; e < 2; e++) {
          int w = lo + e; double part = (e ? x - lo : 1 - (x - lo)); if (w < 0 || w >= WAYS || part <= 0) continue;
          part *= in / whole[w]; int at = share_from[l][b]; while (at < used && shares[at].way != w) at++;
          if (at == used) { if (used == SHARES) continue; shares[used++] = (Share){ (unsigned short)w, 0 }; }
          shares[at].share += (float)part; if (b < bins_from[l]) bins_from[l] = b; last = b + 1; if (w < ways_from[l]) ways_from[l] = w; if (w >= ways_to[l]) ways_to[l] = w + 1;
        }
      }
    }
    bins_to[l] = last;
  }
}

typedef struct {
  int on, key; long t;                 // samples since it was struck
  unsigned own, fresh_dice;            // where the key's pattern begins, and this strike's own chance
  float keep, fresh, blow;             // how much of each it has, by size, and dB of blow over how fast the pattern turns
  float size[WAYS];                    // how loud each way is
  float mix[WAYS][2][2]; unsigned char at[WAYS][2];   // each way's fall and its rise, each a mix of two of `falls` beside each other
  float trail[WAYS], less[WAYS];       // how loud its slow part starts beside the quick one, and what both are times so they hold the power one part did
  double fall[LOTS], rise[LOTS];       // what each lot is shaped by
  double gone[LOTS], built[LOTS];      // how far each has come
  float now[LOTS][2][PIECE_MOST / 2], next[LOTS][2][PIECE_MOST / 2];   // the half piece being heard, and what the last one owes the next
} Strike;

// How loud a way's slow part starts beside its quick one
static double trail_of(const Params *L, double hz) { return inside(L->strike.trail, PARAM_strike_trail) * clip(m_log2(hz / TRAIL_FROM), 0, 1); }
// With a slow part a strike starts quieter, for the power that was read as one fall of 40 a second
static double trail_less(double trail) { return 1 / m_sqrt(1 + 2 * trail * 80 / (40 + 1 / TRAIL_LASTS) + trail * trail * 40 * TRAIL_LASTS); }
// A blow of x dB over 2 m/s on a key, its brightening taken at `hard` dB, with the strike's VARY_FREE draws u. Every size is times gain.
static void strike_start(Strike *k, const Params *L, int midi, double x, double hard, double gain, const float *u, unsigned *dice) {
  double move_vary = inside(L->move.vary, PARAM_move_vary), vary = L->vary.width * move_vary, fresh = clip(L->vary.fresh * move_vary * move_vary, 0, 1), parts = L->vary.parts;
  float louder[PITCHES] = { 0 }, dies[PITCHES] = { 0 }, dot00[PITCHES] = { 0 }, dot01[PITCHES - 1] = { 0 };
  __builtin_memset(k, 0, sizeof *k);
  k->on = 1; k->key = midi - 21; k->own = mixed(7, midi); k->fresh_dice = roll(dice); k->keep = (float)m_sqrt(1 - fresh); k->fresh = (float)m_sqrt(fresh); k->blow = parts > 0 && move_vary > 0 ? (float)(x * move_vary / parts / 1000 / TAU * WAVE) : 0;
  if (vary > 0) {
    for (int d = 0; d < VARY_FREE; d++) {
      float ud = u[d];
      for (int p = 0; p < PITCHES; p++) {
        float qb = L->vary.burst[d][p];
        louder[p] += ud * qb; dies[p] += ud * L->vary.dies[d][p]; dot00[p] += qb * qb;
        if (p + 1 < PITCHES) dot01[p] += qb * L->vary.burst[d][p + 1];
      }
    }
  }
  for (int w = 0; w < WAYS; w++) {
    double hz = way_hz[w], lf = m_log2(hz), bright = strike_brightens(L, midi, lf, hard), at = clip(m_log2(hz / PITCH_LO) / m_log2(PITCH_HI / PITCH_LO) * (PITCHES - 1), 0, PITCHES - 1);
    int i = (int)at; if (i > PITCHES - 2) i = PITCHES - 2; double f = at - i, fm = 1 - f;
    double less = vary > 0 ? vary * vary * (fm * fm * dot00[i] + 2 * f * fm * dot01[i] + f * f * dot00[i + 1]) * LN10 / 20 : 0;
    double db = L->strike.level[midi - 21][w] + inside(L->move.strike, PARAM_move_strike) + held_within(L, VARY_BURST, i, f, louder[i] * fm + louder[i + 1] * f) - less + x + bright + clip(L->strike.grow[w], -0.8, 3) * x;
    double trail = trail_of(L, hz); k->trail[w] = (float)trail; k->less[w] = (float)trail_less(trail);
    double fall = m_exp(L->strike.fall[w] + held_within(L, VARY_DIES, i, f, dies[i] * fm + dies[i + 1] * f)), up = 1 / builds(L, hz), rise = fall + up;
    k->size[w] = (float)(gain * from_db(clip(db, -160, 20))); mix_of(fall, &k->at[w][0], k->mix[w][0]); mix_of(rise, &k->at[w][1], k->mix[w][1]);
    for (int l = 0; l < LOTS; l++) { if (w >= ways_from[l] && w < ways_to[l] && (k->fall[l] == 0 || fall < k->fall[l])) k->fall[l] = fall; if (w >= ways_from[l] && w < ways_to[l] && trail > 0 && 1 / TRAIL_LASTS < k->fall[l]) k->fall[l] = 1 / TRAIL_LASTS; if (w == nearest_way[l]) k->rise[l] = up; }
  }
  for (int l = 0; l < LOTS; l++) { k->rise[l] += k->fall[l]; k->gone[l] = k->built[l] = 1; }
}
// A lot's piece number n, from -1, laid over the last: its first half added to what that owes and its second half owed
static void strike_piece(Strike *k, int l, long n) {
  // A way that falls faster or slower than its lot is shaped by does so in steps, a piece at a time, which overlap louder than
  // the fall they stand for, by `swell`, so its power is read a quarter of a piece before the middle and as far after it
  int size = PIECE[l], half = size / 2; double middle = (n < 0 ? 0.3 : n + 1) * half / SR, apart = (n < 0 ? 0.2 : 0.5) * half / SR, still[2][FALLS], shape[2]; float power[WAYS], re[PIECE_MOST], im[PIECE_MOST]; const float *window = pieces[l];
  for (int e = 0; e < 2; e++) { double t = middle + (e ? apart : -apart); shape[e] = m_exp(-k->fall[l] * t) - m_exp(-k->rise[l] * t); for (int r = 0; r < FALLS; r++) still[e][r] = m_exp(-falls[r] * t); }
  for (int w = 0; w < WAYS; w++) {
    const float *a = k->mix[w][0], *b = k->mix[w][1]; int i = k->at[w][0], j = k->at[w][1]; double p[2];
    for (int e = 0; e < 2; e++) { double v = k->less[w] * (a[0] * still[e][i] + a[1] * still[e][i + 1] - (1 + k->trail[w]) * (b[0] * still[e][j] + b[1] * still[e][j + 1]) + k->trail[w] * (trail_mix[0] * still[e][trail_at] + trail_mix[1] * still[e][trail_at + 1])) / shape[e]; p[e] = v * v + 1e-30; }
    double both = p[0] * p[1], steep = p[0] > p[1] ? p[0] / p[1] : p[1] / p[0];   // the middle's is the root of the two's product
    power[w] = k->size[w] * k->size[w] * (float)(m_sqrt(both) / along(m_log(steep) * half / SR / (2 * apart) * 4, swell, SWELLS));
  }
  for (int i = 0; i < size; i++) re[i] = im[i] = 0;
  unsigned own = mixed(k->own, (unsigned)(n + 1) * LOTS + l), new = mixed(k->fresh_dice, (unsigned)(n + 1) * LOTS + l); float wide = (float)SR / size;
  for (int b = bins_from[l]; b < bins_to[l]; b++) {
    float p = 0; for (int e = share_from[l][b]; e < share_from[l][b + 1]; e++) p += shares[e].share * power[shares[e].way];
    float a = 0.5f * __builtin_sqrtf(0.5f * p), kept = a * k->keep, drawn = a * k->fresh, c = 1, s = 0;
    float lr = normal(&own), li = normal(&own), rr = normal(&own), ri = normal(&own);
    if (k->blow != 0) { int turn = (int)(k->blow * b * wide * drift[l][b]) & (WAVE - 1); c = wave_cos[turn]; s = wave_sin[turn]; }
    float xr = kept * (lr * c - li * s), xi = kept * (lr * s + li * c), yr = kept * (rr * c - ri * s), yi = kept * (rr * s + ri * c);
    if (drawn > 0) { xr += drawn * normal(&new); xi += drawn * normal(&new); yr += drawn * normal(&new); yi += drawn * normal(&new); }
    re[b] = xr - yi; im[b] = xi + yr; re[size - b] = xr + yi; im[size - b] = yr - xi;   // the left in the real part of what comes back and the right in the imaginary
  }
  fft(re, im, size, 1);
  for (int i = 0; i < half; i++) {
    k->now[l][0][i] = k->next[l][0][i] + window[i] * re[i]; k->now[l][1][i] = k->next[l][1][i] + window[i] * im[i];
    k->next[l][0][i] = window[half + i] * re[half + i]; k->next[l][1][i] = window[half + i] * im[half + i];
  }
}
// A block of it added to out. Says whether there's more to come.
static int strike_block(Strike *k, float (*out)[BLOCK]) {
  const long lasts = (long)(STRIKE_LASTS * SR), fades = SR / 20;
  for (int l = 0; l < LOTS; l++) {
    int half = PIECE[l] / 2, at = (int)(k->t % half);
    if (k->t == 0) { strike_piece(k, l, -1); __builtin_memset(k->now[l], 0, sizeof k->now[l]); }
    if (at == 0) strike_piece(k, l, k->t / half);
    double gone = k->gone[l], built = k->built[l], g = m_exp(-k->fall[l] / SR), b = m_exp(-k->rise[l] / SR);
    for (int i = 0; i < BLOCK; i++) {
      float end = k->t + i < lasts - fades ? 1 : k->t + i < lasts ? (float)(lasts - k->t - i) / fades : 0, shape = (float)(gone - built) * end;
      out[0][i] += shape * k->now[l][0][at + i]; out[1][i] += shape * k->now[l][1][at + i]; gone *= g; built *= b;
    }
    k->gone[l] = gone; k->built[l] = built;
  }
  k->t += BLOCK;
  return k->on = k->t < lasts;
}
