#include "zoal_atc/gui/logbook.hpp"

#include "zoal_atc/transport/json_util.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <sstream>
#include <system_error>
#include <utility>
#include <vector>

namespace zoal_atc::gui {

namespace {

// kRemembered is how many lines are remembered to refuse a second copy of: a
// redelivery comes within seconds, never hundreds of lines later.
constexpr std::size_t kRemembered = 512;

std::string field(const std::string &json, const char *key) {
  return transport::json_string_field(json, key).value_or("");
}

// The time a line was said, "HH:MM:SSZ", from its RFC 3339 stamp.
std::string clock_of(const std::string &at) {
  const auto t = at.find('T');
  if (t == std::string::npos || at.size() < t + 9) {
    return at;
  }
  return at.substr(t + 1, 8) + "Z";
}

// The day a line was said, "YYYY-MM-DD", from its RFC 3339 stamp.
std::string date_of(const std::string &at) {
  if (at.size() >= 10 && at[4] == '-' && at[7] == '-') {
    return at.substr(0, 10);
  }
  return "undated";
}

constexpr const char *kPlanTitle = "======== FLIGHT PLAN ========\n";
constexpr const char *kTimesTitle = "======== FLIGHT TIMES =======\n";
constexpr const char *kRule = "=============================\n";

constexpr const char *kFlightsFile = "flights.csv";

// "YYYY-MM-DDTHH:MM:SS" in UTC.
std::string utc(std::int64_t wall_ms) {
  const std::time_t seconds = static_cast<std::time_t>(wall_ms / 1000);
  std::tm parts{};
#ifdef _WIN32
  gmtime_s(&parts, &seconds);
#else
  gmtime_r(&seconds, &parts);
#endif
  char text[32] = {};
  std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%S", &parts);
  return text;
}

// "HH:MMZ", or nothing for a time that never happened.
std::string clock_minutes(std::int64_t wall_ms) {
  return wall_ms == 0 ? "" : utc(wall_ms).substr(11, 5) + "Z";
}

std::uint64_t minutes_of(std::uint64_t ms) { return (ms + 30'000) / 60'000; }

std::string whole(double value) {
  return std::to_string(static_cast<long long>(std::llround(value)));
}

// One "Name        value" line, or nothing without a value.
std::string row(const std::string &name, const std::string &value) {
  return value.empty() ? "" : name + std::string(14 - name.size(), ' ') + value + "\n";
}

// A value that cannot break a row of flights.csv apart.
std::string cell(std::string value) {
  std::replace_if(
      value.begin(), value.end(),
      [](char c) { return c == ',' || c == '"' || c == '\n' || c == '\r'; }, ' ');
  return value;
}

// A flight's log by its bare name: a hand-edited row reaches no other folder.
std::string log_file_of(const LoggedFlight &flight) {
  const std::filesystem::path name(flight.log);
  return name.extension() == ".log" && name == name.filename() ? flight.log : "";
}

// The seat a station's name ends in, as the console names it.
std::string position_of(const std::string &station) {
  std::string last = station.substr(station.find_last_of(' ') + 1);
  std::transform(last.begin(), last.end(), last.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (last == "clearance") {
    return "delivery";
  }
  return last == "centre" ? "center" : last;
}

} // namespace

FlightLog parse_flight_log(const std::string &text, const std::string &callsign) {
  FlightLog log;
  enum class Part { lines, plan, times } part = Part::lines;
  std::istringstream in(text);
  std::string line;
  std::string from;
  std::string to;
  std::string rest;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line + "\n" == kPlanTitle) {
      part = Part::plan; // the last one stands: it was amended
      from.clear();
      to.clear();
      rest.clear();
      continue;
    }
    if (line + "\n" == kTimesTitle) {
      part = Part::times;
      continue;
    }
    if (line + "\n" == kRule) {
      part = Part::lines;
      continue;
    }
    if (part == Part::plan && line.size() > 14) {
      const std::string name = line.substr(0, line.find(' '));
      const std::string value = line.substr(14);
      if (name == "From") {
        from = value;
      } else if (name == "To") {
        to = value;
      } else if (name != "Callsign") {
        rest += " \xC2\xB7 " + value;
      }
      continue;
    }
    if (part != Part::lines || line.empty()) {
      continue;
    }
    const auto close = line.find("] ");
    const auto colon = close == std::string::npos ? close : line.find(": ", close + 2);
    if (line.front() != '[' || colon == std::string::npos) {
      if (!log.lines.empty()) {
        log.lines.back().text += " " + line; // what was said ran over a line
      }
      continue;
    }
    FlightLogLine said;
    said.time = line.substr(1, close - 1);
    said.speaker = line.substr(close + 2, colon - close - 2);
    said.text = line.substr(colon + 2);
    said.pilot = said.speaker == "PILOT" || said.speaker == callsign;
    said.position = said.pilot ? "" : position_of(said.speaker);
    log.lines.push_back(std::move(said));
  }
  if (!from.empty() || !to.empty()) {
    log.plan = from + " \xE2\x86\x92 " + to + rest;
  }
  return log;
}

std::string logbook_file_name(const std::string &callsign, const std::string &at) {
  std::string safe;
  for (const char c : callsign) {
    const auto u = static_cast<unsigned char>(c);
    if (std::isalnum(u) || c == '-' || c == '_') {
      safe.push_back(static_cast<char>(std::toupper(u)));
    }
  }
  if (safe.empty()) {
    safe = "flight";
  }
  const std::string time = clock_of(at); // "HH:MM:SSZ"
  const bool timed = time.size() >= 5 && time[2] == ':';
  return safe + "-" + date_of(at) +
         (timed ? "-" + time.substr(0, 2) + time.substr(3, 2) + "Z" : "") + ".log";
}

Logbook::Logbook(std::string root) : root_(std::move(root)) {}

void Logbook::set_callsign(const std::string &callsign) {
  std::lock_guard<std::mutex> lock(callsign_mutex_);
  if (!callsign.empty()) {
    callsign_ = callsign;
  }
}

std::string Logbook::callsign() const {
  std::lock_guard<std::mutex> lock(callsign_mutex_);
  return callsign_;
}

void Logbook::set_keep(std::size_t keep) {
  std::lock_guard<std::mutex> lock(mutex_);
  keep_ = keep;
  // A smaller number takes effect now, not at the next flight.
  std::error_code error;
  if (!std::filesystem::is_directory(root_, error)) {
    return;
  }
  prune(root_);
  for (const auto &entry : std::filesystem::directory_iterator(root_, error)) {
    if (entry.is_directory(error)) {
      prune(entry.path().string());
    }
  }
  if (flights_revision_ > 0) {
    read_flights();
  }
}

std::size_t Logbook::keep() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return keep_;
}

