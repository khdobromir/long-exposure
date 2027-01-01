#include "life.hpp"

#include "buildings.hpp"
#include "exploration.hpp"
#include "vegetation.hpp"
#include "waterfront.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <numbers>
#include <numeric>
#include <string>

#include <raymath.h>
#include <rlgl.h>

namespace life {
namespace {
constexpr float pi = std::numbers::pi_v<float>, tau = 2 * pi;

std::uint64_t mix(std::uint64_t v) {
    v += 0x9e3779b97f4a7c15ULL;
    v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9ULL;
    v = (v ^ (v >> 27)) * 0x94d049bb133111ebULL;
    return v ^ (v >> 31);
}
float random01(std::uint64_t key) { return static_cast<float>(mix(key) >> 40) / 16777216.f; }

Vector2 xz(Vector3 p) { return {p.x, p.z}; }
Vector3 ground(const terrain::Field& field, Vector2 p) { return {p.x, field.ground(p.x, p.y), p.y}; }

float segment_distance(Vector2 p, Vector2 a, Vector2 b) {
    const auto d = b - a;
    const auto t = std::clamp(Vector2DotProduct(p - a, d) /
                                   std::max(Vector2LengthSqr(d), 1e-8f), 0.f, 1.f);
    return Vector2Distance(p, a + d * t);
}

bool walkway_clear(const terrain::Field& field, Vector2 point) {
    constexpr float radius = .34f;
    if (!field.grid().contains(point.x, point.y)) return false;
    const auto* plan = field.development();
    const auto* city = field.architecture();
    if (!plan) return true;
    const float h = field.ground(point.x, point.y);
    if (!std::isfinite(h)) return false;
    for (auto id : plan->near(point)) {
        const auto& site = plan->sites[id];
        if (city && id < city->lots.size()) {
            const auto local = site.local(point);
            bool collision = false;
            city->lots[id].solids([&](buildings::Rect rect, float low, float high) {
                if (site.level + low >= h + 1.86f || site.level + high <= h + .025f) return;
                rect = rect.expand(radius);
                collision |= local.x >= rect.left && local.x <= rect.right &&
                             local.y >= rect.front && local.y <= rect.back;
            });
            if (collision) return false;
        }
        for (auto i = site.first_wall; i < site.first_wall + site.wall_count; ++i) {
            const auto& wall = plan->walls[i];
            if (std::abs(wall.inside_a - wall.outside_a) > .16f ||
                std::abs(wall.inside_b - wall.outside_b) > .16f) {
                if (segment_distance(point, wall.a, wall.b) < radius + .14f) return false;
            }
        }
    }
    const auto bin = static_cast<std::size_t>(plan->bin(point));
    if (city) {
        for (auto i : city->nearby_boundaries(*plan, point)) {
            const auto& b = city->boundaries[i];
            if (segment_distance(point, b.a, b.b) < radius + b.half) return false;
        }
        if (bin < city->utilities.bins.size())
            for (auto i : city->utilities.bins[bin])
                if (Vector2Distance(point, city->utilities.supports[i].base) < radius + city->utilities.supports[i].radius)
                    return false;
    }
    if (const auto* trees = field.plants(); trees && bin < trees->bins.size())
        for (auto i : trees->bins[bin]) {
            const auto& p = trees->plants[i];
            if (Vector2Distance(point, p.base) < radius + p.radius()) return false;
        }
    return true;
}

bool append(Route& route, Vector3 p) {
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    float distance{};
    if (!route.samples.empty()) {
        const float delta = Vector2Distance(xz(route.samples.back()), xz(p));
        if (delta < .0001f) return true;
        distance = route.stations.back() + delta;
    }
    route.samples.push_back(p);
    route.stations.push_back(distance);
    return true;
}

Vector3 sample_route(const Route& r, float d) {
    d = std::clamp(d, 0.f, r.length());
    const auto found = std::upper_bound(r.stations.begin(), r.stations.end(), d);
    const auto i = std::min(static_cast<std::size_t>(found - r.stations.begin()), r.samples.size() - 1);
    if (i == 0) return r.samples.front();
    const float t = (d - r.stations[i - 1]) / (r.stations[i] - r.stations[i - 1]);
    return Vector3Lerp(r.samples[i - 1], r.samples[i], t);
}

Vector3 tangent(const Route& r, float d) {
    const float left = d - .30f, right = d + .30f;
    auto at = [&](float k) {
        if (r.closed && k < 0) k += r.length();
        if (r.closed && k > r.length()) k -= r.length();
        return sample_route(r, k);
    };
    const auto delta = at(right) - at(left);
    auto h = Vector2Length(xz(delta));
    return h > .0001f ? delta / h : Vector3{0, 0, 1};
}

struct TramAxis { float west{}, east{}, z{}; };
std::optional<TramAxis> avenue(const roads::Graph& graph) {
    std::vector<std::pair<float, float>> intervals;
    std::optional<float> z;
    for (const auto& e : graph.edges) {
        if (e.kind != roads::Class::tram || e.line.size() < 2) continue;
        float low = std::numeric_limits<float>::max(), high = -low;
        for (const auto p : e.line) {
            if (!z) z = p.xz.y;
            // This system draws the two straight contact tracks already in the
            // street shader. Do not silently rotate a car off a bent reserve.
            if (std::abs(p.xz.y - *z) > .06f) return {};
            low = std::min(low, p.xz.x); high = std::max(high, p.xz.x);
        }
        if (high > low) intervals.emplace_back(low, high);
    }
    if (!z || intervals.empty()) return {};
    std::ranges::sort(intervals);
    float right = intervals.front().second;
    for (const auto& p : intervals) {
        if (p.first > right + .25f) return {};
        right = std::max(right, p.second);
    }
    if (right - intervals.front().first < 70.f) return {};
    return TramAxis{intervals.front().first, right, *z};
}

Route straight_path(const terrain::Field& field, Kind kind, float begin, float end, float z,
                    float sample = .5f) {
    Route r; r.kind = kind;
    const int count = std::max(2, static_cast<int>(std::ceil((end - begin) / sample)));
    for (int n = 0; n <= count; ++n) {
        const float x = std::lerp(begin, end, static_cast<float>(n) / static_cast<float>(count));
        if (kind == Kind::walker && !walkway_clear(field, {x, z})) return {};
        if (!append(r, ground(field, {x, z}))) return {};
    }
    return r;
}

Route walk_path(const terrain::Field& field, const roads::Edge& edge, roads::Id id,
                float side, const std::optional<TramAxis>& line) {
    if (edge.line.size() < 2 || edge.length < 13.0f) return {};
    Route source; source.kind = Kind::walker;
    for (const auto& p : edge.line)
        if (!append(source, {p.xz.x, p.height, p.xz.y})) return {};
    if (source.length() < 13.f) return {};
    const float trim = std::min(5.f, source.length() * .22f);
    const float length = source.length() - 2 * trim;
    const int steps = std::max(2, static_cast<int>(std::ceil(length / .38f)));
    Route r; r.kind = Kind::walker; r.source = id;
    for (int n = 0; n <= steps; ++n) {
        const float d = trim + length * static_cast<float>(n) / static_cast<float>(steps);
        const auto center = sample_route(source, d);
        const auto v = tangent(source, d);
        const Vector2 p{center.x - v.z * side, center.z + v.x * side};
        if (line && std::abs(p.y - line->z) < 8.5f) return {};
        if (!walkway_clear(field, p)) return {};
        auto pos = ground(field, p);
        if (!r.samples.empty()) {
            const float dx = Vector2Distance(p, xz(r.samples.back()));
            const float dy = std::abs(pos.y - r.samples.back().y);
            const float limit = edge.kind == roads::Class::stair ? 1.05f : .52f;
            if (dx <= .03f || dy > limit * dx + .06f) return {};
        }
        if (!append(r, pos)) return {};
    }
    return r;
}

bool conflicts(const Route& r, std::span<const Route> previous) {
    // At most a few walkers, chosen once at generation. This conservative
    // clearance also keeps actors on nearby stems from walking into one another.
    for (const auto& a : previous) {
        if (a.kind != Kind::walker) continue;
        for (std::size_t i = 1; i < r.samples.size(); i += 3)
            for (std::size_t j = 1; j < a.samples.size(); ++j)
                if (segment_distance(xz(r.samples[i]), xz(a.samples[j - 1]), xz(a.samples[j])) < 1.65f)
                    return true;
    }
    return false;
}

Route ferry_path() {
    // A harbour launch stays within the fixed navigable channel, well off the
    // quay. It is not a fabricated passenger docking route or route to a port.
    constexpr float x = 132.f, z = -303.f, radius = 19.f;
    Route route; route.kind = Kind::ferry; route.closed = true;
    auto point = [&](float a, float b) { append(route, {a, coast::sea, b}); };
    for (int i = 0; i <= 264; ++i) point(-x + static_cast<float>(i), z - radius);
    for (int i = 1; i <= 60; ++i) {
        const float t = -pi * .5f + pi * static_cast<float>(i) / 60.f;
        point(x + radius * std::cos(t), z + radius * std::sin(t));
    }
    for (int i = 1; i <= 264; ++i) point(x - static_cast<float>(i), z + radius);
    for (int i = 1; i <= 60; ++i) {
        const float t = pi * .5f + pi * static_cast<float>(i) / 60.f;
        point(-x + radius * std::cos(t), z + radius * std::sin(t));
    }
    route.samples.back() = route.samples.front();
    return route;
}
} // namespace

void System::add(Route route, terrain::Seed seed, std::uint64_t id, unsigned style,
                 std::span<const float> stops, float speed, float acceleration, float pause,
                 double offset) {
    if (route.samples.size() < 2 || route.length() < 2.f || actors_.size() == capacity) return;
    Journey trip; trip.speed = speed;
    auto push = [&](float a, float b, float dwell) {
        const float length = std::abs(b - a);
        if (length <= .01f) return;
        const float ramp = std::min(speed / acceleration, std::sqrt(length / acceleration));
        const float peak = acceleration * ramp;
        const float cruise = std::max(0.f, length - acceleration * ramp * ramp) / peak;
        const double moving = 2. * ramp + cruise;
        trip.legs.push_back({a, b, acceleration, ramp, cruise, peak, trip.period, moving,
                            trip.period + moving + dwell});
        trip.period += moving + dwell;
    };
    if (route.closed) {
        trip.period = static_cast<double>(route.length()) / speed;
    } else {
        std::vector<float> points{0.f};
        for (float stop : stops)
            if (stop > points.back() + 10.f && stop < route.length() - 10.f) points.push_back(stop);
        points.push_back(route.length());
        for (std::size_t i = 1; i < points.size(); ++i)
            push(points[i - 1], points[i], i + 1 == points.size() ? pause * 1.3f : pause);
        for (std::size_t i = points.size() - 1; i > 0; --i)
            push(points[i], points[i - 1], i == 1 ? pause * 1.35f : pause);
    }
    if (!(trip.period > 0)) return;
    trip.offset = std::fmod(std::max(0., offset) + random01(id ^ seed) * (route.kind == Kind::tram ? 4.0 : trip.period), trip.period);
    actors_.push_back({id, route.kind, {}, {}, 0.f, 0.f, static_cast<std::uint8_t>(style), true, true});
    journeys_.push_back(std::move(trip)); routes_.push_back(std::move(route));
}

void System::rebuild(const terrain::Field& field, const roads::Graph& graph, terrain::Seed seed) {
    seconds_ = 0; actors_.clear(); routes_.clear(); journeys_.clear();
    actors_.reserve(capacity); routes_.reserve(capacity); journeys_.reserve(capacity);
    const auto axis = avenue(graph);
    if (axis) {
        // Vehicle lengths (10.4 m) fit entirely on the known rails. Reversing
        // shuttles keep the same body orientation at both terminal stops.
        const float left = axis->west + 6.8f, right = axis->east - 6.8f;
        const std::array stops{right - left > 160.f ? (right - left) * .32f : 20.f,
                               right - left > 210.f ? (right - left) * .69f : 45.f};
        for (int side : {-1, 1}) {
            auto r = straight_path(field, Kind::tram, left, right, axis->z + static_cast<float>(side) * roads::track_offset);
            // The authored avenue is level. Reject a future generator change
            // that would require tilting the car or exceeding the rails.
            const auto grade = [&](const Route& candidate) {
                for (std::size_t i = 1; i < candidate.samples.size(); ++i)
                    if (std::abs(candidate.samples[i].y - candidate.samples[i-1].y) > .045f) return false;
                return !candidate.samples.empty();
            };
            if (grade(r)) add(std::move(r), seed, 0x100000000ULL + static_cast<unsigned>(side + 1),
                              side > 0, stops, 6.2f, 1.1f, 5.2f, side > 0 ? 44. : 3.);
        }
        // The two-metre sidewalks are the actual painted avenue shoulders.
        // Leave the central transit reserve empty of pedestrians.
        for (int side : {-1, 1}) {
            for (float start : {-91.f, 22.f}) {
                const float end = start + 42.f;
                if (start < left || end > right) continue;
                auto r = straight_path(field, Kind::walker, start, end, axis->z + static_cast<float>(side) * 7.24f);
                if (r.samples.empty() || conflicts(r, routes_)) continue;
                const auto key = 0x200000000ULL + static_cast<unsigned>(side + 1) * 8ULL +
                                 (start > 0 ? 1ULL : 0ULL);
                add(std::move(r), seed, key, static_cast<unsigned>(mix(key ^ seed) % 4), {},
                    .95f + .30f * random01(key ^ seed), 1.5f, 2.2f);
            }
        }
    }
    // Rank a bounded collection of distinct, short neighborhood walks. More
    // bodies would obscure the photographs rather than make the town richer.
    struct Candidate { roads::Id id{}; float rank{}; };
    std::vector<Candidate> candidates;
    for (roads::Id id = 0; id < graph.edges.size(); ++id) {
        const auto& e = graph.edges[id];
        if (e.kind < roads::Class::local || e.length < 13.f || e.line.size() < 2) continue;
        const auto key = static_cast<std::uint64_t>(seed) << 32 | id;
        const auto p = e.line[e.line.size() / 2].xz;
        const float near = std::hypot(p.x * .65f, p.y - 5.f) / 240.f;
        const float priority = e.kind == roads::Class::stair ? -.4f :
                               e.kind == roads::Class::passage ? -.30f : .08f;
        candidates.push_back({id, priority + random01(key) * .75f + near * .24f});
    }
    std::ranges::stable_sort(candidates, {}, &Candidate::rank);
    auto walkers = std::ranges::count_if(actors_, [](const Actor& a) { return a.kind == Kind::walker; });
    for (const auto candidate : candidates) {
        if (walkers >= 13) break;
        const auto& edge = graph.edges[candidate.id];
        const auto key = 0x300000000ULL + candidate.id;
        const float preferred = edge.kind == roads::Class::stair ? .12f :
                                std::min(.55f, edge.design.width * .20f);
        const float sign = random01(key ^ seed) > .5f ? 1.f : -1.f;
        Route route;
        for (auto side : {preferred * sign, -preferred * sign, 0.f}) {
            route = walk_path(field, edge, candidate.id, side, axis);
            if (!route.samples.empty() && !conflicts(route, routes_)) break;
            route = {};
        }
        if (route.samples.empty()) continue;
        const float speed = edge.kind == roads::Class::stair ? .70f : 1.12f;
        add(std::move(route), seed, key, static_cast<unsigned>(mix(key ^ seed) % 4), {},
            speed * (.80f + .35f * random01(seed ^ (key + 8))), 1.7f, 2.7f);
        ++walkers;
    }
    // Keep the latent service when the coastal scenery is hidden for a
    // comparison. The renderer and sound adapters gate coastal visibility;
    // a seed regenerated with C off still has the same boat when C returns.
    add(ferry_path(), seed, 0x400000000ULL, 0, {}, 3.8f, .8f, 0.f, 19.0);
    sample();
}

void System::update(float seconds, bool focused) {
    if (!focused || !std::isfinite(seconds) || seconds <= 0) return;
    seconds_ += std::min(seconds, .1f);
    // Absolute trip phases use double precision, not a repeatedly accumulated
    // position. The day/season accelerators never enter this clock.
    sample();
}

void System::sample() {
    for (std::size_t i = 0; i < actors_.size(); ++i) actors_[i] = sample_at(i, seconds_);
}

Actor System::sample_at(std::size_t i, double seconds) const {
    auto actor = actors_[i];
    const auto& r = routes_[i]; const auto& trip = journeys_[i];
    const double local = std::fmod(seconds + trip.offset, trip.period);
    float d{}, speed{}, rotation{};
    bool forward = true;
    if (r.closed) {
        d = static_cast<float>(local * trip.speed);
        speed = trip.speed;
    } else {
        auto it = std::ranges::find_if(trip.legs, [&](const Leg& leg) { return local < leg.end; });
        if (it == trip.legs.end()) it = std::prev(trip.legs.end());
        const auto& leg = *it; const float t = static_cast<float>(local - leg.begin);
        const float length = std::abs(leg.to - leg.from);
        forward = leg.to > leg.from;
        const float direction = forward ? 1.f : -1.f;
        float travel = length;
        if (t < leg.acceleration_time) {
            speed = leg.acceleration * std::max(0.f, t);
            travel = .5f * speed * std::max(0.f, t);
        } else if (t < leg.acceleration_time + leg.cruise) {
            speed = leg.peak;
            travel = .5f * leg.peak * leg.acceleration_time + speed * (t - leg.acceleration_time);
        } else if (static_cast<double>(t) < leg.moving) {
            const float tail = static_cast<float>(leg.moving) - t;
            speed = leg.acceleration * tail; travel = length - .5f * speed * tail;
        } else {
            // Pedestrians physically turn in place at their endpoints. A
            // reversible tram never spins its car body on the tracks.
            const bool end = leg.to <= .01f || leg.to >= r.length() - .01f;
            if (end) {
                const float u = static_cast<float>(std::clamp((local - (leg.end - .9)) / .9, 0., 1.));
                rotation = pi * u * u * (3.f - 2.f * u);
                if (u > .5f && actor.kind == Kind::tram) forward = !forward;
            }
        }
        d = leg.from + direction * travel;
        speed *= direction;
    }
    actor.position = sample_route(r, d);
    const auto v = tangent(r, d);
    actor.velocity = v * speed;
    actor.forward = forward;
    const float path_yaw = std::atan2(v.x, v.z);
    actor.yaw = (actor.kind == Kind::tram ? path_yaw :
                path_yaw + (forward ? 0.f : pi) + rotation) * (180.f / pi);
    actor.gait = std::fmod(d / .83f + static_cast<float>(i) * .23f, 1.f);
    return actor;
}

namespace {
struct MeshData {
    std::vector<float> positions, normals;
    std::vector<unsigned char> colors;

