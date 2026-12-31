// The engine's calls for a native host, which piano.c defines.
//
// What's worked out from a piano is a Made, and an Engine plays one. A host holds both only by pointer, each in memory
// of its own of made_size() and engine_size() bytes. A Made is begun with made_start, one at a time, since the first one
// started makes the tables every engine shares, and then made whole with made_make(m, 0), which takes about a quarter of
// a second and may be done on any thread. An engine is begun with engine_start on a Made it plays, and may be played on
// any thread, one call at a time. engine_use hands it another Made between blocks, and once engine_made says it's
// playing the new one, the old one is the host's to free. A Made being played isn't changed by playing it, so another
// thread may read it through the made_ look calls while it plays. piano.c says what each call does.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

typedef struct Made Made;
long made_size(void);
void made_start(Made *m, int piano);     // one of the pianos compiled in, by number, with what every piano shares at its start and nothing made yet
void made_set_piano(Made *m, int piano); // switches to another compiled-in piano, leaving what every piano shares alone
int made_make(Made *m, int units);       // carries the making on by about units billionths of a second, or all of it for 0
int made_ready(const Made *m);
int made_piano(const Made *m);           // which of the pianos compiled in it was begun as
float *made_params(Made *m);             // where a host writes a piano of its own, before making it
float *made_touch(Made *m);
float made_speed_of(const Made *m, float strength);   // a key's strength from 0 to 1 as its blow in m/s
void made_copy(Made *to, const Made *from);           // to made as far as from is, to make again with some params changed
const float *piano_fitted(int piano);                 // a compiled-in piano's params as fitted, as made_params lays them out
const float *piano_globals(void);                     // where the params every piano shares start (of_piano == 0), as made_params lays them out
int piano_param_count(void);                          // the params, by name, where each is among them, and how many numbers it is
const char *piano_param_name(int i);
int piano_param_at(int i);
int piano_param_size(int i);
float piano_param_lo(int i);
float piano_param_hi(int i);
int piano_param_of_piano(int i);                      // whether param i is the piano's own (1), or the room's, the color's or a control's (0)
float piano_param_reach_lo(int i);                    // how far the plugin's control may move param i down and up from where
float piano_param_reach_hi(int i);                    // the piano has it, on the scale it's fitted on, 0 and 0 if no control may
const char *param_about(const char *name);            // what a param of the piano's is, by name, as the catalog says

typedef struct Engine Engine;
long engine_size(void);
void engine_start(Engine *e, Made *m);
void engine_use(Engine *e, Made *m);           // plays m from the next block on, after fading out what's sounding
void engine_update(Engine *e, Made *m);        // plays m, the same piano made again, from the next block on, with nothing faded
void engine_set_width(Engine *e, float width); // a factor on the dry piano's width
const Made *engine_made(const Engine *e);      // the Made it's playing now
int engine_make(Engine *e, int units);         // for an engine that makes its own Made in place, a little each block
int engine_loaded(const Engine *e);
void engine_init(Engine *e, float sample_rate);   // the engine runs at sample_rate() whatever it's told
void engine_reset(Engine *e);
void engine_hear_room(Engine *e, int on);

void engine_note_on(Engine *e, int id, float hz, float velocity, float gain);   // heard a block after it's asked for
void engine_note_off(Engine *e, int id);
void engine_strike_note(Engine *e, int id, float hz, float speed, float gain);
void engine_strike_key(Engine *e, int midi, float speed);
void engine_key_up(Engine *e, int midi);
void engine_set_pedal(Engine *e, float down);
void engine_pedal(Engine *e, int down);
void engine_all_off(Engine *e);
float engine_speed_of(const Engine *e, float strength);
int engine_sounding(const Engine *e);
int engine_tones_held(const Engine *e);
void engine_keys(const Engine *e, float *out);   // 177: each key's level in dB under its peak, or 1 if silent, and whether its damper is down, then the pedal

void engine_render(Engine *e, int n);   // n up to a block of 128
float *engine_out(Engine *e, int side);

float *engine_settings(Engine *e);
void engine_preset_load(Engine *e, int i);
const char *engine_credit(const Engine *e);

// What the parts make of a piano, each into the caller's own memory, sized as each says in piano.c.
void made_overtones(const Made *m, int midi, float speed, float *out);   // modes()
void made_strike(const Made *m, int midi, float speed, float *out);      // strike_ways()
void made_onset(const Made *m, int midi, float speed, float *out);       // 2 onsets()
int onsets(void);
void made_strings(const Made *m, double *out);                           // 4 x 88
int made_note(const Made *m, int midi, float speed, float *out);         // 7 for each tone, note_most() at most
int note_most(void);
const float *made_room(const Made *m);                                   // 4 room_length(), [to][from]

// What's the same for every engine: the settings, the pianos compiled in, and the sizes the look calls hand back.
int param_count(void);
const char *param_text(int i, int field);   // field 0 its name, 1 its group, 2 its unit, 3 its choices with commas between, 4 what it is
float param_range(int i, int which);        // which 0 its lowest, 1 its highest, 2 its curve, 3 where it starts
int preset_count(void);
const char *preset_name(int i);
const char *preset_credit(int i);
int sample_rate(void);                      // the rate the engine was built to run at, 48 kHz unless SR set another
int modes(void);                            // how many overtones a key has
int strike_ways(void);                      // how many stretches of pitch a strike's own sound is made of
int dampers_end(void);                      // the lowest key without a damper
int room_length(void);

// The calls that go by the rate an engine was built for, as a table, for a program that holds two: piano.c's own, and
// lite.c's at half the rate. What one table's calls began is only ever handed to that table's calls. A piano's params are
// laid out alike for both, and every other call here is the same for both.
#define ENGINE_CALLS(X) \
  X(made_size) X(made_start) X(made_set_piano) X(made_make) X(made_ready) X(made_piano) X(made_params) X(made_touch) \
  X(made_speed_of) X(made_copy) X(made_overtones) X(made_strike) X(made_onset) X(onsets) X(made_strings) X(made_note) \
  X(note_most) X(made_room) X(engine_size) X(engine_start) X(engine_use) X(engine_update) X(engine_set_width) \
  X(engine_made) X(engine_make) X(engine_loaded) X(engine_init) X(engine_reset) X(engine_hear_room) X(engine_note_on) \
  X(engine_note_off) X(engine_strike_note) X(engine_strike_key) X(engine_key_up) X(engine_set_pedal) X(engine_pedal) \
  X(engine_all_off) X(engine_speed_of) X(engine_sounding) X(engine_tones_held) X(engine_keys) X(engine_render) \
  X(engine_out) X(engine_settings) X(engine_preset_load) X(engine_credit) X(sample_rate) X(room_length)
#ifdef __cplusplus
#define X(name) decltype(&::name) name;
#else
#define X(name) __typeof__(&name) name;
#endif
typedef struct { ENGINE_CALLS(X) } EngineCalls;
#undef X
extern const EngineCalls full_engine, lite_engine;

#ifdef __cplusplus
}
#endif
