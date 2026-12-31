// The piano as a CLAP plugin, from which clap-wrapper makes the VST3, the Audio Unit and the standalone app. It's the
// engine in ../engine with what a host asks of an instrument round it: notes in as CLAP's own or as MIDI, sound out two
// channels wide, the engine's settings as the host's parameters, kept with the host's project, and panel.cpp's panel.
// Each plugin holds an engine of its own, so a host can play as many as it likes.
//
// The engine makes sound at 48 kHz, and a host at another rate is given it through resample.h. With Lite
// on it's lite.c's instead, at half that rate. A note is then heard a few ms later, and a host lets that change only as
// it starts a plugin, so moving Lite asks the host to start this one again, and activate brings in the engine asked for.
//
// A setting is changed in three places. The host moves it on the audio thread, through events in process or flush, and
// the engine takes it at once. A hand on the panel, or a state being loaded, moves it on the main thread, where it waits
// in value[] with moved[] set until the audio thread takes it into the engine at the start of its next process or
// flush, and tells the host of it if a hand moved it. value[] is what the main thread and the panel read.
//
// The settings are the engine's own, the Piano, the Level and the Room, and then the controls on the piano, in CONTROLS
// below. A control on the piano moves one or two of the piano's params from where they were fitted, as a factor or by
// an amount, all at once across the keyboard or the bands, and Width is a factor on the dry piano's width, which the
// engine takes as it plays.
//
// The Piano setting and the controls on the piano are the exception, since the piano has to be made again for them,
// which the audio thread can't spare: about 5 ms for a control on the piano's own sound, and 50 for one on the room. Wherever one's moved, maker.cpp's thread is told, makes the piano and leaves it in `ready`. The audio
// thread hands it to the engine at the start of its next process. Another piano fades out what's sounding and plays from
// the next block, and the same piano made again takes over quietly: the notes sounding go on as they were struck, and those
// struck from then on are struck from what's new. The piano it let go goes into `retired`, and the main thread frees it. The main
// thread and the panel read the piano that's playing from `shown`, which only the main thread frees, so it's never freed
// while they read it.
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plugin.h"
#include "presets.h"   // the presets it offers
#include "resample.h"
#include "../engine/engine.h"

#define ENGINE_BLOCK 128   // the most engine_render hands out at once, and how long after it's asked for a note is heard
#define CONTROLS_MOST 24
#define STATE_MARK 0x50546f54u   // what a saved state begins with, then its version and how many settings follow it
#define STATE_VERSION 7
#define RETIRED 4          // pianos let go and not yet freed, far more than the main thread ever falls behind by
#define PRESSES 64         // keys and the pedal played from the panel and not yet heard
#define PRESSED_ID 1000    // what the engine calls a key played from the panel, beside the host's own, which are the keys' numbers
#define LOWEST 21          // the piano's keys, A0 to C8. The engine would play a note outside them by the nearest one, retuned
#define HIGHEST 108
#define PEDAL -1           // a press of the sustain pedal rather than a key, down at 1 and up at 0
enum { STILL, BY_HAND, LOADED };   // why a setting is waiting for the audio thread

typedef struct { int key; float velocity; } Press;

struct Plugin {
  clap_plugin_t plugin;
  const clap_host_t *host;
  const clap_host_params_t *host_params;
  const clap_host_latency_t *host_latency;
  const clap_host_state_t *host_state;
  const clap_host_timer_support_t *host_timer;   // on Linux, what calls panel_idle
  clap_id timer;
  const EngineCalls *on;  // the engine that's on, full or lite, whose calls everything it began is handed to
  Engine *engine;
  int settings, piano, lite;    // how many settings, and which of them chooses the piano and which the engine
  atomic_int active;
  double rate;
  uint32_t late;          // the latency the host was last told of
  Resampler *resampler;   // when the host's rate isn't the engine's
  _Atomic float value[CONTROLS_MOST];
  atomic_int moved[CONTROLS_MOST], began[CONTROLS_MOST], ended[CONTROLS_MOST];
  // The pianos
  Maker *maker;
  atomic_int asking;      // set on the audio thread when the host moved a setting the maker makes, for the main thread to ask for
  Made *playing;          // the audio thread's: what the engine plays
  Made *incoming;         // the audio thread's: handed to the engine and not yet playing
  _Atomic(Made *) ready, shown, retired[RETIRED];
  atomic_uint handovers;   // how many times the engine has taken another piano, or the same one made again
  _Atomic float keys[KEYS_SEEN];   // what the strings are doing as of the last process, as engine_keys has it, for the panel
  // Keys and the pedal played from the panel, which the audio thread takes in order
  Press presses[PRESSES];
  atomic_uint pressed, heard;
  // How far each of the two curves moves each MIDI velocity, and the last note's velocity as it was played
  _Atomic float moves[CURVES][VELOCITIES], struck;
  atomic_uint strikes;
  Panel *panel;
  double scale;
  uint32_t wide, high;   // the panel's size in points, kept with the project
};

static const char *const FEATURES[] = { CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_STEREO, NULL };
static const clap_plugin_descriptor_t DESCRIPTOR = {
  .clap_version = CLAP_VERSION_INIT, .id = "com.tonreto.piano", .name = PLUGIN_NAME, .vendor = "Tonreto",
  .url = "", .manual_url = "", .support_url = "", .version = PLUGIN_VERSION, .description = "Tonreto's piano", .features = FEATURES,
};

// ---- The settings ------------------------------------------------------------------------------