    void gradient(Vector3 a, Vector3 b, Vector3 c, Color ca, Color cb, Color cc) {
        const auto cross = Vector3CrossProduct(b - a, c - a);
        if (Vector3LengthSqr(cross) < 1e-14f) return;
        const auto n = Vector3Normalize(cross);
        const std::array vertices{a,b,c};
        const std::array paints{ca,cb,cc};
        for (std::size_t i=0;i<vertices.size();++i) {
            const auto v=vertices[i];const auto paint=paints[i];
            positions.insert(positions.end(), {v.x, v.y, v.z});
            normals.insert(normals.end(), {n.x, n.y, n.z});
            colors.insert(colors.end(), {paint.r, paint.g, paint.b, paint.a});
        }
    }
    void triangle(Vector3 a, Vector3 b, Vector3 c, Color paint) {
        gradient(a,b,c,paint,paint,paint);
    }
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color paint) {
        triangle(a, b, c, paint); triangle(a, c, d, paint);
    }
    void box(Vector3 p, Vector3 size, Color paint) {
        const auto l = p - size * .5f, h = p + size * .5f;
        const Vector3 a{l.x,l.y,l.z}, b{h.x,l.y,l.z}, c{h.x,h.y,l.z}, d{l.x,h.y,l.z};
        const Vector3 e{l.x,l.y,h.z}, f{h.x,l.y,h.z}, g{h.x,h.y,h.z}, j{l.x,h.y,h.z};
        quad(a,d,c,b,paint); quad(e,f,g,j,paint);
        quad(a,e,j,d,paint); quad(b,c,g,f,paint);
        quad(a,b,f,e,paint); quad(d,j,g,c,paint);
    }
    void tube(Vector3 a, Vector3 b, float radius_a, float radius_b, Color paint, int sides = 10) {
        const auto axis = Vector3Normalize(b - a);
        if (Vector3LengthSqr(axis) < .001f) return;
        const auto u = Vector3Normalize(Vector3CrossProduct(std::abs(axis.y) < .90f ? Vector3{0,1,0}
                                                                                : Vector3{1,0,0}, axis));
        const auto v = Vector3CrossProduct(axis, u);
        for (int i = 0; i < sides; ++i) {
            const auto spoke = [&](int k) {
                const float t = tau * static_cast<float>(k) / static_cast<float>(sides);
                return u * std::cos(t) + v * std::sin(t);
            };
            const auto p = spoke(i), q = spoke(i+1);
            const auto a0 = a + p*radius_a, a1 = a+q*radius_a;
            const auto b0 = b + p*radius_b, b1 = b+q*radius_b;
            quad(a0,a1,b1,b0,paint);
            triangle(a,a1,a0,paint); triangle(b,b0,b1,paint);
        }
    }
    void ellipsoid(Vector3 center, Vector3 size, Color paint, int sides = 12, int bands = 8) {
        auto at = [&](int x, int y) {
            const float theta = tau * static_cast<float>(x) / static_cast<float>(sides);
            const float phi = pi * (static_cast<float>(y) / static_cast<float>(bands) - .5f);
            return center + Vector3{size.x*.5f*std::cos(phi)*std::cos(theta),
                                    size.y*.5f*std::sin(phi),size.z*.5f*std::cos(phi)*std::sin(theta)};
        };
        for (int j = 0; j < bands; ++j)
            for (int i = 0; i < sides; ++i)
                quad(at(i,j),at(i,j+1),at(i+1,j+1),at(i+1,j),paint);
    }
    void prism(std::span<const Vector2> section, float start, float end, Color paint) {
        auto p = [](Vector2 v, float z) { return Vector3{v.x,v.y,z}; };
        for (std::size_t i = 0; i < section.size(); ++i) {
            auto a = section[i], b = section[(i+1) % section.size()];
            quad(p(a,start),p(b,start),p(b,end),p(a,end),paint);
        }
        for (std::size_t i = 1; i + 1 < section.size(); ++i) {
            triangle(p(section[0],start),p(section[i+1],start),p(section[i],start),paint);
            triangle(p(section[0],end),p(section[i],end),p(section[i+1],end),paint);
        }
    }
    Mesh upload() const {
        Mesh m{};
        m.vertexCount = static_cast<int>(positions.size()/3);
        m.triangleCount = m.vertexCount/3;
        auto raw = []<class T>(const std::vector<T>& src) {
            auto* p = static_cast<T*>(MemAlloc(static_cast<unsigned>(src.size() * sizeof(T))));
            std::ranges::copy(src, p);
            return p;
        };
        m.vertices=raw(positions); m.normals=raw(normals); m.colors=raw(colors);
        UploadMesh(&m,false);
        return m;
    }
};

Color color(int r,int g,int b,int finish=255) {
    return {static_cast<unsigned char>(r),static_cast<unsigned char>(g),
            static_cast<unsigned char>(b),static_cast<unsigned char>(finish)};
}

constexpr Vector3 lens{.63f,1.12f,5.345f};

void lenses(MeshData& m,float end) {
    for (float x : {-lens.x,lens.x})
        m.tube({x,lens.y,end*5.31f},{x,lens.y,end*lens.z},.106f,.09f,
               color(225,213,167,end > 0 ? 40 : 60),14);
}

Mesh wagon(bool forest) {
    MeshData m;
    const auto trim = forest ? color(43,104,75) : color(38,121,125);
    const auto old_paint = forest ? color(224,211,162) : color(232,219,179);
    const auto rubber=color(39,44,43), steel=color(84,91,88), roof=color(111,116,105);
    const std::array shell{Vector2{-1,.68f}, Vector2{1,.68f}, Vector2{1.10f,.92f},
        Vector2{1.10f,2.88f}, Vector2{.97f,3.15f}, Vector2{-.97f,3.15f},
        Vector2{-1.10f,2.88f},Vector2{-1.10f,.92f}};
    m.prism(shell,-4.98f,4.98f,old_paint);
    const std::array top{Vector2{-1.13f,2.99f},Vector2{1.13f,2.99f},Vector2{1.07f,3.18f},
        Vector2{.76f,3.39f},Vector2{.35f,3.49f},Vector2{-.35f,3.49f},Vector2{-.76f,3.39f},
        Vector2{-1.07f,3.18f}};
    m.prism(top,-5.11f,5.11f,roof);
    m.box({0,.74f,0},{2.06f,.30f,10.18f},steel);
    for (float end : {-1.f,1.f}) {
        // Narrower double-ended cab, rubber-framed split windshield, destination
        // enamel, handrails and two directional marker lenses.
        m.box({0,1.98f,end*5.09f},{1.91f,2.34f,.23f},old_paint);
        m.box({0,1.08f,end*5.23f},{1.93f,.59f,.085f},trim);
        m.box({0,2.57f,end*5.235f},{1.75f,.91f,.07f},rubber);
        for (float x : {-.426f,.426f}) {
            m.box({x,2.59f,end*5.28f},{.79f,.77f,.045f},color(55,83,91,195));
            m.tube({x-.22f,2.25f,end*5.308f},{x+.20f,2.71f,end*5.308f},.018f,.012f,steel,6);
        }
        m.box({0,3.105f,end*5.22f},{.80f,.23f,.08f},rubber);
        m.box({-.20f,3.105f,end*5.27f},{.31f,.10f,.035f},color(223,211,168,173));
        for (int n = 0; n < 3; ++n)
            m.box({.035f + .11f*static_cast<float>(n),3.105f,end*5.27f},
                  {.065f,.082f,.035f},color(223,211,168,173));
        for (float x : {-lens.x,lens.x})
            m.tube({x,lens.y,end*5.24f},{x,lens.y,end*5.31f},.155f,.148f,rubber,16);
        lenses(m,end);
        m.box({0,.61f,end*5.32f},{1.88f,.14f,.22f},steel);
        m.tube({0,.49f,end*5.28f},{0,.49f,end*5.48f},.105f,.089f,rubber,8);
    }
    for (float side : {-1.f,1.f}) {
        const float x=side*1.115f;
        m.box({x,1.13f,0},{.035f,.77f,9.82f},trim);
        m.box({x,1.59f,0},{.043f,.052f,9.82f},color(235,219,170));
        for (float z : {-4.28f,-2.36f,-1.16f,0.f,1.16f,2.36f,4.28f}) {
            m.box({x,2.42f,z},{.045f,.95f,.95f},rubber);
            m.box({x+side*.025f,2.42f,z},{.025f,.81f,.81f},color(50,78,82,195));
            m.box({x+side*.042f,2.09f,z},{.016f,.038f,.81f},steel);
        }
        for (float z : {-3.34f,3.34f}) {
            m.box({x+side*.016f,1.65f,z},{.045f,1.83f,1.02f},trim);
            for (float leaf : {-.25f,.25f}) {
                m.box({x+side*.041f,2.29f,z+leaf},{.025f,.75f,.38f},rubber);
                m.box({x+side*.056f,2.29f,z+leaf},{.018f,.64f,.29f},color(67,89,90,195));
            }
            m.box({x+side*.052f,1.27f,z},{.022f,.036f,.87f},old_paint);
            m.tube({x+side*.085f,.68f,z-.45f},{x+side*.085f,1.40f,z-.45f},.025f,.025f,steel,7);
            m.box({x-side*.07f,.63f,z},{.22f,.085f,1.04f},steel);
        }
        // Thin rocker and the small numbered route medallion make a familiar
        // local tram shape without copying an existing operator's livery.
        m.box({x,1.14f,.37f},{.044f,.30f,.44f},color(195,184,145));
        m.box({x+side*.024f,1.14f,.37f},{.021f,.23f,.33f},trim);
        m.box({x,2.92f,0},{.033f,.067f,9.80f},steel);
    }
    for (float z : {-3.16f,-2.47f,2.47f,3.16f}) {
        m.box({0,.38f,z},{1.22f,.28f,.16f},steel);
        for (float x : {-.72f,.72f}) {
            m.tube({x-.105f,.355f,z},{x+.105f,.355f,z},.332f,.332f,rubber,16);
            m.tube({x+std::copysign(.11f,x),.355f,z},{x+std::copysign(.116f,x),.355f,z},
                   .236f,.236f,steel,12);
        }
    }
    m.box({0,3.56f,.0f},{.96f,.16f,1.23f},steel);
    for (float x : {-.33f,.33f}) {
        m.tube({x,3.59f,-.41f},{x,3.79f,-.41f},.10f,.09f,old_paint,8);
        m.tube({x,3.76f,-.41f},{x,4.51f,.74f},.053f,.047f,steel,8);
        m.tube({x,4.51f,.74f},{x,5.43f,.08f},.049f,.045f,steel,8);
        m.tube({x,3.76f,.40f},{x,4.51f,-.72f},.05f,.046f,steel,8);
        m.tube({x,4.51f,-.72f},{x,5.43f,.08f},.048f,.04f,steel,8);
    }
    m.tube({-.57f,5.48f,.08f},{.57f,5.48f,.08f},.05f,.05f,rubber,8);
    m.box({0,5.53f,.08f},{1.19f,.032f,.13f},steel);
    return m.upload();
}

Mesh pedestrian(unsigned style, float phase, bool walking) {
    MeshData m;
    const std::array coats{color(71,90,91),color(152,121,74),color(100,77,93),color(81,103,71)};
    const std::array slacks{color(48,52,55),color(56,65,58),color(44,55,72),color(69,66,59)};
    const auto jacket=coats[style%coats.size()], pants=slacks[style%slacks.size()];
    const auto skin=style%2 ? color(208,170,135) : color(189,153,122);
    const auto hair=color(40,39,39), shoes=color(39,40,40);
    const float bob=walking ? .024f*std::cos(2.f*phase) : 0.f;
    m.ellipsoid({0,1.12f+bob,0},{.42f,.66f,.285f},jacket,10,7);
    m.ellipsoid({0,.82f+bob,.006f},{.32f,.22f,.22f},pants,10,6);
    m.tube({0,1.37f+bob,0},{0,1.49f+bob,0},.072f,.071f,skin,8);
    m.ellipsoid({0,1.58f+bob,0},{.221f,.278f,.245f},skin,11,7);
    m.ellipsoid({0,1.666f+bob,-.028f},{.236f,.157f,.241f},hair,11,5);
    // A small nose/profile, collar and real clothing silhouette remain legible
    // without facial textures, even from a low camera.
    m.ellipsoid({0,1.571f+bob,.122f},{.059f,.056f,.051f},skin,7,5);
    m.tube({0,1.36f+bob,0},{0,1.405f+bob,0},.101f,.092f,color(188,181,160),12);
    if (style==2) {
        m.ellipsoid({0,1.716f+bob,-.012f},{.280f,.093f,.27f},color(77,81,73),10,5);
        m.box({0,1.706f+bob,.094f},{.234f,.021f,.148f},color(77,81,73));
    }
    for (float sign : {-1.f,1.f}) {
        const float stride=walking ? sign*.20f*std::sin(phase) : 0;
        const float lift=walking ? std::max(0.f,sign*std::sin(phase))*.095f : 0;
        const Vector3 hip{sign*.095f,.82f+bob,0}, knee{sign*.10f,.46f+lift*.28f,stride*.55f+.035f};
        const Vector3 ankle{sign*.10f,.12f+lift,stride};
        m.tube(hip,knee,.082f,.064f,pants,9);
        m.tube(knee,ankle,.064f,.044f,pants,9);
        m.ellipsoid({ankle.x,.063f+lift,ankle.z+.036f},{.105f,.106f,.216f},shoes,9,5);
        const Vector3 shoulder{sign*.207f,1.315f+bob,0}, elbow{sign*.235f,1.09f+bob,-stride*.43f};
        const Vector3 wrist{sign*.23f,.89f+bob,-stride*.74f+.017f};
        m.tube(shoulder,elbow,.068f,.052f,jacket,8);
        m.tube(elbow,wrist,.051f,.042f,jacket,8);
        m.ellipsoid({wrist.x,wrist.y-.038f,wrist.z},{.083f,.125f,.087f},skin,8,5);
    }
    if (style==1 || style==3) {
        m.box({.226f,.91f,-.049f},{.126f,.244f,.21f},color(100,71,49));
        m.tube({-.17f,1.33f+bob,.13f},{.225f,.99f+bob,.095f},.018f,.018f,color(92,64,43),6);
        m.box({.23f,1.f,.045f},{.087f,.055f,.036f},color(160,129,78));
    } else {
        m.tube({0,1.32f+bob,.137f},{0,.95f+bob,.134f},.011f,.011f,color(44,58,58),6);
    }
    return m.upload();
}

Mesh launch_mesh() {
    MeshData m;
    const auto hull=color(27,91,92), cabin=color(229,219,187), keel=color(36,55,64);
    // Authored sections of a little coastal launch. The sharp stem, broad
    // aft deck and narrow waist are not a displaced rectangular solid.
    struct Section { float z, half, rise; };
    constexpr std::array sections{Section{-7.2f,.75f,.25f},Section{-5.9f,2.35f,0},
        Section{-2.0f,2.52f,0},Section{2.8f,2.32f,.05f},Section{5.7f,1.20f,.30f},Section{7.5f,.12f,.60f}};
    for (std::size_t i=1;i<sections.size();++i) {
        const auto a=sections[i-1], b=sections[i];
        for (float sign : {-1.f,1.f}) {
            const Vector3 a0{sign*a.half*.60f,-.35f,a.z}, b0{sign*b.half*.60f,-.35f,b.z};
            const Vector3 a1{sign*a.half, .75f+a.rise,a.z}, b1{sign*b.half,.75f+b.rise,b.z};
            if (sign>0) m.quad(a0,a1,b1,b0,hull); else m.quad(a0,b0,b1,a1,hull);
        }
        m.quad({-a.half,.75f+a.rise,a.z},{-b.half,.75f+b.rise,b.z},
               {b.half,.75f+b.rise,b.z},{a.half,.75f+a.rise,a.z},color(151,133,98));
    }
    m.box({0,.32f,-7.12f},{1.44f,.67f,.14f},keel);
    m.box({0,1.62f,-.55f},{3.62f,1.72f,6.1f},cabin);
    m.box({0,2.61f,-.47f},{3.94f,.22f,6.48f},hull);
    m.box({0,2.76f,1.22f},{3.75f,.12f,2.06f},color(209,201,178));
    for (float side : {-1.f,1.f}) {
        const float x=side*1.82f;
        m.box({x,1.21f,-.55f},{.044f,.24f,6.08f},hull);
        for (float z : {-2.65f,-1.20f,.27f,1.72f})
            m.box({x+side*.023f,1.95f,z},{.04f,.78f,1.18f},color(48,77,83,195));
        for (float z : {-6.f,-4.2f,3.30f,4.7f}) {
            const float offset = z > 4 ? 1.24f : 2.19f;
            m.tube({side*offset,.77f,z},{side*offset,1.18f,z},.036f,.034f,cabin,7);
            if (z == -6.f || z == 3.30f)
                m.tube({side*offset,1.18f,z},{side*offset,1.18f,z+1.4f},.028f,.028f,cabin,7);
        }
        m.ellipsoid({side*1.68f,2.62f,2.38f},{.19f,.16f,.19f},
                    side>0 ? color(65,201,124,145) : color(218,64,50,145),8,5);
    }
    for (float x : {-1.06f,0.f,1.06f})
        m.box({x,2.03f,2.548f},{.89f,.75f,.048f},color(52,80,87,195));
    m.box({0,1.20f,-5.3f},{2.3f,.23f,.42f},color(131,112,83));
    m.tube({0,2.71f,.64f},{0,4.22f,.64f},.058f,.038f,keel,8);
    m.tube({-.68f,4.05f,.64f},{.68f,4.05f,.64f},.045f,.045f,cabin,7);
    m.ellipsoid({0,4.22f,.64f},{.22f,.15f,.22f},color(235,222,181,145),8,5);
    m.box({-.62f,3.03f,-1.16f},{.48f,.72f,.49f},keel);
    return m.upload();
}

Mesh contact_patch(float half_x, float half_z, int opacity) {
    MeshData m;
    const auto middle=color(19,23,29,opacity), soft=color(19,23,29,0);
    constexpr int sides=28;
    auto q=[&](int i,float r) {
        const float t=-tau*static_cast<float>(i)/static_cast<float>(sides);
        return Vector3{r*half_x*std::cos(t),0,r*half_z*std::sin(t)};
    };
    for (int i=0;i<sides;++i) {
        const auto a=q(i,.63f),b=q(i+1,.63f),c=q(i+1,1.f),d=q(i,1.f);
        m.gradient({0,0,0},a,b,middle,middle,middle);
        m.gradient(a,d,c,middle,soft,soft);m.gradient(a,c,b,middle,soft,middle);
    }
    return m.upload();
}

Mesh foam_trace() {
    MeshData m;
    const auto edge=color(210,233,238,0), bright=color(210,233,238,91), fading=color(194,220,228,35);
    // Two widening lines of turbulence. They are small transparent ribbons
    // above the sea mesh, not a simulated fluid or a fake reflection.
    for (float sign:{-1.f,1.f}) {
        for (int i=0;i<11;++i) {
            const float a=static_cast<float>(i)/11.f,b=static_cast<float>(i+1)/11.f;
            const auto column=[&](float t,int j) {
                const float amplitude=.42f+.66f*t;
                const float center=1.48f+5.0f*t;
                const float offset=static_cast<float>(j-1)*amplitude;
                return Vector3{sign*(center+offset),0,-7.2f-19.2f*t};
            };
            const auto tone=[&](float t) {
                return color(210,233,238,static_cast<int>(std::lerp(89.f,0.f,t)*(.78f+.22f*std::sin(24.f*t))));
            };
            for (int j=0;j<2;++j) {
                const auto p0=column(a,j),p1=column(a,j+1),q0=column(b,j),q1=column(b,j+1);
                const auto ca=j==0?edge:tone(a),cb=j==0?tone(a):edge;
                const auto cc=j==0?edge:tone(b),cd=j==0?tone(b):edge;
                if(sign>0) {
                    m.gradient(p0,p1,q1,ca,cb,cd);m.gradient(p0,q1,q0,ca,cd,cc);
                } else {
                    m.gradient(p0,q1,p1,ca,cd,cb);m.gradient(p0,q0,q1,ca,cc,cd);
                }
            }
        }
    }
    m.gradient({-.65f,0,-6.8f},{.65f,0,-6.8f},{1.37f,0,-13.1f},bright,bright,edge);
    m.gradient({-.65f,0,-6.8f},{1.37f,0,-13.1f},{0,0,-17.5f},bright,edge,fading);
    m.gradient({-.65f,0,-6.8f},{0,0,-17.5f},{-1.37f,0,-13.1f},bright,fading,edge);
    return m.upload();
}

constexpr unsigned poses=16;
} // namespace