void Logbook::set_language(const std::string &language) {
  std::lock_guard<std::mutex> lock(mutex_);
  language_ = language.empty() ? "en" : language;
}

bool Logbook::record(const std::string &payload_json) {
  const std::string text = field(payload_json, "text");
  if (text.empty()) {
    return false;
  }
  // Another aircraft's exchange on the frequency is no part of this flight's log.
  if (transport::json_bool_field(payload_json, "overheard").value_or(false)) {
    return false;
  }
  const std::string kind = field(payload_json, "kind");
  const std::string at = field(payload_json, "at");
  const std::string english = field(payload_json, "english");
  const std::string spoken_by = field(payload_json, "spokenBy");
  const std::string station = field(payload_json, "station");

  std::lock_guard<std::mutex> lock(mutex_);
  const std::string key = at + "|" + kind + "|" + spoken_by + "|" + text;
  if (written_.count(key) > 0) {
    return true;
  }
  written_.insert(key);
  written_order_.push_back(key);
  if (written_order_.size() > kRemembered) {
    written_.erase(written_order_.front());
    written_order_.pop_front();
  }

  // Who said it: the pilot by their callsign, a controller by its position.
  std::string speaker;
  if (kind == "pilot") {
    const std::string own = callsign();
    speaker = !spoken_by.empty() ? spoken_by : (!own.empty() ? own : "PILOT");
  } else {
    speaker = !station.empty() ? station : (!spoken_by.empty() ? spoken_by : "ATC");
  }
  const std::string prefix = "[" + clock_of(at) + "] " + speaker + ": ";
  const std::string file = flight_file(at);

  bool ok = append(root_, file, prefix + (english.empty() ? text : english));
  if (language_ != "en") {
    ok = append(root_ + "/" + language_, file, prefix + text) && ok;
  }
  return ok;
}

