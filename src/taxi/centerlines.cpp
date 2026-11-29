#include "zoal_atc/taxi/centerlines.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <unordered_map>

namespace zoal_atc::taxi {

namespace {

constexpr double kRadius = 6371008.8;
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;
// Pieces a Bézier stretch between two nodes is followed in.
constexpr int kCurvePieces = 8;
constexpr double kCellM = 25.0;

struct Node {
  double lat = 0.0;
  double lon = 0.0;
  bool has_control = false;
  double clat = 0.0;
  double clon = 0.0;
  bool centerline = false;
};

bool is_header(const std::string &code) { return code == "1" || code == "16" || code == "17"; }

bool same_icao(const std::string &a, const std::string &b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (std::toupper(static_cast<unsigned char>(a[i])) !=
        std::toupper(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

struct LL {
  double lat;
  double lon;
};

LL bezier(const LL &p0, const LL &p1, const LL &p2, const LL &p3, double t) {
  const double u = 1.0 - t;
  const double a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
  return {a * p0.lat + b * p1.lat + c * p2.lat + d * p3.lat,
          a * p0.lon + b * p1.lon + c * p2.lon + d * p3.lon};
}

// The stretch from a to b: straight, or a curve when either end is a Bézier
// node. A node's control point steers the curve leaving it; the curve
// arriving at it is steered by the control point mirrored through the node.
void emit(const Node &a, const Node &b, Centerlines &out) {
  if (!a.centerline) return;
  const LL p0{a.lat, a.lon};
  const LL p3{b.lat, b.lon};
  if (!a.has_control && !b.has_control) {
    out.segments.push_back({p0.lat, p0.lon, p3.lat, p3.lon});
    return;
  }
  const LL p1 = a.has_control ? LL{a.clat, a.clon} : p0;
  const LL p2 = b.has_control ? LL{2 * b.lat - b.clat, 2 * b.lon - b.clon} : p3;
  LL prev = p0;
  for (int i = 1; i <= kCurvePieces; ++i) {
    const LL next = bezier(p0, p1, p2, p3, static_cast<double>(i) / kCurvePieces);
    out.segments.push_back({prev.lat, prev.lon, next.lat, next.lon});
    prev = next;
  }
}

void close_chain(std::vector<Node> &chain, bool loop, Centerlines &out) {
  for (std::size_t i = 0; i + 1 < chain.size(); ++i) {
    emit(chain[i], chain[i + 1], out);
  }
  if (loop && chain.size() > 2) {
    emit(chain.back(), chain.front(), out);
  }
  chain.clear();
}

// Metres east and north of an origin.
struct Local {
  double lat0;
  double lon0;
  double cos0;
  void to(double lat, double lon, double &x, double &y) const {
    x = (lon - lon0) * kDeg * kRadius * cos0;
    y = (lat - lat0) * kDeg * kRadius;
  }
  void from(double x, double y, double &lat, double &lon) const {
    lat = lat0 + y / kRadius / kDeg;
    lon = lon0 + x / (kRadius * cos0) / kDeg;
  }
};

struct Seg {
  double ax, ay, bx, by;
};

std::int64_t cell_key(int i, int j) {
  return (static_cast<std::int64_t>(i) << 32) ^ static_cast<std::uint32_t>(j);
}

// Douglas-Peucker over local metres: the points a line keeps to stay within
// tolerance of all of it. A point with a hold short is always kept.
void simplify(const std::vector<double> &x, const std::vector<double> &y,
              const std::vector<RoutePoint> &points, std::size_t first, std::size_t last,
              double tolerance, std::vector<bool> &keep) {
  if (last <= first + 1) return;
  const double dx = x[last] - x[first], dy = y[last] - y[first];
  const double len = std::hypot(dx, dy);
  double worst = -1.0;
  std::size_t at = first;
  for (std::size_t i = first + 1; i < last; ++i) {
    double d = len < 1e-9 ? std::hypot(x[i] - x[first], y[i] - y[first])
                          : std::fabs((x[i] - x[first]) * dy - (y[i] - y[first]) * dx) / len;
    if (!points[i].hold_short.empty()) d = tolerance * 2 + 1;
    if (d > worst) {
      worst = d;
      at = i;
    }
  }
  if (worst > tolerance) {
    keep[at] = true;
    simplify(x, y, points, first, at, tolerance, keep);
    simplify(x, y, points, at, last, tolerance, keep);
  }
}

} // namespace

bool is_centerline_code(int code) {
  switch (code) {
  case 1: case 7: case 10: case 11:
  case 51: case 57: case 60: case 61:
  case 101: case 105:
    return true;
  default:
    return false;
  }
}

Centerlines parse_centerlines(std::istream &apt_dat, const std::string &icao) {
  Centerlines out;
  std::vector<Node> chain;
  bool inside = false;
  std::string line;
  while (std::getline(apt_dat, line)) {
    std::istringstream fields(line);
    std::string code;
    if (!(fields >> code)) continue;
    if (is_header(code)) {
      if (inside) break;
      std::string f;
      for (int i = 0; i < 4 && (fields >> f); ++i) {
      }
      inside = !f.empty() && same_icao(f, icao);
      continue;
    }
    if (!inside) continue;
    if (code == "110" || code == "120" || code == "130") {
      close_chain(chain, false, out);
      continue;
    }
    if (code.size() != 3 || code[0] != '1' || code[1] != '1' || code[2] < '1' || code[2] > '6') {
      continue;
    }
    Node node;
    if (!(fields >> node.lat >> node.lon)) continue;
    const bool curved = code == "112" || code == "114" || code == "116";
    if (curved) {
      if (!(fields >> node.clat >> node.clon)) continue;
      node.has_control = true;
    }
    int attr = 0;
    while (fields >> attr) {
      if (is_centerline_code(attr)) node.centerline = true;
    }
    chain.push_back(node);
    if (code == "113" || code == "114") {
      close_chain(chain, true, out);
    } else if (code == "115" || code == "116") {
      close_chain(chain, false, out);
    }
  }
  close_chain(chain, false, out);
  return out;
}

std::vector<RoutePoint> snap_to_centerlines(const std::vector<RoutePoint> &route,
                                            const Centerlines &lines, SnapOptions options) {
  if (route.size() < 2 || lines.empty()) return route;
  const Local local{route.front().lat_deg, route.front().lon_deg,
                    std::cos(route.front().lat_deg * kDeg)};

  // The centrelines near the route, filed in a grid.
  std::vector<Seg> segs;
  segs.reserve(lines.segments.size());
  std::unordered_map<std::int64_t, std::vector<std::size_t>> grid;
  for (const auto &s : lines.segments) {
    Seg g{};
    local.to(s.lat1_deg, s.lon1_deg, g.ax, g.ay);
    local.to(s.lat2_deg, s.lon2_deg, g.bx, g.by);
    // Nothing at an airport is farther than this from its own route.
    if (std::fabs(g.ax) > 20000 || std::fabs(g.ay) > 20000) continue;
    const std::size_t index = segs.size();
    segs.push_back(g);
    const int i0 = static_cast<int>(std::floor(std::min(g.ax, g.bx) / kCellM));
    const int i1 = static_cast<int>(std::floor(std::max(g.ax, g.bx) / kCellM));
    const int j0 = static_cast<int>(std::floor(std::min(g.ay, g.by) / kCellM));
    const int j1 = static_cast<int>(std::floor(std::max(g.ay, g.by) / kCellM));
    for (int i = i0; i <= i1; ++i) {
      for (int j = j0; j <= j1; ++j) grid[cell_key(i, j)].push_back(index);
    }
  }
  const int reach = static_cast<int>(std::ceil(options.max_offset_m / kCellM));
  const double min_cos = std::cos(options.max_angle_deg * kDeg);

  // Nearest centreline point to (x, y) running along one of the directions,
  // within max_offset_m.
  auto nearest = [&](double x, double y, const std::vector<std::pair<double, double>> &dirs,
                     double &out_x, double &out_y) {
    double best = options.max_offset_m;
    bool found = false;
    const int ci = static_cast<int>(std::floor(x / kCellM));
    const int cj = static_cast<int>(std::floor(y / kCellM));
    for (int i = ci - reach; i <= ci + reach; ++i) {
      for (int j = cj - reach; j <= cj + reach; ++j) {
        auto cell = grid.find(cell_key(i, j));
        if (cell == grid.end()) continue;
        for (const auto index : cell->second) {
          const Seg &g = segs[index];
          const double dx = g.bx - g.ax, dy = g.by - g.ay;
          const double len = std::hypot(dx, dy);
          if (len < 1e-6) continue;
          bool along = false;
          for (const auto &[ux, uy] : dirs) {
            if (std::fabs((dx * ux + dy * uy) / len) >= min_cos) along = true;
          }
          if (!along) continue;
          double t = ((x - g.ax) * dx + (y - g.ay) * dy) / (len * len);
          t = std::clamp(t, 0.0, 1.0);
          const double px = g.ax + t * dx, py = g.ay + t * dy;
          const double d = std::hypot(x - px, y - py);
          if (d <= best) {
            best = d;
            out_x = px;
            out_y = py;
            found = true;
          }
        }
      }
    }
    return found;
  };

  std::vector<double> xs(route.size()), ys(route.size());
  for (std::size_t i = 0; i < route.size(); ++i) local.to(route[i].lat_deg, route[i].lon_deg, xs[i], ys[i]);
  auto unit = [&](std::size_t a, std::size_t b) {
    const double dx = xs[b] - xs[a], dy = ys[b] - ys[a];
    const double len = std::hypot(dx, dy);
    return len < 1e-6 ? std::pair<double, double>{0.0, 0.0} : std::pair<double, double>{dx / len, dy / len};
  };

  std::vector<RoutePoint> out;
  auto add = [&](double x, double y, const std::vector<std::pair<double, double>> &dirs,
                 const std::string &hold) {
    double sx = x, sy = y;
    nearest(x, y, dirs, sx, sy);
    RoutePoint p;
    local.from(sx, sy, p.lat_deg, p.lon_deg);
    p.hold_short = hold;
    if (!out.empty() && hold.empty()) {
      double lx = 0, ly = 0;
      local.to(out.back().lat_deg, out.back().lon_deg, lx, ly);
      if (std::hypot(sx - lx, sy - ly) < 0.1) return;
    }
    out.push_back(p);
  };

  for (std::size_t i = 0; i + 1 < route.size(); ++i) {
    const auto dir = unit(i, i + 1);
    // A route node joins two legs: either direction is its own.
    std::vector<std::pair<double, double>> at_node{dir};
    if (i > 0) at_node.push_back(unit(i - 1, i));
    add(xs[i], ys[i], at_node, route[i].hold_short);
    const double len = std::hypot(xs[i + 1] - xs[i], ys[i + 1] - ys[i]);
    const int steps = static_cast<int>(len / options.step_m);
    for (int k = 1; k < steps; ++k) {
      const double t = k * options.step_m / len;
      add(xs[i] + t * (xs[i + 1] - xs[i]), ys[i] + t * (ys[i + 1] - ys[i]), {dir}, {});
    }
  }
  const std::size_t last = route.size() - 1;
  add(xs[last], ys[last], {unit(last - 1, last)}, route[last].hold_short);
  if (out.size() < 2) return route;

  // Followed every step_m, a straight stretch is dozens of points, and the
  // lights' corner rounding (never more than half the shorter leg) would
  // leave every corner sharp. The straight runs are joined up again.
  std::vector<double> ox(out.size()), oy(out.size());
  for (std::size_t i = 0; i < out.size(); ++i) local.to(out[i].lat_deg, out[i].lon_deg, ox[i], oy[i]);
  std::vector<bool> keep(out.size(), false);
  keep.front() = keep.back() = true;
  simplify(ox, oy, out, 0, out.size() - 1, options.simplify_m, keep);
  std::vector<RoutePoint> kept;
  for (std::size_t i = 0; i < out.size(); ++i) {
    if (keep[i]) kept.push_back(out[i]);
  }
  return kept;
}

} // namespace zoal_atc::taxi
