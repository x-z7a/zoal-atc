#ifndef ZOAL_ATC_TRANSPORT_WEBSOCKET_CLIENT_HPP
#define ZOAL_ATC_TRANSPORT_WEBSOCKET_CLIENT_HPP

#include "zoal_atc/transport/reconnect_gate.hpp"

#include <atomic>
#include <cstdint>
#include <cstddef>
#include <mutex>
#include <string>
#include <vector>
#include <string_view>
#include <utility>

namespace zoal_atc::transport {

using SocketHandle = intptr_t;

struct WebSocketEndpoint {
  // The hosted console, because that is where an unconfigured plugin has to
  // land. We host the console and ship only the plugin, so the pilot who
  // downloads a release is not running a console of their own — a loopback
  // default would dial a port nothing is listening on, and the panel's URL is
  // read-only, so their only way out would be hand-editing the config file the
  // panel exists to spare them. Developers running a console locally are the
  // ones who override now: `url = ws://127.0.0.1:8765/plugin` in
  // Output/preferences/zoal_atc.cfg, or ZOAL_ATC_CONSOLE_URL.
  std::string host = "atc.zoal.app";
  std::uint16_t port = 80;
  std::string path = "/plugin";
  // Sent as `Authorization: Bearer <token>` on the upgrade when non-empty.
  // Empty means a console that asks for no shared secret.
  std::string auth_token;
  // Stable identity for this plugin installation, generated on first run and
  // persisted in the config file (phase22 M1). It identifies the airframe, not
  // the flight — the analogue of a Mode S address rather than a callsign — and
  // is what lets the console tell two connected aircraft apart. Empty means a
  // pre-handshake plugin, which the console treats as the single legacy flight.
  std::string client_id;
  // SimBrief pilot ID, so the console can fetch this aircraft's OFP itself.
  // A pilot flying against someone else's console has no UI to type it into
  // (phase22 M11); empty simply means no flight plan, which the arrival chain
  // already tolerates.
  std::string simbrief_id;
  // Capabilities this client declares in its hello beyond the shipped
  // protocol: "local_stt" when it transcribes push-to-talk itself. Each is a
  // plain token, character-fenced like client_id.
  std::vector<std::string> capabilities;
  // The language the pilot chose to be answered in, an ISO 639-1 code from
  // reply_language(): "en", "es", "fr" or "it". Sent on the hello where it is not
  // English, so a console that predates it is spoken to exactly as before.
  // Only replies change: push-to-talk and typing stay English.
  std::string language = "en";
};

// reply_language is a language this plugin can be answered in, from what a
// config or the panel wrote: "es" for "es", "ES" or "es-MX". Anything else is
// English.
std::string reply_language(const std::string &code);

struct WebSocketStatus {
  bool ok = true;
  std::string message;

  static WebSocketStatus success() { return {true, {}}; }
  static WebSocketStatus failure(std::string reason) {
    return {false, std::move(reason)};
  }
};

class TextMessageSink {
public:
  virtual ~TextMessageSink() = default;

  virtual WebSocketStatus send_text(std::string_view payload) = 0;
};

class WebSocketClient : public TextMessageSink {
public:
  explicit WebSocketClient(WebSocketEndpoint endpoint = {});
  ~WebSocketClient();

  WebSocketClient(const WebSocketClient &) = delete;
  WebSocketClient &operator=(const WebSocketClient &) = delete;

  WebSocketStatus connect();
  void close();

  // Swaps the bearer token and drops the connection so the next re-dial carries
  // it. Both halves have to happen under one lock: a token changed while the
  // old socket lived would sit unused until something else disconnected, and
  // the pilot would be told a bad credential was saved and working.
  //
  // The reconnect itself is the receiver loop's job - it already re-dials
  // whatever it finds here.
  void reauthenticate(std::string token);
  // relanguage changes the language sent on the hello and re-dials, so the
  // console learns it on the next connection. Saving the language already
  // set keeps the connection.
  void relanguage(std::string language);
  // add_capability declares one more capability on the hello and re-dials, for
  // a feature that became available after the connection was made (traffic
  // once the pilot picks a CSL folder). One already declared keeps the
  // connection.
  void add_capability(std::string capability);

  // The token currently in use, for a panel that offers to change it.
  [[nodiscard]] std::string auth_token() const;

  // Deliberately lock-free. The flight loop asks this every frame, and the lock
  // it used to take is held across a blocking dial — so with the console away,
  // X-Plane's frame loop stalled for as long as the OS took to give up on the
  // connect. Reported as "massive lag" in flight on 2026-08-17.
  [[nodiscard]] bool connected() const {
    return connected_.load(std::memory_order_acquire);
  }
  // Counts successful connects. A socket that drops and is re-dialled between
  // two looks at connected() still reads as up both times, but it is a new
  // connection: the console has forgotten everything the old one asked for.
  // Comparing this is how a caller tells the difference.
  [[nodiscard]] std::uint64_t connection_generation() const {
    return generation_.load(std::memory_order_acquire);
  }
  WebSocketStatus send_text(std::string_view payload) override;
  [[nodiscard]] WebSocketStatus receive_text(std::string &payload);

private:
  [[nodiscard]] WebSocketStatus connect_locked();
  [[nodiscard]] WebSocketStatus recv_exact(std::uint8_t *data,
                                           std::size_t size);
  [[nodiscard]] WebSocketStatus send_all_locked(const std::uint8_t *data,
                                                std::size_t size);
  [[nodiscard]] WebSocketStatus send_text_locked(std::string_view payload);
  // Introduces this installation to the console as the first frame of every
  // connection, so a reconnect re-attributes the socket too (phase22 M1).
  [[nodiscard]] WebSocketStatus send_hello_locked();
  [[nodiscard]] WebSocketStatus send_handshake_locked();
  [[nodiscard]] WebSocketStatus read_handshake_response_locked();
  void close_locked();

  WebSocketEndpoint endpoint_;
  mutable std::mutex mutex_;
  SocketHandle socket_ = -1;
  // The socket the reply thread is blocked reading, and one closed while it
  // was. A socket being read is shut down rather than closed, and the reader
  // closes it when its read returns. Closing it under the reader freed its
  // number for the very next dial, and the reader, waking on the dead socket,
  // found that number current and closed the new connection instead: on
  // 10 November into Sydney the redial was shut a second after it opened, and
  // the console was dialled twice. Both guarded by mutex_.
  SocketHandle reading_ = -1;
  SocketHandle retired_ = -1;
  // Atomic so connected() can answer without the lock; every write still happens
  // under mutex_.
  std::atomic<bool> connected_{false};
  std::atomic<std::uint64_t> generation_{0};
  // Paces re-dialling. Guarded by mutex_, like the socket it protects.
  ReconnectGate reconnect_gate_;
};

} // namespace zoal_atc::transport

#endif // ZOAL_ATC_TRANSPORT_WEBSOCKET_CLIENT_HPP
