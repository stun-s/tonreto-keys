// Plays a MIDI file into a WAV file, with no host and no window. It runs the plugin as a host does, so each of its settings
// is an option here, by the same name and with the same values.
//   make cli && build/tonreto --help
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "plugin.h"

extern "C" {
bool piano_init(const char *path);
const void *piano_factory(const char *id);
// The plugin's panel, which there's none of here
Panel *panel_make(Plugin *) { return nullptr; }
void panel_free(Panel *) {}
int panel_place(Panel *, const clap_window_t *, double, double, double) { return 0; }
void panel_size(Panel *, double, double, double) {}
void panel_show(Panel *, int) {}
void panel_idle(void) {}
void panel_follow(Panel *) {}
}

#define LOWEST 21             // the piano's keys, A0 to C8, by MIDI number
#define HIGHEST 108
#define WAV_MOST 4.2e9         // bytes, a little under what a WAV can say it holds
#define RINGS 30.0            // s the sound may go on for after the last event, fading over the last one
#define SILENT 3e-5f          // a sample under -90 dB, and s of them that end the file
#define SILENT_FOR 0.5
#define BLOCK_MOST 512
#define NORMAL_DB -1.0        // where --normalize has the loudest sample, dB
#define QUIET_DB -12.0        // and the peak under which it's worth knowing of

[[noreturn]] static void stop(const std::string &why) { std::cerr << "tonreto: " << why << "\n"; exit(2); }
static std::string lower(std::string s) { for (char &c : s) c = (char)tolower((unsigned char)c); return s; }
static bool number(const std::string &s, double *v) { char *end; *v = strtod(s.c_str(), &end); return !s.empty() && !*end && std::isfinite(*v); }

struct Event { double at; uint8_t data[3]; };   // at: s
struct Music { std::vector<Event> events; int notes = 0, outside = 0, drums = 0; };

// ---- The MIDI file -----------------------------------------------------------------------------

struct Reader {
  const std::string &from; size_t at, end;
  unsigned byte() { if (at >= end) stop("the MIDI file ends in the middle of something"); return (uint8_t)from[at++]; }
  unsigned big(int bytes) { unsigned v = 0; while (bytes--) v = v << 8 | byte(); return v; }
  unsigned length() { unsigned v = 0, b; int many = 0; do { if (many++ == 4) stop("the MIDI file has a length that's too long"); b = byte(); v = v << 7 | (b & 0x7F); } while (b & 0x80); return v; }
  void skip(unsigned n) { if (n > end - at) stop("the MIDI file ends in the middle of something"); at += n; }
};
static Music from_midi(const std::string &file) {
  struct Tick { uint64_t at; uint8_t data[3]; }; std::vector<Tick> ticks; std::map<uint64_t, unsigned> tempos;   // microseconds a quarter note, from each tick on
  Music music; Reader r = { file, 4, file.size() }; unsigned header = r.big(4), format = r.big(2); r.big(2); unsigned division = r.big(2);
  if (header < 6) stop("the MIDI file's header is too short");
  r.skip(header - 6);
  if (format > 1) stop("the MIDI file holds separate songs, as format 2, which this doesn't play");
  if (!division || (division & 0x8000 && !(division & 0xFF))) stop("the MIDI file doesn't say how long a tick is");
  while (r.end - r.at >= 8) {
    std::string kind = file.substr(r.at, 4); r.at += 4; size_t size = r.big(4), next = size > r.end - r.at ? r.end : r.at + size;
    if (kind != "MTrk") { r.at = next; continue; }
    Reader t = { file, r.at, next }; uint64_t tick = 0; unsigned status = 0;
    while (t.at < t.end) {
      tick += t.length(); unsigned first = t.byte();
      if (first == 0xFF) {
        unsigned type = t.byte(), n = t.length(); if (type == 0x2F) break;
        if (type == 0x51 && n == 3) tempos[tick] = t.big(3); else t.skip(n);
      } else if (first == 0xF0 || first == 0xF7) { t.skip(t.length()); status = 0; }
      else {
        if (first & 0x80) { if (first > 0xEF) stop("the MIDI file has something in it that only belongs on a cable"); status = first; first = t.byte(); }
        if (!status) stop("the MIDI file has notes with nothing to say what they are");
        unsigned what = status & 0xF0, second = what == 0xC0 || what == 0xD0 ? 0 : t.byte(); bool note = what == 0x90 && second;
        if ((status & 0x0F) == 9) { music.drums += note; continue; }   // MIDI's drum channel, which a piano has no part in
        if ((what == 0x80 || what == 0x90) && (first < LOWEST || first > HIGHEST)) { music.outside += note; continue; }
        music.notes += note; if (what <= 0x90 || what == 0xB0) ticks.push_back({ tick, { (uint8_t)what, (uint8_t)(first & 0x7F), (uint8_t)(second & 0x7F) } });
      }
    }
    r.at = next;
  }
  std::stable_sort(ticks.begin(), ticks.end(), [](const Tick &a, const Tick &b) { return a.at < b.at; });
  const unsigned frames = 256 - (division >> 8 & 0xFF); const double each = division & 0x8000 ? 1 / ((frames == 29 ? 30 / 1.001 : frames) * (division & 0xFF)) : 0;
  double since = 0, quarter = 0.5; uint64_t from = 0; auto tempo = tempos.begin();
  for (const Tick &k : ticks) {
    for (; tempo != tempos.end() && tempo->first <= k.at; tempo++) { since += (tempo->first - from) * quarter / division; from = tempo->first; quarter = tempo->second / 1e6; }
    Event e = { each ? k.at * each : since + (k.at - from) * quarter / division, { k.data[0], k.data[1], k.data[2] } }; music.events.push_back(e);
  }
  return music;
}