enum { ENGINE_SETTING, WIDTH, ON_PIANO, EQ_LOW, EQ_MID, EQ_HIGH, EQ_ON, DECAY, WET, LITE };
typedef struct {
  Control c;                  // its moves are the params of the piano's it moves, and a second, if it has one
  int kind;
  float per, also_per;        // what it adds to each number of each, for each of its unit, or each factor of e if it's a factor
  int at, count, of_piano, also_at, also_count, also_of_piano;
  float lo, hi, also_lo, also_hi;
} Entry;
// Smooth 3-band EQ weights over the 28 third-octave bands (40 Hz .. 20 kHz, k = 0..27).
static float eq_weight(int kind, int k) {
  if (kind == EQ_LOW) return 1.0f / (1.0f + expf(((float)k - 7.5f) / 2.2f));
  if (kind == EQ_MID) { float d = ((float)k - 14.0f) / 3.8f; return expf(-0.5f * d * d); }
  if (kind == EQ_HIGH) return 1.0f / (1.0f + expf(-((float)k - 19.5f) / 2.2f));
  return 1.0f;
}
static int moves_piano(int kind) { return kind == ON_PIANO || kind == DECAY || kind == WET; }
static int is_eq_kind(int kind) { return kind == EQ_LOW || kind == EQ_MID || kind == EQ_HIGH; }
// The controls on the piano, each at its start leaving the piano as fitted, in the order a saved state keeps them. Each
// moves the params of the piano's it names by per for each of its unit, or each factor of e if it's a factor, and
// reaches as far as the catalog's reach for the first of them says, which lay_out turns into its lowest and highest.
// A piano's sound is its overtones' levels, falls and pitches as they were fitted, so most controls move one of params.h's
// `move` numbers, which moves them all together and is at nothing for every piano as fitted.
static const Entry CONTROLS[] = {
  { { "Brightness", "dB", "", "Tone", 0, 0, 0, 0, 0, "Makes notes brighter or darker without changing how loud they are.", { "move.bright" } }, ON_PIANO, 1 },
  { { "Strike", "dB", "", "Tone", 0, 0, 0, 0, 0, "Level of the hammer’s knock against the note.", { "move.strike" }, 1 }, ON_PIANO, 1 },
  { { "Attack", "×", "", "Tone", 0, 0, 1, 1, 0, "How quickly notes speak. Lower is sharper, higher is softer.", { "move.build" } }, ON_PIANO, 1 },
  { { "Variation", "%", "", "Tone", 0, 0, 0, 0, 0, "How much repeated notes differ. 0% is like the real piano, and at −100% the same velocity always sounds the same.", { "move.vary" } }, ON_PIANO, 0.01f },
  { { "Sustain", "×", "", "Ring", 0, 0, 1, 1, 0, "How long notes ring while they’re held. Higher rings longer.", { "move.fall" } }, ON_PIANO, -1 },
  { { "Aftersound", "dB", "", "Ring", 0, 0, 0, 0, 0, "Level of the long, singing tail that follows the start of a note.", { "move.linger" } }, ON_PIANO, 1 },
  { { "Beating", "×", "", "Ring", 0, 0, 1, 1, 0, "How far out of unison each note’s strings are. Higher wavers faster.", { "move.apart" } }, ON_PIANO, 1 },
  { { "Damper time", "×", "", "Dampers", 0, 0, 1, 1, 0, "How long notes take to stop when you let go. The top keys, from F♯6 up, have no dampers.", { "damper.base" } }, ON_PIANO, 1 },
  { { "Sympathetic resonance", "dB", "", "Dampers", 0, 0, 0, 0, 0, "How much the open strings ring along with what you play, most of all with the pedal down.", { "free.level" }, 1 }, ON_PIANO, 1 },
  { { "Decay", "s", "", "Reverb", 0.3f, 3, 1, 1, 0, "Reverb time (RT60). The bass rings a little longer.", { "room.decay_low" } }, DECAY, 1 },
  { { "Wet", "dB", "", "Reverb", -30, 3, 0, 0, 0, "Reverb level against the dry piano.", { "room.tail_db", "room.early_db" } }, WET, 1, 1 },
  { { "Stereo width", "×", "", "Output", 0, 2, 1, 0, 1, "Width of the dry piano. ×0 is mono and ×1 is the piano’s natural spread.", { "pan.dry_width" } }, WIDTH, 0 },
  { { "Low", "dB", "", "EQ", 0, 0, 0, 0, 0, "Boosts or cuts below about 250 Hz.", { "eq.mid" } }, EQ_LOW, 1 },
  { { "Mid", "dB", "", "EQ", 0, 0, 0, 0, 0, "Boosts or cuts around 1 kHz.", { "eq.mid" } }, EQ_MID, 1 },
  { { "High", "dB", "", "EQ", 0, 0, 0, 0, 0, "Boosts or cuts above about 3 kHz.", { "eq.mid" } }, EQ_HIGH, 1 },
  { { "EQ", "", "Off,On", "EQ", 0, 1, 1, 0, 1, "Turns the three EQ bands on. Off is the piano as fitted." }, EQ_ON, 0 },
  { { "Lite mode", "", "Off,On", "Advanced", 0, 1, 0, 0, 0, "Uses about 40% less CPU at a sample rate of 24 kHz rather than 48 kHz." }, LITE, 0 },
};
static Entry entries[CONTROLS_MOST];
static int entry_count, first_dial;   // and where a preset's dials begin among them
#define MIDDLE 3   // the room's band from 550 to 1100 Hz, which Decay and Wet are read in
static int drop_at;   // where room.decay_drop lies among a piano's params
// Each preset's piano whole, as made_params lays it out: its base piano's params, its own for the piano's and the shared
// defaults for the rest, with the numbers presets.h moves moved. Its knobs then all start at the piano as fitted.
static float *preset_params[PRESETS];
static int make_presets(void) {
  int len = 0;
  for (int i = 0; i < piano_param_count(); i++) if (piano_param_at(i) + piano_param_size(i) > len) len = piano_param_at(i) + piano_param_size(i);
  for (int f = 0; f < PRESETS; f++) {
    if (!preset_params[f] && !(preset_params[f] = malloc(len * sizeof(float)))) return 0;
    const float *fitted = piano_fitted(PRESET[f].base), *globals = piano_globals();
    for (int i = 0; i < piano_param_count(); i++) for (int k = 0; k < piano_param_size(i); k++) {
      int at = piano_param_at(i) + k; preset_params[f][at] = (piano_param_of_piano(i) ? fitted : globals)[at];
    }
    for (int m = 0; m < PRESET[f].moves; m++) preset_params[f][PRESET[f].move[m].at] = PRESET[f].move[m].to;
  }
  return 1;
}
static int param_named(const char *name, int *at, int *count, float *lo, float *hi, int *of_piano) {
  for (int i = 0; i < piano_param_count(); i++) if (!strcmp(piano_param_name(i), name)) { *at = piano_param_at(i); *count = piano_param_size(i); *lo = piano_param_lo(i); *hi = piano_param_hi(i); *of_piano = piano_param_of_piano(i); return 1; }
  return 0;
}
// A control's lowest and highest from how far the catalog lets the param it moves first go down and up, or 0 if the
// catalog gives it no reach.
static int reach_of(Entry *e) {
  for (int i = 0; i < piano_param_count(); i++) {
    if (strcmp(piano_param_name(i), e->c.moves[0])) continue;
    double a = piano_param_reach_lo(i) / e->per, b = piano_param_reach_hi(i) / e->per;
    if (a == b) return 0;
    if (a > b) { double t = a; a = b; b = t; }
    e->c.lo = (float)(e->c.log ? exp(a) : a); e->c.hi = (float)(e->c.log ? exp(b) : b);
    return 1;
  }
  return 0;
}
// The engine's settings, then the controls on the piano, worked out once when the plugin's file is loaded. The Piano
// chooses among the presets in presets.h rather than those compiled into the engine.
static int lay_out(void) {
  entry_count = 0;
  if (!make_presets()) return 0;
  for (int i = 0; i < param_count(); i++) {
    const char *name = param_text(i, 0);
    entries[entry_count++] = (Entry){ { name, param_text(i, 2), param_text(i, 3), strcmp(name, "Reverb") ? "Piano" : "Reverb", param_range(i, 0), param_range(i, 1), param_range(i, 3), 0, 1, param_text(i, 4) }, ENGINE_SETTING };
    if (!strcmp(name, "Piano")) { entries[entry_count - 1].c.choices = PRESET_CHOICES; entries[entry_count - 1].c.lo = 0; entries[entry_count - 1].c.hi = PRESETS - 1; entries[entry_count - 1].c.start = 0; }
  }
  for (size_t k = 0; k < sizeof CONTROLS / sizeof *CONTROLS; k++) {
    Entry e = CONTROLS[k];
    if ((moves_piano(e.kind) || is_eq_kind(e.kind)) && !param_named(e.c.moves[0], &e.at, &e.count, &e.lo, &e.hi, &e.of_piano)) return 0;
    if ((e.kind == ON_PIANO || is_eq_kind(e.kind)) && !reach_of(&e)) return 0;
    if (moves_piano(e.kind) && e.c.moves[1] && !param_named(e.c.moves[1], &e.also_at, &e.also_count, &e.also_lo, &e.also_hi, &e.also_of_piano)) return 0;
    if (entry_count == CONTROLS_MOST) return 0;
    entries[entry_count++] = e;
  }
  float lo, hi; int count, of_piano;
  if (!param_named("room.decay_drop", &drop_at, &count, &lo, &hi, &of_piano) || count < MIDDLE) return 0;
  for (first_dial = 0; first_dial < entry_count && strcmp(entries[first_dial].c.name, PRESET_DIAL[0]); first_dial++) {}
  if (first_dial + PRESET_DIALS > entry_count) return 0;
  for (int k = 0; k < PRESET_DIALS; k++) { if (strcmp(entries[first_dial + k].c.name, PRESET_DIAL[k])) return 0; entries[first_dial + k].c.start = PRESET[0].dial[k]; }
  return 1;
}
int control_count(void) { return entry_count; }
const Control *control_info(int i) { return i >= 0 && i < entry_count ? &entries[i].c : NULL; }
// What a host or a saved project gives is held to what the plugin takes, here and as a note is struck. One that's no number at all starts a setting afresh.
static float within(int i, double v) { double lo = entries[i].c.lo, hi = entries[i].c.hi; return (float)(v != v ? entries[i].c.start : v < lo ? lo : v > hi ? hi : v); }
static uint32_t between(double v, uint32_t lo, uint32_t hi) { return v < lo ? lo : v > hi ? hi : (uint32_t)lround(v); }
static int has_choices(int i) { return entries[i].c.choices[0] != 0; }
static int is_off(int i, double v) { return entries[i].c.off && v <= entries[i].c.lo; }   // Off is the least the engine takes, where there's none of it
static int makes(const Plugin *p, int i) { return i == p->piano || moves_piano(entries[i].kind) || entries[i].kind == EQ_ON || is_eq_kind(entries[i].kind); }   // whether the maker has to make the piano again for it
static const EngineCalls *asked_for(const Plugin *p) { return p->value[p->lite] >= 0.5f ? &lite_engine : &full_engine; }
// Lite has moved, on either thread. A plugin that isn't started brings in the engine asked for once it is.
static void choose_engine(Plugin *p) { if (p->active && asked_for(p) != p->on) p->host->request_restart(p->host); }
// A setting taken into the engine, on the audio thread or with nothing playing. The rest are the maker's, or choose the engine.
static void into_engine(Plugin *p, int i) {
  if (entries[i].kind == WIDTH) p->on->engine_set_width(p->engine, p->value[i]);
  else if (entries[i].kind == ENGINE_SETTING && i != p->piano) p->on->engine_settings(p->engine)[i] = p->value[i];
}

