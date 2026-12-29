#include "terrain.hpp"
#include "exploration.hpp"
#include "options.hpp"

#include <raymath.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace {
using namespace terrain;
void check(bool pass, const char* message) {
    if (!pass) {
        std::puts(message);
        std::exit(1);
    }
}

bool near(float a, float b) {
    return std::abs(a - b) < 0.0001f;
}

void queries() {
    const Field flat({1, 1, 2}, {7, 7, 7, 7});
    const auto level = flat.sample(0, 0);
    check(level.height == 7 && level.grade() == 0 && level.normal().y == 1 && level.directional({0, 0}) == 0,
          "Flat or zero direction");
    // y = 10 + 2x - z
    const Field plane({2, 1, 2}, {7, 11, 15, 5, 9, 13});
    for (float x : {-2.f, -1.7f, 0.f, 2.f})
        for (float z : {-1.f, 0.2f, 1.f}) {
            auto s = plane.sample(x, z);
            check(near(s.height, 10 + 2 * x - z) && s.dx == 2 && s.dz == -1, "Plane and edge derivatives");
            check(near(s.grade(), std::sqrt(5.f)) && near(s.directional({1, 2}), 0) &&
                      near(s.directional({-2, 1}), -std::sqrt(5.f)),
                  "Directional grade or contour tangent");
            check(Vector3Distance(s.normal(), Vector3Normalize({-2, 1, 1})) < 0.0001f, "Upward normal");
        }
    // Split from (-1,+1) to (+1,-1). A bilinear patch would lift the entire first triangle.
    const Field folded({1, 1, 2}, {0, 0, 0, 8});
    check(folded.sample(-0.2f, -0.5f).height == 0 && folded.sample(0.5f, 0.25f).height == 3 &&
              folded.sample(0.75f, -0.75f).height == 0,
          "Cell split or diagonal");
    const auto grid = folded.grid();
    const float outside = std::nextafter(1.f, 2.f);
    check(grid.contains(-1, 1) && !grid.contains(outside, 1) && !grid.contains(0, -outside) &&
              !grid.contains(std::numeric_limits<float>::quiet_NaN(), 0) &&
              folded.sample(outside, outside).height == 8 && folded.sample(1, -1).height == 0 &&
              near(folded.sample(std::nextafter(1.f, 0.f), 1).height, 8),
          "Boundary rounding or clamp");
    try {
        Field invalid({1, 1, 1}, {0, 0, 0, std::numeric_limits<float>::infinity()});
        check(false, "Accepted infinite sample");
    } catch (const std::invalid_argument&) {
    }
}

// Check several independent sight lines across the plain from a standing eye.
bool overlooks_plain(const Field& field, Vector2 point) {
    const float eye = field.sample(point.x, point.y).height + 1.65f;
    int clear = 0;
    for (int x = -200; x <= 200; x += 10) {
        bool visible = true;
        for (int i = 1; i < 500; ++i) {
            const float t = static_cast<float>(i) / 500;
            const auto h =
                field.sample(std::lerp(point.x, static_cast<float>(x), t), std::lerp(point.y, -165.f, t))
                    .height;
            if (h > std::lerp(eye, 2.f, t)) {
                visible = false;
                break;
            }
        }
        if (visible) ++clear;
    }
    return clear >= 5;
}

