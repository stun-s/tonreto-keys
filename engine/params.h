// A piano's numbers as the engine holds them, and the numbers that are the same for every piano. about.h says what each one is.
// Generated, so an edit here is lost the next time it's made.
#pragma once
#include <stddef.h>

#define OVERTONES 96   // the most overtones a key has
#define SLOTS 3624   // how many all of them have together, one key's after another's
static const short FIRST[89] = { 0, 96, 192, 288, 384, 480, 576, 672, 768, 864, 960, 1056, 1152, 1216, 1280, 1344, 1408, 1472, 1536, 1600, 1664, 1728, 1792, 1856, 1920, 1984, 2048, 2112, 2176, 2240, 2304, 2368, 2432, 2496, 2558, 2617, 2673, 2726, 2776, 2824, 2869, 2911, 2951, 2989, 3025, 3059, 3091, 3122, 3151, 3179, 3205, 3230, 3254, 3276, 3297, 3317, 3336, 3354, 3371, 3387, 3402, 3417, 3431, 3444, 3457, 3469, 3480, 3491, 3501, 3511, 3520, 3529, 3537, 3545, 3552, 3559, 3566, 3572, 3578, 3584, 3589, 3594, 3599, 3604, 3608, 3612, 3616, 3620, 3624 };   // where each key's begin among them, from its first overtone up, and where the last one's end, the same for every piano