// ---- The presets ----------------------------------------------------------------------------

// A preset is a base piano, with some of its params moved, and where it sets each of its dials, which are the settings
// from Reverb on, in presets.h's order. The EQ is on in every one. The Level and the two curves are the player's, and no
// preset sets them.
static int is_dial(int i) { return i >= first_dial && i < first_dial + PRESET_DIALS; }
int presets_offered(void) { return PRESETS; }
float preset_start(int preset, int i) { return is_dial(i) && preset >= 0 && preset < PRESETS ? within(i, PRESET[preset].dial[i - first_dial]) : entries[i].c.start; }

// ---- The pianos -----------------------------------------------------------------------------

// The piano the settings ask for written into m, which the maker then makes: the piano chosen, swapping only its
// piano-specific params if m is already made so non-piano (room, EQ, pan, gain) settings stay put, and each param a
// control moves set from its fitted value (if of_piano) or the shared global default (otherwise), kept within bounds.
// Called on the maker's thread, and on the main thread while the audio thread isn't running.
// A dial on the piano says how far to move it from how it was fitted. One on the room says what the room is to be, so it
// moves the room by how far that is from what it already is, whatever room the preset was built on.
static double already(int kind, const float *params, const Entry *e) {
  if (kind == WET) return params[e->at + MIDDLE];
  if (kind != DECAY) return e->c.log ? 1 : 0;
  double t = params[e->at];
  for (int b = 0; b < MIDDLE; b++) t -= 0.12 * log(1 + exp(params[drop_at + b]));   // as room.h shortens each band
  return exp(t);
}
static float moved_by(float fitted, float per, const Entry *e, double by, float lo, float hi) {
  double v = fitted + per * by;
  if (isfinite(lo) && v < lo) v = lo;
  if (isfinite(hi) && v > hi) v = hi;
  return (float)v;
}
static int preset_of(const Plugin *p) { int f = (int)lround(p->value[p->piano]); return f < 0 ? 0 : f >= PRESETS ? PRESETS - 1 : f; }
void plugin_dress(Plugin *p, Made *m) {
  int preset = preset_of(p), piano = PRESET[preset].base;
  if (!p->on->made_ready(m)) p->on->made_start(m, piano);
  else if (p->on->made_piano(m) != piano) p->on->made_set_piano(m, piano);
  float *params = p->on->made_params(m); const float *fitted = preset_params[preset], *globals = preset_params[preset];
  for (int i = 0; i < piano_param_count(); i++) for (int k = 0; k < piano_param_size(i); k++) params[piano_param_at(i) + k] = fitted[piano_param_at(i) + k];
  int eq_at = -1, eq_count = 0, eq_on = 1; float eq_lo = -24.0f, eq_hi = 24.0f;
  for (int i = 0; i < p->settings; i++) if (entries[i].kind == EQ_ON) eq_on = p->value[i] >= 0.5f;
  for (int i = 0; i < p->settings; i++) {
    const Entry *e = &entries[i]; float x = p->value[i];
    if (is_eq_kind(e->kind)) {
      if (eq_at < 0) {
        eq_at = e->at; eq_count = e->count; eq_lo = e->lo; eq_hi = e->hi;
        const float *base = e->of_piano ? fitted : globals;
        for (int k = 0; k < eq_count; k++) params[eq_at + k] = base[eq_at + k];
      }
      continue;
    }
    if (!moves_piano(e->kind)) continue;
    const float *base = e->of_piano ? fitted : globals;
    double is = already(e->kind, base, e), by = e->c.log ? log(x / is) : x - is;
    for (int k = 0; k < e->count; k++) params[e->at + k] = is_off(i, x) ? e->lo : moved_by(base[e->at + k], e->per, e, by, e->lo, e->hi);
    const float *also_base = e->also_of_piano ? fitted : globals;
    for (int k = 0; e->c.moves[1] && k < e->also_count; k++) params[e->also_at + k] = moved_by(also_base[e->also_at + k], e->also_per, e, by, e->also_lo, e->also_hi);
  }
  if (eq_at >= 0 && eq_on) {
    for (int i = 0; i < p->settings; i++) {
      const Entry *e = &entries[i];
      if (!is_eq_kind(e->kind)) continue;
      float x = p->value[i];
      for (int k = 0; k < eq_count; k++) params[eq_at + k] += x * eq_weight(e->kind, k);
    }
    for (int k = 0; k < eq_count; k++) {
      if (params[eq_at + k] < eq_lo) params[eq_at + k] = eq_lo;
      if (params[eq_at + k] > eq_hi) params[eq_at + k] = eq_hi;
    }
  }
}
static Made *made_whole(Plugin *p) {
  Made *m = malloc((size_t)p->on->made_size());
  if (m) { p->on->made_start(m, PRESET[preset_of(p)].base); plugin_dress(p, m); p->on->made_make(m, 0); }
  return m;
}
// A setting the maker makes has moved: the maker asked on the main thread, or the main thread asked to ask when the
// host calls it back, on the audio thread.
static void ask(Plugin *p, int on_main_thread) {
  if (on_main_thread) maker_ask(p->maker);
  else { p->asking = 1; p->host->request_callback(p->host); }
}
// Called on the maker's thread with each piano it's made. One left waiting that the audio thread never took is freed.
void plugin_made_one(Plugin *p, Made *m) { free(atomic_exchange(&p->ready, m)); }
// On the audio thread: a piano let go, for the main thread to free.
static void retire(Plugin *p, Made *m) {
  if (!m) return;
  for (int i = 0; i < RETIRED; i++) { Made *none = NULL; if (atomic_compare_exchange_strong(&p->retired[i], &none, m)) break; }
  p->host->request_callback(p->host);
}
static void free_retired(Plugin *p) { for (int i = 0; i < RETIRED; i++) free(atomic_exchange(&p->retired[i], NULL)); }
// On the audio thread, at the start of a process: a piano made and waiting is handed to the engine.
static void take_ready(Plugin *p) {
  Made *m = atomic_exchange(&p->ready, NULL);
  if (!m) return;
  int same = p->on->made_piano(m) == p->on->made_piano(p->incoming ? p->incoming : p->playing);
  retire(p, p->incoming);   // handed over before and never played
  p->incoming = m;
  if (same) p->on->engine_update(p->engine, m); else p->on->engine_use(p->engine, m);
}
// And at the end: once the engine plays what it was handed, the piano it played before is let go.
static void note_playing(Plugin *p) {
  if (!p->incoming || p->on->engine_made(p->engine) != p->incoming) return;
  retire(p, p->playing);
  p->playing = p->incoming; p->incoming = NULL; p->shown = p->playing; p->handovers++;
}