void generation() {
    // Regional interpolation keeps the same lattice and continuous shape.
    for (int i = -32; i <= 32; ++i)
        for (int j = -32; j <= 32; ++j) {
            const float x = static_cast<float>(i) / 5, z = static_cast<float>(j) / 7;
            check(std::abs(relief_noise(77, x, z) - noise(77, x, z)) < .000001f, "Regional noise drift");
        }

    auto broken = coast;
    broken.crest = broken.foot;
    try {
        generate(42, {1, 1, 1}, broken);
        check(false, "Accepted empty ascent");
    } catch (const std::invalid_argument&) {
    }
    const auto a = generate(42), b = generate(42), c = generate(43);
    const auto grid = a.grid();
    check(grid.nx == 400 && grid.nz == 400 && grid.half_x() == 200 && grid.half_z() == 200, "Default scale");
    const auto high_ridge = generate(41);
    for (const auto* field : {&a, &c, &high_ridge}) {
        const auto spawn = Observer(*field).view().position;
        check(overlooks_plain(*field, {spawn.x, spawn.z}), "Spawn lost its view of the plain");
        const auto center = coast.terraces.front().center;
        check(overlooks_plain(*field, {center.x, center.y - 6}) &&
                  overlooks_plain(*field, {center.x + 4, center.y - 4}),
              "Overlook obscured by foreground ridge");
    }
    const auto coarse = generate(42, {200, 200, 2});
    const auto smooth = generate(42, {}, coast, 0);
    double variation = 0;
    for (const Field* field : {&a, &c, &smooth}) {
        check(field->maximum() - field->minimum() > 40 && field->maximum() - field->minimum() < 60 &&
                  field->sample(-82, 122).height == 51 && field->sample(130, -170).height == 2,
              "Protected plain, overlook or relief");
        check(field->sample(112, 60).height > field->sample(10, 60).height + 10 &&
                  field->sample(-90, 60).height > field->sample(10, 60).height + 10,
              "Valley between hills");
    }
    for (int j = 0; j <= 400; ++j)
        for (int i = 0; i <= 400; ++i) {
            float x = static_cast<float>(i - 200), z = static_cast<float>(j - 200);
            const auto s = a.sample(x, z);
            check(std::isfinite(s.height) && std::isfinite(s.grade()) && near(Vector3Length(s.normal()), 1),
                  "Invalid surface");
            check(s.height == b.sample(x, z).height, "Unrepeatable seed");
            check(std::abs(s.height - smooth.sample(x, z).height) <= 4.001f, "Unbounded variation");
            variation += std::abs(s.height - c.sample(x, z).height);
            if (i % 2 == 0 && j % 2 == 0)
                check(near(s.height, coarse.sample(x, z).height), "Features moved with resolution");
        }
    check(variation / 160801 > 0.4, "Seed has little effect");
}

void observer() {
    // y = 60 + x/10 + z/5
    Field field({1, 1, 400}, {0, 40, 80, 120});
    Field raised({1, 1, 400}, {10, 50, 90, 130});
    Observer player(field);
    const auto spawn = player.view();
    const auto step = [&](Input input, int frames = 1) {
        for (int i = 0; i < frames; ++i) {
            player.update(input, 0.1f, true, {}, &field);
            auto [x, y, z] = player.view().position;
            const float floor = 60 + x / 10 + z / 5;
            check(field.grid().contains(x, z) &&
                      (player.aerial() ? y >= floor + 0.299f : near(y, floor + 1.65f)),
                  "Lost terrain contact or clearance");
        }
    };
    step({.forward = true, .mouse = {-spawn.yaw / tuning::sensitivity, 0}});
    step({.forward = true}, 9);
    auto downhill = player.view().position;
    check(near(downhill.z, spawn.position.z - 1.95f) && downhill.y < spawn.position.y, "Downhill pace");
    step({.right = true, .precise = true}, 10);
    auto stop = player.view().position;
    step({});
    check(player.view().position == stop && stop.y > downhill.y && near(stop.x, downhill.x + 0.45f),
          "Cross slope precision");
    step({.back = true, .right = true, .wheel = 1}, 10);
    auto saved = player.view();
    check(saved.position.z > stop.z && saved.position.x > stop.x && saved.position.y > stop.y,
          "Diagonal climb");
    player.resettle(raised);
    check(near(player.view().position.y, saved.position.y + 10) &&
              player.view().position.x == saved.position.x,
          "Ground regeneration");
    player.resettle(field);
    step({.toggle = true});
    step({.right = true, .down = true, .fast = true}, 22);
    const auto airborne = player.view().position;
    player.resettle(raised);
    check(player.aerial() && player.view().position.x == airborne.x &&
              player.view().position.z == airborne.z && near(player.view().position.y, airborne.y + 10),
          "Airborne regeneration");
    player.update({.toggle = true}, 0.1f, true, {}, &raised);
    player.resettle(field);
    step({}, 4);
    check(!player.aerial() && player.view().position == saved.position && player.view().fov == saved.fov,
          "Return during regeneration");
    step({.back = true, .fast = true}, 300);
    check(player.view().position.z > 199 && player.speed() == 0, "Ground boundary");
    step({.reset = true});
    check(player.view().position == spawn.position, "Terrain reset");
}