// ---- The plugin --------------------------------------------------------------------------------

static const clap_host_t HOST = { CLAP_VERSION_INIT, nullptr, "tonreto", "Tonreto", "", PLUGIN_VERSION,
  [](const clap_host_t *, const char *) -> const void * { return nullptr; }, [](const clap_host_t *) {}, [](const clap_host_t *) {}, [](const clap_host_t *) {} };
struct List { std::vector<clap_event_midi_t> midi; std::vector<clap_event_param_value_t> moves; };
static const clap_output_events_t NOWHERE = { nullptr, [](const clap_output_events_t *, const clap_event_header_t *) { return true; } };
static clap_input_events_t events_of(List *l) {
  return { l, [](const clap_input_events_t *e) -> uint32_t { auto l = (List *)e->ctx; return (uint32_t)(l->midi.size() + l->moves.size()); },
           [](const clap_input_events_t *e, uint32_t i) -> const clap_event_header_t * { auto l = (List *)e->ctx; return i < l->moves.size() ? &l->moves[i].header : &l->midi[i - l->moves.size()].header; } };
}
static std::string slug(std::string s) { s = lower(s); std::replace(s.begin(), s.end(), ' ', '-'); return s; }   // Japanese CF Grand as japanese-cf-grand
static std::string option_of(const Control *c) { return slug(c->name); }
static std::vector<std::string> choices_of(const Control *c) { std::vector<std::string> all; std::istringstream from(c->choices); std::string one; while (std::getline(from, one, ',')) all.push_back(slug(one)); return all; }

struct Keys {
  const clap_plugin_t *plugin; const clap_plugin_params_t *params; const clap_plugin_latency_t *latency;
  Keys() {
    if (!piano_init("")) stop("the plugin doesn't start");
    auto f = (const clap_plugin_factory_t *)piano_factory(CLAP_PLUGIN_FACTORY_ID); plugin = f->create_plugin(f, &HOST, f->get_plugin_descriptor(f, 0)->id);
    if (!plugin || !plugin->init(plugin)) stop("the plugin doesn't start");
    params = (const clap_plugin_params_t *)plugin->get_extension(plugin, CLAP_EXT_PARAMS); latency = (const clap_plugin_latency_t *)plugin->get_extension(plugin, CLAP_EXT_LATENCY);
  }
  std::string text(int i, double v) const { char s[64]; std::string said = params->value_to_text(plugin, (clap_id)i, v, s, sizeof s) ? s : ""; return *control_info(i)->choices || said == "Off" ? slug(said) : said; }   // as it's given here
  std::string range(int i) const {
    const Control *c = control_info(i); std::string s; auto all = choices_of(c); if (all.empty()) return text(i, c->lo) + " to " + text(i, c->hi);
    for (size_t k = 0; k < all.size(); k++) s += (k ? k + 1 == all.size() ? " or " : ", " : "") + all[k];
    return s;
  }
  double value(int i, const std::string &said) const {
    const Control *c = control_info(i); const auto all = choices_of(c); const std::string want = slug(said); int found = -1, many = 0; double v;
    for (size_t k = 0; k < all.size(); k++) { if (all[k] == want) return (double)k; if (!want.empty() && all[k].find(want) != std::string::npos) { found = (int)k; many++; } }
    if (many == 1) return found;
    if (all.empty() && c->off && want == "off") return c->lo;
    if (all.empty() && number(said, &v) && (float)v >= c->lo && (float)v <= c->hi) return v;   // as floats, which the limits are, so 0.3 is no less than 0.3
    stop("--" + option_of(c) + " takes " + range(i) + ", and not \"" + said + "\"");
  }
  void set(const std::vector<std::pair<int, double>> &to) {
    List l; for (auto &[i, v] : to) { clap_event_param_value_t e = {}; e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 }; e.param_id = (clap_id)i; e.note_id = e.port_index = e.channel = e.key = -1; e.value = v; l.moves.push_back(e); }
    auto in = events_of(&l); params->flush(plugin, &in, &NOWHERE); plugin->on_main_thread(plugin);
  }
};