// ---- What the panel calls, on the main thread ----------------------------------------

float plugin_setting(Plugin *p, int i) { return i >= 0 && i < p->settings ? p->value[i] : 0; }
// A preset chosen by hand sets every dial it has, each told to the host as if turned by hand. One the host chooses moves
// the piano alone, since a host may bring settings back one at a time and in any order, and dials set by this would be
// lost, or would undo those it's just brought back.
static void set_dials(Plugin *p) {
  int preset = preset_of(p);
  for (int i = 0; i < p->settings; i++) {
    if (!is_dial(i) && entries[i].kind != EQ_ON) continue;
    float to = preset_start(preset, i);
    if (p->value[i] == to) continue;
    p->began[i] = 1; p->value[i] = to; p->moved[i] = BY_HAND; p->ended[i] = 1;
  }
}
void plugin_move(Plugin *p, int i, float value) {
  if (i < 0 || i >= p->settings) return;
  p->value[i] = within(i, value); p->moved[i] = BY_HAND;
  if (i == p->piano) set_dials(p);
  if (makes(p, i)) ask(p, 1);
  if (i == p->lite) choose_engine(p);
  if (p->host_params) p->host_params->request_flush(p->host);
  if (p->host_state) p->host_state->mark_dirty(p->host);
}
void plugin_touch(Plugin *p, int i, int down) {
  if (i < 0 || i >= p->settings) return;
  if (down) p->began[i] = 1; else p->ended[i] = 1;
  if (p->host_params) p->host_params->request_flush(p->host);
}
const struct Made *plugin_playing(Plugin *p) { return p->shown; }
const EngineCalls *plugin_engine(Plugin *p) { return p->on; }
unsigned plugin_handovers(Plugin *p) { return p->handovers; }
void plugin_keys(Plugin *p, float *out) { for (int i = 0; i < KEYS_SEEN; i++) out[i] = atomic_load_explicit(&p->keys[i], memory_order_relaxed); }
void plugin_play(Plugin *p, int key, float velocity) {
  unsigned at = p->pressed;
  if (at - p->heard == PRESSES || key < 21 || key > 108) return;
  p->presses[at % PRESSES] = (Press){ key, velocity };
  p->pressed = at + 1;
}
void plugin_pedal(Plugin *p, int down) {
  unsigned at = p->pressed;
  if (at - p->heard == PRESSES) return;
  p->presses[at % PRESSES] = (Press){ PEDAL, down ? 1 : 0 };
  p->pressed = at + 1;
}

// ---- The curves a note goes through ------------------------------------------------------------

static double hz_of(int key) { return 440 * exp2((key - 69) / 12.0); }
static void set_curve(Plugin *p, int c, const float *moves) { for (int i = 0; i < VELOCITIES; i++) p->moves[c][i] = moves[i]; }
static void straighten(Plugin *p, int c) { static const float moves[VELOCITIES]; set_curve(p, c, moves); }
static int fair(const float *v, int n, float lo, float hi) { for (int i = 0; i < n; i++) if (!(v[i] >= lo && v[i] <= hi)) return 0; return 1; }   // and no NaN
void plugin_curve(Plugin *p, int c, const float *gives) {
  if (c < 0 || c >= CURVES || !fair(gives, VELOCITIES, 0, 1)) return;
  float moves[VELOCITIES];
  for (int i = 0; i < VELOCITIES; i++) moves[i] = gives[i] - (float)(i / 127.0);
  set_curve(p, c, moves);
  if (p->host_state) p->host_state->mark_dirty(p->host);
}
void plugin_gives(Plugin *p, int c, float *out) { for (int i = 0; i < VELOCITIES; i++) out[i] = (float)(i / 127.0) + p->moves[c][i]; }
unsigned plugin_struck(Plugin *p, float *velocity) { *velocity = p->struck; return p->strikes; }

