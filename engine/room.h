// The room and the microphones. The dry piano's sides are narrowed or widened by pan.dry_width, then it goes through one answer from
// each side to each, and comes out at gain_db. The answer is the dry sound itself, the room's tail, its burst of early
// reflections and its single ones, all with the microphones' color laid on, so the color and the room are one
// convolution. A change to the width or the level is heard at once, and a change to the room or the color makes the
// answer again.
//
// The tail and the burst are shaped from noise that's the same for every piano, made once: for each pair of sides,
// white noise, drawn at 48 kHz and brought to the audio's rate, so it's the same sound at every rate, through each band's
// filter run forwards and then backwards from rest, with half a second more of it either end so the filter has settled
// by the part that's kept. A band's filter is scipy's butter(3, [lo, hi], 'band').
//
// The answer is drawn out in two ways. Its first 2 SLOW samples are kept in pieces of a block
// and heard at once. The rest is in pieces of SLOW, which are cheaper for their length, and each piece's work is spread
// over the SLOW / BLOCK blocks before it's heard.
#pragma once
#include "small.h"
#include "params.h"
#include "fft.h"

#define ROOM_LENGTH (SR * 12 / 5)        // 2.4 s of tail
#define ROOM_LEAD (SR / 2)               // the noise runs on this far past either end
#define ROOM_BANDS 8
#define EARLY_TAPS 20
#define COLOR ((SR * 128 + 749) / 750)  // how long the color answers for, 171 ms, past which it's 100 dB down
#define SLOW 1024
#define SLOW_BINS (SLOW + 1)
#define SLOW_HEARD (HEARD_TOP + 1500 < 0.5 * SR ? (int)((HEARD_TOP + 1500) * 2 * SLOW / SR) : SLOW_BINS)   // the slow pieces' places that hold any sound, since the piano has none higher
#define SLOW_EVERY (SLOW / BLOCK)
#define HEAD (2 * SLOW / BLOCK)
#define SLOWS ((ROOM_LENGTH + COLOR - 2 * SLOW + SLOW - 1) / SLOW)
#define ANSWER (2 * SLOW + SLOWS * SLOW)
_Static_assert(ANSWER <= LONG, "the answer is worked out on a transform of LONG points");

static const double ROOM_EDGES[ROOM_BANDS + 1] = { 40, 120, 260, 550, 1100, 2200, 4400, 8800, 15500 };
static const double EARLY_MS[EARLY_TAPS] = { 4.7, 7.1, 9.8, 12.6, 15.9, 19.3, 23.1, 27.4, 31.8, 36.7, 41.5, 46.8, 52.3, 57.9, 63.6, 69.2, 74.8, 79.5, 83.1, 86.4 };
static const double WARM[ROOM_BANDS] = { 1.0, 1.0, 1.0, 0.95, 0.85, 0.60, 0.30, 0.12 };   // the burst's fixed balance over the bands

// The noise each pair of sides' tail is shaped from, [to][from][band].
static float basis[2][2][ROOM_BANDS][ROOM_LENGTH];

static double white(unsigned stream, unsigned count) {   // a hash of the count and stream, spread evenly
  unsigned x = count + (stream << 20);
  x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
  return ((x >> 8) + 0.5) * (1.0 / 16777216) * 3.4641016151377544 - 1.7320508075688772;   // evenly spread to the root of 3 either side of 0, so its power is 1
}

