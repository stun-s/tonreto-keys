// The presets: which of the engine's pianos each plays, what it changes in it, and where it starts each dial.
// Generated, so an edit here is lost the next time it's made.
#pragma once
#define PRESETS 3
#define PRESET_CHOICES "German D Grand,Japanese CF Grand,Japanese EX Grand"
typedef struct { int at; float to; } PresetMove;   // where a number lies among a piano's, as made_params lays them out
#define PRESET_DIALS 16   // named so the plugin can check that its own dials are in the order the presets' numbers are
static const char *const PRESET_DIAL[PRESET_DIALS] = { "Reverb", "Brightness", "Strike", "Attack", "Variation", "Sustain", "Aftersound", "Beating", "Damper time", "Sympathetic resonance", "Decay", "Wet", "Stereo width", "Low", "Mid", "High" };
typedef struct { const char *name; int base, moves; const PresetMove *move; float dial[PRESET_DIALS]; } Preset;
static const PresetMove PRESET_MOVES_0[] = {
  { 190661, 0.14892f },   // gain_db
};
static const PresetMove PRESET_MOVES_1[] = {
  { 190661, -0.32266f },   // gain_db
};
static const PresetMove PRESET_MOVES_2[] = {
  { 190661, -2.43409f },   // gain_db
};
static const Preset PRESET[PRESETS] = {
  { "German D Grand", 0, 1, PRESET_MOVES_0, { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.02112f, -3.2625f, 0.74471f, 0.0f, 0.0f, 0.0f } },
  { "Japanese CF Grand", 1, 1, PRESET_MOVES_1, { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.78488f, -4.0f, 0.8026f, 0.0f, 0.0f, 0.0f } },
  { "Japanese EX Grand", 2, 1, PRESET_MOVES_2, { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.05612f, -2.6125f, 0.83849f, 0.0f, 0.0f, 0.0f } },
};