// What a velocity gives on a curve. Kept as how far it's moved, a straight one gives exactly what it's given.
static float curved(const Plugin *p, int c, float velocity) {
  double at = velocity <= 0 ? 0 : velocity >= 1 ? 127 : velocity * 127.0; int i = at >= 127 ? 126 : (int)at;
  float a = p->moves[c][i], b = p->moves[c][i + 1];
  return (float)(velocity + a + (at - i) * (b - a));
}
// A note played, on the audio thread, or nothing where the piano has no such key. A note is as loud as its blow is fast, so
// the gain is one blow's speed over another's.
static void strike(Plugin *p, int id, int key, float velocity) {
  if (key < LOWEST || key > HIGHEST) return;
  velocity = velocity > 0 ? velocity < 1 ? velocity : 1 : 0;
  float loud = curved(p, GAIN, velocity), gain = loud == velocity ? 1 : p->on->engine_speed_of(p->engine, loud) / p->on->engine_speed_of(p->engine, velocity);
  p->struck = velocity; p->strikes++;
  p->on->engine_note_on(p->engine, id, (float)hz_of(key), curved(p, TOUCH, velocity), gain);
}

// ---- The audio thread's side of the settings ------------------------------------------

// The settings the main thread moved, taken into the engine, and those a hand moved told to the host between the hand
// going down and coming up, so it can write them down as automation. The settings the maker makes aren't the engine's
// to take, since the piano is made elsewhere and handed to it.
static void take_moves(Plugin *p, const clap_output_events_t *out) {
  for (int i = 0; i < p->settings; i++) {
    clap_event_param_gesture_t touch = { { sizeof touch, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_GESTURE_BEGIN, 0 }, (clap_id)i };
    if (atomic_exchange(&p->began[i], 0)) out->try_push(out, &touch.header);
    int why = atomic_exchange(&p->moved[i], STILL);
    if (why) {
      float v = p->value[i];
      into_engine(p, i);
      clap_event_param_value_t said = { { sizeof said, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 }, (clap_id)i, NULL, -1, -1, -1, -1, v };
      if (why == BY_HAND) out->try_push(out, &said.header);
    }
    touch.header.type = CLAP_EVENT_PARAM_GESTURE_END;
    if (atomic_exchange(&p->ended[i], 0)) out->try_push(out, &touch.header);
  }
}
static void set_by_host(Plugin *p, const clap_event_param_value_t *e) {
  int i = (int)e->param_id;
  if (e->param_id >= (clap_id)p->settings) return;
  float v = within(i, e->value);
  p->value[i] = v;
  if (makes(p, i)) ask(p, 0);
  else if (i == p->lite) choose_engine(p);
  else into_engine(p, i);
}

// ---- Sound -------------------------------------------------------------------------------

static void fill(Plugin *p, float *left, float *right, uint32_t n) {
  Engine *e = p->engine; const float *l = p->on->engine_out(e, 0), *r = p->on->engine_out(e, 1);
  if (!p->resampler) {
    for (uint32_t at = 0; at < n;) {
      uint32_t k = n - at < ENGINE_BLOCK ? n - at : ENGINE_BLOCK;
      p->on->engine_render(e, (int)k);
      memcpy(left + at, l, k * sizeof(float)); memcpy(right + at, r, k * sizeof(float));
      at += k;
    }
    return;
  }
  for (uint32_t i = 0; i < n; i++) {   // the engine a sample at a time, as the resampler needs it, so a note's delay doesn't depend on where it falls
    while (resampler_wants(p->resampler)) { p->on->engine_render(e, 1); resampler_put(p->resampler, l[0], r[0]); }
    resampler_take(p->resampler, &left[i], &right[i]);
  }
}

static void let_go(Plugin *p, int key) { if (key >= 0) p->on->engine_note_off(p->engine, key); else for (int k = 0; k < 128; k++) p->on->engine_note_off(p->engine, k); }

static void play(Plugin *p, const clap_event_header_t *h) {
  Engine *e = p->engine;
  if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
  switch (h->type) {
    case CLAP_EVENT_NOTE_ON: { const clap_event_note_t *n = (const void *)h; strike(p, n->key, n->key, (float)n->velocity); break; }
    case CLAP_EVENT_NOTE_OFF: case CLAP_EVENT_NOTE_CHOKE: let_go(p, ((const clap_event_note_t *)(const void *)h)->key); break;
    case CLAP_EVENT_PARAM_VALUE: set_by_host(p, (const void *)h); break;
    case CLAP_EVENT_MIDI: {   // notes, the right pedal, and all notes off
      const uint8_t *m = ((const clap_event_midi_t *)(const void *)h)->data; int kind = m[0] & 0xF0, a = m[1] & 0x7F, b = m[2] & 0x7F;
      if (kind == 0x90 && b) strike(p, a, a, b / 127.0f);
      else if (kind == 0x80 || kind == 0x90) p->on->engine_note_off(e, a);
      else if (kind == 0xB0 && a == 64) p->on->engine_set_pedal(e, b >= 64);
      else if (kind == 0xB0 && (a == 120 || a == 123)) p->on->engine_all_off(e);
      break;
    }
  }
}

// Keys and the pedal played from the panel, at the start of the slice.
static void take_presses(Plugin *p) {
  for (unsigned at = p->heard, until = p->pressed; at != until; at++) {
    Press k = p->presses[at % PRESSES];
    if (k.key == PEDAL) p->on->engine_set_pedal(p->engine, k.velocity);
    else if (k.velocity > 0) strike(p, PRESSED_ID + k.key, k.key, k.velocity);
    else p->on->engine_note_off(p->engine, PRESSED_ID + k.key);
    p->heard = at + 1;
  }
}

// A slice of sound, rendered in pieces that end where an event falls, so a note starts on its own sample.
static clap_process_status process(const clap_plugin_t *plugin, const clap_process_t *pr) {
  Plugin *p = plugin->plugin_data;
  take_ready(p);
  take_moves(p, pr->out_events);
  take_presses(p);
  if (pr->audio_outputs_count < 1 || pr->audio_outputs[0].channel_count < 2 || !pr->audio_outputs[0].data32) return CLAP_PROCESS_ERROR;
  float *left = pr->audio_outputs[0].data32[0], *right = pr->audio_outputs[0].data32[1];
  uint32_t n = pr->frames_count, done = 0, count = pr->in_events->size(pr->in_events);
  for (uint32_t k = 0; k < count; k++) {
    const clap_event_header_t *h = pr->in_events->get(pr->in_events, k);
    uint32_t at = h->time > n ? n : h->time < done ? done : h->time;
    fill(p, left + done, right + done, at - done); done = at;
    play(p, h);
  }
  fill(p, left + done, right + done, n - done);
  note_playing(p);
  float k[KEYS_SEEN]; p->on->engine_keys(p->engine, k);
  for (int i = 0; i < KEYS_SEEN; i++) atomic_store_explicit(&p->keys[i], k[i], memory_order_relaxed);
  return CLAP_PROCESS_CONTINUE;   // the room rings on after the last note, so it's never asked to sleep
}