// A band's filter as three sections, each b (1 - z^-2) over 1 + a1 z^-1 + a2 z^-2, with the band's middle passed at its own size.
typedef struct { double b, a1, a2; } Section;
static void band_design(double lo, double hi, double rate, Section *sec) {
  double two = 2 * rate, w1 = two * m_sin(PI * lo / rate) / m_cos(PI * lo / rate), w2 = two * m_sin(PI * hi / rate) / m_cos(PI * hi / rate);
  double wide = w2 - w1, mid = w1 * w2;
  // Each pole of a plain low-pass becomes two of the band's. The real one's two are a pair, or two real poles where the
  // band is wide, its warped top more than 3 + 2 root 2 times its foot, as when its top is held under the half rate;
  // and the pair's two, with their own pairs, are two pairs.
  Z pole[2] = { { -1, 0 }, { -0.5, 0.8660254037844386 } }, s[4];   // half a turn round, and a third of one
  for (int n = 0; n < 2; n++) {
    Z pb = z_scale(pole[n], wide), root = z_sqrt(z_sub(z_mul(pb, pb), (Z){ 4 * mid, 0 }));
    s[2 * n] = z_scale(z_add(pb, root), 0.5); s[2 * n + 1] = z_scale(z_sub(pb, root), 0.5);
  }
  Z at = z_div((Z){ two, m_sqrt(mid) }, (Z){ two, -m_sqrt(mid) }), gain = { 1, 0 }, back = z_div((Z){ 1, 0 }, at), back2 = z_mul(back, back);
  for (int n = 0; n < 3; n++) {   // the real pole's two in the first section, and each pair in one of its own
    Z z = z_div(z_add((Z){ two, 0 }, s[n ? n + 1 : 0]), z_sub((Z){ two, 0 }, s[n ? n + 1 : 0]));
    Z w = n ? (Z){ z.re, -z.im } : z_div(z_add((Z){ two, 0 }, s[1]), z_sub((Z){ two, 0 }, s[1]));
    sec[n] = (Section){ 1, -(z.re + w.re), z.re * w.re - z.im * w.im };
    Z den = z_add((Z){ 1, 0 }, z_add(z_scale(back, sec[n].a1), z_scale(back2, sec[n].a2)));
    gain = z_mul(gain, z_div(z_sub((Z){ 1, 0 }, back2), den));
  }
  sec[0].b = 1 / z_abs(gain);
}
static double band_step(const Section *sec, double (*past)[4], double v) {   // past holds each section's last two in and out
  for (int n = 0; n < 3; n++) {
    double y = sec[n].b * (v - past[n][1]) - sec[n].a1 * past[n][2] - sec[n].a2 * past[n][3];
    past[n][1] = past[n][0]; past[n][0] = v; past[n][3] = past[n][2]; past[n][2] = y; v = y;
  }
  return v;
}

#define NOISE_RATE 48000   // the rate the room's noise is drawn at
#define NOISE_LENGTH (ROOM_LENGTH + 2 * ROOM_LEAD)
static double drawn[NOISE_LENGTH], ahead[NOISE_LENGTH];   // one path's noise at the audio's rate, and a band of it run forwards
static long gcd_of(long a, long b) { while (b) { long t = a % b; a = b; b = t; } return a; }
// One path's noise at the audio's rate: white noise at NOISE_RATE, with 64 samples
// more, brought to SR as scipy.signal.resample_poly brings it, up by `up` and down by `down` through its low-pass of 20 times
// the larger of them and a tap, and scaled to stay of power one. The taps are kept in `ahead` until the bands need it.
static void noise_drawn(int path) {
  long g = gcd_of(SR, NOISE_RATE), up = SR / g, down = NOISE_RATE / g;
  if (up == down) { for (int i = 0; i < NOISE_LENGTH; i++) drawn[i] = white(path, i); return; }
  long most = up > down ? up : down, half = 10 * most, taps = 2 * half + 1, n_in = (long)(((long long)NOISE_LENGTH * NOISE_RATE + SR - 1) / SR + 64);
  double *h = ahead, scale = m_sqrt((double)NOISE_RATE / SR) * up;
  kaiser_lowpass(1.0 / most, taps, h);
  for (long j = 0; j < NOISE_LENGTH; j++) {   // each sample out at the middle of the low-pass, read off the input with up - 1 zeros between its samples
    long long at = half + (long long)j * down; double sum = 0;
    for (long t = (long)(at % up); t < taps; t += up) { long long i = (at - t) / up; if (i >= 0 && i < n_in) sum += h[t] * white(path, (unsigned)i); }
    drawn[j] = sum * scale;
  }
}
// One band of one path's noise, so the noise can be made a piece at a time, each path's bands in turn.
static void room_noise(int b, int path) {
  double hi = ROOM_EDGES[b + 1] < 0.48 * SR ? ROOM_EDGES[b + 1] : 0.48 * SR, past[3][4] = { { 0 } }; Section sec[3];
  int to = path / 2, from = path % 2;
  if (b == 0) noise_drawn(path);
  band_design(ROOM_EDGES[b], hi, SR, sec);
  for (int i = 0; i < NOISE_LENGTH; i++) ahead[i] = band_step(sec, past, drawn[i]);
  for (int n = 0; n < 3; n++) for (int j = 0; j < 4; j++) past[n][j] = 0;
  for (int i = NOISE_LENGTH - 1; i >= 0; i--) {
    double v = band_step(sec, past, ahead[i]);
    if (i >= ROOM_LEAD && i < ROOM_LEAD + ROOM_LENGTH) basis[to][from][b][i - ROOM_LEAD] = (float)v;
  }
}