typedef struct {
  struct {
    float hz[SLOTS];  // Where each overtone of each of the 88 keys lies.
    float level[SLOTS];  // How loud each overtone starts at a blow of 2 m/s.
    float grow[SLOTS];  // How many dB more each overtone grows for a dB of blow than the curve every key shares gives it.
    float quick[SLOTS];  // How fast each overtone's quick tone falls, in log 1/s.
    float slow[SLOTS];  // How fast its slow tone falls, in log 1/s.
    float lingers[SLOTS];  // How loud the slow tone starts beside the quick one.
    float split[SLOTS];  // How far the slow tone is tuned from the quick one.
    float more[SLOTS][6];  // How loud each tone past the slow one starts beside the quick one. At -60 or under there is none.
    float more_fall[SLOTS][6];  // How fast each of them falls, as a log factor on the slow one's.
    float more_split[SLOTS][6];  // How far each of them is tuned from the quick one.
    float comes[SLOTS];  // How long each overtone takes to come in, as a log factor on attack.build at its pitch.
    float phase[SLOTS];  // How far round each overtone starts, over a struck string's.
    float side[SLOTS];  // How much louder the quick tone is at the left than at the right.
    float side_slow[SLOTS];  // How much further left the slower tones lean than the quick one.
    float turn[SLOTS];  // How far the left leads the right, half of it each way, so a whole turn more is not the same.
    float turn_slow[SLOTS][2];  // How far the slow tone starts round from the quick one, at each side.
    float more_turn[SLOTS][6][2];  // How far each tone past the slow one starts round from the quick one, at each side.
    float bend[SLOTS];  // How each overtone's growth with the blow bends: dB for each dB of blow squared, over 2 m/s. It's nothing at 2 m/s itself.
    float bend_slope[SLOTS];  // And dB for each dB of blow, which goes with it.
    float bend_from[SLOTS];  // The softest blow it bends from, dB over 2 m/s, under which it adds no more or less.
    float bend_to[SLOTS];  // And the hardest it bends to.
  } overtone;
  struct {
    float curve;  // How far the curve every key brightens along with the blow goes from SLIDE to BY_BLOW.
    float fades;  // The power of a blow, over 2 m/s, that a note's tones fall faster by for each octave they lie over 500 Hz, up to four.
  } blow;
  struct {
    float build[12];  // How long a tone takes to build after a strike, at 12 pitches from 30 Hz to 14 kHz, as a log factor on 3.9 ms at 1 kHz and a quarter shorter each octave up.
  } attack;
  struct {
    float level[88][96];  // How loud each key's strike is in each of the 96 stretches of pitch its own sound is made of, from 45 Hz to 13.5 kHz, at a blow of 2 m/s.
    float fall[96];  // How fast each of them falls, in log 1/s.
    float grow[96];  // How many dB more each grows for a dB of blow than the curve every key shares gives it.
    float follows[88];  // How much of the overtones' brightening with the blow each key's strike has.
    float apart;  // How far a strike's own sound brightens with the blow by a curve of its own, STRUCK, and not by SLIDE as strike.follows has it.
    float trail;  // How loud a slow part of each strike starts beside the quick one from 2 kHz up, by amplitude. It comes in from 1 kHz.
  } strike;
  struct {
    float base;  // How long a damper takes to stop a string at middle C, in log s.
    float key_slope;  // How that time changes with each key up, in octaves.
    float hf_slope;  // How much faster a damper stops overtones over 500 Hz, in doublings of its rate an octave.
  } damper;
  struct {
    float level;  // How loud the strings with no damper on them answer the notes at 500 Hz, over strings that take from the bridge as readily as they give to it. At -60 none do.
    float low;  // How much louder they answer for each octave under 500 Hz, to 125.
    float lift;  // How long a damper takes to leave its string when the pedal goes down after a strike. In an instant, strings far from any sounding pitch are set off by it.
  } free;
  struct {
    float burst[32][12];  // How each of a strike's 32 draws moves the strike's own sound at 12 pitches from 30 Hz to 14 kHz.
    float dies[32][12];  // How each draw moves how fast the strike's own sound falls at 12 pitches.
    float start[32][12];  // How each draw moves how loud overtones start at 12 pitches.
    float linger[32][12];  // How each draw moves how loud slower tones start beside the quick one at 12 pitches.
    float fall[32][12];  // How each draw moves how fast overtones fall at 12 pitches.
    float beat[32][12];  // How each draw moves how far round slower tones start from the quick one at 12 pitches.
    float turn[32][12];  // How each draw moves how far round overtones start at 12 pitches.
    float start_n[32][32];  // How each draw moves how loud each of the first 32 overtones starts.
    float linger_n[32][32];  // How each draw moves how loud each of the first 32 overtones' slower tones start.
    float fall_n[32][32];  // How each draw moves how fast each of the first 32 overtones falls.
    float beat_n[32][32];  // How each draw moves how far round each of the first 32 overtones' slower tones start.
    float turn_n[32][32];  // How each draw moves how far round each of the first 32 overtones starts.
    float limit[7][12];  // The most a strike's draws may move each thing, all together, at 12 pitches: how loud its own sound is, how fast that falls, how loud overtones start, how much of them lingers, how fast they fall, and how far round slower tones and overtones start. 0 is no limit.
    float width;  // How wide the 32 draws are taken, in units of how far the fit's own strikes differed.
    float fresh;  // The share of the power of a strike's own sound that's new each time, the rest being the key's own pattern.
    float parts;  // How fast that pattern changes with the blow: the pitch in kHz times how many dB apart two strikes are when they have 1/e of it in common. 0 is never.
  } vary;
  struct {
    float bright;  // How many dB of blow further along the curve that brightens a note with its blow every strike is taken, with the note held as loud as it was.
    float strike;  // How much louder every strike's own sound is beside its note, in dB. At -60 there's none.
    float build;  // Log factor on how long every tone and every strike's own sound take to come in.
    float vary;  // A factor on how far strikes differ from one another. At 0 a key struck alike sounds alike.
    float fall;  // Log factor on how fast every overtone's tones fall.
    float linger;  // How much louder every overtone's slower tones are beside its quick one, in dB, with the note held as loud as it was over its first half second.
    float apart;  // Log factor on how far each overtone's slower tones are tuned from its quick one.
  } move;
  struct {
    float mid[28];  // The microphones' color in the middle, in 28 bands, in dB.
    float side[28];  // The microphones' color at the sides, left minus right, in 28 bands, in dB.
  } eq;
  struct {
    float dry_width;  // How wide the dry piano sounds. 0 is mono and 1 is the board's own spread.
  } pan;
  float gain_db;  // The track's level, in dB.
  struct {
    float decay_low;  // The tail's time to fall by 60 dB in its lowest band, 40 to 120 Hz, in log s.
    float decay_drop[7];  // How much shorter each band above decays than the one below, through a softplus, so none decays slower.
    float tail_db[8];  // The tail's level beside the dry sound in each of 8 bands, in dB.
    float buildup;  // How long the tail takes to build up, in log s.
    float early_db;  // The level of a short diffuse burst of early reflections, in dB.
    float reflections[2][2][20];  // Single early reflections from each side to each side at 20 fixed delays from 4.7 to 86.4 ms, through tanh.
  } room;
} Params;