// How long after a note is asked for it's heard, in the host's samples: the engine's block, and the resampler's lag.
static uint32_t latency_get(const clap_plugin_t *plugin) {
  Plugin *p = plugin->plugin_data;
  if (!p->resampler) return ENGINE_BLOCK;
  return (uint32_t)lround((ENGINE_BLOCK + resampler_lag()) * p->rate / (double)p->on->sample_rate());
}

// ---- Starting and stopping -----------------------------------------------------------------

// The first piano is made here, on the main thread, which also makes the tables every engine shares, about 70 ms more
// the first time, so the maker's thread never has to.
static bool init(const clap_plugin_t *plugin) {
  Plugin *p = plugin->plugin_data; const clap_host_t *h = p->host;
  p->host_params = h->get_extension(h, CLAP_EXT_PARAMS);
  p->host_latency = h->get_extension(h, CLAP_EXT_LATENCY);
  p->host_state = h->get_extension(h, CLAP_EXT_STATE);
  p->host_timer = h->get_extension(h, CLAP_EXT_TIMER_SUPPORT); p->timer = CLAP_INVALID_ID;
  p->settings = control_count(); p->piano = p->lite = -1; p->on = &full_engine;
  for (int i = 0; i < KEYS_SEEN; i++) p->keys[i] = i < 176 && i % 2 == 0 ? 1 : 0;   // every key silent until the first process
  for (int i = 0; i < p->settings; i++) { p->value[i] = entries[i].c.start; if (!strcmp(entries[i].c.name, "Piano")) p->piano = i; if (entries[i].kind == LITE) p->lite = i; }
  if (p->piano < 0 || p->lite < 0) return false;
  if (!(p->engine = malloc((size_t)p->on->engine_size())) || !(p->playing = made_whole(p))) return false;
  p->shown = p->playing;
  if (!(p->maker = maker_start(p, p->playing))) return false;
  p->wide = PANEL_WIDE; p->high = PANEL_HIGH;
  for (int c = 0; c < CURVES; c++) straighten(p, c);
  return true;
}
static void destroy(const clap_plugin_t *plugin) {
  Plugin *p = plugin->plugin_data;
  if (p->panel) panel_free(p->panel);
  if (p->maker) maker_stop(p->maker);
  free_retired(p);
  free(atomic_exchange(&p->ready, NULL)); free(p->incoming); free(p->playing);
  free(p->resampler); free(p->engine); free(p);
}

// The other engine brought in, with the piano wanted made for it, on the main thread with nothing playing or being made.
// Everything the one before began goes with it.
static bool change_engine(Plugin *p, const EngineCalls *to) {
  const EngineCalls *was = p->on; p->on = to;
  Engine *engine = malloc((size_t)to->engine_size()); Made *made = engine ? made_whole(p) : NULL; Maker *maker = made ? maker_start(p, made) : NULL;
  if (!maker) { free(made); free(engine); p->on = was; return false; }
  maker_stop(p->maker); free_retired(p);
  free(atomic_exchange(&p->ready, NULL)); free(p->incoming); free(p->playing); free(p->engine);
  p->maker = maker; p->engine = engine; p->playing = made; p->incoming = NULL;
  return true;
}
// The engine starts afresh on the piano wanted, waiting for the maker if it's still making it, or a project's first notes
// would be played on the piano as it was before the project was opened.
static bool activate(const clap_plugin_t *plugin, double rate, uint32_t least, uint32_t most) {
  Plugin *p = plugin->plugin_data;
  free_retired(p);
  maker_settle(p->maker);
  if (asked_for(p) != p->on && !change_engine(p, asked_for(p))) return false;
  Made *ready = atomic_exchange(&p->ready, NULL);
  if (ready) { free(p->incoming); p->incoming = ready; }
  if (p->incoming) { free(p->playing); p->playing = p->incoming; p->incoming = NULL; }
  if (p->on->made_piano(p->playing) != PRESET[preset_of(p)].base) { Made *m = made_whole(p); if (!m) return false; free(p->playing); p->playing = m; }
  p->shown = p->playing; p->handovers++;
  p->on->engine_start(p->engine, p->playing);
  for (int i = 0; i < p->settings; i++) { into_engine(p, i); if (p->moved[i] == LOADED) p->moved[i] = STILL; }   // the host is still to be told of one a hand moved
  p->heard = p->pressed;
  free(p->resampler); p->resampler = NULL;
  if (rate != (double)p->on->sample_rate()) {
    if (!(p->resampler = malloc(sizeof *p->resampler))) return false;
    resampler_start(p->resampler, (double)p->on->sample_rate(), rate);
  }
  p->rate = rate; p->active = 1;
  uint32_t late = latency_get(plugin); int changed = late != p->late; p->late = late;
  if (changed && p->host_latency) p->host_latency->changed(p->host);
  return true;
}
static void deactivate(const clap_plugin_t *plugin) { ((Plugin *)plugin->plugin_data)->active = 0; }
static bool start_processing(const clap_plugin_t *plugin) { return true; }
static void stop_processing(const clap_plugin_t *plugin) {}
static void reset(const clap_plugin_t *plugin) {
  Plugin *p = plugin->plugin_data;
  p->on->engine_reset(p->engine);
  if (p->resampler) resampler_start(p->resampler, (double)p->on->sample_rate(), p->rate);
}
// The host calling back on the main thread, as the audio thread asked: a piano asked of the maker, and those let go freed.
static void on_main_thread(const clap_plugin_t *plugin) {
  Plugin *p = plugin->plugin_data;
  if (atomic_exchange(&p->asking, 0)) maker_ask(p->maker);
  free_retired(p);
}

// ---- Ports ---------------------------------------------------------------------------------

static uint32_t audio_ports_count(const clap_plugin_t *plugin, bool input) { return input ? 0 : 1; }
static bool audio_ports_get(const clap_plugin_t *plugin, uint32_t index, bool input, clap_audio_port_info_t *info) {
  if (input || index) return false;
  *info = (clap_audio_port_info_t){ .id = 0, .flags = CLAP_AUDIO_PORT_IS_MAIN, .channel_count = 2, .port_type = CLAP_PORT_STEREO, .in_place_pair = CLAP_INVALID_ID };
  snprintf(info->name, sizeof info->name, "Piano");
  return true;
}
static const clap_plugin_audio_ports_t AUDIO_PORTS = { audio_ports_count, audio_ports_get };

