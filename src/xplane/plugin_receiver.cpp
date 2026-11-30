#include "plugin_receiver.hpp"

#include "atc_speech.hpp"
#include "plugin_models.hpp"
#include "plugin_runtime.hpp"
#include "sim_telemetry.hpp"
#include "taxi_lights.hpp"
#include "traffic_layer.hpp"

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <utility>

namespace zoal_atc::xplane::plugin {

namespace {

std::atomic_bool g_reply_receiver_stopping{false};
std::thread g_reply_receiver_thread;

void reply_receiver_loop() {
  // The last failure reported, so a console that stays away fills Log.txt with
  // one line rather than one per second. A *changed* reason is still news --
  // "connection refused" becoming "401" is the difference between a console
  // that is down and a token that is wrong.
  std::string last_failure;
  while (!g_reply_receiver_stopping.load()) {
    if (!g_websocket) {
      break;
    }
    std::string payload;
    const auto status = g_websocket->receive_text(payload);
    if (g_reply_receiver_stopping.load()) {
      break;
    }
    if (!status.ok) {
      if (status.message != last_failure) {
        last_failure = status.message;
        log_line("websocket receive failed: " + status.message);
      }
      // Connection lost: drop any console-commanded rate so sampling reverts to
      // the local policy until the console reconnects and re-commands (P2-M4).
      reset_telemetry_rate();
      // Settle whatever the panel was waiting on rather than leave it spinning
      // on a link that is gone.
      g_gui_bridge.set_connected(false, monotonic_ms());
      zoal_atc::xplane::traffic_layer::disconnected();
      std::this_thread::sleep_for(std::chrono::seconds(1));
      continue;
    }
    // A frame arriving is the only evidence this thread gets that the socket is
    // up; receive_text reconnects underneath us.
    if (!last_failure.empty()) {
      log_line("websocket reconnected");
      last_failure.clear();
    }
    // Connected is not decided here. This thread only hears the socket when
    // the console speaks, and after a reconnect the console may have nothing
    // to say until it is asked -- which the panel would not do while it
    // believed the socket was down. sync_gui_connection reads the socket.
    // GUI frames are queued, never delivered from here: the panel and the HUD
    // are drawn on the main thread and this is not it.
    if (g_gui_bridge.on_socket_frame(payload, monotonic_ms())) {
      continue;
    }
    if (zoal_atc::xplane::traffic_layer::offer_frame(payload)) {
      continue;
    }
    if (zoal_atc::xplane::taxi_lights::offer_frame(payload)) {
      continue;
    }
    if (auto context = zoal_atc::stt::parse_stt_context(payload)) {
      g_stt_prompt.set(std::move(*context));
      continue;
    }
    if (offer_atc_reply_frame(payload)) {
      continue;
    }
    // Console-commanded sampling profile/rate (P2-M4): apply it to the controller
    // so the flight loop samples at the commanded interval.
    auto control = zoal_atc::telemetry::parse_telemetry_control(payload);
    if (control.valid) {
      apply_telemetry_control(control);
      log_line("telemetry_control: profile=" + control.profile);
      continue;
    }
    // Console one-off pull query (P2-M4 T4): enqueue for the flight loop to
    // service on the main thread (dataref reads are main-thread-only).
    auto query = zoal_atc::telemetry::parse_telemetry_query(payload);
    if (query.valid) {
      queue_telemetry_query(std::move(query));
      continue;
    }
    auto radio_tune = zoal_atc::telemetry::parse_radio_tune_command(payload);
    if (radio_tune.valid) {
      queue_radio_tune(std::move(radio_tune));
      continue;
    }
  }
}

} // namespace

void start_reply_receiver() {
  g_reply_receiver_stopping.store(false);
  g_reply_receiver_thread = std::thread(reply_receiver_loop);
}

void stop_reply_receiver() {
  g_reply_receiver_stopping.store(true);
  if (g_websocket) {
    g_websocket->close();
  }
  if (g_reply_receiver_thread.joinable()) {
    g_reply_receiver_thread.join();
  }
  clear_reply_queue();
}

} // namespace zoal_atc::xplane::plugin