static void help(const Keys &keys) {
  std::cout << "Tonreto Keys " PLUGIN_VERSION ", a modeled piano. It plays a MIDI file into a stereo, 24-bit WAV.\n\n"
    "  tonreto <in.mid or -> <out.wav> [--option value ...]\n\n"
    "Every channel plays on the one piano, but for the drums', which is left out.\n\n"
    "  --rate <Hz>     the WAV's sample rate (default 48000)\n"
    "  --normalize     raises or lowers all of it alike, for its loudest moment to be at -1 dB\n"
    "  --help, --version\n\n"
    "The rest shape the sound. Each piano has its own defaults, and these are " + keys.text(0, 0) + "'s.\n\n";
  for (int i = 0; i < control_count(); i++) {
    const Control *c = control_info(i); std::string s = "  --" + option_of(c) + " ", about = c->about ? c->about : ""; s += std::string(s.size() < 27 ? 27 - s.size() : 1, ' ') + keys.range(i);
    std::cout << s << " (default " << keys.text(i, c->start) << ")\n" << std::string(27, ' ') << about << "\n";
  }
}

// ---- The WAV -----------------------------------------------------------------------------------

struct Wav {
  std::ofstream out; std::string path; uint32_t rate; bool normal; uint64_t samples = 0; float peak = 0;   // normal: whether it's to be normalized, for which it's written as floats until its peak is known
  Wav(const std::string &path, uint32_t rate, bool normal) : out(path, std::ios::binary), path(path), rate(rate), normal(normal) { if (!out) stop("can't write " + path); header(); }
  void little(std::ostream &to, uint32_t v, int n) { while (n--) { to.put((char)(v & 0xFF)); v >>= 8; } }
  void header() { const uint32_t bytes = (uint32_t)(samples * 3); out << "RIFF"; little(out, 36 + bytes, 4); out << "WAVEfmt "; little(out, 16, 4); little(out, 1, 2); little(out, 2, 2); little(out, rate, 4); little(out, rate * 6, 4); little(out, 6, 2); little(out, 24, 2); out << "data"; little(out, bytes, 4); }
  void whole(std::ostream &to, float v) { little(to, (uint32_t)(int32_t)lround(std::clamp(v, -1.f, 1.f) * 8388607.0), 3); }
  void add(float v) { peak = std::max(peak, std::fabs(v)); samples++; if (normal) out.write((const char *)&v, sizeof v); else whole(out, v); }
  // Says how many dB it was moved by. The floats are made into whole numbers in place, which are shorter and so never catch up
  double close() {
    const double by = normal && peak > 0 ? pow(10, NORMAL_DB / 20) / peak : 1; out.seekp(0); header(); out.close(); bool good = !!out;
    if (normal && good) {
      std::fstream both(path, std::ios::in | std::ios::out | std::ios::binary); std::vector<float> some(1 << 16); const int from = 44;
      for (uint64_t at = 0; at < samples && both; at += some.size()) {
        const size_t n = (size_t)std::min<uint64_t>(some.size(), samples - at); both.seekg((std::streamoff)(from + at * 4)); both.read((char *)some.data(), (std::streamsize)(n * 4));
        both.seekp((std::streamoff)(from + at * 3)); for (size_t i = 0; i < n; i++) whole(both, (float)(some[i] * by));
      }
      both.close(); std::error_code bad; if ((good = !!both)) std::filesystem::resize_file(path, from + samples * 3, bad); good = good && !bad; peak *= (float)by;
    }
    if (!good) stop("couldn't write all of " + path);
    return 20 * log10(by);
  }
};