TramLights tram_lights(const Actor& tram) {
    const auto rotation = MatrixRotateY(tram.yaw * DEG2RAD);
    const float end = tram.forward ? 1.f : -1.f;
    const auto at = [&](float x) {
        return tram.position + Vector3Transform({x, lens.y, end*lens.z}, rotation);
    };
    return {tram.position, at(-lens.x), at(lens.x)};
}

struct Renderer::State {
    Material material{};
    std::array<Mesh,2> trams{};
    std::array<std::array<Mesh,poses+1>,4> walkers{};
    Mesh lamps{}, ferry{}, tram_shadow{}, walker_shadow{}, wake{};
    Illumination illumination;
    int eye{-1}, coast{-1}, active_end{-1}, overlay_mode{-1}, motion_weight{-1};
    bool good{};
    State() {
        const auto dir = std::filesystem::path(GetApplicationDirectory()) / "assets" / "shaders";
        const auto vert=(dir/"life.vert").string(), frag=(dir/"life.frag").string();
        if (!FileExists(vert.c_str()) || !FileExists(frag.c_str())) return;
        material=LoadMaterialDefault();
        material.shader=LoadShader(vert.c_str(),frag.c_str());
        const auto shader = material.shader;
        if (!IsShaderValid(shader) || shader.id == rlGetShaderIdDefault()) return;
        illumination.bind(shader);
        eye = GetShaderLocation(shader, "eye");
        coast = GetShaderLocation(shader, "coastal");
        shader.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(shader, "grainMap");
        shader.locs[SHADER_LOC_MAP_DIFFUSE] = GetShaderLocation(shader,"worldColor");
        shader.locs[SHADER_LOC_MAP_SPECULAR] = GetShaderLocation(shader,"worldDepth");
        active_end = GetShaderLocation(shader, "activeEnd");
        overlay_mode = GetShaderLocation(shader, "overlayMode");
        motion_weight = GetShaderLocation(shader,"motionWeight");
        if (shader.locs[SHADER_LOC_MAP_DIFFUSE] < 0 || shader.locs[SHADER_LOC_MAP_SPECULAR] < 0 ||
            motion_weight < 0 || eye < 0 || coast < 0 || active_end < 0 || overlay_mode < 0 ||
            shader.locs[SHADER_LOC_MAP_ROUGHNESS] < 0 || shader.locs[SHADER_LOC_MAP_EMISSION] < 0 ||
            illumination.shadow_transform < 0) return;
        for (std::size_t i=0;i<trams.size();++i) trams[i]=wagon(i==0);
        for (unsigned style=0;style<walkers.size();++style) {
            for (unsigned pose=0;pose<poses;++pose)
                walkers[style][pose]=pedestrian(style,tau*static_cast<float>(pose)/static_cast<float>(poses),true);
            walkers[style][poses]=pedestrian(style,0,false);
        }
        ferry=launch_mesh();
        tram_shadow=contact_patch(1.50f,5.75f,97);walker_shadow=contact_patch(.42f,.47f,105);wake=foam_trace();
        MeshData pair;
        lenses(pair,1.f);
        lamps = pair.upload();
        good = lamps.vertexCount>0 && ferry.vertexCount>0 && trams[0].vertexCount>0 && walkers[0][0].vertexCount>0;
    }
    ~State() {
        for (auto m:trams) if (m.vertexCount) UnloadMesh(m);
        for (const auto& group:walkers)
            for (auto m:group) if (m.vertexCount) UnloadMesh(m);
        if (ferry.vertexCount) UnloadMesh(ferry);
        for (auto m:{lamps,tram_shadow,walker_shadow,wake}) if (m.vertexCount) UnloadMesh(m);
        if (material.maps) UnloadMaterial(material);
    }

};

