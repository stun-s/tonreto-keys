// A second engine for a program that has piano.c's: the same one at half the rate, which takes about half the work, for a
// small computer or a busy one. It plays nothing over some 11 kHz. Every call of it has a name of its own, lite_ before
// piano.c's, and a host makes them through engine.h's two tables, defined here. It takes the pianos from the first. A call
// left out of the names below is defined twice, and the program won't link.
#include "engine.h"

#define X(name) name,
const EngineCalls full_engine = { ENGINE_CALLS(X) };
#undef X
#define X(name) extern __typeof__(name) lite_##name;
ENGINE_CALLS(X)
#undef X

#undef SR
#define SR 24000
#define SECOND
#define made_size lite_made_size
#define made_start lite_made_start
#define made_set_piano lite_made_set_piano
#define made_make lite_made_make
#define made_ready lite_made_ready
#define made_piano lite_made_piano
#define made_params lite_made_params
#define made_touch lite_made_touch
#define made_speed_of lite_made_speed_of
#define made_copy lite_made_copy
#define made_overtones lite_made_overtones
#define made_strike lite_made_strike
#define made_onset lite_made_onset
#define onsets lite_onsets
#define made_strings lite_made_strings
#define made_note lite_made_note
#define note_most lite_note_most
#define made_room lite_made_room
#define engine_size lite_engine_size
#define engine_start lite_engine_start
#define engine_use lite_engine_use
#define engine_update lite_engine_update
#define engine_set_width lite_engine_set_width
#define engine_made lite_engine_made
#define engine_make lite_engine_make
#define engine_loaded lite_engine_loaded
#define engine_init lite_engine_init
#define engine_reset lite_engine_reset
#define engine_hear_room lite_engine_hear_room
#define engine_note_on lite_engine_note_on
#define engine_note_off lite_engine_note_off
#define engine_strike_note lite_engine_strike_note
#define engine_strike_key lite_engine_strike_key
#define engine_key_up lite_engine_key_up
#define engine_set_pedal lite_engine_set_pedal
#define engine_pedal lite_engine_pedal
#define engine_all_off lite_engine_all_off
#define engine_speed_of lite_engine_speed_of
#define engine_sounding lite_engine_sounding
#define engine_tones_held lite_engine_tones_held
#define engine_keys lite_engine_keys
#define engine_render lite_engine_render
#define engine_out lite_engine_out
#define engine_settings lite_engine_settings
#define engine_preset_load lite_engine_preset_load
#define engine_credit lite_engine_credit
#define sample_rate lite_sample_rate
#define room_length lite_room_length
#include "piano.c"

#define X(name) name,
const EngineCalls lite_engine = { ENGINE_CALLS(X) };
