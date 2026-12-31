#ifndef ZOAL_ATC_GUI_LOGBOOK_HPP
#define ZOAL_ATC_GUI_LOGBOOK_HPP

#include "zoal_atc/gui/flight_stats.hpp"
#include "zoal_atc/telemetry/flight_timer.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace zoal_atc::gui {

// FlightLog is one flight's radio log, read back.
struct FlightLogLine {
  std::string time;     // "HH:MM:SSZ"
  std::string speaker;  // a callsign, or the station's name
  std::string position; // the station's seat ("tower", ...); empty when unknown
  std::string text;
  bool pilot = false;
};
struct FlightLog {
  std::string plan; // the filed plan on one line; empty without one
  std::vector<FlightLogLine> lines;
};

// parse_flight_log reads a log this plugin wrote, for the flight of callsign.
FlightLog parse_flight_log(const std::string &text, const std::string &callsign);

// Logbook keeps a flight's own conversation with ATC on the pilot's own disk,
// under the plugin folder:
//
//   logbook/<callsign>-<date>-<time>.log   in English, always
//   logbook/<language>/<callsign>-<date>-<time>.log
//                                          as the pilot heard it, where they
//                                          chose a language other than English
//
// A line is what the console pushes as comm_log: the pilot's own calls and
// what controllers say to them. Overheard lines, other aircraft's exchanges on
// the frequency, are not kept; only the panel and the HUD show those.
// Its English is the line's "english" where the pilot heard another language,
// and its text where they did not; a line with no English beside it — the
// open lookup tier, a typed call — is written in the English file as said.
//
// A flight's lines stand under the plan filed for it and end with its times. The
// plan is written with the flight's first line, so a plan loaded and never flown
// leaves no file. flights.csv, beside the logs, has a row for every flight.
//
// Only the newest files are kept in each folder: keep, 20 unless the pilot
// changed it in Settings. Zero keeps every file, and flights.csv is always kept. A file is one
// flight, so there may be several a day.
class Logbook {
public:
  static constexpr std::size_t kDefaultKeep = 20;

  explicit Logbook(std::string root);

  // set_callsign is the flight's callsign as the simulator reports it, which
  // names the file. Until one is known the file is "flight-<date>.log".
  void set_callsign(const std::string &callsign);

  // set_keep is how many files each folder keeps; zero keeps all of them.
  void set_keep(std::size_t keep);
  std::size_t keep() const;

  // set_language is the language the pilot hears, an ISO 639-1 code: the
  // folder their own words are kept in.
  void set_language(const std::string &language);

  // record writes one comm_log payload. A line already written — the console
  // delivers at least once — is not written twice. Returns false when the
  // payload is not a line, was overheard, or could not be written.
  bool record(const std::string &payload_json);

  // record_plan takes one flight_plan payload as the plan of the flight that
  // follows. Returns false when it holds no plan.
  bool record_plan(const std::string &payload_json);

  // end_flight closes the log: the next line starts another file. The plan stays,
  // for a flight that never left was only being set up.
  void end_flight();

  // record_flight writes a flight's times under its last line, and its row in
  // flights.csv, and closes its log. Returns false when either could not be written.
  bool record_flight(const telemetry::FlightRecord &flight);

  // remove_daily_logs deletes the logs of before there was one for each flight,
  // told by their name: "<callsign>-<date>.log". Returns how many went.
  std::size_t remove_daily_logs();

  // flights is every row of flights.csv, as of the last flight written, and
  // flights_revision a number that changes when it does.
  std::vector<LoggedFlight> flights();
  std::uint64_t flights_revision() const;

  // set_fuel_in_lb writes the logs' fuel in pounds. flights.csv is always in kg.
  void set_fuel_in_lb(bool in_lb);

  // read_log is a flight's radio log as the pilot heard it, or in English where
  // only that is kept; nullopt when it is gone.
  std::optional<FlightLog> read_log(const LoggedFlight &flight) const;

  const std::string &root() const { return root_; }

private:
  // Writes a line, under the plan when this flight's log does not have it yet.
  bool append(const std::string &dir, const std::string &file, const std::string &line);
  // The log of the flight now flown, named by its first line.
  const std::string &flight_file(const std::string &at);
  void prune(const std::string &dir) const;
  void read_flights();

  [[nodiscard]] std::string callsign() const;

  std::string root_;
  mutable std::mutex mutex_;
  // The callsign under a lock of its own, and the revision atomic: the flight
  // loop sets one and reads the other, and must not wait behind mutex_ while
  // another thread holds it to write a log to disk.
  mutable std::mutex callsign_mutex_;
  std::string callsign_;
  std::string language_ = "en";
  bool fuel_in_lb_ = false;
  std::string plan_; // the filed plan as it is written; empty without one
  std::string file_; // the flight's log; empty until its first line
  // The plan each of the flight's files was last given.
  std::unordered_map<std::string, std::string> headed_;
  std::vector<LoggedFlight> flights_;
  std::atomic<std::uint64_t> flights_revision_{0}; // zero until flights.csv is read
  std::size_t keep_ = kDefaultKeep;
  std::unordered_set<std::string> written_;
  std::deque<std::string> written_order_;
};

// logbook_file_name is "<callsign>-<date>-<HHMM>Z.log" for the moment a flight's
// log began, an RFC 3339 stamp in UTC, with anything a file system
// would refuse taken out of the callsign; "flight" when there is none.
std::string logbook_file_name(const std::string &callsign, const std::string &at);

} // namespace zoal_atc::gui

#endif // ZOAL_ATC_GUI_LOGBOOK_HPP