Renderer::Renderer() : state_(std::make_unique<State>()) {
    if (!valid()) TraceLog(LOG_ERROR, "Actor renderer unavailable. Check assets/shaders/life.vert, "
                           "life.frag and the OpenGL mesh upload log.");
}
Renderer::~Renderer() = default;
bool Renderer::valid() const { return state_ && state_->good; }

void Renderer::draw(const System& system,const View& view,const Lighting& l,bool coastal,
                    const LightingMaps& maps) const {
    if (!valid()) return;
    rlDrawRenderBatchActive();
    const auto& s=*state_;
    const auto shader=s.material.shader;
    s.illumination.apply(l, maps);
    s.material.maps[MATERIAL_MAP_ROUGHNESS].texture = maps.weather;
    s.material.maps[MATERIAL_MAP_EMISSION].texture = maps.shadow;
    s.material.maps[MATERIAL_MAP_OCCLUSION].texture = maps.grid;
    s.material.maps[MATERIAL_MAP_NORMAL].texture = maps.grain;
    const int c=coastal, off=0;
    SetShaderValue(shader,s.eye,&view.position,SHADER_UNIFORM_VEC3);
    SetShaderValue(shader,s.coast,&c,SHADER_UNIFORM_INT);
    const float yaw=view.yaw*pi/180.f, pitch=view.pitch*pi/180.f;
    const Vector3 forward{std::sin(yaw)*std::cos(pitch),std::sin(pitch),
                          -std::cos(yaw)*std::cos(pitch)};
    const auto actors=system.actors();
    const auto* photo=l.photo;
    std::array<std::size_t,2> moving{};
    std::size_t count=0;
    for (std::size_t i=0; i<actors.size(); ++i) {
        const auto actor=photo ? system.sample_at(i,photo->time(system.seconds(),.5)) : actors[i];
        if (!actor.visible || (actor.kind==Kind::ferry && !coastal)) continue;
        const auto delta=actor.position-view.position;
        const float distance=Vector3Length(delta);
        const float limit = actor.kind==Kind::walker ? 205.f : 680.f;
        if (distance>limit) continue;
        // A conservative cone includes a long car at the edge of frame.
        const float radius=actor.kind==Kind::walker ? 1.65f : actor.kind==Kind::tram ? 8.f : 10.f;
        if (distance>radius && Vector3DotProduct(Vector3Normalize(delta),forward) <
            std::cos((std::min(151.f,view.fov*1.90f)*.5f)*pi/180.f) - radius/distance) continue;
        if (distance < (actor.kind==Kind::walker ? 65.f : 420.f)) {
            const int overlay=actor.kind==Kind::ferry ? 2 : 1;
            SetShaderValue(shader,s.overlay_mode,&overlay,SHADER_UNIFORM_INT);
            rlDisableDepthMask();
            const auto p=actor.position+Vector3{0,actor.kind==Kind::ferry?.048f:.026f,0};
            const auto& patch=actor.kind==Kind::ferry ? s.wake :
                              actor.kind==Kind::tram ? s.tram_shadow : s.walker_shadow;
            DrawMesh(patch,s.material,MatrixMultiply(MatrixRotateY(actor.yaw*pi/180.f),
                                                     MatrixTranslate(p.x,p.y,p.z)));
            rlEnableDepthMask();
        }
        if (photo && photo->integral && photo->weight>0 && actor.kind==Kind::tram && count<moving.size()) {
            const auto first=system.sample_at(i,photo->time(system.seconds(),0));
            const auto last=system.sample_at(i,photo->time(system.seconds(),1));
            if (first.position!=last.position || first.forward!=last.forward) {
                moving[count++]=i;
                continue;
            }
        }
        const auto& mesh=actor.kind==Kind::tram ? s.trams[actor.style%2] :
            actor.kind==Kind::ferry ? s.ferry :
                s.walkers[actor.style%4][Vector3LengthSqr(actor.velocity)>.012f ?
                    static_cast<unsigned>(std::floor(actor.gait*static_cast<float>(poses)))%poses : poses];
        const int end=actor.forward ? 1 : -1;
        SetShaderValue(shader,s.active_end,&end,SHADER_UNIFORM_INT);
        SetShaderValue(shader,s.overlay_mode,&off,SHADER_UNIFORM_INT);
        const auto pos=actor.position + Vector3{0,actor.kind==Kind::walker ? .022f : 0.f,0};
        DrawMesh(mesh,s.material,MatrixMultiply(MatrixRotateY(actor.yaw*pi/180.f),
                                              MatrixTranslate(pos.x,pos.y,pos.z)));
    }

    // Keep only the nearest car surface per subinterval. Add its difference
    // from the unmodified world, which the camera integrates once afterwards.
    if (count) {
        if (count==2 && std::abs(actors[moving[1]].position.z-view.position.z) <
                        std::abs(actors[moving[0]].position.z-view.position.z))
            std::swap(moving[0],moving[1]);
        const auto scene=rlGetActiveFramebuffer();
        rlEnableFramebuffer(photo->integral);
        const auto white=s.material.maps[MATERIAL_MAP_DIFFUSE].texture;
        s.material.maps[MATERIAL_MAP_DIFFUSE].texture=photo->color;
        s.material.maps[MATERIAL_MAP_SPECULAR].texture=photo->depth;
        BeginBlendMode(BLEND_ADDITIVE);
        const int steps=std::max(1,static_cast<int>(std::ceil(photo->weight*240.f)));
        const float weight=photo->weight/static_cast<float>(steps);
        constexpr int subdivisions=4;
        const float bulb=weight/subdivisions, correction=-weight, normal=0.f;
        SetShaderValue(shader,s.overlay_mode,&off,SHADER_UNIFORM_INT);
        const auto draw = [&](const Mesh& mesh,const Actor& pose,float angle) {
            const auto p=pose.position;
            DrawMesh(mesh,s.material,MatrixMultiply(MatrixRotateY(angle*DEG2RAD),MatrixTranslate(p.x,p.y,p.z)));
        };
        for (int step=0; step<steps; ++step) {
            rlColorMask(false,false,false,false);
            rlClearScreenBuffers();
            std::array<Actor,2> cars{};
            for (std::size_t k=0; k<count; ++k) {
                const auto i=moving[k];
                // The nearer track already occupies depth when the far lenses arrive.
                rlColorMask(true,true,true,true);
                rlDisableDepthMask();
                SetShaderValue(shader,s.motion_weight,&bulb,SHADER_UNIFORM_FLOAT);
                for (int j=0; j<subdivisions; ++j) {
                    const double fraction=(step+(j+.5)/subdivisions)/steps;
                    const auto pose=system.sample_at(i,photo->time(system.seconds(),fraction));
                    const auto axis=Vector3Transform({0,0,1},MatrixRotateY(pose.yaw*DEG2RAD));
                    const float along=Vector3DotProduct(view.position-pose.position,axis);
                    if (std::abs(along)<5.31f) continue;
                    const int head=(along>0)==pose.forward ? 1 : -1;
                    SetShaderValue(shader,s.active_end,&head,SHADER_UNIFORM_INT);
                    draw(s.lamps,pose,pose.yaw+(along>0 ? 0.f : 180.f));
                }
                rlEnableDepthMask();
                rlColorMask(false,false,false,false);
                SetShaderValue(shader,s.motion_weight,&normal,SHADER_UNIFORM_FLOAT);
                auto& pose=cars[k];
                pose=system.sample_at(i,photo->time(system.seconds(),(step+.5)/steps));
                draw(s.trams[pose.style%2],pose,pose.yaw);
            }
            rlColorMask(true,true,true,true);
            rlDisableDepthMask();
            SetShaderValue(shader,s.motion_weight,&correction,SHADER_UNIFORM_FLOAT);
            for (std::size_t k=0; k<count; ++k)
                draw(s.trams[cars[k].style%2],cars[k],cars[k].yaw);
            rlEnableDepthMask();
        }
        EndBlendMode();
        SetShaderValue(shader,s.motion_weight,&normal,SHADER_UNIFORM_FLOAT);
        s.material.maps[MATERIAL_MAP_DIFFUSE].texture=white;
        s.material.maps[MATERIAL_MAP_SPECULAR].texture={};
        rlEnableFramebuffer(scene);
    }
    s.material.maps[MATERIAL_MAP_ROUGHNESS].texture = {};
    s.material.maps[MATERIAL_MAP_EMISSION].texture = {};
    s.material.maps[MATERIAL_MAP_OCCLUSION].texture = {};
    s.material.maps[MATERIAL_MAP_NORMAL].texture = {};
}
} // namespace life