bool Logbook::record_plan(const std::string &payload_json) {
  if (!transport::json_bool_field(payload_json, "hasPlan").value_or(false)) {
    return false;
  }
  const double cruise = transport::json_number_field(payload_json, "cruiseAltFt").value_or(0.0);
  const std::string plan = kPlanTitle + row("Callsign", field(payload_json, "callsign")) +
                           row("Aircraft", field(payload_json, "aircraftIcao")) +
                           row("From", field(payload_json, "origin")) +
                           row("To", field(payload_json, "destination")) +
                           row("Cruise", cruise > 0.0 ? whole(cruise) + " ft" : "") +
                           row("Route", field(payload_json, "route")) + kRule;
  std::lock_guard<std::mutex> lock(mutex_);
  plan_ = plan;
  return true;
}

bool Logbook::record_flight(const telemetry::FlightRecord &flight) {
  const std::string out = utc(flight.out_ms);
  const std::string block = format_hours(minutes_of(flight.block_ms));
  const std::string air = format_hours(minutes_of(flight.air_ms));
  const std::string night = format_hours(minutes_of(flight.night_ms));

  std::lock_guard<std::mutex> lock(mutex_);
  const std::string file = flight_file(out);
  std::error_code error;
  std::filesystem::create_directories(root_, error);
  const std::filesystem::path flights = std::filesystem::path(root_) / kFlightsFile;
  const bool fresh = !std::filesystem::exists(flights, error);
  bool ok = false;
  {
    std::ofstream csv(flights, std::ios::app | std::ios::binary);
    if (fresh) {
      csv << kFlightsColumns;
    }
    csv << date_of(out) << ',' << cell(callsign()) << ',' << cell(flight.aircraft_type) << ','
        << cell(flight.registration) << ',' << cell(flight.from) << ',' << cell(flight.to) << ','
        << clock_minutes(flight.out_ms) << ',' << clock_minutes(flight.off_ms) << ','
        << clock_minutes(flight.on_ms) << ',' << clock_minutes(flight.in_ms) << ',' << block << ','
        << air << ',' << night << ',' << flight.day_landings << ',' << flight.night_landings << ','
        << whole(flight.distance_nm) << ',' << whole(flight.fuel_used_kg) << ','
        << whole(flight.max_altitude_ft) << ',' << file << '\n';
    csv.flush();
    ok = csv.good();
  }
  read_flights();
  std::uint64_t total_minutes = 0;
  for (const LoggedFlight &logged : flights_) {
    total_minutes += logged.block_minutes;
  }

  const std::string times =
      kTimesTitle + row("Aircraft", flight.aircraft_type) +
      row("Registration", flight.registration) + row("From", flight.from) + row("To", flight.to) +
      row("Out", clock_minutes(flight.out_ms)) + row("Off", clock_minutes(flight.off_ms)) +
      row("On", clock_minutes(flight.on_ms)) + row("In", clock_minutes(flight.in_ms)) +
      row("Block", block) + row("Air", air) + row("Night", night) +
      row("Landings", std::to_string(flight.day_landings) + " day, " +
                          std::to_string(flight.night_landings) + " night") +
      row("Distance", whole(flight.distance_nm) + " nm") +
      row("Fuel used", format_fuel(flight.fuel_used_kg, fuel_in_lb_)) +
      row("Max altitude", whole(flight.max_altitude_ft) + " ft") +
      row("Total", format_hours(total_minutes) + " in " + std::to_string(flights_.size()) +
                       (flights_.size() == 1 ? " flight" : " flights")) +
      "=============================";
  ok = append(root_, file, times) && ok;
  if (language_ != "en") {
    ok = append(root_ + "/" + language_, file, times) && ok;
  }
  // That plan is flown. The next flight's is fetched anew, even if the same.
  plan_.clear();
  headed_.clear();
  file_.clear();
  return ok;
}

