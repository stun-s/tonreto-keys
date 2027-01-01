// The piano's panel, a page in the system's own web view, placed in the window the host gives: WebKit on a Mac, and
// Edge's WebView2 on Windows, both through CHOC's WebView. The page is panel/index.html, built into the plugin.
//
// The page and the plugin say little to each other. The page asks once what the settings are, with tonreto_describe,
// and moves them as a hand would, with tonreto_touch and tonreto_move. Twenty times a second the panel shows it how they
// stand, with tonreto_show, if anything's changed, as when the host plays automation, opens a project, or the piano made
// again takes over. The panel keeps its own timer for that, on the main thread, since some hosts give a plugin none,
// Audio Units among them as clap-wrapper makes them, and a page's own timers slow to once a second while its window is
// hidden. A page that draws the
// piano asks what its parts make of it with tonreto_look, which reads the piano being played, plays a key through
// the host with tonreto_play, and presses or lets up the sustain pedal with tonreto_pedal.
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#if defined(_WIN32)   // before CHOC, which otherwise names a few of its functions itself, and not as mingw-w64's headers have them
#define NOMINMAX
#include <windows.h>
#endif
#include "choc/gui/choc_WebView.h"
#include "choc/gui/choc_MessageLoop.h"
#if defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#include "choc/platform/choc_ObjectiveCHelpers.h"
#endif
#include "plugin.h"
#include "panel_page.h"   // PANEL_PAGE, written from panel/index.html by the build
#if defined(__APPLE__) && defined(PANEL_TRACE)   // built with -DPANEL_TRACE, what the panel does goes in the system log under "tonreto"
#include <os/log.h>
#define TRACE(...) os_log(OS_LOG_DEFAULT, "tonreto panel: " __VA_ARGS__)
#else
#define TRACE(...)
#endif

struct Panel {
  Plugin *plugin;
  std::unique_ptr<choc::ui::WebView> view;
#if defined(__linux__)
  GtkWidget *plug = nullptr;   // the GTK window the view is in, made a child of the host's X11 window
#endif
  std::string shown;   // what it was last shown, so it's only shown again when that changes
  choc::messageloop::Timer following;   // twenty times a second, panel_follow
  std::string placed;   // for TRACE, where the view last was
  std::string keys;     // what the strings were last shown doing
  unsigned strikes = 0; // how many notes had been played when the last was shown
};

// What the page is shown: each setting as it stands, and the two curves a note goes through.
static std::string how_they_stand(Plugin *p) {
  auto values = choc::value::createEmptyArray();
  for (int i = 0; i < control_count(); i++) values.addArrayElement(plugin_setting(p, i));
  auto curves = choc::value::createEmptyArray();
  for (int c = 0; c < CURVES; c++) { float gives[VELOCITIES]; plugin_gives(p, c, gives); auto curve = choc::value::createEmptyArray(); for (float v : gives) curve.addArrayElement(v); curves.addArrayElement(curve); }
  auto out = choc::value::createObject("", "values", values, "curves", curves, "playing", (int)plugin_handovers(p));   // which piano is sounding, counted, which follows the settings once it's made
  return choc::json::toString(out);
}

static choc::value::Value describe() {
  auto settings = choc::value::createEmptyArray();
  for (int i = 0; i < control_count(); i++) {
    const Control *c = control_info(i);
    auto choices = choc::value::createEmptyArray();
    std::string all = c->choices;
    for (size_t at = 0; !all.empty();) {
      size_t comma = all.find(',', at);
      choices.addArrayElement(all.substr(at, comma == std::string::npos ? std::string::npos : comma - at));
      if (comma == std::string::npos) break;
      at = comma + 1;
    }
    auto moves = choc::value::createEmptyArray();   // what the catalog says of each param it moves, as about.h has it
    for (const char *name : c->moves) if (name) moves.addArrayElement(choc::value::createObject("", "name", std::string(name), "about", std::string(param_about(name))));
    auto starts = choc::value::createEmptyArray();   // where each preset sets it
    for (int k = 0; k < presets_offered(); k++) starts.addArrayElement(preset_start(k, i));
    settings.addArrayElement(choc::value::createObject("", "name", std::string(c->name), "unit", std::string(c->unit), "group", std::string(c->group),
                                                       "lo", c->lo, "hi", c->hi, "start", c->start, "starts", starts, "log", (bool)c->log, "off", (bool)c->off, "choices", choices,
                                                       "about", std::string(c->about ? c->about : ""), "moves", moves));
  }
  return settings;
}