static uint32_t note_ports_count(const clap_plugin_t *plugin, bool input) { return input ? 1 : 0; }
static bool note_ports_get(const clap_plugin_t *plugin, uint32_t index, bool input, clap_note_port_info_t *info) {
  if (!input || index) return false;
  *info = (clap_note_port_info_t){ .id = 0, .supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI, .preferred_dialect = CLAP_NOTE_DIALECT_MIDI };
  snprintf(info->name, sizeof info->name, "Keys");
  return true;
}
static const clap_plugin_note_ports_t NOTE_PORTS = { note_ports_count, note_ports_get };

static const clap_plugin_latency_t LATENCY = { latency_get };

// ---- Settings as the host's parameters ---------------------------------------------------------

static uint32_t params_count(const clap_plugin_t *plugin) { return (uint32_t)((Plugin *)plugin->plugin_data)->settings; }
static bool params_info(const clap_plugin_t *plugin, uint32_t index, clap_param_info_t *info) {
  Plugin *p = plugin->plugin_data; int i = (int)index;
  if (index >= (uint32_t)p->settings) return false;
  memset(info, 0, sizeof *info);
  info->id = index;
  const Control *c = &entries[i].c;
  info->flags = (c->automatable ? CLAP_PARAM_IS_AUTOMATABLE : 0) | (has_choices(i) ? CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM : 0);
  info->min_value = c->lo; info->max_value = c->hi; info->default_value = c->start;
  snprintf(info->name, sizeof info->name, "%s", c->name);
  snprintf(info->module, sizeof info->module, "%s", c->group);
  return true;
}
static bool params_value(const clap_plugin_t *plugin, clap_id id, double *value) {
  Plugin *p = plugin->plugin_data;
  if (id >= (clap_id)p->settings) return false;
  *value = p->value[id];
  return true;
}
// A setting's choice by number, from the engine's list with commas between, into out.
static int choice_at(int i, int which, char *out, uint32_t size) {
  const char *s = entries[i].c.choices;
  for (int k = 0; k < which && s; k++) if ((s = strchr(s, ','))) s++;
  if (!s || !*s) return 0;
  size_t n = strcspn(s, ","); if (n >= size) n = size - 1;
  memcpy(out, s, n); out[n] = 0;
  return 1;
}
static bool params_to_text(const clap_plugin_t *plugin, clap_id id, double value, char *out, uint32_t size) {
  Plugin *p = plugin->plugin_data; int i = (int)id;
  if (id >= (clap_id)p->settings) return false;
  if (has_choices(i)) return choice_at(i, (int)lround(value), out, size);
  if (is_off(i, value)) return snprintf(out, size, "Off") > 0;
  if (!strcmp(entries[i].c.unit, "×")) snprintf(out, size, "×%.2f", value);
  else if (!strcmp(entries[i].c.unit, "s")) snprintf(out, size, "%.2f s", value);
  else snprintf(out, size, "%.1f %s", value, entries[i].c.unit);
  return true;
}
static bool params_from_text(const clap_plugin_t *plugin, clap_id id, const char *text, double *value) {
  Plugin *p = plugin->plugin_data; int i = (int)id;
  if (id >= (clap_id)p->settings) return false;
  if (has_choices(i)) {
    char name[64];
    for (int k = 0; choice_at(i, k, name, sizeof name); k++) if (!strcmp(name, text)) { *value = k; return true; }
    return false;
  }
  if (entries[i].c.off && (*text == 'O' || *text == 'o') && !strcmp(text + 1, "ff")) { *value = entries[i].c.lo; return true; }
  if (!strncmp(text, "×", strlen("×"))) text += strlen("×");
  char *end; double v = strtod(text, &end);
  if (end == text) return false;
  *value = within(i, v);
  return true;
}
static void params_flush(const clap_plugin_t *plugin, const clap_input_events_t *in, const clap_output_events_t *out) {
  Plugin *p = plugin->plugin_data;
  for (uint32_t k = 0, count = in->size(in); k < count; k++) {
    const clap_event_header_t *h = in->get(in, k);
    if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE) set_by_host(p, (const void *)h);
  }
  take_moves(p, out);
}
static const clap_plugin_params_t PARAMS = { params_count, params_info, params_value, params_to_text, params_from_text, params_flush };

// ---- What a host keeps with its project ------------------------------------------------------

static bool write_all(const clap_ostream_t *s, const void *data, size_t n) {
  for (const char *at = data; n;) { int64_t put = s->write(s, at, n); if (put <= 0) return false; at += put; n -= (size_t)put; }
  return true;
}
static bool read_all(const clap_istream_t *s, void *data, size_t n) {
  for (char *at = data; n;) { int64_t got = s->read(s, at, n); if (got <= 0) return false; at += got; n -= (size_t)got; }
  return true;
}
// The mark, the version, how many settings, each as a float, the panel's width and height, and how far each of the two
// curves moves each velocity, all little-endian as every machine it's built for is. A state laid out any
// other way isn't taken, and leaves the settings as they are.
static bool state_save(const clap_plugin_t *plugin, const clap_ostream_t *s) {
  Plugin *p = plugin->plugin_data;
  uint32_t head[3] = { STATE_MARK, STATE_VERSION, (uint32_t)p->settings }, size[2] = { p->wide, p->high }; float v[CONTROLS_MOST];
  float curve[CURVES][VELOCITIES];
  for (int i = 0; i < p->settings; i++) v[i] = p->value[i];
  for (int c = 0; c < CURVES; c++) for (int i = 0; i < VELOCITIES; i++) curve[c][i] = p->moves[c][i];
  return write_all(s, head, sizeof head) && write_all(s, v, p->settings * sizeof(float)) && write_all(s, size, sizeof size) && write_all(s, curve, sizeof curve);
}
static bool state_load(const clap_plugin_t *plugin, const clap_istream_t *s) {
  Plugin *p = plugin->plugin_data;
  uint32_t head[3], size[2]; float v[CONTROLS_MOST], curve[CURVES][VELOCITIES];
  if (!read_all(s, head, sizeof head) || head[0] != STATE_MARK || head[1] != STATE_VERSION || head[2] != (uint32_t)p->settings) return false;
  if (!read_all(s, v, p->settings * sizeof(float)) || !read_all(s, size, sizeof size) || !read_all(s, curve, sizeof curve)) return false;
  for (int i = 0; i < p->settings; i++) { p->value[i] = within(i, v[i]); p->moved[i] = LOADED; }
  for (int c = 0; c < CURVES; c++) if (fair(curve[c], VELOCITIES, -1, 1)) set_curve(p, c, curve[c]); else straighten(p, c);
  ask(p, 1);
  choose_engine(p);
  if (!p->panel) { p->wide = between(size[0], PANEL_LEAST_WIDE, PANEL_MOST_WIDE); p->high = between(size[1], PANEL_LEAST_HIGH, PANEL_MOST_HIGH); }   // an open panel keeps the size it's been dragged to
  if (p->host_params) { p->host_params->rescan(p->host, CLAP_PARAM_RESCAN_VALUES); p->host_params->request_flush(p->host); }
  return true;
}
static const clap_plugin_state_t STATE = { state_save, state_load };

