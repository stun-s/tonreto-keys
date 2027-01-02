// The piano engine, which makes a piano's sound out of dying tones and noise, with nothing recorded.
// A piano is its numbers, laid out by params.h: how loud each overtone of each key starts, how its tones fall and beat, and
// how loud the strike's own sound is, with how far one strike may differ from the next. A page or a test writes them
// into the engine's memory by name, and reads back what each part makes of them through the look_ calls.
//
// What's worked out from a piano, each key's tones, the strings that answer and the room's answer, is a Made, and an Engine
// plays one, with everything that's sounding, so a program can play several at once, each on its own thread if it likes. A
// native host builds a Made whole wherever it likes, off the thread the sound is made on, and hands it to an engine with
// engine_use. Once made, a Made isn't changed by playing it, so a panel can read the one that's playing through the made_
// calls while it plays. engine.h lists the calls for a native host. A browser and the tests play the one
// engine at the bottom of this file through the calls without a prefix, and it makes its own Made in place, a step at a time.
#include "small.h"
#include "params.h"
#include "random.h"
#include "tones.h"
#include "key.h"
#include "strike.h"
#include "answer.h"
#include "voice.h"
#include "room.h"
#include "pianos.h"
#include "about.h"
#include "engine.h"

typedef struct {
  Params L;
  float touch[2];        // a key's strength becomes its blow's log speed as touch[0] * log strength + touch[1]
} Piano;
#ifdef ENGINE_INSIDE   // a plugin names no recording, so it doesn't carry whose they were
#undef PIANO_CREDITS
#define PIANO_CREDITS { 0 }
#endif
static const char *piano_names[PIANOS] = PIANO_NAMES, *piano_credits[PIANOS] = PIANO_CREDITS;

#ifndef SECOND   // lite.c's engine takes them from the one it's beside, whose piano_fitted and piano_globals it calls
// The pianos compiled in as their numbers, and what every one of them shares, each in a whole Params with nothing in the rest
static Params fitted_params[PIANOS], shared_params;
static int fitted_ready;
static void ensure_fitted(void) {
  if (fitted_ready) return;
  for (int p = 0; p < PIANOS; p++) {
    float *to = (float *)&fitted_params[p]; const unsigned short *from = PIANO_NUMBERS[p]; const Scale *scale = PIANO_SCALES[p];
    for (int i = 0; i < PARAM_COUNT; i++) if (PARAM_PLACES[i].of_piano) { for (int k = 0; k < PARAM_PLACES[i].count; k++) to[PARAM_PLACES[i].at + k] = scale->least + scale->step * *from++; scale++; }
    for (int q = 0; q < 88; q++) for (int at = FIRST[q]; at < FIRST[q + 1]; at++) fitted_params[p].overtone.hz[at] = (float)(440 * m_exp2((q - 48) / 12.0) * (at - FIRST[q] + 1) * m_exp2(fitted_params[p].overtone.hz[at] / 1200.0));   // kept as cents
  }
  float *to = (float *)&shared_params; const float *from = SHARED_NUMBERS;
  for (int i = 0; i < PARAM_COUNT; i++) if (!PARAM_PLACES[i].of_piano) for (int k = 0; k < PARAM_PLACES[i].count; k++) to[PARAM_PLACES[i].at + k] = *from++;
  fitted_ready = 1;
}
// The numbers of one of the pianos compiled in, as fitted, and those every piano shares, laid out as made_params lays them out.
const float *piano_fitted(int piano) { ensure_fitted(); return (const float *)&fitted_params[(int)clip(piano, 0, PIANOS - 1)]; }
const float *piano_globals(void) { ensure_fitted(); return (const float *)&shared_params; }
#endif

// What's worked out from the piano: each key, the strings that answer, and the room's answer.
typedef struct { Key keys[88]; Strings strings; Answer room; } Kept;

typedef struct Made {   // engine.h names it for a native host, which holds it only by pointer
  Piano piano;          // the piano it's made from, which a page may write a piano of its own into
  int chosen;           // which of the pianos compiled in was written into piano
  Kept kept;
  RoomWork work;        // what the room's answer carries from one part of its making to the next
  Piano from;           // what it was last made from, so that the making can tell which of its numbers have changed since
  int ready, step, making_once, making_keys, making_room, last_dirty;
} Made;

#ifndef VOICES   // a build that renders offline can hold more
#define VOICES 256
#endif
#define STRIKES 48   // strikes' own sounds going at once, each gone in STRIKE_LASTS

// A player's three settings, as Tonreto lists a device's: which of the pianos compiled in it is, the level, on top of
// the track's, and the room on or off, each with what it is for a player's panel to show.
enum { PIANO, LEVEL, ROOM_ON, SETTINGS };
typedef struct { const char *name, *group, *unit, *choices; float lo, hi, curve, start; const char *about; } Setting;
static const Setting SETTING[SETTINGS] = {
  { "Piano", "Piano", "", PIANO_CHOICES, 0, PIANOS - 1, 1, 0, "Which piano plays." },
  { "Level", "Piano", "dB", "", -24, 12, 1, 0, "Overall volume." },
  { "Reverb", "Piano", "", "Off,On", 0, 1, 1, 1, "Turns the reverb on. Off is the dry piano." },
};

// Keys asked to be struck and not yet begun, all begun at the start of the next block. A key asked for partway through a
// block that's already been handed out is struck that far into the next one, so a note is heard exactly a block after
// it's asked for however the asking falls, and one asked for just as a block ran out waits a block like any other.
#define WAITING 64
typedef struct { int id, midi, up, lead, hold; float speed, gain; double ratio; } Waiting;

typedef struct Engine {   // engine.h names it for a native host, which holds it only by pointer
  Made *made;             // the piano it plays
  Made *next;             // another to play from the next block on, which engine_use or engine_update hands it
  int next_quiet;         // whether it's the same piano made again, which takes over without a fade
  float width;            // a factor on the dry piano's width, which a host may move as it plays
  Voice voices[VOICES];
  Strike strikes[STRIKES];
  Answering answering;
  Room room;
  long clock;             // samples made, as the next block begins
  double loud, lately;    // how loud the loudest tone struck of late began, coming down slowly and fast, which strings that answer are left out beside
  unsigned dice;          // the strikes' chance
  float fresh[2][BLOCK], leaving[2][BLOCK];   // the newest block made, and what's already owed to the next
  float out[2][BLOCK];                        // what render last handed out
  int handed;                                 // how much of the newest block has been handed out
  int pedal_down, hearing_room, roomed, giving;   // giving: whether a damped note may still have strings to give what they took
  unsigned char down[88]; int downs[88]; long freed[88];   // whether each key is down, whether or not it still sounds, which note has it down, as the host calls it, and when its damper last came off
  float settings[SETTINGS];
  Waiting waiting[WAITING];
  int waiting_count;
} Engine;

