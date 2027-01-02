// The strings that answer. Every string with no damper on it, the top keys' always and the rest's while their own key or the
// pedal's down, is set ringing by the notes struck: a note's tones and its strike push each
// overtone up to ANSWER_TOP by how near they lie to its own pitch, but for those so near that their own level was read with it,
// and it then rings at that pitch, in a quick part and a slow one as a struck string does, until its damper comes down.
// Those so near are heard once the note's own damper comes down: they ring on with KEEPS of what they took from it by then.
//
// One set of strings answers every note, so what they cost doesn't grow with how many sound. What a note does to them is
// worked out as it's struck, or as a damper's lifted off other strings while its key's held, for the few with no dampers at
// once and the rest over the next blocks, well inside the time an answer takes to build.
#pragma once
#include "small.h"
#include "fft.h"
#include "params.h"
#include "random.h"
#include "tones.h"
#include "key.h"

// How a string that answers rings is one law for every piano, and not its key's own tones, whose quick ones may be a strike's
// thump: how fast its quick part and its slow one fall, by its key and pitch, and the slow one SLOW_BESIDE the quick.
#define STRINGS_MOST 3200   // more than the overtones under ANSWER_TOP of 88 keys
#define SLOWLY (SR < 36000 ? 0.1f : 0.05f)   // how much of itself a string may change by in a block and be heard as falling steadily
#define PARTS 3             // a quick part, a slow one, and one against the two, gone as an answer builds
typedef struct {
  int count, open;                            // how many there are, those with no dampers first, and how many those are, each a whole number of fours
  int none;                                   // whether no string answers
  int first[89];                              // where each key's begin, and its overtones follow in order
  short key[STRINGS_MOST], overtone[STRINGS_MOST];   // key is -1 for one that only fills out a four
  float way[STRINGS_MOST];                    // where among a strike's WAYS its pitch lies
  v4 hz[STRINGS_MOST / 4], fall[STRINGS_MOST / 4], size[STRINGS_MOST / 4], lingers[STRINGS_MOST / 4];   // how much a push is worth to it, and how much of what it rings with is slow
  v4 lean_re[2][STRINGS_MOST / 4], lean_im[2][STRINGS_MOST / 4];
  v4 less_re[STRINGS_MOST / 4], sample_im[STRINGS_MOST / 4], block_re[STRINGS_MOST / 4], block_im[STRINGS_MOST / 4];   // how far a sample and a block turn it, a sample's real part less 1
  v4 still[2][PARTS][STRINGS_MOST / 4];       // what's left of each part after a block, with its damper off and on
} Strings;