int main(int argc, char **argv) {
  Keys keys; std::vector<std::string> files; std::vector<std::pair<int, double>> piano, moves; double rate = 48000; bool normal = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; if (a == "-h" || a == "--help") { help(keys); return 0; } if (a == "--version") { std::cout << "Tonreto Keys " PLUGIN_VERSION "\n"; return 0; }
    if (a.compare(0, 2, "--")) { files.push_back(a); continue; }
    size_t is = a.find('='); std::string name = a.substr(2, is == std::string::npos ? is : is - 2), said; int setting = -1;
    for (int k = 0; k < control_count(); k++) if (option_of(control_info(k)) == name) setting = k;
    if (name == "normalize") { if (is != std::string::npos) stop("--normalize takes no value"); normal = true; continue; }
    if (setting < 0 && name != "rate") stop("there's no --" + name + ". --help lists what there is");
    if (is != std::string::npos) said = a.substr(is + 1); else if (++i < argc) said = argv[i]; else stop("--" + name + " needs a value after it");
    if (name == "rate") { if (!number(said, &rate) || rate < 8000 || rate > 192000 || rate != (int)rate) stop("--rate takes a whole number from 8000 to 192000"); }
    else (name == "piano" ? piano : moves).push_back({ setting, keys.value(setting, said) });
  }
  if (files.size() != 2) { if (argc == 1) { help(keys); return 2; } stop("it takes a MIDI file and then the WAV file to write. --help says more"); }
  if (files[1] == "-" || files[1] == files[0]) stop(files[1] == "-" ? "it writes the WAV to a file, and not to standard output" : "the WAV would go over the MIDI file");

  std::string from; if (files[0] == "-") from.assign(std::istreambuf_iterator<char>(std::cin), {}); else { std::ifstream in(files[0], std::ios::binary); if (!in) stop("can't read " + files[0]); from.assign(std::istreambuf_iterator<char>(in), {}); }
  const std::string its = files[0] == "-" ? "standard input" : files[0]; if (from.compare(0, 4, "MThd")) stop(its + " isn't a MIDI file");
  const Music music = from_midi(from); if (!music.notes) stop("there are no notes in " + its);
  const double last = music.events.back().at; if ((last + RINGS) * rate * 6 > WAV_MOST) stop("it's too long for a WAV file. At " + std::to_string((int)rate) + " Hz one holds " + std::to_string((int)(WAV_MOST / 6 / rate / 60)) + " minutes");

  if (!piano.empty()) {   // a piano chosen as a host chooses it leaves the dials where they are, so its own are set with it
    const auto [at, its_own] = piano.back(); for (int i = 0; i < control_count(); i++) if (i != at) piano.push_back({ i, preset_start((int)its_own, i) });
    keys.set(piano);
  }
  if (!moves.empty()) keys.set(moves);
  const clap_plugin_t *p = keys.plugin; if (!p->activate(p, rate, 1, BLOCK_MOST) || !p->start_processing(p)) stop("the plugin doesn't start");
  Wav wav(files[1], (uint32_t)rate, normal); const int64_t late = keys.latency->get(p), ends = llround((last + RINGS) * rate), quiet_for = llround(SILENT_FOR * rate), last_at = llround(last * rate); int64_t quiet = 0; size_t next = 0;
  float left[BLOCK_MOST], right[BLOCK_MOST], *both[] = { left, right };
  for (int64_t at = 0; at - late < ends && !(at - late > last_at && quiet >= quiet_for); at += BLOCK_MOST) {
    List l; for (; next < music.events.size() && llround(music.events[next].at * rate) < at + BLOCK_MOST; next++) {
      const Event &e = music.events[next]; clap_event_midi_t m = {}; m.header = { sizeof m, (uint32_t)(llround(e.at * rate) - at), CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 }; memcpy(m.data, e.data, 3); l.midi.push_back(m);
    }
    auto in = events_of(&l); clap_audio_buffer_t out = {}; out.data32 = both; out.channel_count = 2; clap_process_t q = {}; q.frames_count = BLOCK_MOST; q.audio_outputs = &out; q.audio_outputs_count = 1; q.in_events = &in; q.out_events = &NOWHERE;
    if (p->process(p, &q) == CLAP_PROCESS_ERROR) stop("the plugin stopped");
    for (int i = 0; i < BLOCK_MOST; i++) {   // the plugin sounds a little late, by as much as it says, which is taken off the front
      const int64_t t = at + i - late; if (t < 0 || t >= ends) continue;
      const float fade = (float)std::min(1.0, (ends - t) / rate); wav.add(left[i] * fade); wav.add(right[i] * fade); quiet = std::max(std::fabs(left[i]), std::fabs(right[i])) < SILENT * (normal ? wav.peak : 1) ? quiet + 1 : 0;
    }
  }
  const double by = wav.close(), peak = 20 * log10(std::max(wav.peak, 1e-9f)); p->stop_processing(p); p->deactivate(p); p->destroy(p);
  printf("%s: %.1f s, %d note%s, peak %.1f dB", files[1].c_str(), wav.samples / 2 / rate, music.notes, music.notes == 1 ? "" : "s", peak);
  if (normal) printf(", %s by %.1f\n", by < 0 ? "lowered" : "raised", fabs(by)); else printf("%s\n", peak < QUIET_DB ? " (--normalize brings it up to -1)" : "");
  if (wav.peak > 1) fprintf(stderr, "tonreto: it's too loud for the file, by %.1f dB, and is clipped there. --normalize or a lower --level mends it\n", peak);
  if (music.outside) fprintf(stderr, "tonreto: %d of the file's notes are outside a piano's keys and weren't played\n", music.outside);
  if (music.drums) fprintf(stderr, "tonreto: %d of the file's notes are on the drum channel and weren't played\n", music.drums);
}