// ---- Making ------------------------------------------------------------------------------------

// Whether the tables every engine shares have been made. made_start makes them for the first Made a native host
// starts, before anything plays, so they're never made twice. The one engine a browser plays makes them in steps as it's
// first made, spread over blocks like the rest of its making.
static int tables_made;

static int differs(const void *a, const void *b, int bytes) { const unsigned char *x = a, *y = b; for (int i = 0; i < bytes; i++) if (x[i] != y[i]) return 1; return 0; }
#define CHANGED(part) differs(&m->piano.part, &m->from.part, sizeof m->piano.part)

// The making goes in steps, so that a host can carry it on a little at a time: the transforms' tables, chance's, the
// strike's, the room's noise a band and a path at a time, the keys a few at a time, the strings that answer, and the room's
// answer in its parts. What a step costs, in billionths of a second, is about the most any of its kind took in wasm under
// node on an M-series Mac, and only says how many steps go in a call.
#define KEYS_A_STEP 4
enum { TABLES, CHANCE = TABLES + TABLE_PARTS, SHARES_OF, NOISE, KEYS = NOISE + 4 * ROOM_BANDS, STRINGS_OF = KEYS + 88 / KEYS_A_STEP, ROOM, STEPS = ROOM + ROOM_PARTS };

static int wanted(const Made *m, int s) { return s < KEYS ? m->making_once : s < ROOM ? m->making_keys : m->making_room; }
static double step_cost(int s) { return s < CHANCE ? 5e5 : s == CHANCE ? 3e6 : s == SHARES_OF ? 3e6 : s < KEYS ? 1.6e6 : s < STRINGS_OF ? 3e5 : s == STRINGS_OF ? 1.5e6 : 2.4e6; }
static void make_step(Made *m, int s) {
  const Params *L = &m->piano.L; Kept *K = &m->kept;
  if (s < CHANCE) fft_begin(s - TABLES);
  else if (s == CHANCE) random_begin();
  else if (s == SHARES_OF) strike_begin();
  else if (s < KEYS) room_noise((s - NOISE) % ROOM_BANDS, (s - NOISE) / ROOM_BANDS);
  else if (s < STRINGS_OF) for (int k = 0; k < KEYS_A_STEP; k++) { int q = (s - KEYS) * KEYS_A_STEP + k; key_make(L, 21 + q, &K->keys[q]); }
  else if (s == STRINGS_OF) strings_make(L, K->keys, &K->strings);
  else room_make(L, &K->room, s - ROOM, &m->work);
}

// Copies either the piano's own numbers (own 1) or those every piano shares (0) from one Params to another.
static void copy_params(Params *to, const Params *from, int own) {
  float *dst = (float *)to; const float *src = (const float *)from;
  for (int i = 0; i < PARAM_COUNT; i++) if (PARAM_PLACES[i].of_piano == own) __builtin_memcpy(dst + PARAM_PLACES[i].at, src + PARAM_PLACES[i].at, PARAM_PLACES[i].count * sizeof(float));
}
long made_size(void) { return sizeof(Made); }
// Switches to another compiled-in piano, leaving what every piano shares, the room's, the color's and the moves', as it is.
void made_set_piano(Made *m, int piano) {
  m->chosen = (int)clip(piano, 0, PIANOS - 1);
  copy_params(&m->piano.L, (const Params *)piano_fitted(m->chosen), 1);
  m->piano.touch[0] = TOUCH_SLOPE; m->piano.touch[1] = TOUCH_AT;
  m->step = STEPS;
}
static void begin_made(Made *m, int piano) {   // the fields that don't start at zero
  __builtin_memset(&m->piano, 0, sizeof m->piano); copy_params(&m->piano.L, (const Params *)piano_globals(), 0);
  made_set_piano(m, piano);
}
// The same, made as far as from is: what a host copies to make the piano again with some numbers changed, which then
// makes again only what they change.
void made_copy(Made *to, const Made *from) { __builtin_memcpy(to, from, sizeof *to); }
void made_start(Made *m, int piano) {
  if (!tables_made) { for (int s = 0; s < KEYS; s++) make_step(m, s); tables_made = 1; }
  __builtin_memset(m, 0, sizeof *m); begin_made(m, piano);
}

// Works out what's kept from the piano as it's written, or after the first time, only what's changed since. A change to the
// room's numbers or the color's makes the room's answer again, and one to the piano's makes its keys and the strings that
// answer, in a few milliseconds. The strike's levels, how it varies, the dry width and the level are read as the sound is
// made. It carries the making on by about `units` billionths of a second of work, or all of it if units isn't above 0, and
// says whether it's all made.
int made_make(Made *m, int units) {
  if (m->step == STEPS) {   // a making begins, of what's changed since the last
    m->making_once = !tables_made;
    m->making_keys = !m->ready || CHANGED(L.overtone) || CHANGED(L.blow) || CHANGED(L.attack) || CHANGED(L.damper) || CHANGED(L.free) || CHANGED(L.vary) || CHANGED(L.move);
    m->making_room = !m->ready || CHANGED(L.room) || CHANGED(L.eq);
    m->last_dirty = 1 | (m->making_keys ? 6 : 0) | (m->making_room ? 8 : 0);
    m->from = m->piano; m->step = 0;
  }
  for (double spent = 0;; m->step++) {
    while (m->step < STEPS && !wanted(m, m->step)) m->step++;
    if (m->step == STEPS || (units > 0 && spent >= units)) break;
    make_step(m, m->step); spent += step_cost(m->step);
  }
  if (m->step == STEPS) tables_made = m->ready = 1;
  return m->step == STEPS;
}
int made_ready(const Made *m) { return m->ready; }
int made_piano(const Made *m) { return m->chosen; }
// The piano's numbers, where a host writes a piano of its own before making it.
float *made_params(Made *m) { return (float *)&m->piano.L; }
float *made_touch(Made *m) { return m->piano.touch; }

// ---- Playing -----------------------------------------------------------------------------------

#define DICE 0x2545f491u
long engine_size(void) { return sizeof(Engine); }
static void begin_engine(Engine *e, Made *m) {   // the fields that don't start at zero
  e->made = m; e->handed = BLOCK; e->hearing_room = 1; e->width = 1; e->dice = DICE;
  for (int k = 0; k < SETTINGS; k++) e->settings[k] = SETTING[k].start;
  e->settings[PIANO] = (float)m->chosen;
}
// An engine that plays m, from its settings' starts. A host starts its Mades one at a time, since the first one started
// makes the tables every engine shares, which takes about 60 ms.
void engine_start(Engine *e, Made *m) { __builtin_memset(e, 0, sizeof *e); begin_engine(e, m); }

