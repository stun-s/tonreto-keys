// The plugin's way in, which clap-wrapper builds once for each format: the CLAP itself, and the VST3, the Audio Unit
// and the standalone app that each hold it. Everything else is in plugin.c.
#include <clap/clap.h>

extern "C" {
bool piano_init(const char *path);
void piano_deinit(void);
const void *piano_factory(const char *id);

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
#endif
const CLAP_EXPORT clap_plugin_entry_t clap_entry = { CLAP_VERSION_INIT, piano_init, piano_deinit, piano_factory };
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
}
