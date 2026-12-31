#include "weather_render.hpp"

#include "buildings.hpp"
#include "climate.hpp"
#include "exploration.hpp"
#include "lighting.hpp"
#include "terrain.hpp"
#include "weather_particles.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>

namespace weather {
// Reuse the active parcel index; don't render drops through the visible cover
// of roofs, canopies or terraces. This is intentionally a vertical shelter
// approximation, rather than a fluid simulation or expensive ray cast per drop.
float surface_height(const terrain::Field& field, Vector2 xz) {
    float top = field.ground(xz.x, xz.y);
    const auto* plan = field.development();
    const auto* layout = field.architecture();
    if (!plan || !layout) return top;
    for (auto id : plan->near(xz)) {
        if (id >= plan->sites.size() || id >= layout->lots.size()) continue;
        const auto& lot = layout->lots[id];
        const auto& site = plan->sites[id];
        // Since all bounds have nonnegative height in the site frame, this
        // also excludes the interior; skipped view gaps expose the ground.
        const Vector2 uv = site.local(xz);
        lot.solids([&](buildings::Rect r, float /*low*/, float high) {
            if (r.width() > 0.f && r.depth() > 0.f && uv.x >= r.left && uv.x <= r.right &&
                uv.y >= r.front && uv.y <= r.back)
                top = std::max(top, site.level + high);
        });
    }
    return top;
}

namespace {
struct Lens {
    Vector3 eye, forward, right, up;
    float tan_x, tan_y, metres_per_pixel;
};

float luma(Vector3 rgb) {
    return rgb.x * .2126f + rgb.y * .7152f + rgb.z * .0722f;
}

unsigned char channel(float value) {
    return static_cast<unsigned char>(std::clamp(value, 0.f, 1.f) * 255.f + .5f);
}

Color pigment(Vector3 rgb, float alpha) {
    return {channel(rgb.x), channel(rgb.y), channel(rgb.z), channel(alpha)};
}

struct Vertex {
    Vector3 p;
    Color c;
};

void triangle(Vertex a, Vertex b, Vertex c) {
    rlCheckRenderBatchLimit(3);
    for (const auto& v : {a, b, c}) {
        rlColor4ub(v.c.r, v.c.g, v.c.b, v.c.a);
        rlVertex3f(v.p.x, v.p.y, v.p.z);
    }
}

void edge_ribbon(Vector3 a, Vector3 b, Vector3 side, Color head, Color tail) {
    const Color fade_head{head.r, head.g, head.b, 0}, fade_tail{tail.r, tail.g, tail.b, 0};
    // Analytic soft edges keep fine streaks legible without hard aliased GL lines.
    triangle({a - side, fade_head}, {b - side, fade_tail}, {a, head});
    triangle({a, head}, {b - side, fade_tail}, {b, tail});
    triangle({a, head}, {b, tail}, {a + side, fade_head});
    triangle({a + side, fade_head}, {b, tail}, {b + side, fade_tail});
}

void flake(Vector3 point, Vector3 right, Vector3 up, Color color) {
    const Color fade{color.r, color.g, color.b, 0};
    const Vertex center{point, color};
    // Soft diamond, no texture atlas or pixel-size point sprites required.
    const Vertex west{point - right, fade}, east{point + right, fade};
    const Vertex north{point + up, fade}, south{point - up, fade};
    triangle(center, west, north); triangle(center, north, east);
    triangle(center, east, south); triangle(center, south, west);
}

void render_cell(const Lens& lens, const terrain::Field& field, const Lighting& lighting,
                 const climate::Weather& local, double seconds, int x, int y, int z,
                 float intensity, bool snow, std::uint32_t seed, bool linear) {
    if (intensity < .002f) return;
    const auto sun = Vector3Normalize(lighting.sun_direction);
    const float sunlit = std::clamp(Vector3DotProduct(sun, lens.forward), 0.f, 1.f) *
                         std::clamp(luma(lighting.sunlight), 0.f, 1.f);
    // The thin optical streak is lit by the sky, not a pure white screen mark.
    // The silhouette still reads in dark, diffuse rain over a bright coastline.
    const Vector3 sky = lighting.sky_horizon;
    const float brightness = std::clamp(luma(sky), .025f, 1.f);
    Vector3 rgb = Vector3Lerp(lighting.fog_color, sky, .45f);
    rgb = Vector3Lerp(rgb, {0.72f, .83f, .92f}, .37f * std::clamp(brightness * 1.65f, .1f, 1.f));
    rgb = Vector3Lerp(rgb, {1.f, .90f, .72f}, .24f * sunlit * (1.f - local.cloud));
    if (snow) rgb = Vector3Lerp(rgb, {.94f, .96f, 1.f}, .28f * std::sqrt(brightness));
    if (linear) rgb = {std::pow(rgb.x,2.2f),std::pow(rgb.y,2.2f),std::pow(rgb.z,2.2f)};
    for (unsigned slot = 0; slot < slots_per_cell; ++slot) {
        if (snow && slot >= 8u) break;
        const auto p = particle(x, y, z, slot, seconds, local.wind, snow, seed);
        const float storm = slot < 12u ? 1.f : smooth(.55f, .94f, intensity);
        const float present = coverage(intensity, p.rank) * p.life * storm;
        if (present < .006f) continue;
        const auto offset = p.position - lens.eye;
        const float distance2 = Vector3LengthSqr(offset);
        if (distance2 < .7f || distance2 > particle_range * particle_range) continue;
        const float depth = Vector3DotProduct(lens.forward, offset);
        // Include enough margin for the ribbon's tail, so nothing pops at the viewport edge.
        if (depth < .5f || std::abs(Vector3DotProduct(lens.right, offset)) > lens.tan_x * depth + .8f ||
            std::abs(Vector3DotProduct(lens.up, offset)) > lens.tan_y * depth + .8f) continue;
        const float top = surface_height(field, {p.position.x, p.position.z});
        if (p.position.y < top + .045f) continue;
        const float distance = std::sqrt(distance2);
        const float envelope = (1.f - smooth(20.f, particle_range, distance)) * smooth(.9f, 2.8f, distance);
        const float mist = std::exp(-std::max(lighting.fog_density, 0.f) * distance * 1.2f);
        const float shelter = smooth(.045f, .24f, p.position.y - top);
        const float alpha = envelope * present * mist * shelter * std::lerp(.64f, 1.f, p.variation);
        const float pixel = lens.metres_per_pixel * depth;
        if (snow) {
            const float size = std::clamp(std::lerp(.023f, .055f, p.variation), std::min(pixel * .75f, .095f), .095f);
            flake(p.position, lens.right * size, lens.up * size, pigment(rgb, alpha * .68f));
        } else {
            const Vector3 upstream = Vector3Normalize(p.velocity * -1.f);
            const Vector3 tail = p.position + upstream * std::lerp(.20f, .43f, p.variation);
            auto side = Vector3CrossProduct(upstream, Vector3Normalize(offset));
            if (Vector3LengthSqr(side) < .000001f) side = lens.right;
            const float radius = std::clamp(pixel * .96f, .003f, .049f);
            const float opacity = alpha * std::lerp(.35f, .68f, brightness);
            edge_ribbon(p.position, tail, Vector3Normalize(side) * radius,
                        pigment(rgb, opacity), pigment(rgb, opacity * .12f));
        }
    }
}
} // namespace

void draw_precipitation(const View& view, const terrain::Field& field,
                        const climate::System& climate, const Lighting& lighting, bool linear) {
    const auto direction = view.direction();
    const auto right = Vector3Normalize(Vector3CrossProduct(direction, {0, 1, 0}));
    const float tan_y = std::tan(view.fov * DEG2RAD * .5f);
    const float height = static_cast<float>(std::max(1, GetRenderHeight()));
    const Lens lens{view.position, direction, right, Vector3CrossProduct(right, direction),
                    tan_y * static_cast<float>(GetRenderWidth()) / height, tan_y, 2.f * tan_y / height};
    const int cx = static_cast<int>(std::floor(view.position.x / column_size));
    const int cy = static_cast<int>(std::floor(view.position.y / layer_size));
    const int cz = static_cast<int>(std::floor(view.position.z / column_size));
    const double seconds = climate.weather_seconds();
    const auto seed = climate.seed();
    bool began = false;
    for (int z = cz - 6; z <= cz + 6; ++z) {
        for (int x = cx - 6; x <= cx + 6; ++x) {
            const Vector2 center{(static_cast<float>(x) + .5f) * column_size,
                                 (static_cast<float>(z) + .5f) * column_size};
            if (Vector2DistanceSqr(center, {view.position.x, view.position.z}) > 40.f * 40.f) continue;
            const auto local = climate.sample_weather(center);
            if (std::max(local.rain, local.snow) < .002f) continue;
            if (!began) {
                rlDrawRenderBatchActive();
                rlDisableBackfaceCulling();
                rlDisableDepthMask(); // Opaque world remains the depth authority.
                rlSetTexture(0);
                rlBegin(RL_TRIANGLES);
                began = true;
            }
            for (int y = cy - 7; y <= cy + 7; ++y) {
                const Vector3 p{center.x, (static_cast<float>(y) + .5f) * layer_size, center.y};
                // A conservative cell sphere avoids evaluating most empty/behind-camera paths.
                const auto offset = p - lens.eye;
                const float along = Vector3DotProduct(offset, lens.forward);
                if (Vector3LengthSqr(offset) > 40.f * 40.f || along < -8.f) continue;
                if (std::abs(Vector3DotProduct(lens.right, offset)) > std::max(along, 0.f) * lens.tan_x + 12.f ||
                    std::abs(Vector3DotProduct(lens.up, offset)) > std::max(along, 0.f) * lens.tan_y + 12.f) continue;
                render_cell(lens, field, lighting, local, seconds, x, y, z, local.rain, false, seed, linear);
                render_cell(lens, field, lighting, local, seconds, x, y, z, local.snow, true, seed, linear);
            }
        }
    }
    if (began) {
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        rlEnableBackfaceCulling();
    }
}
} // namespace weather
