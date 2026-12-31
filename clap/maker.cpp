// A thread of the plugin's own that makes pianos, so the audio thread never does. It keeps a piano of its own to work
// on, the bench, made as the last one it handed over was. Asked for another, it has plugin_dress write the piano the
// settings now ask for into the bench, makes again only what that changed, about 5 ms, or 50 for the room, and hands a
// copy to plugin_made_one, which passes it to the audio thread. Asked again while it makes one, it finishes that and then
// makes the piano as the settings stand by then, so a control dragged across its range is made a few times, not once for
// each step.
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>
#include "plugin.h"

struct Maker {
  Plugin *plugin;
  const EngineCalls *on;   // the engine it makes pianos for, the one that's on when it's started
  Made *bench;
  std::mutex lock;
  std::condition_variable told;
  unsigned asked = 0, done = 0;
  bool stopping = false;
  std::thread thread;
};

static void run(Maker *k) {
  for (;;) {
    unsigned now;
    {
      std::unique_lock<std::mutex> held(k->lock);
      k->told.wait(held, [k] { return k->stopping || k->asked != k->done; });
      if (k->stopping) return;
      now = k->asked;
    }
    plugin_dress(k->plugin, k->bench);
    k->on->made_make(k->bench, 0);
    if (Made *m = (Made *)std::malloc((size_t)k->on->made_size())) { k->on->made_copy(m, k->bench); plugin_made_one(k->plugin, m); }
    std::lock_guard<std::mutex> held(k->lock);
    k->done = now;
    k->told.notify_all();
  }
}

// Begun from the piano playing, which the bench starts as a copy of.
extern "C" Maker *maker_start(Plugin *p, const Made *playing) {
  Maker *k = new Maker;
  k->plugin = p; k->on = plugin_engine(p);
  k->bench = (Made *)std::malloc((size_t)k->on->made_size());
  if (!k->bench) { delete k; return nullptr; }
  k->on->made_copy(k->bench, playing);
  k->thread = std::thread(run, k);
  return k;
}
extern "C" void maker_ask(Maker *k) {
  { std::lock_guard<std::mutex> held(k->lock); k->asked++; }
  k->told.notify_all();
}
extern "C" void maker_settle(Maker *k) {
  std::unique_lock<std::mutex> held(k->lock);
  k->told.wait(held, [k] { return k->stopping || k->asked == k->done; });
}
// Waits for a piano being made to be finished, and stops.
extern "C" void maker_stop(Maker *k) {
  { std::lock_guard<std::mutex> held(k->lock); k->stopping = true; }
  k->told.notify_all();
  k->thread.join();
  std::free(k->bench);
  delete k;
}