// What a part makes of the piano being played, as the made_ calls in engine.h give it: tonreto_look(what, key, x), where
// key is a key's number from 21 to 108, x is a blow in m/s, and what is
//   overtones  how loud each of the key's overtones starts at that blow, in dB
//   strike     how loud its strike's own sound is in each stretch of pitch, in dB
//   onset      how loud its tones are together as it comes in, and then its strike's own sound, in dB every 2 ms, as made_onset has it
//   note       each of its tones as made_note lists them, 7 numbers a tone
//   speed      a key's strength x from 0 to 1 as its blow in m/s
//   sizes      modes, strike_ways and dampers_end
//   strings    each key's ring as made_strings gives it, 4 numbers a key
//   tail       the room's answer from each side to itself, as its level in dB every 10 ms, the two sides' power together
//   eq         the microphones' color, eq.mid, as the piano being played has it
static choc::value::Value look(Plugin *p, const choc::value::ValueView &args) {
  const Made *m = plugin_playing(p); const EngineCalls *on = plugin_engine(p);
  std::string what = args[0].getWithDefault<std::string>("");
  int key = args[1].getWithDefault<int>(60); double x = args[2].getWithDefault<double>(0);
  bool whole = what == "speed" || what == "sizes" || what == "strings" || what == "tail" || what == "eq";
  if ((key < 21 || key > 108) && !whole) return {};
  std::vector<double> d; std::vector<float> f;
  if (what == "overtones") { f.resize(modes()); on->made_overtones(m, key, (float)x, f.data()); }
  else if (what == "strike") { f.resize(strike_ways()); on->made_strike(m, key, (float)x, f.data()); }
  else if (what == "onset") { f.resize(2 * on->onsets()); on->made_onset(m, key, (float)x, f.data()); }
  else if (what == "note") { f.resize(7 * on->note_most()); f.resize(7 * on->made_note(m, key, (float)x, f.data())); }
  else if (what == "speed") d.push_back(on->made_speed_of(m, (float)x));
  else if (what == "strings") { d.resize(4 * 88); on->made_strings(m, d.data()); }
  else if (what == "tail") {
    const float *r = on->made_room(m); int n = on->room_length(), step = on->sample_rate() / 100;   // 10 ms
    for (int at = 0; at + step <= n; at += step) {
      double power = 0;
      for (int i = at; i < at + step; i++) { double l = r[i], g = r[3 * n + i]; power += l * l + g * g; }   // [0][0] and [1][1]
      d.push_back(10 * std::log10(power / step + 1e-30));
    }
  }
  else if (what == "eq") {
    for (int i = 0; i < piano_param_count(); i++) {
      if (std::string(piano_param_name(i)) == "eq.mid") {
        const float *params = on->made_params(const_cast<Made *>(m));
        int at = piano_param_at(i), sz = piano_param_size(i);
        f.assign(params + at, params + at + sz);
        break;
      }
    }
  }
  else if (what == "sizes") d.insert(d.end(), { (double)modes(), (double)strike_ways(), (double)dampers_end() });
  else return {};
  auto out = choc::value::createEmptyArray();
  for (double v : d) out.addArrayElement(v);
  for (float v : f) out.addArrayElement(v);
  return out;
}

#if defined(__linux__)
// XEMBED leaves it to the host to put a plug's window on the screen, and not every host does
static void plug_show(Panel *panel) {
  gtk_widget_show_all(panel->plug);
  if (auto window = gtk_widget_get_window(panel->plug)) gdk_window_show(window);
}
#endif