// ---- The panel ---------------------------------------------------------------------------------

#if defined(__APPLE__)
#define WINDOW_API CLAP_WINDOW_API_COCOA
#elif defined(_WIN32)
#define WINDOW_API CLAP_WINDOW_API_WIN32
#elif defined(__linux__)
#define WINDOW_API CLAP_WINDOW_API_X11
#else
#define WINDOW_API "none"
#endif

static bool gui_supported(const clap_plugin_t *plugin, const char *api, bool floating) { return !floating && !strcmp(api, WINDOW_API); }
static bool gui_preferred(const clap_plugin_t *plugin, const char **api, bool *floating) { *api = WINDOW_API; *floating = false; return true; }
static bool gui_create(const clap_plugin_t *plugin, const char *api, bool floating) {
  Plugin *p = plugin->plugin_data;
  if (!gui_supported(plugin, api, floating) || p->panel) return false;
#if defined(__linux__)   // without the host's timer nothing would run GTK, so there's no panel and the host shows its own
  if (!p->host_timer || !p->host_timer->register_timer(p->host, 16, &p->timer)) return false;
#endif
  if ((p->panel = panel_make(p))) return true;
  if (p->timer != CLAP_INVALID_ID) { p->host_timer->unregister_timer(p->host, p->timer); p->timer = CLAP_INVALID_ID; }
  return false;
}
static void gui_destroy(const clap_plugin_t *plugin) {
  Plugin *p = plugin->plugin_data;
  if (p->panel) panel_free(p->panel);
  p->panel = NULL;
  if (p->timer != CLAP_INVALID_ID) { p->host_timer->unregister_timer(p->host, p->timer); p->timer = CLAP_INVALID_ID; }
}
static void on_timer(const clap_plugin_t *plugin, clap_id id) { panel_idle(); }
static const clap_plugin_timer_support_t TIMER = { on_timer };
// Windows and X11 give sizes in the screen's own pixels, so the panel is made larger as the screen's scale is. A Mac's are points already.
static bool gui_set_scale(const clap_plugin_t *plugin, double scale) {
#if defined(_WIN32) || defined(__linux__)
  ((Plugin *)plugin->plugin_data)->scale = scale; return true;
#else
  return false;
#endif
}
static double scale_of(const Plugin *p) { return p->scale > 0 ? p->scale : 1; }
static bool gui_get_size(const clap_plugin_t *plugin, uint32_t *wide, uint32_t *high) {
  Plugin *p = plugin->plugin_data;
  *wide = (uint32_t)lround(p->wide * scale_of(p)); *high = (uint32_t)lround(p->high * scale_of(p));
  return true;
}
// The panel can be dragged to any size between the least and the most, and lays itself out to fit.
static bool gui_can_resize(const clap_plugin_t *plugin) { return true; }
static bool gui_resize_hints(const clap_plugin_t *plugin, clap_gui_resize_hints_t *hints) {
  *hints = (clap_gui_resize_hints_t){ .can_resize_horizontally = true, .can_resize_vertically = true, .preserve_aspect_ratio = false };
  return true;
}
static bool gui_adjust_size(const clap_plugin_t *plugin, uint32_t *wide, uint32_t *high) {
  double s = scale_of(plugin->plugin_data);
  *wide = (uint32_t)lround(between(*wide / s, PANEL_LEAST_WIDE, PANEL_MOST_WIDE) * s); *high = (uint32_t)lround(between(*high / s, PANEL_LEAST_HIGH, PANEL_MOST_HIGH) * s);
  return true;
}
static bool gui_set_size(const clap_plugin_t *plugin, uint32_t wide, uint32_t high) {
  Plugin *p = plugin->plugin_data; double s = scale_of(p);
  p->wide = between(wide / s, PANEL_LEAST_WIDE, PANEL_MOST_WIDE); p->high = between(high / s, PANEL_LEAST_HIGH, PANEL_MOST_HIGH);
  if (p->panel) panel_size(p->panel, p->wide, p->high, s);
  return true;
}
static bool gui_set_parent(const clap_plugin_t *plugin, const clap_window_t *window) { Plugin *p = plugin->plugin_data; return p->panel && panel_place(p->panel, window, p->wide, p->high, scale_of(p)); }
static bool gui_set_transient(const clap_plugin_t *plugin, const clap_window_t *window) { return false; }
static void gui_suggest_title(const clap_plugin_t *plugin, const char *title) {}
static bool gui_show(const clap_plugin_t *plugin) { Plugin *p = plugin->plugin_data; if (p->panel) panel_show(p->panel, 1); return p->panel != NULL; }
static bool gui_hide(const clap_plugin_t *plugin) { Plugin *p = plugin->plugin_data; if (p->panel) panel_show(p->panel, 0); return p->panel != NULL; }
static const clap_plugin_gui_t GUI = { gui_supported, gui_preferred, gui_create, gui_destroy, gui_set_scale, gui_get_size, gui_can_resize, gui_resize_hints,
                                       gui_adjust_size, gui_set_size, gui_set_parent, gui_set_transient, gui_suggest_title, gui_show, gui_hide };

static const void *get_extension(const clap_plugin_t *plugin, const char *id) {
  if (!strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &AUDIO_PORTS;
  if (!strcmp(id, CLAP_EXT_NOTE_PORTS)) return &NOTE_PORTS;
  if (!strcmp(id, CLAP_EXT_PARAMS)) return &PARAMS;
  if (!strcmp(id, CLAP_EXT_STATE)) return &STATE;
  if (!strcmp(id, CLAP_EXT_LATENCY)) return &LATENCY;
  if (!strcmp(id, CLAP_EXT_GUI)) return &GUI;
  if (!strcmp(id, CLAP_EXT_TIMER_SUPPORT)) return &TIMER;
  return NULL;
}

// ---- The plugin as a host finds it ---------------------------------------------------------------

static uint32_t factory_count(const clap_plugin_factory_t *f) { return 1; }
static const clap_plugin_descriptor_t *factory_descriptor(const clap_plugin_factory_t *f, uint32_t index) { return index ? NULL : &DESCRIPTOR; }
static const clap_plugin_t *factory_create(const clap_plugin_factory_t *f, const clap_host_t *host, const char *id) {
  if (strcmp(id, DESCRIPTOR.id)) return NULL;
  Plugin *p = calloc(1, sizeof *p);
  if (!p) return NULL;
  p->host = host;
  p->plugin = (clap_plugin_t){ &DESCRIPTOR, p, init, destroy, activate, deactivate, start_processing, stop_processing, reset, process, get_extension, on_main_thread };
  return &p->plugin;
}
static const clap_plugin_factory_t FACTORY = { factory_count, factory_descriptor, factory_create };

// What entry.cpp gives as clap_entry.
bool piano_init(const char *path) { return lay_out(); }
void piano_deinit(void) {}
const void *piano_factory(const char *id) { return !strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? &FACTORY : NULL; }