static double rings(int part, int q, double hz) {   // 1/s, how fast a part of it falls, 0 quick and 1 slow
  const float *by = RINGS[part]; double a = (q - 43) / 24.0, y = m_log2((hz > 20 ? hz : 20) / 700) / 2; return m_exp(by[0] + by[1] * a + by[2] * y + by[3] * y * y + by[4] * a * a + by[5] * a * y);
}
static void strings_make(const Params *L, const Key *keys, Strings *S) {
  double level = inside(L->free.level, PARAM_free_level), low = inside(L->free.low, PARAM_free_low), top = ANSWER_TOP < 0.45 * SR ? ANSWER_TOP : 0.45 * SR; int n = 0; const double slower = m_exp(inside(L->move.fall, PARAM_move_fall)), slow = from_db(SLOW_BESIDE + inside(L->move.linger, PARAM_move_linger)); S->none = none(L->free.level, PARAM_free_level);
  for (int open = 1; open >= 0; open--) {
    for (int q = 0; q < 88; q++) if ((q + 21 >= DAMPERS_END) == open) {
      S->first[q] = n;
      for (int o = 0; o < OVERTONES && keys[q].hz[o] < top && n < STRINGS_MOST - 4; o++, n++) {
        const Key *k = &keys[q]; double f = k->hz[o], more = low * clip(-m_log2(f / 500), 0, 2), fall[2] = { rings(0, q, f) * slower, rings(1, q, f) * slower }, w = TAU * f / SR, t = (double)BLOCK / SR; int g = n / 4, l = n % 4; Z turn = z_turn(w), far = z_turn(w * BLOCK - TAU * (long)(w * BLOCK / TAU));
        S->key[n] = (short)q; S->overtone[n] = (short)o; S->way[n] = (float)clip(way_at(f), 0, WAYS - 1);
        S->hz[g][l] = (float)f; S->fall[g][l] = (float)fall[0]; S->lingers[g][l] = (float)(slow / (1 + slow)); S->size[g][l] = (float)(TAKES * k->hz[0] / 261.6 * from_db(level + (more < LOW_MOST ? more : LOW_MOST)));
        for (int s = 0; s < 2; s++) { S->lean_re[s][g][l] = (float)k->lean[0][s][o].re; S->lean_im[s][g][l] = (float)k->lean[0][s][o].im; }
        S->less_re[g][l] = (float)(turn.re - 1); S->sample_im[g][l] = (float)turn.im; S->block_re[g][l] = (float)far.re; S->block_im[g][l] = (float)far.im;
        for (int d = 0; d < 2; d++) for (int p = 0; p < PARTS; p++) S->still[d][p][g][l] = (float)m_exp(-(fall[p == 1] + (p == 2 ? 1 / ANSWER_UP : 0) + (d ? k->damp[o] : 0)) * t);
      }
    }
    for (; n % 4; n++) { int g = n / 4, l = n % 4; S->key[n] = -1; S->overtone[n] = 0; S->way[n] = 0; S->hz[g][l] = 100; S->fall[g][l] = 1; S->size[g][l] = S->lingers[g][l] = 0; S->less_re[g][l] = 0; S->block_re[g][l] = 1; S->sample_im[g][l] = S->block_im[g][l] = 0; for (int s = 0; s < 2; s++) S->lean_re[s][g][l] = S->lean_im[s][g][l] = 0; for (int d = 0; d < 2; d++) for (int p = 0; p < PARTS; p++) S->still[d][p][g][l] = 0; }
    if (open) S->open = n;
  }
  S->count = n; S->first[88] = n;
}

// What a note pushes with: its overtones' tones as they began, with no side to them, and how fast its damper stops each overtone
typedef struct { int key, sounding, tones; float stop[OVERTONES], re[A_TONES][OVERTONES], im[A_TONES][OVERTONES], fall[A_TONES][OVERTONES], hz[A_TONES][OVERTONES]; } Drive;
// Those of its tones that are loud enough to matter as it pushes, one after another. ways: its strike's own power, if blow. keys: whose strings it pushes, and next, the first it has yet to. from: when it began, in the engine's samples
// Each overtone's tones lie together in the list, from first[o] up to first[o + 1], but for the one against them, gone, which is by itself.
// To a string far from them they're as one, re and im of them all at the middle one's fall and pitch, and more, what they'd add for lying either side of it
typedef struct {
  int key, count, overtones, first[OVERTONES + 1]; float re[LIST], im[LIST], fall[LIST], hz[LIST];
  struct { float re, im, more_re, more_im, fall, hz; } all[OVERTONES]; struct { float re, im, fall, hz; } gone[OVERTONES];
  float ways[WAYS]; int blow, next; long from; unsigned char keys[88];
  int damped; double lasted; float stop[OVERTONES], off[88];   // whether it's been damped, and then s it lasted, how fast its damper stops each overtone, and s each key's strings were off theirs while it did
} Push;
#define FAR_OFF 150.0f   // Hz past which it's far
#define NEARBY (2 * ANSWER_NEAR)   // Hz within which a string's taken from a damped note's tone
#define PUSHES 48
typedef struct {
  v4 re[PARTS][STRINGS_MOST / 4], im[PARTS][STRINGS_MOST / 4];   // where each part of each string is at the block's start
  unsigned char ringing[STRINGS_MOST / 4];
  int any, waiting; Push push[PUSHES];
} Answering;