void geometry() {
    auto field = generate(42);
    auto sections = build_sections(field);
    check(sections.size() == 4, "Expected four sections");
    std::size_t vertices = 0, indices = 0;
    for (const auto& section : sections) {
        const auto point = [&](std::size_t i) {
            const auto& p = section.positions;
            return Vector3{p[i * 3], p[i * 3 + 1], p[i * 3 + 2]};
        };
        vertices += section.positions.size() / 3;
        indices += section.indices.size();
        check(section.positions.size() == section.normals.size() && section.indices.size() % 3 == 0,
              "Incomplete mesh");
        for (auto index : section.indices)
            check(index < section.positions.size() / 3, "Index out of range");
        for (std::size_t i = 0; i < section.indices.size(); i += 3) {
            auto a = point(section.indices[i]), b = point(section.indices[i + 1]),
                 c = point(section.indices[i + 2]);
            check(Vector3CrossProduct(b - a, c - a).y == 1, "Degenerate or reversed triangle");
            auto center = (a + b + c) / 3.f;
            check(near(center.y, field.sample(center.x, center.z).height), "Mesh and contact differ");
        }
    }
    check(vertices == 161604 && indices == 960000, "Unexpected mesh totals");
    for (std::size_t i = 0; i <= 200; ++i)
        for (std::size_t k = 0; k < 3; ++k) {
            const auto match = [&](std::size_t a, std::size_t u, std::size_t b, std::size_t v) {
                check(sections[a].positions[3 * u + k] == sections[b].positions[3 * v + k] &&
                          sections[a].normals[3 * u + k] == sections[b].normals[3 * v + k],
                      "Section seam");
            };
            for (auto row : {0u, 2u})
                match(row, 201 * i + 200, row + 1, 201 * i);
            for (auto col : {0u, 1u})
                match(col, 40200 + i, col + 2, i);
        }
}
} // namespace

int main() {
    const char* explicit_seed[]{"--seed", "4294967295", "--terrain"};
    const char* bad_seed[]{"--seed", "4294967296"};
    const char* negative[]{"--seed", "-1"};
    const char* mixed[]{"--graybox", "--reference"};
    const char* unknown[]{"--seed", "42x"};
    const char* buildings[]{"--buildings", "--seed", "305"};
    const char* parcels[]{"--parcels", "--seed", "42"};
    const char* duplicate[]{"--parcels", "--streets"};
    const char* full[]{"--streets", "--seed", "42"};
    const char* streets[]{"--roads", "--seed", "42"};
    const char* conflict[]{"--roads", "--terrain"};
    const char* gray_seed[]{"--graybox", "--seed", "2"};
    const char* climate_args[]{"--hour", "5.5", "--day", "344", "--day-rate", "0",
                               "--weather-seconds", "900", "--coast"};
    const char* climate_nan[]{"--hour", "nan"};
    const char* climate_duplicate[]{"--hour", "15", "--hour", "7"};
    const char* climate_conflict[]{"--graybox", "--day", "6"};
    const char* fixed_conflict[]{"--fixed-light", "--hour", "6"};
    const char* fixed[]{"--fixed-light"};
    const char* low[]{"--no-shadows", "--mute", "--transform-seconds", "42"};
    const char* bad_transform[]{"--terrain", "--transform-seconds", "42"};
    const auto weather = parse_options(climate_args);
    check(weather && weather->hour == 5.5 && weather->day == 344 &&
              weather->day_rate == 0 && weather->weather_seconds == 900 &&
              !parse_options(climate_nan) && !parse_options(climate_duplicate) &&
              !parse_options(climate_conflict) && !parse_options(fixed_conflict) &&
              parse_options(fixed)->fixed_light && parse_options(low)->no_shadows &&
              parse_options(low)->mute && parse_options(low)->transform_seconds == 42 &&
              !parse_options(bad_transform),
          "climate command line validation");
    const auto selected = parse_options(explicit_seed);
    check(parse_options({})->scene == Scene::coast &&
              parse_options(buildings)->scene == Scene::buildings && parse_options(buildings)->seed == 305 &&
              parse_options(parcels)->scene == Scene::parcels && !parse_options(duplicate) &&
              parse_options(full)->scene == Scene::streets && parse_options(streets)->scene == Scene::roads &&
              !parse_options(conflict) && !parse_options(gray_seed) && selected &&
              selected->scene == Scene::terrain && selected->seed == 4294967295u &&
              !parse_options(bad_seed) && !parse_options(negative) && !parse_options(mixed) &&
              !parse_options(unknown),
          "Scene selection or unsigned seed parsing");
    queries();
    generation();
    geometry();
    observer();
}
