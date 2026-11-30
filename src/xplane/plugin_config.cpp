#include "plugin_config.hpp"

#include "plugin_runtime.hpp"
#include "plugin_settings.hpp"

#include <cstdio>
#include <cstdlib>
#include <random>
#include <utility>

using zoal_atc::transport::WebSocketEndpoint;
using zoal_atc::transport::apply_config_text;
using zoal_atc::transport::parse_websocket_url;

namespace zoal_atc::xplane::plugin {

// Where the console lives. Resolution order, last wins:
//   1. the loopback default (a console running on this machine, unchanged behaviour)
//   2. <X-Plane>/Output/preferences/zoal_atc.cfg
//   3. ZOAL_ATC_CONSOLE_URL / ZOAL_ATC_CONSOLE_TOKEN
//
// X-Plane is usually launched from Finder or Steam, where exported environment
// variables do not reach it, so the file is the path a user can actually rely
// on; the variables exist for a terminal-launched dev run.
const char *const kConfigRelativePath = "Output/preferences/zoal_atc.cfg";

std::string g_config_path;
std::string g_console_label;

// Nullopt distinguishes "no such file" from "the file is empty": the first is
// a config we should offer to create, the second is one the user emptied on
// purpose and must not be written over.
std::optional<std::string> read_file(const std::string &path) {
  std::FILE *file = std::fopen(path.c_str(), "rb");
  if (file == nullptr) {
    return std::nullopt;
  }
  std::string contents;
  char buffer[4096];
  while (const std::size_t n = std::fread(buffer, 1, sizeof(buffer), file)) {
    contents.append(buffer, n);
  }
  std::fclose(file);
  return contents;
}

namespace {

// Drops the commented template at `path` so the file is discoverable where it
// is read, not only in the README. Best effort in every direction: an existing
// file is never touched, and a read-only or otherwise unwritable X-Plane
// install is logged and flown past. The template is fully commented, so its
// appearance cannot move the console.
void write_config_template_if_missing(const std::string &path) {
  // "wx" fails if the path already exists, so a config written between the
  // read above and this call is still safe from being clobbered.
  std::FILE *file = std::fopen(path.c_str(), "wbx");
  if (file == nullptr) {
    log_line("could not create " + path +
             "; set the console URL via ZOAL_ATC_CONSOLE_URL instead");
    return;
  }
  const std::string contents =
      zoal_atc::transport::default_config_template();
  const std::size_t written =
      std::fwrite(contents.data(), 1, contents.size(), file);
  const bool complete = written == contents.size();
  if (std::fclose(file) != 0 || !complete) {
    log_line("could not finish writing " + path);
    return;
  }
  log_line("wrote a starter console config to " + path);
}

// Phase 22 M1. The console tells two connected aircraft apart by an identity
// the plugin carries, not by anything in the frames — so it has to be stable
// across restarts, which means it lives in the config file.
//
// It identifies the installation, the way a Mode S address identifies an
// airframe. It is an identifier, not a credential: anyone who learns it can
// claim it, which is what the JWT step (phase22 A2) exists to fix.
std::string generate_client_id() {
  std::random_device rd;
  std::uniform_int_distribution<int> hex(0, 15);
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string id;
  id.reserve(16);
  for (int i = 0; i < 16; ++i) {
    id.push_back(kDigits[hex(rd)]);
  }
  return id;
}

// Appends the generated identity rather than rewriting the file, so a config
// the pilot has edited keeps its comments and its ordering. Failure is logged
// and flown past: an identity that cannot be persisted still works for this
// session, it just will not survive a restart.
void append_client_id(const std::string &path, const std::string &client_id) {
  std::FILE *file = std::fopen(path.c_str(), "ab");
  if (file == nullptr) {
    log_line("could not record client_id in " + path +
             "; this aircraft will get a new identity next start");
    return;
  }
  const std::string block =
      "\n# Identity for this plugin installation, generated on first run.\n"
      "# The console uses it to tell connected aircraft apart. Copying it to\n"
      "# another machine makes both look like the same aircraft.\n"
      "client_id = " +
      client_id + "\n";
  const std::size_t written = std::fwrite(block.data(), 1, block.size(), file);
  const bool complete = written == block.size();
  if (std::fclose(file) != 0 || !complete) {
    log_line("could not finish recording client_id in " + path);
    return;
  }
  log_line("recorded a new client_id in " + path);
}

std::optional<std::string> env_value(const char *name) {
  const char *value = std::getenv(name);
  if (value == nullptr || *value == '\0') {
    return std::nullopt;
  }
  return std::string(value);
}

} // namespace

// Writes through a temporary and renames, so a crash or a full disk cannot
// leave the pilot with a truncated config and no way to reach a console. The
// file holds their hand-written comments and their client_id, not just our key.
bool write_config_atomically(const std::string &path,
                             const std::string &contents) {
  const std::string temp = path + ".tmp";
  std::FILE *file = std::fopen(temp.c_str(), "wb");
  if (file == nullptr) {
    return false;
  }
  const std::size_t written =
      std::fwrite(contents.data(), 1, contents.size(), file);
  const bool complete = written == contents.size();
  if (std::fclose(file) != 0 || !complete) {
    std::remove(temp.c_str());
    return false;
  }
  // POSIX renames over an existing file atomically; Windows refuses, so the
  // target goes first there and the window is accepted.
#if defined(_WIN32)
  std::remove(path.c_str());
#endif
  if (std::rename(temp.c_str(), path.c_str()) != 0) {
    std::remove(temp.c_str());
    return false;
  }
  return true;
}

// config_value reads one key out of the config text, applying the same
// last-one-wins rule the config parser does.
std::optional<std::string> config_value(const std::string &text,
                                        const std::string &key) {
  std::optional<std::string> found;
  std::size_t pos = 0;
  while (pos <= text.size()) {
    const std::size_t end = text.find('\n', pos);
    std::string line = text.substr(pos, end == std::string::npos
                                            ? std::string::npos
                                            : end - pos);
    pos = (end == std::string::npos) ? text.size() + 1 : end + 1;

    const std::size_t hash = line.find('#');
    if (hash != std::string::npos) {
      line = line.substr(0, hash);
    }
    const std::size_t equals = line.find('=');
    if (equals == std::string::npos) {
      continue;
    }
    std::string name = line.substr(0, equals);
    std::string value = line.substr(equals + 1);
    const auto trim = [](std::string &text) {
      const std::size_t first = text.find_first_not_of(" \t\r");
      const std::size_t last = text.find_last_not_of(" \t\r");
      text = (first == std::string::npos) ? std::string()
                                          : text.substr(first, last - first + 1);
    };
    trim(name);
    trim(value);
    if (name == key) {
      found = value;
    }
  }
  return found;
}

bool save_config_value(const std::string &key, const std::string &value, std::string *why) {
  if (g_config_path.empty()) {
    *why = "no config file path is known";
    return false;
  }
  const std::string updated = zoal_atc::transport::upsert_config_value(
      read_file(g_config_path).value_or(std::string()), key, value);
  if (!write_config_atomically(g_config_path, updated)) {
    *why = "could not write " + g_config_path;
    return false;
  }
  return true;
}

WebSocketEndpoint resolve_console_endpoint(const std::string &system_path) {
  WebSocketEndpoint endpoint;  // loopback default

  const std::string config_path = system_path + kConfigRelativePath;
  // Remembered so the panel can write the token back to the same file this
  // resolution read it from.
  g_config_path = config_path;
  load_call_settings(read_file(config_path).value_or(std::string()));
  const auto config_text = read_file(config_path);
  if (!config_text.has_value()) {
    // First run on this install: leave a documented file at the path that
    // reads it. It changes nothing by itself -- every key ships commented.
    write_config_template_if_missing(config_path);
  } else if (!config_text->empty()) {
    auto configured = apply_config_text(*config_text, endpoint);
    if (configured.ok) {
      endpoint = std::move(configured.endpoint);
      log_line("console config loaded from " + config_path);
    } else {
      // Keep flying against the previous endpoint rather than not at all, but
      // say plainly that the file was ignored.
      log_line("console config " + config_path + " ignored: " +
               configured.error);
    }
  }

  // Generated after the file is read so an existing identity is reused, and
  // before the env overrides so a URL override does not decide whether this
  // aircraft has one.
  if (endpoint.client_id.empty()) {
    endpoint.client_id = generate_client_id();
    append_client_id(config_path, endpoint.client_id);
  }

  if (const auto url = env_value("ZOAL_ATC_CONSOLE_URL")) {
    auto parsed = parse_websocket_url(*url);
    if (parsed.ok) {
      parsed.endpoint.auth_token = endpoint.auth_token;
      parsed.endpoint.client_id = endpoint.client_id;
      endpoint = std::move(parsed.endpoint);
      log_line("console URL overridden by ZOAL_ATC_CONSOLE_URL");
    } else {
      log_line("ZOAL_ATC_CONSOLE_URL ignored: " + parsed.error);
    }
  }
  if (const auto token = env_value("ZOAL_ATC_CONSOLE_TOKEN")) {
    endpoint.auth_token = *token;
    log_line("console token overridden by ZOAL_ATC_CONSOLE_TOKEN");
  }

  return endpoint;
}

} // namespace zoal_atc::xplane::plugin