// Nothing sounding or waiting, and everything that rings starting again from rest.
static void silence(Engine *e) {
  e->waiting_count = 0; e->loud = e->lately = 0; __builtin_memset(e->down, 0, sizeof e->down);
  __builtin_memset(e->voices, 0, sizeof e->voices); __builtin_memset(e->strikes, 0, sizeof e->strikes); __builtin_memset(&e->answering, 0, sizeof e->answering);
  __builtin_memset(&e->room, 0, sizeof e->room); __builtin_memset(e->leaving, 0, sizeof e->leaving);
}
static int choice(const Engine *e) { return (int)clip(e->settings[PIANO] + 0.5f, 0, PIANOS - 1); }
// The piano the setting chooses written into the engine's own Made, with nothing sounding or waiting, and its making begun
// afresh. A page that writes a piano of its own leaves the setting alone, and so keeps its piano.
static void choose(Engine *e) {
  Made *m = e->made;
  made_set_piano(m, choice(e)); m->ready = 0;
  silence(e);
}
// The strings that answer carried over to a piano whose overtones under ANSWER_TOP aren't the same ones, each to its own place
static void strings_moved(Answering *g, const Strings *from, const Strings *to) {
  static const v4 none; v4 re[PARTS][STRINGS_MOST / 4], im[PARTS][STRINGS_MOST / 4]; int same = from->count == to->count;
  for (int q = 0; q < 88 && same; q++) same = from->first[q] == to->first[q];
  if (same) return;
  g->waiting = 0;
  __builtin_memcpy(re, g->re, sizeof re); __builtin_memcpy(im, g->im, sizeof im);
  for (int f = 0; f < STRINGS_MOST / 4; f++) { g->ringing[f] = 0; for (int p = 0; p < PARTS; p++) g->re[p][f] = g->im[p][f] = none; }
  for (int s = 0; s < to->count; s++) {
    int q = to->key[s], was; if (q < 0) continue;
    was = from->first[q] + to->overtone[s]; if (was >= from->count || from->key[was] != q || from->overtone[was] != to->overtone[s]) continue;
    for (int p = 0; p < PARTS; p++) { g->re[p][s / 4][s % 4] = re[p][was / 4][was % 4]; g->im[p][s / 4][s % 4] = im[p][was / 4][was % 4]; }
    g->ringing[s / 4] = 1;
  }
}

// The engine's own Made made a little more, for an engine that makes its own, as the one at the bottom of this file
// does: what the Piano setting chooses, or what a page wrote. It can be called between two blocks while notes sound: the
// notes struck from then on are struck from what's new, and those sounding go on as they were struck.
int engine_make(Engine *e, int units) {
  if (choice(e) != e->made->chosen) choose(e);
  int done = made_make(e->made, units);
  if (done && e->answering.any && (e->made->last_dirty & 6)) { __builtin_memset(&e->answering, 0, sizeof e->answering); e->made->last_dirty &= ~6; }   // its strings were made over in place, so what they rang with has no place to go
  return done;
}
// Whether the piano's been made once, and so can be played.
int engine_loaded(const Engine *e) { return e->made->ready; }
// Plays m from the next block on, made whole elsewhere: what's sounding is faded out across the block before it, and m
// starts from silence. The engine holds the Made it played until then, and engine_made says when it's let it go.
void engine_use(Engine *e, Made *m) { e->next = m; e->next_quiet = 0; }
// Plays m from the next block on with nothing faded: m is the same piano with some of its numbers changed. The notes sounding
// go on as they were struck, those struck from then on are struck from m, and the strings that answer and the room change at once.
void engine_update(Engine *e, Made *m) { e->next = m; e->next_quiet = 1; }
// A factor on how wide the dry piano sounds, on top of the piano's own, heard from the next block.
void engine_set_width(Engine *e, float width) { e->width = width < 0 ? 0 : width; }
const Made *engine_made(const Engine *e) { return e->made; }

void engine_reset(Engine *e) { silence(e); e->handed = BLOCK; e->pedal_down = e->roomed = 0; e->clock = 0; e->dice = DICE; }
// Whether what's heard is the piano as the microphones hear it in the room, or dry.
void engine_hear_room(Engine *e, int on) { e->hearing_room = on; }

