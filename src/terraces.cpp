#include "parcels.hpp"

#include <chrono>

namespace parcels {
namespace {
using Clock = std::chrono::steady_clock;
float height(const terrain::Field& field, Vector2 p) {
    return field.ground(p.x, p.y);
}

// Split the perimeter at every change of triangle plane.
void trace(Vector2 a, Vector2 b, auto segment) {
    std::vector<double> cuts{0, 1};
    const auto split = [&](double u, double v) {
        for (double k = std::floor(std::min(u, v)) + 1; k < std::max(u, v); ++k)
            cuts.push_back((k - u) / (v - u));
    };
    split(a.x, b.x);
    split(a.y, b.y);
    split(double(a.x) + a.y, double(b.x) + b.y);
    std::ranges::sort(cuts);
    auto last = a;
    for (Id i = 1; i < cuts.size(); ++i) {
        auto p = Vector2Lerp(a, b, static_cast<float>(cuts[i]));
        if (Vector2DistanceSqr(last, p) < 1e-10f) continue;
        segment(last, p);
        last = p;
    }
}

bool reachable(const Site& s, const terrain::Field& field, Entrance& g) {
    const auto at = [&](float x, float z) { return height(field, s.at(x, z)); };
    g.height = at(g.x, Site::strip);
    const float grade = g.width > 2 ? .16f : .42f;
    const int steps = static_cast<int>(std::ceil((s.clearance + Site::strip) * 10));
    for (float side : {-.5f, -.25f, 0.f, .25f, .5f}) {
        float x = g.x + g.width * side;
        float last = at(x, -s.clearance);
        for (int i = 1; i <= steps; i++) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            float h = at(x, std::lerp(-s.clearance, Site::strip, t));
            if (std::abs(h - last) > grade * (s.clearance + Site::strip) / static_cast<float>(steps))
                return false;
            if (std::abs(h - at(g.x, std::lerp(-s.clearance, Site::strip, t))) > .155f) return false;
            last = h;
        }
        if (std::abs(last - g.height) > (s.landing ? .155f : .105f)) return false;
    }
    return true;
}

// Perimeter crossings constrain the fit but carry no area. Integrate the accepted
// surface with midpoint samples on strips that follow the skewed rear boundary.
void measure_earthwork(Site& s, const terrain::Field& field) {
    constexpr float spacing = .25f;
    const float width = s.width - 2 * Site::strip;
    const int columns = static_cast<int>(std::ceil(width / spacing));
    const float dx = width / static_cast<float>(columns);
    double cut = 0, fill = 0;
    for (int i = 0; i < columns; ++i) {
        const float x = (static_cast<float>(i) + .5f) * dx - width / 2;
        const float depth = s.rear(x) - 2 * Site::strip;
        const int rows = static_cast<int>(std::ceil(depth / spacing));
        const float dz = depth / static_cast<float>(rows);
        const bool at_gate = std::abs(x - s.gate.x) <= s.gate.width / 2;
        for (int j = 0; j < rows; ++j) {
            const float run = (static_cast<float>(j) + .5f) * dz;
            const float z = Site::strip + run;
            float top = s.level;
            if (at_gate && run < s.gate.run) {
                const float step = run / s.gate.run * static_cast<float>(s.gate.steps);
                top = s.gate.steps ? s.tread(static_cast<int>(std::round(step))).y : s.contact(x, z);
            }
            const float volume = (top - height(field, s.at(x, z))) * dx * dz;
            cut += std::max(-volume, 0.f);
            fill += std::max(volume, 0.f);
        }
    }
    s.cut = static_cast<float>(cut);
    s.fill = static_cast<float>(fill);
}
} // namespace

Site::Tread Site::tread(int index) const {
    if (!gate.steps) return {0, 1, gate.height, level};
    const float i = static_cast<float>(index), n = static_cast<float>(gate.steps);
    const auto y = std::lerp(gate.height, level, i / n);
    return {std::max(0.f, (i - .5f) / n), std::min(1.f, (i + .5f) / n), y, y};
}

float Site::contact(float x, float z) const {
    if (std::abs(x - gate.x) > gate.width / 2 || z >= strip + gate.run) return level;
    return std::lerp(gate.height, level, std::clamp((z - strip) / gate.run, 0.f, 1.f));
}