extern "C" Panel *panel_make(Plugin *p) {
#if defined(__linux__)
  // A host hands over an X11 window, and a Wayland desktop runs it through XWayland, so GTK has to use X11 too. It's
  // run from the host's main thread, which panel_idle has GTK's work done on.
  gdk_set_allowed_backends("x11");
  choc::messageloop::initialise();
#endif
  auto panel = new Panel{ p };
  float last; panel->strikes = plugin_struck(p, &last);   // what was played before it opened isn't shown
  TRACE("make %p", panel);
  choc::ui::WebView::Options options;
  options.transparentBackground = true;   // no flash of white before the page has drawn its own ground
  options.acceptsFirstMouseClick = true;  // a control moves on the first click, though the host's window wasn't in front
  options.fetchResource = [](const std::string &path) -> std::optional<choc::ui::WebView::Options::Resource> {
    if (path == "/" || path == "/index.html") return choc::ui::WebView::Options::Resource(PANEL_PAGE, "text/html");
    return {};
  };
  options.shouldAllowRequest = [](const choc::ui::WebView::Options::Request &) { return false; };   // the page goes nowhere else
  panel->view = std::make_unique<choc::ui::WebView>(options);
  if (!panel->view->loadedOK()) { delete panel; return nullptr; }
  auto &view = *panel->view;
  view.bind("tonreto_describe", [](const choc::value::ValueView &) -> choc::value::Value { TRACE("describe asked"); return describe(); });
  view.bind("tonreto_trace", [](const choc::value::ValueView &args) -> choc::value::Value { TRACE("page: %{public}s", args[0].getWithDefault<std::string>("").c_str()); return {}; });
  view.bind("tonreto_touch", [p](const choc::value::ValueView &args) -> choc::value::Value {
    plugin_touch(p, args[0].getWithDefault<int>(-1), args[1].getWithDefault<bool>(false)); return {};
  });
  view.bind("tonreto_move", [panel](const choc::value::ValueView &args) -> choc::value::Value {
    plugin_move(panel->plugin, args[0].getWithDefault<int>(-1), args[1].getWithDefault<float>(0));
    panel_follow(panel);   // its readout follows the hand at once
    return {};
  });
  view.bind("tonreto_look", [p](const choc::value::ValueView &args) -> choc::value::Value { return look(p, args); });
  view.bind("tonreto_play", [p](const choc::value::ValueView &args) -> choc::value::Value {
    plugin_play(p, args[0].getWithDefault<int>(0), args[1].getWithDefault<float>(0)); return {};
  });
  view.bind("tonreto_pedal", [p](const choc::value::ValueView &args) -> choc::value::Value { plugin_pedal(p, args[0].getWithDefault<bool>(false)); return {}; });
  view.bind("tonreto_curve", [panel](const choc::value::ValueView &args) -> choc::value::Value {   // a curve as it's drawn: which, and what each MIDI velocity gives
    float gives[VELOCITIES];
    auto take = [&](uint32_t which, float *out, uint32_t n) {
      if (args.size() <= which || !args[which].isArray() || args[which].size() != n) return false;
      for (uint32_t i = 0; i < n; i++) out[i] = args[which][i].getWithDefault<float>(-1);
      return true;
    };
    if (take(1, gives, VELOCITIES)) { plugin_curve(panel->plugin, args[0].getWithDefault<int>(-1), gives); panel_follow(panel); }
    return {};
  });
  view.bind("tonreto_ready", [panel](const choc::value::ValueView &) -> choc::value::Value { TRACE("ready"); panel->shown.clear(); panel->keys.clear(); panel_follow(panel); return {}; });
  panel->following = choc::messageloop::Timer(50, [panel] { panel_follow(panel); return true; });
  return panel;
}

extern "C" void panel_free(Panel *panel) {
  auto t0 = std::chrono::steady_clock::now(); auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };   // TRACE
  panel->following.clear();
  double stopped = ms();
#if defined(__APPLE__)
  if (panel->view) choc::objc::call<void>((id)panel->view->getViewHandle(), "removeFromSuperview");
#elif defined(__linux__)
  if (panel->plug) { gtk_container_remove(GTK_CONTAINER(panel->plug), GTK_WIDGET(panel->view->getViewHandle())); gtk_widget_destroy(panel->plug); }
#endif
  double removed = ms();
  delete panel;
  TRACE("free: timer %.1f ms, removed %.1f ms, deleted %.1f ms", stopped, removed, ms());
}