// A voice's block laid where it falls: the part of it past `lead` in the block being made, and the rest in the next.
static void voice_into(Voice *v, float (*now)[BLOCK], float (*ahead)[BLOCK]) {
  float own[2][BLOCK] = { { 0 } }; int at = v->lead;
  voice_block(v, own);
  for (int s = 0; s < 2; s++) { for (int i = at; i < BLOCK; i++) now[s][i] += own[s][i - at]; for (int i = 0; i < at; i++) ahead[s][i] += own[s][BLOCK - at + i]; }
}
// A voice's next block made now and faded out across the part of it that falls in the next block made, and the voice stopped.
static void fade_out(Engine *e, Voice *v) {
  float own[2][BLOCK] = { { 0 } }; int at = v->lead, n = BLOCK - at;
  voice_block(v, own);
  for (int i = 0; i < n; i++) { float fade = 1 - (i + 1) / (float)n; e->leaving[0][at + i] += fade * own[0][i]; e->leaving[1][at + i] += fade * own[1][i]; }
  if (v->strike) v->strike->on = 0;
  v->on = 0; v->strike = 0;
}
// Whether a key's damper is off its strings: it has none, or the pedal or the key itself is down
static int is_off(const Engine *e, int key) { return key + 21 >= DAMPERS_END || e->pedal_down || e->down[key]; }
// The notes yet to push the strings of a key whose damper has come down don't
static void spare(Engine *e) { Answering *g = &e->answering; for (int n = 0; n < g->waiting; n++) for (int q = 0; q < 88; q++) if (!is_off(e, q)) g->push[n].keys[q] = 0; }
static void key_rises(Engine *e, int key) { e->down[key] = 0; if (!e->pedal_down) spare(e); }
// How quiet a string that answers is when it's left out: QUIET of the loudest struck of late, which comes down some 13 dB a second so that a soft note after
// a loud chord is answered, but by no more than 20 dB, or strings would ring on until their numbers grew so small that an Intel works them slowly
static double strings_floor(const Engine *e) { return QUIET * (e->lately > 0.1 * e->loud ? e->lately : 0.1 * e->loud); }
#define LEAST 0.1   // how loud a note's tone has to be to push the strings, beside that
static Push *push_waiting(Engine *e) {   // room for one more. With none, the oldest gives up what it had left to do
  Answering *g = &e->answering;
  if (g->waiting == PUSHES) { for (int n = 1; n < PUSHES; n++) g->push[n - 1] = g->push[n]; g->waiting--; }
  return &g->push[g->waiting++];
}
// Brings down a voice's damper. The strings of keys still off theirs are to ring on with what they took from it
static void let_go(Engine *e, Voice *v) {
  if (v->damped || v->lands) return;
  v->lands = 1; if (v->gives || v->key + 21 >= DAMPERS_END) return;
  for (int q = 0; q < 88; q++) if (q != v->key && e->down[q]) { v->gives = 1; v->gone = e->clock; v->lasted = v->t - v->lead; e->giving = 1; break; }
}
// Gives them it, the loudest GIVEN notes a block, since a pedal coming up may damp hundreds at once. All are heard for far longer than that takes
#define GIVEN 3
static void give(Engine *e) {
  for (int n = 0; n < GIVEN && e->giving && e->answering.waiting < PUSHES / 2; n++) {
    Voice *v = 0; for (int i = 0; i < VOICES; i++) { Voice *w = &e->voices[i]; if (w->on && w->gives == 1 && (!v || w->now > v->now)) v = w; }
    if (!v) { e->giving = 0; return; }
    v->gives = 2; double lasted = (double)v->lasted / SR; int any = 0; unsigned char keys[88]; float off[88];
    for (int q = 0; q < 88; q++) { double s = (double)(v->gone - e->freed[q]) / SR; keys[q] = e->down[q] && s > 0; off[q] = (float)(s < lasted ? s : lasted); any |= keys[q]; }
    if (!any || lasted <= 0) continue;
    Push *p = push_waiting(e); push_with(p, &v->drive, 0, (float)(LEAST * strings_floor(e))); p->damped = 1; p->blow = 0; p->next = 0; p->from = v->gone; p->lasted = lasted; __builtin_memcpy(p->keys, keys, sizeof keys); __builtin_memcpy(p->off, off, sizeof off);
  }
}
// Every note whose key is held sets ringing the strings of `keys` [88], whose dampers have just been lifted off.
static void lifted(Engine *e, const unsigned char *keys) {
  for (int i = 0; i < VOICES && e->made->ready; i++) {
    const Voice *v = &e->voices[i]; if (!v->on || !v->held) continue;
    Push *p = push_waiting(e); push_with(p, &v->drive, v->t - v->lead, (float)(LEAST * strings_floor(e))); p->blow = 0; p->next = 0; p->from = e->clock; __builtin_memcpy(p->keys, keys, sizeof p->keys);
  }
}
// Strikes a key now, with the pedal as it is. With every voice sounding, the longest let go makes way, or failing that the
// one struck longest ago, faded out across the block. A voice takes all it needs of the Made as it's struck.
static void strike_now(Engine *e, const Waiting *w) {
  Voice *v = 0, *voices = e->voices; const Made *m = e->made; Strike *strike = 0; float ways[WAYS] = { 0 }; const int struck = !none(m->piano.L.move.strike, PARAM_move_strike);   // whether its strike has a sound of its own
  for (int i = 0; i < VOICES && !v; i++) if (!voices[i].on) v = &voices[i];
  if (!v) {
    v = &voices[0];
    for (int i = 1; i < VOICES; i++) if (voices[i].damped > v->damped || (voices[i].damped == v->damped && voices[i].t > v->t)) v = &voices[i];
    fade_out(e, v);
  }
  for (int i = 0; i < STRIKES && struck && !strike; i++) if (!e->strikes[i].on) strike = &e->strikes[i];
  if (struck && !strike) {   // the oldest strike's own sound, nearly gone, makes way
    strike = &e->strikes[0]; for (int i = 1; i < STRIKES; i++) if (e->strikes[i].t > strike->t) strike = &e->strikes[i];
    for (int i = 0; i < VOICES; i++) if (voices[i].on && voices[i].strike == strike) voices[i].strike = 0;
  }
  voice_strike(v, &m->piano.L, &m->kept.keys[w->midi - 21], w->speed, w->ratio, w->gain, &e->dice, strike, ways);
  v->id = w->id; v->lead = w->lead; if (v->loudest > e->loud) e->loud = v->loudest;
  if (v->loudest > e->lately) e->lately = v->loudest;
  for (int i = 0; i < VOICES; i++) if (voices[i].on && voices[i].since < v->loudest) voices[i].since = v->loudest;
  Push *p = push_waiting(e); push_with(p, &v->drive, 0, (float)(LEAST * strings_floor(e))); p->blow = 1; p->next = 0; p->from = e->clock + w->lead; __builtin_memcpy(p->ways, ways, sizeof ways); for (int q = 0; q < 88; q++) p->keys[q] = (unsigned char)is_off(e, q);
  if (w->up) { v->held = 0; if (!e->pedal_down) let_go(e, v); key_rises(e, v->key); }
}
static void begin_waiting(Engine *e) {
  int kept = 0, any = 0; unsigned char keys[88] = { 0 };
  for (int n = 0; n < e->waiting_count; n++) if (!e->waiting[n].hold) { int q = e->waiting[n].midi - 21; if (!is_off(e, q)) keys[q] = 1, any = 1, e->freed[q] = e->clock; e->down[q] = 1; e->downs[q] = e->waiting[n].id; }
  if (any) lifted(e, keys);   // all struck in this block are down before any is, so each pushes the others' strings as it's struck
  for (int n = 0; n < e->waiting_count; n++) if (e->waiting[n].hold) { e->waiting[kept] = e->waiting[n]; e->waiting[kept++].hold = 0; } else strike_now(e, &e->waiting[n]);
  e->waiting_count = kept;
}
// What the notes do to the strings that answer, up to PUSHED fours of them a block besides those with no dampers.
#ifndef PUSHED
#define PUSHED 400
#endif
static void push_strings(Engine *e) {
  Answering *g = &e->answering; const Strings *S = &e->made->kept.strings; int spend = PUSHED, kept = 0; float floor = (float)strings_floor(e);
  for (int n = 0; n < g->waiting; n++) {
    Push *p = &g->push[n]; double late = (double)(e->clock - p->from) / SR;
    if (late >= 0) {
      spend -= strings_push(g, S, p, spend, late, inside(e->made->piano.L.free.lift, PARAM_free_lift), floor);
    }
    if (p->next < S->count) { if (kept != n) g->push[kept] = *p; kept++; }
  }
  g->waiting = kept;
}
// Asks for a key to be struck at speed m/s, at the start of the next block, with the pedal as it is then.
void engine_strike_key(Engine *e, int midi, float speed) { if (e->made->ready && e->waiting_count < WAITING) e->waiting[e->waiting_count++] = (Waiting){ -1, midi, 0, 0, 0, speed, 1, 1 }; }
// Lets a key go at the start of the next block. Its damper comes down then, or when the pedal comes up if it's down.
void engine_key_up(Engine *e, int midi) {
  Voice *voices = e->voices;
  for (int v = 0; v < VOICES; v++) if (voices[v].on && voices[v].held && voices[v].key == midi - 21) { voices[v].held = 0; if (!e->pedal_down) let_go(e, &voices[v]); }
  if (midi >= 21 && midi <= 108) key_rises(e, midi - 21);
  for (int n = 0; n < e->waiting_count; n++) if (e->waiting[n].midi == midi) e->waiting[n].up = 1;
}
// Puts the pedal down or lets it up at the start of the next block. Putting it down lifts the dampers of the keys that
// have been let go off again, or keeps one that hasn't come down yet from coming down, and frees every other string to
// answer the notes whose keys are held. Letting it up brings down the dampers of every key that isn't held, and stops
// their strings answering.
void engine_pedal(Engine *e, int down) {
  Voice *voices = e->voices; unsigned char keys[88]; for (int q = 0; q < 88; q++) { keys[q] = (unsigned char)!is_off(e, q); if (down && keys[q]) e->freed[q] = e->clock; }
  e->pedal_down = down;
  for (int v = 0; v < VOICES; v++) if (voices[v].on) {
    if (!down) { if (!voices[v].held) let_go(e, &voices[v]); voices[v].lifts = 0; continue; }
    if (voices[v].damped) voices[v].lifts = 1;
    voices[v].lands = 0;
  }
  if (down) lifted(e, keys); else spare(e);
}