// The answer as it's kept: each piece of it from each side to each, transformed.
typedef struct {
  float answer[2][2][ANSWER];            // [to][from], for pages and tests
  float head[2][2][HEAD][2][BINS], slow[2][2][SLOWS][2][SLOW_BINS];   // [to][from][piece], its real part and its imaginary
} Answer;

// The room's answer from the room's and the color's params, made in ROOM_PARTS parts so a host can spread the making
// over several blocks: the color on either side in four parts, the tail, each path's answer in two halves, and the
// pieces each path's answer is cut into.
#define ROOM_PARTS 21
typedef struct { double re[LONG], im[LONG], ir[2][2][ROOM_LENGTH]; Z color[2][LONG / 2 + 1]; } RoomWork;   // what's carried from one part to the next
static void room_make(const Params *L, Answer *A, int part, RoomWork *w) {
  double *re = w->re, *im = w->im, (*ir)[2][ROOM_LENGTH] = w->ir; Z (*color)[LONG / 2 + 1] = w->color;
  const double sr = SR;
  if (part < 8) {
    // The color on either side, eq.side being left minus right, laid on with the least delay its gains allow: the log
    // of its gains turned into a time, folded onto the times after zero, and turned back.
    int side = part / 4, quarter = part % 4;
    if (quarter == 0) {
      float octaves[28]; for (int k = 0; k < 28; k++) octaves[k] = (float)(m_log2(40) + k / 3.0);
      for (int k = 0; k <= LONG / 2; k++) {
        double hz = (double)k * sr / LONG, at = m_log2(hz > 40 ? hz : 40);
        double db = interp(at, octaves, L->eq.mid, 28) + (side ? -0.5 : 0.5) * interp(at, octaves, L->eq.side, 28);
        re[k] = db * (LN10 / 20); im[k] = 0;
        if (k > 0 && k < LONG / 2) { re[LONG - k] = re[k]; im[LONG - k] = 0; }
      }
    }
    else if (quarter == 1) fft_long(re, im, LONG, 1);
    else if (quarter == 2) {
      for (int k = 0; k < LONG; k++) { double fold = k == 0 || k == LONG / 2 ? 1 : k < LONG / 2 ? 2 : 0; re[k] *= fold / LONG; im[k] = 0; }
      fft_long(re, im, LONG, 0);
    }
    else for (int k = 0; k <= LONG / 2; k++) color[side][k] = z_exp((Z){ re[k], im[k] });
  } else if (part == 8) {
    // The tail's time to fall 60 dB in each band, each band's shorter than the one below by 0.12 softplus(decay_drop) in log, and held within 0.15 to 3.5 s
    double die[ROOM_BANDS], loud[ROOM_BANDS], log_t60 = inside(L->room.decay_low, PARAM_room_decay_low);
    for (int b = 0; b < ROOM_BANDS; b++) {
      if (b > 0) { double x = L->room.decay_drop[b - 1]; log_t60 -= 0.12 * (x > 30 ? x : m_log(1 + m_exp(x))); }
      double t60 = m_exp(clip(log_t60, m_log(0.15), m_log(3.5)));
      die[b] = 13.8155 / t60;
      loud[b] = m_sqrt(m_exp(inside(L->room.tail_db[b], PARAM_room_tail_db) / 10 * LN10) * die[b] / sr);
    }
    double buildup = m_exp(inside(L->room.buildup, PARAM_room_buildup)), die_early = 13.8155 / 0.28;
    double early = m_sqrt(m_exp(inside(L->room.early_db, PARAM_room_early_db) / 10 * LN10) * die_early / sr);
    double cross = 1 / (1 + m_exp(-ROOM_CROSSFEED)), same = m_sqrt(1 - 0.5 * cross), over = m_sqrt(0.5 * cross);
    // The tail, rising over buildup and dying at each band's rate, and the burst, rising over 6 ms and dying in 0.28 s,
    // their fades carried a sample at a time
    double fall[ROOM_BANDS], step[ROOM_BANDS], rise = 1, rise_step = m_exp(-1 / (buildup * sr)), burst_rise = 1, burst_rise_step = m_exp(-1 / (0.006 * sr));
    double burst_fall = 1, burst_step = m_exp(-0.5 * die_early / sr);
    for (int b = 0; b < ROOM_BANDS; b++) { fall[b] = loud[b]; step[b] = m_exp(-0.5 * die[b] / sr); }
    for (int i = 0; i < ROOM_LENGTH; i++) {
      for (int to = 0; to < 2; to++) for (int from = 0; from < 2; from++) {
        double tail = 0, burst = 0;
        for (int b = 0; b < ROOM_BANDS; b++) { double x = basis[to][from][b][i]; tail += x * fall[b]; burst += x * WARM[b]; }
        ir[to][from][i] = (to == from ? same : over) * (tail * (1 - rise) + burst * early * (1 - burst_rise) * burst_fall);
      }
      for (int b = 0; b < ROOM_BANDS; b++) fall[b] *= step[b];
      rise *= rise_step; burst_rise *= burst_rise_step; burst_fall *= burst_step;
    }
  } else if (part < 17) {
    // Each path's answer: its tail and reflections, colored as the side it's heard on
    int to = (part - 9) / 4, from = (part - 9) / 2 % 2;
    if (part % 2 == 1) {
      double *h = ir[to][from];
      for (int k = 0; k < EARLY_TAPS; k++) {   // the single reflections, each spread over three samples
        int d = (int)(EARLY_MS[k] * sr / 1000 + 0.5); double tap = 0.08 * m_exp(-EARLY_MS[k] / 45) * m_tanh(L->room.reflections[to][from][k]);
        h[d - 1] += 0.2 * tap; h[d] += 0.6 * tap; h[d + 1] += 0.2 * tap;
      }
      if (to == from) h[0] += 1;   // and the dry sound, straight through
      for (int i = 0; i < LONG; i++) { re[i] = i < ROOM_LENGTH ? h[i] : 0; im[i] = 0; }
      fft_long(re, im, LONG, 0);
    } else {
      for (int k = 0; k <= LONG / 2; k++) {
        Z y = z_mul((Z){ re[k], im[k] }, color[to][k]); re[k] = y.re; im[k] = y.im;
        if (k > 0 && k < LONG / 2) { re[LONG - k] = y.re; im[LONG - k] = -y.im; }
      }
      fft_long(re, im, LONG, 1);
      for (int i = 0; i < ANSWER; i++) A->answer[to][from][i] = (float)(re[i] / LONG);
    }
  } else {
    // A path's answer cut into pieces, each transformed with as many zeros after it
    int to = (part - 17) / 2, from = (part - 17) % 2;
    float pr[2 * SLOW], pi[2 * SLOW];
    const float *a = A->answer[to][from];
    for (int p = 0; p < HEAD; p++) {
      for (int i = 0; i < FFT_SIZE; i++) { pr[i] = i < BLOCK ? a[p * BLOCK + i] : 0; pi[i] = 0; }
      fft(pr, pi, FFT_SIZE, 0);
      for (int b = 0; b < BINS; b++) { A->head[to][from][p][0][b] = pr[b]; A->head[to][from][p][1][b] = pi[b]; }
    }
    for (int p = 0; p < SLOWS; p++) {
      for (int i = 0; i < 2 * SLOW; i++) { pr[i] = i < SLOW ? a[2 * SLOW + p * SLOW + i] : 0; pi[i] = 0; }
      fft(pr, pi, 2 * SLOW, 0);
      for (int b = 0; b < SLOW_BINS; b++) { A->slow[to][from][p][0][b] = pr[b]; A->slow[to][from][p][1][b] = pi[b]; }
    }
  }
}

