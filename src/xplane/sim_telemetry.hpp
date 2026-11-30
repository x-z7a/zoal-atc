#ifndef ZOAL_ATC_XPLANE_SIM_TELEMETRY_HPP
#define ZOAL_ATC_XPLANE_SIM_TELEMETRY_HPP

#include "zoal_atc/telemetry/telemetry_frame.hpp"

// The telemetry stream to the console, at the rate the console commands, and
// the one-off queries and radio tunes it sends. The receiver thread queues;
// the flight loop samples and services.
namespace zoal_atc::xplane::plugin {

// Receiver thread.
void apply_telemetry_control(const zoal_atc::telemetry::TelemetryControl &control);
// Drops a commanded rate, so sampling reverts to the local policy (P2-M4).
void reset_telemetry_rate();
void queue_telemetry_query(zoal_atc::telemetry::TelemetryQuery query);
void queue_radio_tune(zoal_atc::telemetry::RadioTuneCommand command);

// Main thread.
void sample_and_send_telemetry(double now_secs);
void process_pending_queries();
void process_pending_radio_tunes();
// Sends the next frame whether or not it is due.
void force_next_telemetry_frame();

} // namespace zoal_atc::xplane::plugin

#endif