// Makes the next block of sound into fresh.
static void block(Engine *e) {
  float (*fresh)[BLOCK] = e->fresh, (*leaving)[BLOCK] = e->leaving;
  if (!e->made->ready) engine_make(e, 1000000);   // a host that didn't wait for the making has it carried on a little each block
  const Made *m = e->made;
  begin_waiting(e);
  for (int i = 0; i < BLOCK; i++) { fresh[0][i] = leaving[0][i]; fresh[1][i] = leaving[1][i]; leaving[0][i] = leaving[1][i] = 0; }
  for (int i = 0; i < VOICES; i++) if (e->voices[i].on) {
    Voice *v = &e->voices[i]; double floor = QUIET * (v->loudest > v->since ? v->loudest : v->since), most = v->floor * RISES; v->floor = floor < most ? floor : most; v->since *= FADES;
    voice_into(v, fresh, leaving);
  }
  if (m->ready) { give(e); push_strings(e); unsigned char off[88]; for (int q = 0; q < 88; q++) off[q] = (unsigned char)is_off(e, q); strings_block(&e->answering, &m->kept.strings, off, (float)strings_floor(e), fresh); }
  e->loud *= FADES; e->lately *= 1 - 192.0 / SR; e->clock += BLOCK;
  if (!e->hearing_room) return;
  // The dry piano's sides narrowed or widened, then through the room and the color if the room's on, and at the track's level and the player's
  float wide[2][BLOCK];
  float width = (float)inside(m->piano.L.pan.dry_width, PARAM_pan_dry_width) * e->width, gain = (float)m_exp((m->piano.L.gain_db + e->settings[LEVEL]) / 20 * LN10);
  int room_on = e->settings[ROOM_ON] >= 0.5f;
  for (int i = 0; i < BLOCK; i++) {
    float mid = 0.5f * (fresh[0][i] + fresh[1][i]), side = 0.5f * (fresh[0][i] - fresh[1][i]) * width;
    wide[0][i] = mid + side; wide[1][i] = mid - side; fresh[0][i] = room_on ? 0 : wide[0][i]; fresh[1][i] = room_on ? 0 : wide[1][i];
  }
  if (room_on && !e->roomed) __builtin_memset(&e->room, 0, sizeof e->room);   // a room turned on starts from silence
  if (room_on) room_block(&e->room, &m->kept.room, wide, fresh);
  e->roomed = room_on;
  for (int i = 0; i < BLOCK; i++) { fresh[0][i] *= gain; fresh[1][i] *= gain; }
}
// Hands out the next n samples, up to a block, at engine_out, left then right a block apart, making a block when it needs one.
void engine_render(Engine *e, int n) {
  if (n > BLOCK) n = BLOCK;
  for (int i = 0; i < n; i++) {
    if (e->handed == BLOCK) {
      if (e->next && e->next_quiet) { strings_moved(&e->answering, &e->made->kept.strings, &e->next->kept.strings); e->made = e->next; e->next = 0; }   // the same piano made again takes over between blocks
      // Another piano while this one plays, handed over or chosen by the setting: a last block faded out, and then the
      // new one from silence, made already, or made a little each block if the engine makes its own
      int switching = e->next || (e->made->ready && choice(e) != e->made->chosen);
      block(e); e->handed = 0;
      if (switching) {
        for (int t = 0; t < BLOCK; t++) { float fade = 1 - (t + 1) / (float)BLOCK; e->fresh[0][t] *= fade; e->fresh[1][t] *= fade; }
        if (e->next) { e->made = e->next; e->next = 0; e->settings[PIANO] = (float)e->made->chosen; silence(e); }
        else choose(e);
      }
    }
    e->out[0][i] = e->fresh[0][e->handed]; e->out[1][i] = e->fresh[1][e->handed]; e->handed++;
  }
}
float *engine_out(Engine *e, int side) { return e->out[side & 1]; }

// A key's strength from 0 to 1 as its blow in m/s, through the piano's touch line.
float made_speed_of(const Made *m, float strength) { double s = clip(strength, 0.02, 1); return (float)m_exp(clip(m->piano.touch[0] * m_log(s) + m->piano.touch[1], LOG_SPEED_LO, LOG_SPEED_HI)); }
float engine_speed_of(const Engine *e, float strength) { return made_speed_of(e->made, strength); }

