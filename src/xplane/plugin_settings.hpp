#ifndef ZOAL_ATC_XPLANE_PLUGIN_SETTINGS_HPP
#define ZOAL_ATC_XPLANE_PLUGIN_SETTINGS_HPP

#include "zoal_atc/gui/gui_bridge.hpp"

#include <cstdint>
#include <optional>
#include <string>

// The pilot's own preferences, which the panel reads and saves here rather
// than through the console, and the connection settings.
namespace zoal_atc::xplane::plugin {

// The pilot's voice, numbered as the console numbers a station's (entry n-1 of
// the catalogue); zero until the config names one.
extern std::uint64_t g_my_voice;
// Read back a transmission the moment it has played, by pressing the readback
// the position offers. Off unless the pilot turns it on.
extern bool g_auto_readback;
// How many files each of the logbook's folders keeps.
extern std::uint64_t g_logbook_keep;

// stt_size_of is the size a whisper model in the manifest is.
std::string stt_size_of(const std::string &model);

// Reads the settings out of the config text.
void load_call_settings(const std::string &text);

// The bridge's local action: the actions answered in the cockpit, or nullopt
// for one the console answers.
std::optional<zoal_atc::gui::LocalAnswer>
handle_local_gui_action(const std::string &action, const std::string &payload_json);

} // namespace zoal_atc::xplane::plugin

#endif
