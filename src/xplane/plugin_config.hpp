#ifndef ZOAL_ATC_XPLANE_PLUGIN_CONFIG_HPP
#define ZOAL_ATC_XPLANE_PLUGIN_CONFIG_HPP

#include "zoal_atc/transport/endpoint_config.hpp"

#include <optional>
#include <string>

// zoal_atc.cfg: where the console lives, this installation's identity, and the
// pilot's preferences, read at startup and written back by the panel.
namespace zoal_atc::xplane::plugin {

// Relative to X-Plane's folder.
extern const char *const kConfigRelativePath;

// The config file resolve_console_endpoint read, so the panel writes back to
// the same one; empty until then.
extern std::string g_config_path;
// The console's address, shown read-only beside the token in the panel.
extern std::string g_console_label;

// Nullopt is "no such file", as opposed to an empty one.
std::optional<std::string> read_file(const std::string &path);
// Through a temporary and a rename, so a crash cannot truncate the file.
bool write_config_atomically(const std::string &path, const std::string &contents);
// One key out of config text, last one winning as in the config parser.
std::optional<std::string> config_value(const std::string &text, const std::string &key);
// Sets one key in g_config_path, keeping the rest of the file. On failure,
// `why` says what went wrong.
bool save_config_value(const std::string &key, const std::string &value, std::string *why);

// Reads the config (and the pilot's settings in it), creating the file or the
// client_id on first run, then applies the environment overrides.
zoal_atc::transport::WebSocketEndpoint resolve_console_endpoint(const std::string &system_path);

} // namespace zoal_atc::xplane::plugin

#endif