static Z turned(double size, double cycles) {   // size at a turn of so many cycles
  double far = (cycles - (long)cycles) * WAVE * 16; int turn = (int)far & (WAVE * 16 - 1); float x = (float)(turn & 15) * (float)(TAU / WAVE / 16), c = wave_cos[turn >> 4], s = wave_sin[turn >> 4]; return (Z){ size * (c - s * x), size * (s + c * x) };
}
// What a string at hz that falls at `fall` rings with as a note near its pitch is damped: what's left in it of what it took from the note's tones
// while both were undamped, and what it takes as the damper stops them. Only the share its push left out counts. size: what a push is worth to it. many: how many tones were worked out, added to
static Z taken(const Push *p, float hz, float fall, float size, double off, float floor, int *many) {
  const double near = TAU * ANSWER_NEAR * TAU * ANSWER_NEAR, before = p->lasted - off, kept = m_exp(-fall * off); Z sum = { 0, 0 }, its = turned(kept, hz * off);
  for (int o = 0; o < p->overtones; o++) {
    if (p->all[o].hz < hz - NEARBY || p->all[o].hz > hz + NEARBY) continue;
    for (int j = p->first[o]; j <= p->first[o + 1]; j++) {   // its tones, and last the one against them
      const int last_one = j == p->first[o + 1]; if (last_one && p->gone[o].fall <= 0) break;
      const double re = last_one ? p->gone[o].re : p->re[j], im = last_one ? p->gone[o].im : p->im[j], falls = last_one ? p->gone[o].fall : p->fall[j], at = last_one ? p->gone[o].hz : p->hz[j];
      double began = (m_abs(re) + m_abs(im)) * size, left; if (began * (off + 2 / p->stop[o]) < 0.25 * floor) continue;
      began *= m_exp(-falls * before); left = m_exp(-falls * off); ++*many; if (began * (off * (left > kept ? left : kept) + 2 * left / p->stop[o]) < 0.25 * floor) continue;
      *many += 4; double dr = fall - falls, di = TAU * (at - hz), far = dr * dr + di * di, share = near / (far + near);
      Z then = z_mul((Z){ re, im }, turned(m_exp(-falls * before), at * before)), now = turned(left, at * off), got;
      if (far < 1e-4) got = z_scale(its, off); else { Z d = { now.re - its.re, now.im - its.im }; got = (Z){ (d.re * dr + d.im * di) / far, (d.im * dr - d.re * di) / far }; }
      double er = p->stop[o] - dr; if (er < 0.5 * p->stop[o]) er = 0.5 * p->stop[o]; double last = er * er + di * di; got.re += (now.re * er - now.im * di) / last; got.im += (now.im * er + now.re * di) / last;   // the damper's own time
      sum = z_add(sum, z_scale(z_mul(then, got), share));
    }
  }
  return z_scale(sum, size);
}
// The strings a note pushes, from the next it has yet to, set ringing from the start of the block `late` seconds after it
// began: those with no dampers, and up to `spend` fours of the rest. floor: a string this quiet is left alone. Gives how many fours it was.
static int strings_push(Answering *g, const Strings *S, Push *p, int spend, double late, double lift, float floor) {
  if (S->none) { p->next = S->count; return 0; }
  int spent = 0;
  const float keeps = p->damped ? (float)from_db(KEEPS) : 1, near = (float)(TAU * ANSWER_NEAR * TAU * ANSWER_NEAR), tau = (float)TAU, slack = p->blow ? 0 : (float)(lift * lift);   // a damper that takes its time to leave a string sets it off less, the further its pitch from what pushes it
  for (; p->next < S->count; p->next += 4) {
    int f = p->next / 4, its[4], some = 0; for (int l = 0; l < 4; l++) { int q = S->key[4 * f + l]; its[l] = q >= 0 && p->keys[q]; some |= its[l]; }
    if (!some) continue;
    if (p->next >= S->open && spent >= spend) return spend;
    if (p->next >= S->open) spent++;
    v4 ar = all(0), ai = all(0), hz = S->hz[f], fall = S->fall[f];
    int many = 0; if (p->damped) for (int l = 0; l < 4; l++) { int q = S->key[4 * f + l]; if (!its[l] || q == p->key) continue; Z z = taken(p, hz[l], fall[l], S->size[f][l] * keeps, p->off[q], floor, &many); ar[l] = (float)z.re; ai[l] = (float)z.im; }
    spent += many / 16;
    float low = hz[0], high = hz[0]; for (int l = 1; l < 4; l++) { if (hz[l] < low) low = hz[l]; if (hz[l] > high) high = hz[l]; }
    for (int o = 0; o < p->overtones && !p->damped; o++) {
      if (p->gone[o].fall > 0) { v4 dr = fall - all(p->gone[o].fall), di = tau * (all(p->gone[o].hz) - hz), over = 1.0f / ((dr * dr + di * di + near) * (1.0f + slack * di * di)), kr = dr * over, ki = -di * over; ar += kr * p->gone[o].re - ki * p->gone[o].im; ai += kr * p->gone[o].im + ki * p->gone[o].re; }
      if (p->first[o] == p->first[o + 1]) continue;
      if (p->all[o].hz < low - FAR_OFF || p->all[o].hz > high + FAR_OFF) {
        v4 dr = fall - all(p->all[o].fall), di = tau * (all(p->all[o].hz) - hz), over = 1.0f / (dr * dr + di * di + near), kr = dr * over, ki = -di * over, re = p->all[o].re + kr * p->all[o].more_re - ki * p->all[o].more_im, im = p->all[o].im + kr * p->all[o].more_im + ki * p->all[o].more_re, left = 1.0f / (1.0f + slack * di * di);
        ar += left * (kr * re - ki * im); ai += left * (kr * im + ki * re);
      } else for (int j = p->first[o]; j < p->first[o + 1]; j++) {
        v4 dr = fall - all(p->fall[j]), d = tau * (all(p->hz[j]) - hz), over = 1.0f / ((dr * dr + d * d + near) * (1.0f + slack * d * d)), kr = dr * over, ki = -d * over;
        ar += kr * p->re[j] - ki * p->im[j]; ai += kr * p->im[j] + ki * p->re[j];
      }
    }
    for (int l = 0; l < 4; l++) {
      int s = 4 * f + l; if (!its[l] || S->key[s] == p->key) { ar[l] = ai[l] = 0; continue; }
      if (p->blow) {   // the strike's own noise at its pitch, at a turn of the two keys' own
        int w = (int)S->way[s]; float u = S->way[s] - w, power = p->ways[w] * (1 - u) + p->ways[w + 1 < WAYS ? w + 1 : w] * u, size = __builtin_sqrtf(power); unsigned turn = mixed(p->key * 131 + 9, s) >> 7 & (WAVE - 1);
        ar[l] += size * wave_cos[turn]; ai[l] += size * wave_sin[turn];
      }
      double cycles = hz[l] * late; int turn = (int)((cycles - (long)cycles) * WAVE * 16); float x = (float)(turn & 15) * (float)(TAU / WAVE / 16), c0 = wave_cos[turn >> 4], s0 = wave_sin[turn >> 4], c = c0 - s0 * x, i = s0 + c0 * x, worth = p->damped ? 1 : S->size[f][l], re = ar[l] * worth, im = ai[l] * worth;
      ar[l] = re * c - im * i; ai[l] = re * i + im * c;
    }
    v4 heard = ar * ar + ai * ai; if (across(heard) < floor * floor) continue;
    v4 slow = S->lingers[f], quick = 1.0f - slow;
    g->re[0][f] += quick * ar; g->im[0][f] += quick * ai; g->re[1][f] += slow * ar; g->im[1][f] += slow * ai; g->re[2][f] -= ar; g->im[2][f] -= ai; g->ringing[f] = 1; g->any = 1;
  }
  return spent;
}
// A block of what they ring with added to out. off [88]: whether each key's damper is off its strings
static void strings_block(Answering *g, const Strings *S, const unsigned char *off, float floor, float (*out)[BLOCK]) {
  if (!g->any) return;
  v4 heard[2][BLOCK]; int any = 0, abreast = 0; const v4 step = all(1.0f / BLOCK), least = all(1e-6f * floor * floor); Heard h;   // least: a part this quiet, 60 dB under the floor, is over. Left to fade its numbers grow so small that an Intel works them slowly
  for (int i = 0; i < BLOCK; i++) heard[0][i] = heard[1][i] = all(0);
  for (int f = 0; f < S->count / 4; f++) if (g->ringing[f]) {
    v4i free; for (int l = 0; l < 4; l++) { int q = S->key[4 * f + l]; free[l] = q < 0 || off[q] ? -1 : 0; }
    v4 br = S->block_re[f], bi = S->block_im[f], r0 = all(0), i0 = all(0), r1 = all(0), i1 = all(0), most = all(0);
    for (int p = 0; p < PARTS; p++) {   // where it is as the block begins, and where it would be at its end if it stood still and only fell
      v4 re = g->re[p][f], im = g->im[p][f], still = (v4)(((v4i)S->still[0][p][f] & free) | ((v4i)S->still[1][p][f] & ~free)), er = re * still, ei = im * still; v4i on = er * er + ei * ei > least; er = (v4)((v4i)er & on); ei = (v4)((v4i)ei & on); r0 += re; i0 += im; r1 += er; i1 += ei;
      g->re[p][f] = er * br - ei * bi; g->im[p][f] = er * bi + ei * br; if (p < 2) most += er * er + ei * ei;
    }
    if (across(most) < floor * floor) { g->ringing[f] = 0; for (int p = 0; p < PARTS; p++) g->re[p][f] = g->im[p][f] = all(0); }
    else any = 1;
    v4 dr = r1 - r0, di = i1 - i0, size = r0 * r0 + i0 * i0, change = dr * dr + di * di, cr = S->less_re[f], ci = S->sample_im[f]; int slowly = 1;
    for (int l = 0; l < 4; l++) slowly &= change[l] <= SLOWLY * SLOWLY * size[l] || (size[l] < least[l] && change[l] < least[l]);
    if (slowly) {   // it falls so little over the block that a steady fall is as good as a straight line, so it's a tone like any other
      v4 over = (v4)((v4i)(1.0f / (size + 1e-30f)) & (size >= least)), pr = (dr * r0 + di * i0) * over, pi = (di * r0 - dr * i0) * over, er = (pr - 0.5f * (pr * pr - pi * pi)) * step, ei = (pi - pr * pi) * step;
      heard_from(&h, abreast++, r0, i0, cr + er + cr * er - ci * ei, ci + ei + cr * ei + ci * er, (v4[2]){ S->lean_re[0][f], S->lean_re[1][f] }, (v4[2]){ S->lean_im[0][f], S->lean_im[1][f] });
      if (abreast == ABREAST) { heard_added(&h, heard); abreast = 0; }
      continue;
    }
    v4 a[2], b[2], da[2], db[2], c = all(1), s = all(0); cr += 1.0f;
    for (int w = 0; w < 2; w++) {
      v4 lr = S->lean_re[w][f], li = S->lean_im[w][f]; a[w] = lr * r0 - li * i0; b[w] = lr * i0 + li * r0;
      da[w] = (lr * r1 - li * i1 - a[w]) * step; db[w] = (lr * i1 + li * r1 - b[w]) * step;
    }
    for (int i = 0; i < BLOCK; i++) {
      heard[0][i] += a[0] * c - b[0] * s; heard[1][i] += a[1] * c - b[1] * s; a[0] += da[0]; b[0] += db[0]; a[1] += da[1]; b[1] += db[1];
      v4 x = c * cr - s * ci; s = c * ci + s * cr; c = x;
    }
  }
  if (abreast) {
    for (; abreast < ABREAST; abreast++) h.x[0][abreast] = h.x[1][abreast] = h.d[0][abreast] = h.d[1][abreast] = h.keep[abreast] = h.pull[abreast] = all(0);
    heard_added(&h, heard);
  }
  for (int i = 0; i < BLOCK; i++) { out[0][i] += across(heard[0][i]); out[1][i] += across(heard[1][i]); }
  g->any = any;
}