// What Tonreto calls, as it calls every device: init, note_on and note_off, set_pedal, all_off, render and out_ptr, the
// settings and the presets, make and loaded. The engine runs at SR whatever it's told, 48 kHz unless it was built for
// another, and a host at another rate brings it to its own, as the plugin's resampler does.
void engine_init(Engine *e, float sample_rate) { (void)sample_rate; engine_reset(e); }
// id is whatever the host calls the note, and hz its pitch. The piano's own key is the nearest one, and the note is tuned
// away from it by however far hz is from that key in equal temperament, or not at all within a hundredth of a cent.
// speed is the blow's in m/s, and gain sizes the note.
void engine_strike_note(Engine *e, int id, float hz, float speed, float gain) {
  if (!e->made->ready || e->waiting_count == WAITING || hz <= 0) return;
  double exact = 69 + 12 * m_log2(hz / 440.0); int midi = (int)clip(exact + 0.5, 21, 108);
  double off = exact - midi, ratio = off > -1e-4 && off < 1e-4 ? 1 : m_exp2(off / 12);
  e->waiting[e->waiting_count++] = (Waiting){ id, midi, 0, e->handed == BLOCK ? 0 : e->handed, e->handed == BLOCK, speed, gain, ratio };
}
// The same with velocity, the key's strength from 0 to 1, which the touch line turns into its blow.
void engine_note_on(Engine *e, int id, float hz, float velocity, float gain) { engine_strike_note(e, id, hz, engine_speed_of(e, velocity), gain); }
// A key comes up. Its damper comes down unless the pedal is holding it, or it's one of the top keys, which have none.
void engine_note_off(Engine *e, int id) {
  Voice *voices = e->voices;
  for (int v = 0; v < VOICES; v++) if (voices[v].on && voices[v].held && voices[v].id == id) { voices[v].held = 0; if (!e->pedal_down) let_go(e, &voices[v]); }
  for (int q = 0; q < 88; q++) if (e->down[q] && e->downs[q] == id) key_rises(e, q);
  for (int n = 0; n < e->waiting_count; n++) if (e->waiting[n].id == id) e->waiting[n].up = 1;
}
// The right pedal, down for anything over a half.
void engine_set_pedal(Engine *e, float down) { if ((down >= 0.5f) != e->pedal_down) engine_pedal(e, down >= 0.5f); }
// Everything sounding is faded out across the next block, and nothing waiting is struck.
void engine_all_off(Engine *e) { for (int v = 0; v < VOICES; v++) if (e->voices[v].on) fade_out(e, &e->voices[v]); e->waiting_count = 0; __builtin_memset(e->down, 0, sizeof e->down); spare(e); }
float *engine_settings(Engine *e) { return e->settings; }
// A preset for each piano compiled in, at its own level with its room.
void engine_preset_load(Engine *e, int i) { for (int k = 0; k < SETTINGS; k++) e->settings[k] = SETTING[k].start; e->settings[PIANO] = (float)clip(i, 0, PIANOS - 1); }
// The credit of the piano the setting chooses.
const char *engine_credit(const Engine *e) { return piano_credits[choice(e)]; }
// How many voices are sounding, and how many tones they hold between them.
int engine_sounding(const Engine *e) { int n = 0; for (int v = 0; v < VOICES; v++) n += e->voices[v].on; return n; }
int engine_tones_held(const Engine *e) { int n = 0; for (int v = 0; v < VOICES; v++) if (e->voices[v].on) n += e->voices[v].tones.n; return n; }
// What each key's strings are doing as of the last block: 2 numbers a key, how loud its loudest voice is in dB under
// the loudest that voice has been, or 1 if none is sounding, and 1 if that voice's damper is down on its strings, else
// 0; then 1 if the pedal is down. 177 numbers. A voice's own tones are counted, not the strings that answer it.
void engine_keys(const Engine *e, float *out) {
  for (int k = 0; k < 88; k++) { out[2 * k] = 1; out[2 * k + 1] = 0; }
  double best[88] = { 0 };
  for (int i = 0; i < VOICES; i++) {
    const Voice *v = &e->voices[i];
    if (!v->on || v->top <= 0 || v->now <= best[v->key]) continue;
    best[v->key] = v->now; out[2 * v->key] = (float)(10 * m_log2(v->now / v->top) * 0.3010299956639812); out[2 * v->key + 1] = (float)v->damped;   // dB, by the log of 2 to base 10
  }
  out[176] = (float)e->pedal_down;
}

// ---- What the parts make of a piano, for tests and for pages and panels that show them -----------------------------
// Each writes into the caller's own memory, so a panel can read the Made an engine is playing while it plays. None has any
// chance in it: each shows a key as it's struck on the middle.