void Logbook::read_flights() {
  std::ifstream in(std::filesystem::path(root_) / kFlightsFile, std::ios::binary);
  flights_ = parse_flights(
      std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
  for (LoggedFlight &flight : flights_) {
    std::error_code error;
    flight.log_kept =
        !log_file_of(flight).empty() &&
        std::filesystem::exists(std::filesystem::path(root_) / log_file_of(flight), error);
  }
  ++flights_revision_;
}

void Logbook::set_fuel_in_lb(bool in_lb) {
  std::lock_guard<std::mutex> lock(mutex_);
  fuel_in_lb_ = in_lb;
}

std::optional<FlightLog> Logbook::read_log(const LoggedFlight &flight) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const std::string file = log_file_of(flight);
  if (file.empty()) {
    return std::nullopt;
  }
  const std::filesystem::path root(root_);
  for (const auto &path : {root / language_ / file, root / file}) {
    std::ifstream in(path, std::ios::binary);
    if (in) {
      return parse_flight_log(
          std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()),
          flight.callsign);
    }
  }
  return std::nullopt;
}

std::vector<LoggedFlight> Logbook::flights() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (flights_revision_ == 0) {
    read_flights();
  }
  return flights_;
}

std::uint64_t Logbook::flights_revision() const { return flights_revision_.load(); }

void Logbook::end_flight() {
  std::lock_guard<std::mutex> lock(mutex_);
  headed_.clear();
  file_.clear();
}

const std::string &Logbook::flight_file(const std::string &at) {
  if (file_.empty()) {
    file_ = logbook_file_name(callsign(), at);
  }
  return file_;
}

std::size_t Logbook::remove_daily_logs() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::error_code error;
  std::vector<std::filesystem::path> dirs{root_};
  for (const auto &entry : std::filesystem::directory_iterator(root_, error)) {
    if (entry.is_directory(error)) {
      dirs.push_back(entry.path());
    }
  }
  static const std::regex daily("[A-Za-z0-9_-]+-[0-9]{4}-[0-9]{2}-[0-9]{2}\\.log");
  std::vector<std::filesystem::path> old;
  for (const auto &dir : dirs) {
    for (const auto &entry : std::filesystem::directory_iterator(dir, error)) {
      if (entry.is_regular_file(error) &&
          std::regex_match(entry.path().filename().string(), daily)) {
        old.push_back(entry.path());
      }
    }
  }
  std::size_t removed = 0;
  for (const auto &path : old) {
    removed += std::filesystem::remove(path, error) ? 1U : 0U;
  }
  return removed;
}

bool Logbook::append(const std::string &dir, const std::string &file, const std::string &line) {
  std::error_code error;
  std::filesystem::create_directories(dir, error);
  const std::filesystem::path path = std::filesystem::path(dir) / file;
  const bool fresh = !std::filesystem::exists(path, error);
  std::string &headed = headed_[path.string()];
  const bool with_plan = !plan_.empty() && headed != plan_;
  {
    std::ofstream out(path, std::ios::app | std::ios::binary);
    if (!out) {
      return false;
    }
    if (with_plan) {
      out << (fresh ? "" : "\n") << plan_;
      headed = plan_;
    }
    out << line << '\n';
  }
  if (fresh) {
    prune(dir);
    if (flights_revision_ > 0) {
      read_flights(); // a log came, and an old one may have gone
    }
  }
  return true;
}

// prune keeps the newest keep_ logs in a folder: newest by when they were last
// written, so the flight being flown is never the one removed.
void Logbook::prune(const std::string &dir) const {
  if (keep_ == 0) {
    return;
  }
  std::error_code error;
  std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> logs;
  for (const auto &entry : std::filesystem::directory_iterator(dir, error)) {
    if (entry.is_regular_file(error) && entry.path().extension() == ".log") {
      logs.emplace_back(entry.last_write_time(error), entry.path());
    }
  }
  if (logs.size() <= keep_) {
    return;
  }
  std::sort(logs.begin(), logs.end(),
            [](const auto &a, const auto &b) { return a.first > b.first; });
  for (std::size_t i = keep_; i < logs.size(); ++i) {
    std::filesystem::remove(logs[i].second, error);
  }
}

} // namespace zoal_atc::gui