std::optional<Reason> fit(Site& s, const terrain::Field& field, Plan& plan, terrain::Seed seed) {
    const auto begin = Clock::now();
    const auto shape = s.shape(Site::strip);
    const auto b = Bounds(shape);
    const bool commercial = s.use == Use::shop || s.use == Use::mixed;
    const float limit = commercial ? .85f : s.use == Use::house ? 1.85f : 2.55f;
    std::vector<float> samples;
    float low = roads::blocked, high = -roads::blocked, sum = 0;
    const auto sample = [&](Vector2 p) {
        float h = height(field, p);
        low = std::min(low, h);
        high = std::max(high, h);
        samples.push_back(h);
        sum += h;
    };
    for (float z = std::ceil(b.low.y); z <= b.high.y; z++)
        for (float x = std::ceil(b.low.x); x <= b.high.x; x++) {
            const auto v = s.local({x, z});
            if (std::abs(v.x) < s.width / 2 - Site::strip && v.y > Site::strip &&
                v.y < s.rear(v.x) - Site::strip)
                sample({x, z});
        }
    for (Id i = 0; i < 4; i++)
        trace(shape[i], shape[(i + 1) % 4], [&](Vector2 p, Vector2) { sample(p); });
    const float mean = sum / static_cast<float>(samples.size());
    const auto access = Clock::now();
    plan.terrace_ms += std::chrono::duration<double, std::milli>(access - begin).count();
    if (high - low > 2 * limit) return Reason::relief;
    std::vector<Entrance> gates;
    const bool car = s.vehicle;
    for (float w : {2.6f, s.landing ? 1.1f : 1.3f}) {
        if (!car && w > 2) continue;
        for (float offset : {0.f, -.19f, .19f}) {
            if ((s.landing || s.clearance > 3.1f) && offset != 0) continue;
            Entrance gate{offset * s.width, 0, 0, w};
            if (std::abs(gate.x) + w / 2 > s.width / 2 - .65f) continue;
            if (reachable(s, field, gate)) gates.push_back(gate);
        }
    }
    const auto choose = Clock::now();
    plan.access_ms += std::chrono::duration<double, std::milli>(choose - access).count();
    if (gates.empty()) return Reason::access;
    float best = roads::blocked;
    const float setback =
        (commercial ? 1.f : 1.55f) + streets::variation(seed + 63, s.origin) * (commercial ? .55f : 1.15f);
    const float back = s.depth - std::abs(s.skew) - .8f;
    for (auto g : gates) {
        const float delta = mean - g.height;
        for (float fraction : {0.f, .35f, .7f, 1.f}) {
            float rise = std::clamp(delta * fraction, -1.15f, 1.15f);
            float level = g.height + rise;
            const float peak = std::max(high - level, level - low);
            if (peak > limit) continue;
            const float change = std::abs(rise);
            const float slope = g.width > 2 ? .125f : .21f;
            g.steps = 0;
            g.run = std::max(.4f, change / slope);
            if (change > .34f && g.width < 2) {
                g.steps = static_cast<int>(std::ceil(change / .18f));
                g.run = .32f * static_cast<float>(g.steps);
            }
            if (g.run > 2.65f) continue;
            const float front = std::max(setback, g.run + Site::strip + .42f);
            if (back - front < 3.9f) continue;
            float cost = 0;
            for (float h : samples)
                cost += std::abs(h - level);
            cost = cost / static_cast<float>(samples.size()) + .26f * peak + .15f * change + .03f * g.run +
                   (g.width > 2 ? -.08f : 0);
            if (cost >= best) continue;
            best = cost;
            s.level = level;
            s.peak = peak;
            s.gate = g;
            s.vehicle = g.width > 2;
            auto rect = [&](float half, float end) {
                return Quad{s.at(-half, front), s.at(half, front), s.at(half, end), s.at(-half, end)};
            };
            float half = s.width / 2 - (commercial ? .58f : .76f);
            s.envelope = rect(half, back);
            float use = .78f + .22f * streets::variation(seed + 72, s.origin);
            s.footprint =
                rect(half * (commercial ? .99f : .94f), front + std::max(3.9f, (back - front) * use));
        }
    }
    if (std::isfinite(best)) measure_earthwork(s, field);
    plan.terrace_ms += std::chrono::duration<double, std::milli>(Clock::now() - choose).count();
    if (!std::isfinite(best)) return Reason::relief;
    return {};
}

void build_walls(Plan& plan, const terrain::Field& field) {
    for (auto& site : plan.sites) {
        site.first_wall = plan.walls.size();
        const auto quad = site.shape(Site::strip);
        auto g = site.gate;
        const float left = g.x - g.width / 2, right = g.x + g.width / 2;
        const auto edge = [&](Vector2 a, Vector2 b, float h) {
            trace(a, b, [&](Vector2 p, Vector2 q) {
                float y = height(field, p), z = height(field, q);
                if ((y - h) * (z - h) < 0) {
                    auto middle = Vector2Lerp(p, q, (h - y) / (z - y));
                    plan.walls.push_back({p, middle, y, h, h, h});
                    plan.walls.push_back({middle, q, h, z, h, h});
                } else if (std::max(std::abs(y - h), std::abs(z - h)) > .00001f)
                    plan.walls.push_back({p, q, y, z, h, h});
            });
        };
        for (Id i = 1; i < 4; i++)
            edge(quad[i], quad[(i + 1) % 4], site.level);
        const auto l = site.at(left, Site::strip), r = site.at(right, Site::strip);
        edge(quad[0], l, site.level);
        edge(r, quad[1], site.level);
        edge(l, r, g.height);
        if (site.level != g.height) {
            // The two returns face the path. Stepped returns follow individual treads.
            for (int i = 0; i <= g.steps; i++) {
                auto [f, t, y, z] = site.tread(i);
                if (y == site.level && z == site.level) continue;
                const float a = Site::strip + g.run * f, b = Site::strip + g.run * t;
                plan.walls.push_back({site.at(left, a), site.at(left, b), y, z, site.level, site.level});
                plan.walls.push_back({site.at(right, b), site.at(right, a), z, y, site.level, site.level});
            }
        }
        site.wall_count = plan.walls.size() - site.first_wall;
    }
}
} // namespace parcels