extern "C" void panel_size(Panel *panel, double wide, double high, double scale) {
  void *mine = panel->view->getViewHandle();
#if defined(__APPLE__)
  choc::objc::call<void>((id)mine, "setFrame:", CGRectMake(0, 0, wide, high));
#elif defined(_WIN32)
  SetWindowPos((HWND)mine, nullptr, 0, 0, (int)std::lround(wide * scale), (int)std::lround(high * scale), SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#elif defined(__linux__)
  // X11 sizes are pixels, so the page is zoomed by the scale to keep its layout the size it is at 1
  if (!panel->plug) return;
  int w = (int)std::lround(wide * scale), h = (int)std::lround(high * scale);
  gtk_widget_set_size_request(panel->plug, w, h); gtk_window_resize(GTK_WINDOW(panel->plug), w, h);
  webkit_web_view_set_zoom_level(WEBKIT_WEB_VIEW(mine), scale);
#endif
}

extern "C" int panel_place(Panel *panel, const clap_window_t *window, double wide, double high, double scale) {
  void *mine = panel->view->getViewHandle();
  TRACE("place %p in %p, %.0f by %.0f at %.2f", panel, window->ptr, wide, high, scale);
  if (!mine) return 0;
#if defined(__APPLE__)
  choc::objc::call<void>((id)window->cocoa, "addSubview:", (id)mine);   // and sized by the host, as CLAP has it
#elif defined(_WIN32)
  HWND child = (HWND)mine;
  SetParent(child, (HWND)window->win32);
  SetWindowLongPtr(child, GWL_STYLE, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS);
#elif defined(__linux__)
  if (panel->plug) return 0;
  panel->plug = gtk_plug_new((Window)window->x11);   // a plug given a window reparents itself into it
  gtk_container_add(GTK_CONTAINER(panel->plug), GTK_WIDGET(mine));
  plug_show(panel);
#else
  return 0;
#endif
  panel_size(panel, wide, high, scale);
  return 1;
}

extern "C" void panel_show(Panel *panel, int shown) {
  TRACE("show %p %d", panel, shown);
#if defined(__APPLE__)
  choc::objc::call<void>((id)panel->view->getViewHandle(), "setHidden:", (BOOL)!shown);
#elif defined(_WIN32)
  ShowWindow((HWND)panel->view->getViewHandle(), shown ? SW_SHOW : SW_HIDE);
#elif defined(__linux__)
  if (panel->plug) { if (shown) plug_show(panel); else gtk_widget_hide(panel->plug); }
#endif
}

// GTK's work done, as the host's timer asks: on Linux nothing else runs GTK's loop inside a host, and the page, its
// timer and the view's drawing all wait on it. A Mac's and Windows' own loops do this for the others.
extern "C" void panel_idle(void) {
#if defined(__linux__)
  while (g_main_context_iteration(nullptr, FALSE)) {}
#endif
}

// What each key's strings are doing, as plugin_keys has it, shown to the page with tonreto_keys when that's changed:
// each key's level in dB under its peak to a tenth, or 1 if silent, whether its damper is down, then the pedal.
static void follow_keys(Panel *panel) {
  float k[KEYS_SEEN]; plugin_keys(panel->plugin, k);
  std::string now = "[";
  for (int i = 0; i < KEYS_SEEN; i++) { char n[16]; snprintf(n, sizeof n, i % 2 == 0 && i < 176 ? "%.1f" : "%.0f", k[i]); now += (i ? "," : "") + std::string(n); }
  now += "]";
  if (now != panel->keys && panel->view->evaluateJavascript("window.tonreto_keys && tonreto_keys(" + now + ")")) panel->keys = now;
}
extern "C" void panel_follow(Panel *panel) {
#if defined(__APPLE__) && defined(PANEL_TRACE)   // the view's frame, its parent's bounds and its window, when they change
  {
    id v = (id)panel->view->getViewHandle(), up = choc::objc::call<id>(v, "superview"), w = choc::objc::call<id>(v, "window");
    CGRect f = choc::objc::call<CGRect>(v, "frame"), b = up ? choc::objc::call<CGRect>(up, "bounds") : CGRect{};
    char at[200]; snprintf(at, sizeof at, "view %.0f,%.0f %.0fx%.0f in %.0fx%.0f, window %p key %d", f.origin.x, f.origin.y, f.size.width, f.size.height, b.size.width, b.size.height,
                           (void *)w, w ? (int)choc::objc::call<BOOL>(w, "isKeyWindow") : -1);
    if (panel->placed != at) { panel->placed = at; TRACE("%{public}s", at); }
  }
#endif
  if (!panel->view->isReady()) return;
  follow_keys(panel);
  float velocity; unsigned strikes = plugin_struck(panel->plugin, &velocity);   // the last note's velocity, once for each note or few
  if (strikes != panel->strikes && panel->view->evaluateJavascript("window.tonreto_struck && tonreto_struck(" + choc::json::toString(choc::value::createFloat32(velocity)) + ")")) panel->strikes = strikes;
  std::string now = how_they_stand(panel->plugin);
  if (now == panel->shown) return;
  if (panel->view->evaluateJavascript("window.tonreto_show && tonreto_show(" + now + ")")) { if (panel->shown.empty()) TRACE("first shown"); panel->shown = now; }
}