// What the room holds of the sound so far: each side's last pieces, transformed, and what the slow pieces have made.
typedef struct {
  float before[2][BLOCK];
  float head_past[2][HEAD][2][BINS];
  int head_newest;
  float slow_in[2][2 * SLOW];
  float slow_past[2][SLOWS][2][SLOW_BINS], slow_sum[2][2][SLOW_BINS];
  float slow_out[2][SLOW];
  int slow_newest, phase;
} Room;

// Adds to y what's heard at either side of the sound x through the answer, block by block. The left side's sum goes in
// the real part and the right's in the imaginary, which one transform back keeps apart.
static void room_block(Room *r, const Answer *A, float (*x)[BLOCK], float (*y)[BLOCK]) {
  float re[2 * SLOW], im[2 * SLOW];
  float sum[2][2][BINS] = { { { 0 } } };
  int phase = r->phase, share = (SLOWS + SLOW_EVERY - 1) / SLOW_EVERY;
  // The slow piece that has just filled is transformed with the one before it, and a new sum begun
  if (phase == 0) {
    r->slow_newest = (r->slow_newest + 1) % SLOWS;
    float (*l)[SLOW_BINS] = r->slow_past[0][r->slow_newest], (*g)[SLOW_BINS] = r->slow_past[1][r->slow_newest];
    for (int i = 0; i < 2 * SLOW; i++) { re[i] = r->slow_in[0][i]; im[i] = r->slow_in[1][i]; }
    fft(re, im, 2 * SLOW, 0); parted(re, im, 2 * SLOW, l[0], l[1], g[0], g[1]);
    __builtin_memset(r->slow_sum, 0, sizeof r->slow_sum);
    for (int s = 0; s < 2; s++) for (int i = 0; i < SLOW; i++) r->slow_in[s][i] = r->slow_in[s][SLOW + i];
  }
  for (int s = 0; s < 2; s++) for (int i = 0; i < BLOCK; i++) r->slow_in[s][SLOW + phase * BLOCK + i] = x[s][i];
  // The head: this block with the one before it, transformed, kept, and every kept block times its piece of the answer
  r->head_newest = (r->head_newest + 1) % HEAD;
  for (int i = 0; i < BLOCK; i++) { re[i] = r->before[0][i]; im[i] = r->before[1][i]; re[BLOCK + i] = r->before[0][i] = x[0][i]; im[BLOCK + i] = r->before[1][i] = x[1][i]; }
  fft(re, im, FFT_SIZE, 0);
  float (*l)[BINS] = r->head_past[0][r->head_newest], (*g)[BINS] = r->head_past[1][r->head_newest]; parted(re, im, FFT_SIZE, l[0], l[1], g[0], g[1]);
  for (int p = 0; p < HEAD; p++) for (int from = 0; from < 2; from++) {
    const float (*in)[BINS] = r->head_past[from][(r->head_newest - p + HEAD) % HEAD];
    for (int to = 0; to < 2; to++) times_added(sum[to][0], sum[to][1], in[0], in[1], A->head[to][from][p][0], A->head[to][from][p][1], BINS);
  }
  for (int b = 0; b < FFT_SIZE; b++) re[b] = im[b] = 0;
  for (int b = 0; b < BINS; b++) {
    float lr = sum[0][0][b], li = sum[0][1][b], gr = sum[1][0][b], gi = sum[1][1][b];
    re[b] = lr - gi; im[b] = li + gr;
    if (b > 0 && b < BLOCK) { re[FFT_SIZE - b] = lr + gi; im[FFT_SIZE - b] = gr - li; }
  }
  fft(re, im, FFT_SIZE, 1);
  for (int i = 0; i < BLOCK; i++) { y[0][i] += re[BLOCK + i] / FFT_SIZE + r->slow_out[0][phase * BLOCK + i]; y[1][i] += im[BLOCK + i] / FFT_SIZE + r->slow_out[1][phase * BLOCK + i]; }
  // This block's share of the slow pieces, each against the sound from that many pieces ago
  for (int p = phase * share; p < (phase + 1) * share && p < SLOWS; p++) for (int from = 0; from < 2; from++) {
    const float (*in)[SLOW_BINS] = r->slow_past[from][(r->slow_newest - p + SLOWS) % SLOWS];
    for (int to = 0; to < 2; to++) times_added(r->slow_sum[to][0], r->slow_sum[to][1], in[0], in[1], A->slow[to][from][p][0], A->slow[to][from][p][1], SLOW_HEARD);
  }
  // The sum turned back into sound, to be heard over the next SLOW_EVERY blocks
  if (phase == SLOW_EVERY - 1) {
    for (int b = 0; b < 2 * SLOW; b++) re[b] = im[b] = 0;
    for (int b = 0; b < SLOW_BINS; b++) {
      float lr = r->slow_sum[0][0][b], li = r->slow_sum[0][1][b], gr = r->slow_sum[1][0][b], gi = r->slow_sum[1][1][b];
      re[b] = lr - gi; im[b] = li + gr;
      if (b > 0 && b < SLOW) { re[2 * SLOW - b] = lr + gi; im[2 * SLOW - b] = gr - li; }
    }
    fft(re, im, 2 * SLOW, 1);
    for (int i = 0; i < SLOW; i++) { r->slow_out[0][i] = re[SLOW + i] / (2 * SLOW); r->slow_out[1][i] = im[SLOW + i] / (2 * SLOW); }
  }
  r->phase = (phase + 1) % SLOW_EVERY;
}