// A key struck at a speed: how loud each overtone starts, its tones together at both sides, in dB. OVERTONES numbers.
void made_overtones(const Made *m, int midi, float speed, float *out) {
  const Key *k = &m->kept.keys[midi - 21]; const Params *L = &m->piano.L; double x = 20 / LN10 * m_log(speed / 2), hard = x + inside(L->move.bright, PARAM_move_bright); Hold hold = key_hold(L, k, x);
  for (int n = 0; n < OVERTONES; n++) {
    double power = 0; for (int j = 0; j < TONES_PER; j++) for (int s = 0; s < 2; s++) { double a = z_abs(k->lean[j][s][n]); power += a * a; }
    out[n] = n < k->sounding ? (float)(overtone_db(L, k, n, x, hard) + 10 / LN10 * m_log(power / 2 * hold.tones * hold.tones)) : -200;
  }
}
// How loud a key's strike's own sound is in each of WAYS stretches of pitch from 45 Hz to 13.5 kHz, in dB
static double strike_db(const Params *L, int midi, int w, double x, double hard) {
  return none(L->move.strike, PARAM_move_strike) ? -200 : L->strike.level[midi - 21][w] + inside(L->move.strike, PARAM_move_strike) + x + strike_brightens(L, midi, m_log2(way_hz[w]), hard) + clip(L->strike.grow[w], -0.8, 3) * x;
}
void made_strike(const Made *m, int midi, float speed, float *out) {   // WAYS numbers
  const Params *L = &m->piano.L; double x = 20 / LN10 * m_log(speed / 2), hard = x + inside(L->move.bright, PARAM_move_bright), held = 20 / LN10 * m_log(key_hold(L, &m->kept.keys[midi - 21], x).strike);
  for (int w = 0; w < WAYS; w++) out[w] = (float)(strike_db(L, midi, w, x, hard) + held);
}
// A key struck at a speed, as it comes in: how loud its overtones are together and then its strike's own sound, in dB, at
// each of ONSETS moments ONSET_EVERY s apart, the first that long after the strike. 2 ONSETS numbers.
#define ONSETS 60
#define ONSET_EVERY 0.002
void made_onset(const Made *m, int midi, float speed, float *out) {
  const Key *k = &m->kept.keys[midi - 21]; const Params *L = &m->piano.L; double x = 20 / LN10 * m_log(speed / 2), hard = x + inside(L->move.bright, PARAM_move_bright), tones[ONSETS], strike[ONSETS]; Hold hold = key_hold(L, k, x);
  for (int i = 0; i < ONSETS; i++) tones[i] = strike[i] = 0;
  for (int n = 0; n < k->sounding; n++) {
    double size = hold.tones * from_db(clip(overtone_db(L, k, n, x, hard), -160, 20)), faster = m_exp(key_fades(L, k, n, x));
    for (int s = 0; s < 2; s++) {
      Z at[TONES_PER], step[TONES_PER], sum = { 0, 0 }; double gone = m_exp(-(k->fall[TONES_PER][n] + (faster - 1) * k->fall[0][n]) * ONSET_EVERY), left = 1;
      for (int j = 0; j < TONES_PER; j++) { at[j] = z_scale(k->lean[j][s][n], size); sum = z_add(sum, at[j]); step[j] = z_exp((Z){ -k->fall[j][n] * faster * ONSET_EVERY, TAU * k->off[j][n] * ONSET_EVERY }); }
      for (int i = 0; i < ONSETS; i++) {
        left *= gone; Z now = z_scale(sum, -left);
        for (int j = 0; j < TONES_PER; j++) { at[j] = z_mul(at[j], step[j]); now = z_add(now, at[j]); }
        tones[i] += (now.re * now.re + now.im * now.im) / 2;
      }
    }
  }
  for (int w = 0; w < WAYS; w++) {
    double size = hold.strike * from_db(clip(strike_db(L, midi, w, x, hard), -160, 20)), fall = m_exp(L->strike.fall[w]), rise = fall + 1 / builds(L, way_hz[w]), a = m_exp(-fall * ONSET_EVERY), b = m_exp(-rise * ONSET_EVERY), t = m_exp(-ONSET_EVERY / TRAIL_LASTS), trail = trail_of(L, way_hz[w]), less = trail_less(trail), p = 1, r = 1, s = 1;
    for (int i = 0; i < ONSETS; i++) { p *= a; r *= b; s *= t; double v = less * (p + trail * s - (1 + trail) * r); strike[i] += size * size * v * v; }   // half that at each side
  }
  for (int i = 0; i < ONSETS; i++) { out[i] = (float)(10 / LN10 * m_log(tones[i] + 1e-20)); out[ONSETS + i] = (float)(10 / LN10 * m_log(strike[i] + 1e-20)); }
}
int onsets(void) { return ONSETS; }
// Each key's strings as they ring, 4 numbers a key: how long its first overtone takes to fall 60 dB, the slowest of its
// tones and the quickest, in seconds, how far apart those tones are tuned, in cents, and how long its damper takes to
// stop it, in seconds, or 0 for a key without one.
void made_strings(const Made *m, double *out) {
  for (int q = 0; q < 88; q++) {
    const Key *k = &m->kept.keys[q]; double slow = 0, quick = 0, lo = 0, hi = 0, *o = out + 4 * q;
    for (int j = 0; j < TONES_PER; j++) if (k->beside[j][0] > 1e-3) {
      double fall = k->fall[j][0], cents = 1200 * m_log2(1 + k->off[j][0] / k->hz[0]);
      if (slow == 0 || fall < slow) slow = fall;
      if (fall > quick) quick = fall;
      if (cents < lo) lo = cents;
      if (cents > hi) hi = cents;
    }
    o[0] = LN1000 / slow; o[1] = LN1000 / quick; o[2] = hi - lo; o[3] = k->damp[0] > 0 ? LN1000 / (k->damp[0] + slow) : 0;
  }
}
// The room's answer from each side to each, [to][from][ANSWER], the color and the dry sound in it.
const float *made_room(const Made *m) { return &m->kept.room.answer[0][0][0]; }
// A key struck at a speed and held: each of its tones as 7 numbers, which of an overtone's it is (0 its quick one, 1..4
// its slower tones), its pitch in Hz, how fast it falls in ln per second, and how it's heard at either side at the
// start as pairs. Says how many.
int made_note(const Made *m, int midi, float speed, float *out) {
  const Key *k = &m->kept.keys[midi - 21]; const Params *L = &m->piano.L; double x = 20 / LN10 * m_log(speed / 2), hard = x + inside(L->move.bright, PARAM_move_bright); float *o = out; Hold hold = key_hold(L, k, x);
  for (int n = 0; n < k->sounding; n++) {
    double size = hold.tones * from_db(overtone_db(L, k, n, x, hard)), faster = m_exp(key_fades(L, k, n, x));
    for (int j = 0; j < TONES_PER; j++) if (k->beside[j][n] > 0) {
      Z l = z_scale(z_mul(k->start[n], k->lean[j][0][n]), size), r = z_scale(z_mul(k->start[n], k->lean[j][1][n]), size);
      *o++ = (float)j; *o++ = (float)(k->hz[n] + k->off[j][n]); *o++ = (float)(-k->fall[j][n] * faster); *o++ = (float)l.re; *o++ = (float)l.im; *o++ = (float)r.re; *o++ = (float)r.im;
    }
  }
  return (int)(o - out) / 7;
}
#define NOTE_MOST (TONES_PER * OVERTONES)
int note_most(void) { return NOTE_MOST; }   // the most tones made_note lists
EXPORT(sample_rate) int sample_rate(void) { return SR; }   // the rate the engine was built to run at
EXPORT(room_length) int room_length(void) { return ANSWER; }

#ifndef SECOND   // the rest is one engine's for a whole program, or the same for them all

