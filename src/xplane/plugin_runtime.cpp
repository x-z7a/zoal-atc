#include "plugin_runtime.hpp"

#include <XPLMProcessing.h>
#include <XPLMUtilities.h>

#include <chrono>

namespace zoal_atc::xplane::plugin {

namespace {
constexpr const char *kLogPrefix = "[zoal-atc] ";
} // namespace

std::string g_client_id;

std::string frame_session_id() {
  return g_client_id.empty() ? std::string("xplane-user") : g_client_id;
}

std::unique_ptr<zoal_atc::transport::WebSocketClient> g_websocket;
std::unique_ptr<zoal_atc::transport::AsyncWebSocketPttSink> g_transport_sink;
zoal_atc::gui::GuiBridge g_gui_bridge;
std::unique_ptr<zoal_atc::gui::Logbook> g_logbook;

std::uint64_t now_ms() {
  return static_cast<std::uint64_t>(XPLMGetElapsedTime() * 1000.0f);
}

std::uint64_t monotonic_ms() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

void log_line(const std::string &message) {
  XPLMDebugString((std::string(kLogPrefix) + message + "\n").c_str());
}

bool websocket_connected() {
  return g_websocket && g_websocket->connected();
}

} // namespace zoal_atc::xplane::plugin