// Each number by its name: where it starts among the floats of a Params, how many floats it is, its shape, the bounds it's held inside, whether it's the piano's own, and how far the
// panel's control may move it down and up from where the piano has it, 0 and 0 if none.
typedef struct { const char *name; int at, count, dims, shape[3]; float lo, hi; int of_piano; float reach_lo, reach_hi; } ParamPlace;
enum { PARAM_overtone_hz, PARAM_overtone_level, PARAM_overtone_grow, PARAM_overtone_quick, PARAM_overtone_slow, PARAM_overtone_lingers, PARAM_overtone_split, PARAM_overtone_more, PARAM_overtone_more_fall, PARAM_overtone_more_split, PARAM_overtone_comes, PARAM_overtone_phase, PARAM_overtone_side, PARAM_overtone_side_slow, PARAM_overtone_turn, PARAM_overtone_turn_slow, PARAM_overtone_more_turn, PARAM_overtone_bend, PARAM_overtone_bend_slope, PARAM_overtone_bend_from, PARAM_overtone_bend_to, PARAM_blow_curve, PARAM_blow_fades, PARAM_attack_build, PARAM_strike_level, PARAM_strike_fall, PARAM_strike_grow, PARAM_strike_follows, PARAM_strike_apart, PARAM_strike_trail, PARAM_damper_base, PARAM_damper_key_slope, PARAM_damper_hf_slope, PARAM_free_level, PARAM_free_low, PARAM_free_lift, PARAM_vary_burst, PARAM_vary_dies, PARAM_vary_start, PARAM_vary_linger, PARAM_vary_fall, PARAM_vary_beat, PARAM_vary_turn, PARAM_vary_start_n, PARAM_vary_linger_n, PARAM_vary_fall_n, PARAM_vary_beat_n, PARAM_vary_turn_n, PARAM_vary_limit, PARAM_vary_width, PARAM_vary_fresh, PARAM_vary_parts, PARAM_move_bright, PARAM_move_strike, PARAM_move_build, PARAM_move_vary, PARAM_move_fall, PARAM_move_linger, PARAM_move_apart, PARAM_eq_mid, PARAM_eq_side, PARAM_pan_dry_width, PARAM_gain_db, PARAM_room_decay_low, PARAM_room_decay_drop, PARAM_room_tail_db, PARAM_room_buildup, PARAM_room_early_db, PARAM_room_reflections, PARAM_COUNT };
static const ParamPlace PARAM_PLACES[PARAM_COUNT] = {
  { "overtone.hz", (int)(offsetof(Params, overtone.hz) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, 10.0f, 10000000.0f, 1, 0.0f, 0.0f },
  { "overtone.level", (int)(offsetof(Params, overtone.level) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -160.0f, 60.0f, 1, 0.0f, 0.0f },
  { "overtone.grow", (int)(offsetof(Params, overtone.grow) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -0.800000011920929f, 3.0f, 1, 0.0f, 0.0f },
  { "overtone.quick", (int)(offsetof(Params, overtone.quick) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -3.0f, 6.0f, 1, 0.0f, 0.0f },
  { "overtone.slow", (int)(offsetof(Params, overtone.slow) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -3.0f, 6.0f, 1, 0.0f, 0.0f },
  { "overtone.lingers", (int)(offsetof(Params, overtone.lingers) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -60.0f, 60.0f, 1, 0.0f, 0.0f },
  { "overtone.split", (int)(offsetof(Params, overtone.split) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -30.0f, 30.0f, 1, 0.0f, 0.0f },
  { "overtone.more", (int)(offsetof(Params, overtone.more) / sizeof(float)), 21744, 2, { 3624, 6, 0 }, -140.0f, 60.0f, 1, 0.0f, 0.0f },
  { "overtone.more_fall", (int)(offsetof(Params, overtone.more_fall) / sizeof(float)), 21744, 2, { 3624, 6, 0 }, -6.0f, 13.0f, 1, 0.0f, 0.0f },
  { "overtone.more_split", (int)(offsetof(Params, overtone.more_split) / sizeof(float)), 21744, 2, { 3624, 6, 0 }, -30.0f, 30.0f, 1, 0.0f, 0.0f },
  { "overtone.comes", (int)(offsetof(Params, overtone.comes) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -2.5f, 2.5f, 1, 0.0f, 0.0f },
  { "overtone.phase", (int)(offsetof(Params, overtone.phase) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -3.1500000953674316f, 3.1500000953674316f, 1, 0.0f, 0.0f },
  { "overtone.side", (int)(offsetof(Params, overtone.side) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -80.0f, 80.0f, 1, 0.0f, 0.0f },
  { "overtone.side_slow", (int)(offsetof(Params, overtone.side_slow) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -80.0f, 80.0f, 1, 0.0f, 0.0f },
  { "overtone.turn", (int)(offsetof(Params, overtone.turn) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -6.300000190734863f, 6.300000190734863f, 1, 0.0f, 0.0f },
  { "overtone.turn_slow", (int)(offsetof(Params, overtone.turn_slow) / sizeof(float)), 7248, 2, { 3624, 2, 0 }, -3.1500000953674316f, 3.1500000953674316f, 1, 0.0f, 0.0f },
  { "overtone.more_turn", (int)(offsetof(Params, overtone.more_turn) / sizeof(float)), 43488, 3, { 3624, 6, 2 }, -3.1500000953674316f, 3.1500000953674316f, 1, 0.0f, 0.0f },
  { "overtone.bend", (int)(offsetof(Params, overtone.bend) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -1.0f, 1.0f, 1, 0.0f, 0.0f },
  { "overtone.bend_slope", (int)(offsetof(Params, overtone.bend_slope) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -40.0f, 40.0f, 1, 0.0f, 0.0f },
  { "overtone.bend_from", (int)(offsetof(Params, overtone.bend_from) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -30.0f, 20.0f, 1, 0.0f, 0.0f },
  { "overtone.bend_to", (int)(offsetof(Params, overtone.bend_to) / sizeof(float)), 3624, 1, { 3624, 0, 0 }, -30.0f, 20.0f, 1, 0.0f, 0.0f },
  { "blow.curve", (int)(offsetof(Params, blow.curve) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 1.0f, 1, 0.0f, 0.0f },
  { "blow.fades", (int)(offsetof(Params, blow.fades) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 1.0f, 1, 0.0f, 0.0f },
  { "attack.build", (int)(offsetof(Params, attack.build) / sizeof(float)), 12, 1, { 12, 0, 0 }, -20.0f, 20.0f, 1, 0.0f, 0.0f },
  { "strike.level", (int)(offsetof(Params, strike.level) / sizeof(float)), 8448, 2, { 88, 96, 0 }, -400.0f, 40.0f, 1, 0.0f, 0.0f },
  { "strike.fall", (int)(offsetof(Params, strike.fall) / sizeof(float)), 96, 1, { 96, 0, 0 }, -3.0f, 8.5f, 1, 0.0f, 0.0f },
  { "strike.grow", (int)(offsetof(Params, strike.grow) / sizeof(float)), 96, 1, { 96, 0, 0 }, -0.800000011920929f, 3.0f, 1, 0.0f, 0.0f },
  { "strike.follows", (int)(offsetof(Params, strike.follows) / sizeof(float)), 88, 1, { 88, 0, 0 }, 0.0f, 1.0f, 1, 0.0f, 0.0f },
  { "strike.apart", (int)(offsetof(Params, strike.apart) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 1.0f, 1, 0.0f, 0.0f },
  { "strike.trail", (int)(offsetof(Params, strike.trail) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 4.0f, 1, 0.0f, 0.0f },
  { "damper.base", (int)(offsetof(Params, damper.base) / sizeof(float)), 1, 0, { 0, 0, 0 }, -3.9120230674743652f, -0.5108256340026855f, 1, -1.3862943649291992f, 1.3862943649291992f },
  { "damper.key_slope", (int)(offsetof(Params, damper.key_slope) / sizeof(float)), 1, 0, { 0, 0, 0 }, -0.07999999821186066f, 0.019999999552965164f, 1, 0.0f, 0.0f },
  { "damper.hf_slope", (int)(offsetof(Params, damper.hf_slope) / sizeof(float)), 1, 0, { 0, 0, 0 }, -1.0f, 2.0f, 1, 0.0f, 0.0f },
  { "free.level", (int)(offsetof(Params, free.level) / sizeof(float)), 1, 0, { 0, 0, 0 }, -60.0f, 24.0f, 1, -30.0f, 12.0f },
  { "free.low", (int)(offsetof(Params, free.low) / sizeof(float)), 1, 0, { 0, 0, 0 }, -3.0f, 15.0f, 1, 0.0f, 0.0f },
  { "free.lift", (int)(offsetof(Params, free.lift) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 0.10000000149011612f, 1, 0.0f, 0.0f },
  { "vary.burst", (int)(offsetof(Params, vary.burst) / sizeof(float)), 384, 2, { 32, 12, 0 }, -20.0f, 20.0f, 1, 0.0f, 0.0f },
  { "vary.dies", (int)(offsetof(Params, vary.dies) / sizeof(float)), 384, 2, { 32, 12, 0 }, -5.0f, 5.0f, 1, 0.0f, 0.0f },
  { "vary.start", (int)(offsetof(Params, vary.start) / sizeof(float)), 384, 2, { 32, 12, 0 }, -20.0f, 20.0f, 1, 0.0f, 0.0f },
  { "vary.linger", (int)(offsetof(Params, vary.linger) / sizeof(float)), 384, 2, { 32, 12, 0 }, -20.0f, 20.0f, 1, 0.0f, 0.0f },
  { "vary.fall", (int)(offsetof(Params, vary.fall) / sizeof(float)), 384, 2, { 32, 12, 0 }, -5.0f, 5.0f, 1, 0.0f, 0.0f },
  { "vary.beat", (int)(offsetof(Params, vary.beat) / sizeof(float)), 384, 2, { 32, 12, 0 }, -5.0f, 5.0f, 1, 0.0f, 0.0f },
  { "vary.turn", (int)(offsetof(Params, vary.turn) / sizeof(float)), 384, 2, { 32, 12, 0 }, -5.0f, 5.0f, 1, 0.0f, 0.0f },
  { "vary.start_n", (int)(offsetof(Params, vary.start_n) / sizeof(float)), 1024, 2, { 32, 32, 0 }, -20.0f, 20.0f, 1, 0.0f, 0.0f },
  { "vary.linger_n", (int)(offsetof(Params, vary.linger_n) / sizeof(float)), 1024, 2, { 32, 32, 0 }, -20.0f, 20.0f, 1, 0.0f, 0.0f },
  { "vary.fall_n", (int)(offsetof(Params, vary.fall_n) / sizeof(float)), 1024, 2, { 32, 32, 0 }, -5.0f, 5.0f, 1, 0.0f, 0.0f },
  { "vary.beat_n", (int)(offsetof(Params, vary.beat_n) / sizeof(float)), 1024, 2, { 32, 32, 0 }, -5.0f, 5.0f, 1, 0.0f, 0.0f },
  { "vary.turn_n", (int)(offsetof(Params, vary.turn_n) / sizeof(float)), 1024, 2, { 32, 32, 0 }, -5.0f, 5.0f, 1, 0.0f, 0.0f },
  { "vary.limit", (int)(offsetof(Params, vary.limit) / sizeof(float)), 84, 2, { 7, 12, 0 }, 0.0f, 100.0f, 1, 0.0f, 0.0f },
  { "vary.width", (int)(offsetof(Params, vary.width) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 4.0f, 1, 0.0f, 0.0f },
  { "vary.fresh", (int)(offsetof(Params, vary.fresh) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 1.0f, 1, 0.0f, 0.0f },
  { "vary.parts", (int)(offsetof(Params, vary.parts) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 1000.0f, 1, 0.0f, 0.0f },
  { "move.bright", (int)(offsetof(Params, move.bright) / sizeof(float)), 1, 0, { 0, 0, 0 }, -20.0f, 20.0f, 0, -8.0f, 8.0f },
  { "move.strike", (int)(offsetof(Params, move.strike) / sizeof(float)), 1, 0, { 0, 0, 0 }, -60.0f, 24.0f, 0, -30.0f, 12.0f },
  { "move.build", (int)(offsetof(Params, move.build) / sizeof(float)), 1, 0, { 0, 0, 0 }, -3.0f, 3.0f, 0, -1.0986123085021973f, 1.0986123085021973f },
  { "move.vary", (int)(offsetof(Params, move.vary) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 3.0f, 0, -1.0f, 1.0f },
  { "move.fall", (int)(offsetof(Params, move.fall) / sizeof(float)), 1, 0, { 0, 0, 0 }, -3.0f, 3.0f, 0, -0.6931471824645996f, 0.6931471824645996f },
  { "move.linger", (int)(offsetof(Params, move.linger) / sizeof(float)), 1, 0, { 0, 0, 0 }, -40.0f, 24.0f, 0, -9.0f, 9.0f },
  { "move.apart", (int)(offsetof(Params, move.apart) / sizeof(float)), 1, 0, { 0, 0, 0 }, -6.0f, 6.0f, 0, -1.3862943649291992f, 0.6931471824645996f },
  { "eq.mid", (int)(offsetof(Params, eq.mid) / sizeof(float)), 28, 1, { 28, 0, 0 }, -24.0f, 24.0f, 0, -12.0f, 12.0f },
  { "eq.side", (int)(offsetof(Params, eq.side) / sizeof(float)), 28, 1, { 28, 0, 0 }, -12.0f, 12.0f, 0, 0.0f, 0.0f },
  { "pan.dry_width", (int)(offsetof(Params, pan.dry_width) / sizeof(float)), 1, 0, { 0, 0, 0 }, 0.0f, 1.350000023841858f, 0, 0.0f, 0.0f },
  { "gain_db", (int)(offsetof(Params, gain_db) / sizeof(float)), 1, 0, { 0, 0, 0 }, -__builtin_inff(), __builtin_inff(), 0, 0.0f, 0.0f },
  { "room.decay_low", (int)(offsetof(Params, room.decay_low) / sizeof(float)), 1, 0, { 0, 0, 0 }, -1.3862943649291992f, 1.2527629137039185f, 0, -1.3862943649291992f, 0.6931471824645996f },
  { "room.decay_drop", (int)(offsetof(Params, room.decay_drop) / sizeof(float)), 7, 1, { 7, 0, 0 }, -6.0f, 4.0f, 0, 0.0f, 0.0f },
  { "room.tail_db", (int)(offsetof(Params, room.tail_db) / sizeof(float)), 8, 1, { 8, 0, 0 }, -40.0f, 8.0f, 0, -18.0f, 9.0f },
  { "room.buildup", (int)(offsetof(Params, room.buildup) / sizeof(float)), 1, 0, { 0, 0, 0 }, -5.521461009979248f, -2.1202635765075684f, 0, 0.0f, 0.0f },
  { "room.early_db", (int)(offsetof(Params, room.early_db) / sizeof(float)), 1, 0, { 0, 0, 0 }, -40.0f, 6.0f, 0, 0.0f, 0.0f },
  { "room.reflections", (int)(offsetof(Params, room.reflections) / sizeof(float)), 80, 3, { 2, 2, 20 }, -__builtin_inff(), __builtin_inff(), 0, 0.0f, 0.0f },
};
#define PRESET_NUMBERS 190597   // how many numbers are the piano's own
#define PRESET_PARAMS 52   // and how many settings they are

// Where the numbers every preset shares start: a neutral room, a flat color and no control moved
static const float SHARED_NUMBERS[] = { 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.9380000233650208f, -0.800000011920929f, -0.800000011920929f, -0.800000011920929f, -0.800000011920929f, -0.800000011920929f, -0.800000011920929f, -0.800000011920929f, -7.0f, -7.0f, -7.0f, -7.0f, -7.0f, -7.0f, -7.0f, -7.0f, -2.872999906539917f, -15.95199966430664f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };   // in PARAM_PLACES' order, those that are not the piano's own

#define WAYS 96   // the stretches of pitch a strike's own sound is made of
#define PITCHES 12   // where what goes by pitch alone has its values, evenly in log from PITCH_LO to PITCH_HI, Hz
#define PITCH_LO 30.0
#define PITCH_HI 14000.0
#define VARY_FREE 32   // unlabeled draws of chance each strike takes
#define VARY_COUNTED 32   // first overtones with per-overtone-number variation weights
#define LOG_SPEED_LO -2.525728702545166f   // the bounds a blow's log speed is held inside
#define LOG_SPEED_HI 2.4849066734313965f
#define DAMPERS_END 90   // keys from here up have no dampers
#define TOUCH_SLOPE 1.5f   // a key's strength from 0 to 1 as the log of its blow, a line in log strength
#define TOUCH_AT 1.6094379425048828f
static const float SLIDE[12] = { 1.541290521621704f, 0.14910805225372314f, 0.5233673453330994f, -0.14066466689109802f, -0.7245022654533386f, -0.834230363368988f, -1.080151915550232f, -2.0472891330718994f, -5.20247745513916f, -14.149154663085938f, -17.62608528137207f, -1.2527270317077637f };   // the curve every key brightens along with its blow
static const float SLIDE_AT[9] = { 5.0f, 7.0f, 8.0f, 9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.5f };   // log2 Hz, where its slopes change
static const float BY_BLOW[12] = { 1.9300999641418457f, 0.34310001134872437f, 0.586899995803833f, -0.02630000002682209f, -0.7037000060081482f, -0.13439999520778656f, -0.5115000009536743f, -1.7944999933242798f, -4.670899868011475f, -13.355999946594238f, -23.75480079650879f, 0.3391999900341034f };   // another, laid out alike, which blow.curve goes some of the way to
static const float STRUCK[12] = { 1.3650000095367432f, 0.29899999499320984f, 0.39100000262260437f, 0.041999999433755875f, 0.5419999957084656f, 0.5799999833106995f, -0.05700000002980232f, -2.515000104904175f, -8.312000274658203f, -17.607999801635742f, -16.792999267578125f, 6.843999862670898f };   // and the one a strike's own sound has where strike.apart says so
#define STRUCK_ALL 45.22600173950195f   // the key up to which a strike has all of it, and the one from which it has none
#define STRUCK_NONE 122.927001953125f
#define STRUCK_FROM (-10.0)   // dB over 2 m/s, the softest blow it was drawn on, under which it goes on as SLIDE does
#define BUILD_AT 1.35   // log ms a tone takes to build at 1 kHz, and what each octave up adds
#define BUILD_OCTAVE (-0.28)
#define WAYS_LO 45.0   // Hz, the first of WAYS and the last
#define WAYS_HI 13500.0
#define WAYS_TOP 14000.0   // Hz, where a strike's own sound ends
#define STRIKE_LASTS 0.4   // s a strike's own sound is laid for
#define FALLS 22   // the falls a strike's own is mixed from, 1.5 to the power of 0 and up, 1/s
#define FALL_STEP 1.5
#define TRAIL_LASTS 0.12   // s a strike's slow part takes to fall by e
#define TRAIL_FROM 1000.0   // Hz it comes in from, whole an octave up
#define TAKES 2.0   // 1/s, how fast middle C takes from the bridge any overtone of it
#define ANSWER_TOP 4000.0   // Hz, the highest string that answers
#define ANSWER_NEAR 25.0   // Hz within which a string lies too near a sounding overtone to answer it
#define ANSWER_UP 0.015   // s an answer takes to build
static const float RINGS[2][6] = { { 0.955079972743988f, 0.7575299739837646f, 0.21649999916553497f, 0.22808000445365906f, 0.36329999566078186f, -0.5411499738693237f }, { -0.6524999737739563f, 0.5679799914360046f, 0.18810999393463135f, 0.4498800039291382f, 0.4649699926376343f, -0.36987000703811646f } };   // how fast a string that answers falls, its quick part and its slow one: the log of 1/s as a number, key, pitch, pitch squared, key squared and the two together, as single notes of five pianos do
#define SLOW_BESIDE (-6.0)   // dB its slow part starts at beside its quick one
#define LOW_MOST 6.0   // dB more at most that low ones answer, which brings a preset's to what they give the bridge
#define KEEPS (-6.0)   // dB, how much of what it took from a note near its pitch it keeps once that's damped
#define ROOM_CROSSFEED 4.0   // the logit of how much the tail mixes left and right