// ---- The one engine a browser and the tests play, and the calls they make on it ----------------------
// It starts all zero, and so takes no room in the compiled file, and the rest of its start is laid on at the first call.
static Engine one;
static Made one_made, spare_made;
static Engine *the(void) { static int begun; if (!begun) { begin_made(&one_made, 0); begin_engine(&one, &one_made); begun = 1; } return &one; }
// Dual-Made standby cutover helpers for a browser host building pianos off the audio thread (e.g. in a Web Worker):
// parts 0..PARTS_OF_MADE - 1 are the piano's numbers, its keys, the strings that answer and the room (without RoomWork, which only its making needs).
#define PARTS_OF_MADE 4
static Made *standby(void) { Engine *e = the(); return e->made == &one_made ? &spare_made : &one_made; }
static void *made_part_ptr(Made *m, int part) {
  return part == 0 ? (void *)&m->piano : part == 1 ? (void *)m->kept.keys : part == 2 ? (void *)&m->kept.strings : (void *)&m->kept.room;
}
EXPORT(part_ptr) void *part_ptr(int use_standby, int part) { return made_part_ptr(use_standby ? standby() : the()->made, part); }
EXPORT(part_bytes) int part_bytes(int part) {
  return part == 0 ? (int)sizeof(Piano) : part == 1 ? (int)sizeof one_made.kept.keys : part == 2 ? (int)sizeof(Strings) : (int)sizeof(Answer);
}
EXPORT(part_count) int part_count(void) { return PARTS_OF_MADE; }
EXPORT(made_dirty_mask) int made_dirty_mask(void) { return the()->made->last_dirty; }
EXPORT(standby_free) int standby_free(void) { return the()->next == 0; }
EXPORT(standby_copy_part) void standby_copy_part(int part, int offset, int len) {
  unsigned char *dst = (unsigned char *)made_part_ptr(standby(), part) + offset;
  const unsigned char *src = (const unsigned char *)made_part_ptr(the()->made, part) + offset;
  __builtin_memcpy(dst, src, (size_t)len);
}
EXPORT(standby_commit) void standby_commit(int chosen, int quiet) {
  Engine *e = the(); Made *s = standby();
  s->chosen = (int)clip(chosen, 0, PIANOS - 1);
  s->ready = 1; s->step = STEPS;
  if (quiet) engine_update(e, s); else engine_use(e, s);
}
EXPORT(make) int make(int units) { return engine_make(the(), units); }
EXPORT(loaded) int loaded(void) { return engine_loaded(the()); }
EXPORT(reset) void reset(void) { engine_reset(the()); }
EXPORT(hear_room) void hear_room(int on) { engine_hear_room(the(), on); }
EXPORT(strike_key) void strike_key(int midi, float speed) { engine_strike_key(the(), midi, speed); }
EXPORT(key_up) void key_up(int midi) { engine_key_up(the(), midi); }
EXPORT(pedal) void pedal(int down) { engine_pedal(the(), down); }
EXPORT(render) void render(int n) { engine_render(the(), n); }
EXPORT(out_ptr) float *out_ptr(int side) { return engine_out(the(), side); }
EXPORT(speed_of) float speed_of(float strength) { return engine_speed_of(the(), strength); }
EXPORT(init) void init(float sample_rate) { engine_init(the(), sample_rate); }
EXPORT(strike_note) void strike_note(int id, float hz, float speed, float gain) { engine_strike_note(the(), id, hz, speed, gain); }
EXPORT(note_on) void note_on(int id, float hz, float velocity, float gain) { engine_note_on(the(), id, hz, velocity, gain); }
EXPORT(note_off) void note_off(int id) { engine_note_off(the(), id); }
EXPORT(set_pedal) void set_pedal(float down) { engine_set_pedal(the(), down); }
EXPORT(all_off) void all_off(void) { engine_all_off(the()); }
EXPORT(set_bend) void set_bend(float semitones) { (void)semitones; }
EXPORT(set_mod) void set_mod(float amount) { (void)amount; }
EXPORT(params_ptr) float *params_ptr(void) { return engine_settings(the()); }
EXPORT(param_count) int param_count(void) { return SETTINGS; }
EXPORT(param_text) const char *param_text(int i, int field) { const Setting *p = &SETTING[i]; return field == 0 ? p->name : field == 1 ? p->group : field == 2 ? p->unit : field == 3 ? p->choices : p->about; }
EXPORT(param_range) float param_range(int i, int which) { const Setting *p = &SETTING[i]; return which == 0 ? p->lo : which == 1 ? p->hi : which == 2 ? p->curve : p->start; }
EXPORT(preset_count) int preset_count(void) { return PIANOS; }
EXPORT(preset_name) const char *preset_name(int i) { return piano_names[(int)clip(i, 0, PIANOS - 1)]; }
EXPORT(preset_credit) const char *preset_credit(int i) { return piano_credits[(int)clip(i, 0, PIANOS - 1)]; }
EXPORT(preset_load) void preset_load(int i) { engine_preset_load(the(), i); }
EXPORT(set_piano) void set_piano(int i) { Engine *e = the(); e->settings[PIANO] = (float)clip(i, 0, PIANOS - 1); if (choice(e) != e->made->chosen) choose(e); }
EXPORT(credit) const char *credit(void) { return engine_credit(the()); }

EXPORT(piano_params_ptr) float *piano_params_ptr(void) { return made_params(the()->made); }
EXPORT(piano_fitted_ptr) const float *piano_fitted_ptr(int i) { return piano_fitted(i); }
EXPORT(piano_globals_ptr) const float *piano_globals_ptr(void) { return piano_globals(); }
EXPORT(piano_param_count) int piano_param_count(void) { return PARAM_COUNT; }
EXPORT(piano_param_name) const char *piano_param_name(int i) { return PARAM_PLACES[i].name; }
EXPORT(piano_param_at) int piano_param_at(int i) { return PARAM_PLACES[i].at; }
EXPORT(piano_param_size) int piano_param_size(int i) { return PARAM_PLACES[i].count; }
EXPORT(piano_param_lo) float piano_param_lo(int i) { return PARAM_PLACES[i].lo; }
EXPORT(piano_param_hi) float piano_param_hi(int i) { return PARAM_PLACES[i].hi; }
EXPORT(piano_param_of_piano) int piano_param_of_piano(int i) { return PARAM_PLACES[i].of_piano; }
EXPORT(piano_param_reach_lo) float piano_param_reach_lo(int i) { return PARAM_PLACES[i].reach_lo; }
EXPORT(piano_param_reach_hi) float piano_param_reach_hi(int i) { return PARAM_PLACES[i].reach_hi; }
// What a param is, by its name, as the catalog says, or nothing for a name it doesn't know.
static int same(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
EXPORT(param_about) const char *param_about(const char *name) { for (int i = 0; i < PARAM_ABOUT_COUNT; i++) if (same(PARAM_ABOUT[i].name, name)) return PARAM_ABOUT[i].about; return ""; }
EXPORT(piano_param_about) const char *piano_param_about(int i) { return i >= 0 && i < PARAM_COUNT ? param_about(PARAM_PLACES[i].name) : ""; }
EXPORT(set_width) void set_width(float w) { engine_set_width(the(), w); }
EXPORT(touch_ptr) float *touch_ptr(void) { return made_touch(the()->made); }
EXPORT(roll_dice) void roll_dice(int seed) { the()->dice = mixed(DICE, seed); }   // begins the strikes' chance elsewhere, so a take differs from the last

// The look calls for the one engine, each handing back the same memory, which the next call writes over.
static float looked[WAYS + OVERTONES], looked_note[7 * NOTE_MOST], seen_keys[177];
static double seen[4 * 88];
EXPORT(look_overtones) const float *look_overtones(int midi, float speed) { made_overtones(the()->made, midi, speed, looked); return looked; }
EXPORT(look_strike) const float *look_strike(int midi, float speed) { made_strike(the()->made, midi, speed, looked); return looked; }
EXPORT(look_onset) const float *look_onset(int midi, float speed) { made_onset(the()->made, midi, speed, looked); return looked; }
EXPORT(look_strings) const double *look_strings(void) { made_strings(the()->made, seen); return seen; }
EXPORT(look_room) const float *look_room(void) { return made_room(the()->made); }
EXPORT(look_note) int look_note(int midi, float speed) { return 7 * made_note(the()->made, midi, speed, looked_note); }
EXPORT(look_note_ptr) const float *look_note_ptr(void) { return looked_note; }
EXPORT(look_keys_now) const float *look_keys_now(void) { engine_keys(the(), seen_keys); return seen_keys; }
EXPORT(sounding) int sounding(void) { return engine_sounding(the()); }
EXPORT(tones_held) int tones_held(void) { return engine_tones_held(the()); }
// The sizes a page needs to read what the look calls hand it.
EXPORT(modes) int modes(void) { return OVERTONES; }
EXPORT(strike_ways) int strike_ways(void) { return WAYS; }
EXPORT(onset_moments) int onset_moments(void) { return onsets(); }
EXPORT(dampers_end) int dampers_end(void) { return DAMPERS_END; }
#endif
