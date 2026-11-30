#include "sim_weather.hpp"

#include "plugin_new_flight.hpp"
#include "plugin_runtime.hpp"
#include "sim_datarefs.hpp"
#include "sim_telemetry.hpp"
#include "zoal_atc/weather/metar.hpp"

#include <XPLMNavigation.h>

#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace zoal_atc::xplane::plugin {

namespace {

double g_last_airport_check_secs = 0;
double g_last_metar_sent_secs = 0;
std::string g_airport_id;
std::string g_airport_name;
bool g_metar_retry_pending = false;
bool g_last_websocket_connected = false;

constexpr double kAirportCheckIntervalSecs = 3.0;
constexpr double kMetarIntervalSecs = 600.0;

// --- METAR worker ------------------------------------------------------------
//
// Reading the sim's real-weather file never runs on the flight loop: a
// dedicated worker reads the newest METAR and queues the frame on the async
// sink. Requests coalesce, since only the newest file ever matters.
class MetarWorker {
public:
  explicit MetarWorker(const std::string &xplane_root)
      : metar_dir_(zoal_atc::weather::metar_dir(xplane_root)),
        thread_([this] { run(); }) {}

  ~MetarWorker() { stop(); }

  void enqueue() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_) {
        return;
      }
      pending_ = true;
    }
    cv_.notify_one();
  }

  void stop() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_) {
        return;
      }
      stopping_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

private:
  void run() {
    for (;;) {
      {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return stopping_ || pending_; });
        if (stopping_) {
          return;
        }
        pending_ = false;
      }
      send_metar();
    }
  }

  void send_metar() {
    namespace wx = zoal_atc::weather;
    const auto newest = wx::newest_metar_file(metar_dir_);
    if (!newest.has_value()) {
      return;
    }
    const auto text = wx::read_file_text(*newest);
    if (!text.has_value() || text->empty()) {
      return;
    }
    if (g_transport_sink) {
      const auto frame = wx::build_metar_frame(*text);
      log_line("queue weather_metar frame bytes=" +
               std::to_string(frame.size()));
      g_transport_sink->publish_text(frame);
    }
  }

  std::string metar_dir_;
  std::mutex mutex_;
  std::condition_variable cv_;
  bool pending_ = false;
  bool stopping_ = false;
  std::thread thread_;
};

std::unique_ptr<MetarWorker> g_metar_worker;

void send_metar_now(double now_secs) {
  if (!g_metar_worker) {
    return;
  }
  g_metar_worker->enqueue();
  g_last_metar_sent_secs = now_secs;
  g_metar_retry_pending = !websocket_connected();
}

} // namespace

void start_weather(const std::string &xplane_root) {
  g_metar_worker = std::make_unique<MetarWorker>(xplane_root);
}

void stop_weather() { g_metar_worker.reset(); }

const std::string &airport_id() { return g_airport_id; }
const std::string &airport_name() { return g_airport_name; }

// resend_metar_after_websocket_reconnect re-sends the weather once the socket
// comes back, so a console that reconnects mid-flight is not left without it.
void resend_metar_after_websocket_reconnect(double now_secs) {
  const bool connected = websocket_connected();
  if (!connected) {
    // Force the first frame after reconnect even when X-Plane is paused and its
    // monotonic clock cannot make the normal rate controller due.
    force_next_telemetry_frame();
    if (g_last_websocket_connected) {
      g_metar_retry_pending = true;
    }
    g_last_websocket_connected = false;
    return;
  }

  const bool reconnected = !g_last_websocket_connected;
  g_last_websocket_connected = true;
  if (!g_metar_retry_pending) {
    return;
  }
  log_line(reconnected ? "websocket connected; re-sending METAR"
                       : "websocket ready; sending pending METAR");
  send_metar_now(now_secs);
}

// check_nearest_airport refreshes the active field from the nav database for
// telemetry, and re-sends the weather when it changes. Runs at a slow cadence off the flight
// loop (the lookup is cheap but not free).
void check_nearest_airport(double now_secs) {
  if (now_secs - g_last_airport_check_secs < kAirportCheckIntervalSecs &&
      g_last_airport_check_secs != 0) {
    return;
  }
  g_last_airport_check_secs = now_secs;

  float lat = static_cast<float>(read_d(g_datarefs.latitude));
  float lon = static_cast<float>(read_d(g_datarefs.longitude));
  const XPLMNavRef ref =
      XPLMFindNavAid(nullptr, nullptr, &lat, &lon, nullptr, xplm_Nav_Airport);
  if (ref == XPLM_NAV_NOT_FOUND) {
    return;
  }
  char id[32] = {};
  char name[256] = {};
  XPLMGetNavAidInfo(ref, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                    id, name, nullptr);
  if (id[0] == '\0' || g_airport_id == id) {
    return;
  }
  g_airport_id = id;
  g_airport_name = name;
  log_line("active airport changed to " + g_airport_id);
  note_airport_changed(monotonic_ms());
  send_metar_now(now_secs);
}

void tick_metar(double now_secs) {
  // Real weather refreshes periodically; re-send the newest METAR file on a
  // slow cadence (also sent immediately on airport change).
  if (g_metar_worker && g_last_metar_sent_secs != 0 &&
      now_secs - g_last_metar_sent_secs >= kMetarIntervalSecs) {
    g_last_metar_sent_secs = now_secs;
    g_metar_worker->enqueue();
  }
}

} // namespace zoal_atc::xplane::plugin
