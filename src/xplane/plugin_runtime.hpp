#ifndef ZOAL_ATC_XPLANE_PLUGIN_RUNTIME_HPP
#define ZOAL_ATC_XPLANE_PLUGIN_RUNTIME_HPP

#include "zoal_atc/gui/gui_bridge.hpp"
#include "zoal_atc/gui/logbook.hpp"
#include "zoal_atc/transport/async_websocket_ptt_sink.hpp"
#include "zoal_atc/transport/websocket_client.hpp"

#include <cstdint>
#include <memory>
#include <string>

// What every part of the plugin (xplane_plugin.cpp and the plugin_*.cpp,
// sim_*.cpp and atc_speech.cpp beside it) shares: the log, the clocks, this
// installation's identity and the connection to the console.
namespace zoal_atc::xplane::plugin {

// Phase 22 M1: what used to be a compile-time constant here made every plugin
// ever built claim to be the same aircraft, so two connected pilots merged into
// one flight. The console now attributes frames to the socket they arrived on
// and treats this field as advisory, but it still carries the installation's
// own identity so logs on both ends name the same aircraft.
//
// Empty until resolve_console_endpoint runs; the legacy value is the fallback
// so a frame emitted before then still reads as the single legacy flight.
extern std::string g_client_id;
std::string frame_session_id();

extern std::unique_ptr<zoal_atc::transport::WebSocketClient> g_websocket;
extern std::unique_ptr<zoal_atc::transport::AsyncWebSocketPttSink> g_transport_sink;

// The panel's and the HUD's proxy to the console. It outlives every connection
// and is safe to hand to them before the socket exists, because it is only
// ever a queue: the receiver thread feeds it, the flight loop drains it, and
// neither waits on the other.
extern zoal_atc::gui::GuiBridge g_gui_bridge;

// The radio log on disk, under the plugin folder (gui/logbook.hpp).
extern std::unique_ptr<zoal_atc::gui::Logbook> g_logbook;

// X-Plane's flight clock, which stops when the sim pauses.
std::uint64_t now_ms();
// A clock that never stops.
std::uint64_t monotonic_ms();
void log_line(const std::string &message);

bool websocket_connected();

} // namespace zoal_atc::xplane::plugin

#endif
