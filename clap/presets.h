// The presets: which of the engine's pianos each plays, what it changes in it, and where it starts each dial.
// Generated, so an edit here is lost the next time it's made.
#pragma once
#define PRESETS 3
#define PRESET_CHOICES "Concert D-274,Japanese FX Grand,Japanese EX Grand"
typedef struct { int at; float to; } PresetMove;   // where a number lies among a piano's, as made_params lays them out
#define PRESET_DIALS 16   // named so the plugin can check that its own dials are in the order the presets' numbers are
static const char *const PRESET_DIAL[PRESET_DIALS] = { "Reverb", "Brightness", "Strike", "Attack", "Variation", "Sustain", "Aftersound", "Beating", "Damper time", "Sympathetic resonance", "Decay", "Wet", "Stereo width", "Low", "Mid", "High" };
typedef struct { const char *name; int base, moves; const PresetMove *move; float dial[PRESET_DIALS]; } Preset;
static const PresetMove PRESET_MOVES_0[] = {
  { 190661, -0.11782f },   // gain_db
};
static const PresetMove PRESET_MOVES_1[] = {
  { 190661, 0.82153f },   // gain_db
};
static const PresetMove PRESET_MOVES_2[] = {
  { 190661, 0.69804f },   // gain_db
};
static const Preset PRESET[PRESETS] = {
  { "Concert D-274", 0, 1, PRESET_MOVES_0, { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.33211f, -8.17635f, 0.69718f, 0.0f, 0.0f, 0.0f } },
  { "Japanese FX Grand", 1, 1, PRESET_MOVES_1, { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.37655f, -7.20043f, 0.72553f, 0.0f, 0.0f, 0.0f } },
  { "Japanese EX Grand", 2, 1, PRESET_MOVES_2, { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.5038f, -7.81452f, 0.70293f, 0.0f, 0.0f, 0.0f } },
};
