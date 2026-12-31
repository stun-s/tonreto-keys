// What plugin.c and panel.cpp say to each other. The panel lives on the main thread and only ever asks the plugin how
// its settings stand and moves them as a hand would, through these calls.
#pragma once
#include <clap/clap.h>
#include "../engine/engine.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct Plugin Plugin;

// The plugin's settings, which are the host's parameters, in this order: the engine's own, then the controls on the
// piano. A control on the piano moves a param of the piano's from where it was fitted, and is made by the maker.
typedef struct {
  const char *name, *unit, *choices, *group;   // choices with commas between, or "" for a number
  float lo, hi, start;
  int log;           // whether its control goes evenly in log, as a factor does
  int automatable;   // whether a host may change it smoothly as it plays
  const char *about;       // what it does, in a line, for a player
  const char *moves[2];    // the params of the piano's it moves, whose own words the catalog has, or none
  int off;                 // whether its lowest is Off, with none of what it's the level of
} Control;
int control_count(void);
const Control *control_info(int i);
int presets_offered(void);                // how many presets the Piano setting chooses among
float preset_start(int preset, int i);   // where a preset sets a setting, or where it starts if a preset leaves it alone

float plugin_setting(Plugin *p, int i);                 // a setting as it stands
void plugin_touch(Plugin *p, int i, int down);          // a hand on a setting's control, or off it
void plugin_move(Plugin *p, int i, float value);        // a setting moved by hand
struct Made;
const struct Made *plugin_playing(Plugin *p);           // the piano being played, to look at, on the main thread only
const EngineCalls *plugin_engine(Plugin *p);             // and the engine it's for, whose calls look at it
unsigned plugin_handovers(Plugin *p);                   // how many times that's changed, so a page knows when to look again
#define KEYS_SEEN 177
void plugin_keys(Plugin *p, float *out);                // what the strings are doing as of the last process, as engine_keys gives it
void plugin_play(Plugin *p, int key, float velocity);   // a key played from the panel, through the host like any note, and let go at 0
void plugin_pedal(Plugin *p, int down);                 // the sustain pedal pressed or let up from the panel

// Two curves that every note played goes through, the host's and the panel's, each from the velocity it's played at:
// TOUCH, the velocity it plays as, and GAIN, the velocity it's as loud as, with its tone left as it is. A curve is what
// each MIDI velocity gives, from 0 to 1, straight between them, and the panel is where it's drawn.
enum { TOUCH, GAIN, CURVES };
#define VELOCITIES 128
void plugin_curve(Plugin *p, int which, const float *gives);   // gives [VELOCITIES]
void plugin_gives(Plugin *p, int which, float *out);
unsigned plugin_struck(Plugin *p, float *velocity);     // how many notes have been played, and the last one's velocity as it was played

// The thread that makes pianos, in maker.cpp, and what it calls: plugin_dress writes the piano the settings ask for
// into its bench, and plugin_made_one is handed each piano it's made.
typedef struct Maker Maker;
Maker *maker_start(Plugin *p, const struct Made *playing);
void maker_ask(Maker *k);
void maker_settle(Maker *k);   // waits until everything asked for has been made
void maker_stop(Maker *k);
void plugin_dress(Plugin *p, struct Made *m);
void plugin_made_one(Plugin *p, struct Made *m);

// The panel's size in points, as it opens the first time, and the least and most it can be dragged to.
typedef struct Panel Panel;
#define PANEL_WIDE 900
#define PANEL_HIGH 540
#define PANEL_LEAST_WIDE 820
#define PANEL_LEAST_HIGH 480
#define PANEL_MOST_WIDE 2600
#define PANEL_MOST_HIGH 1700
Panel *panel_make(Plugin *p);
void panel_free(Panel *panel);
int panel_place(Panel *panel, const clap_window_t *window, double wide, double high, double scale);   // into the host's window, at its scale
void panel_size(Panel *panel, double wide, double high, double scale);
void panel_show(Panel *panel, int shown);
void panel_idle(void);             // GTK's work done, on Linux, where the host's timer calls it, and nothing elsewhere
void panel_follow(Panel *panel);   // shows the settings as they now stand, if they've changed since it last did, twenty times a second

#ifdef __cplusplus
}
#endif
