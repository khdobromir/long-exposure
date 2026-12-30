#include "buildings.hpp"
#include "climate.hpp"
#include "road_surface.hpp"
#include "soundscape.hpp"
#include "weather_render.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

void district(terrain::Seed seed) {
    const auto raw = terrain::generate(seed);
    const auto roads = roads::generate(raw);
    const auto streets = streets::grow(raw, roads.graph, seed);
    auto surface = roads::integrate(raw, streets.graph, terrain::coast, {}, streets.stairs);
    auto& field = surface.field;
    field.develop(parcels::develop(field, streets, seed));
    field.build(streets, seed);
    field.show_coast(true);
    const auto& plan = *field.development();
    const auto& layout = *field.architecture();
    require(layout.boundaries.size() > 2 * layout.lots.size(), "Exercise distinct index domains");
    if (seed == 42) {
        soundscape::Listener listener{.position={5.7f,3.65f,-185.f}};
        listener.shelter = soundscape::shelter_at(listener.position, &field);
        climate::System weather(seed);
        weather.set_weather_seconds(10.);
        auto mix = soundscape::weights(listener, weather.sample({5.7f,-185.f}));
        const auto drops = mix.beds[static_cast<std::size_t>(soundscape::Bed::roof_rain)].gain;
        std::printf("Shop passage shelter %.5f, roof rain %.5f\n", listener.shelter, drops);
        require(listener.shelter > .5f && drops > 0, "Sheltered rain in the shop passage");
    }
    // Scan every solid and facade without consulting either spatial index.
    const auto probe = [&](Vector2 p) {
        const float ground = field.ground(p.x,p.y);
        float top = ground, enclosure = 0;
        for (std::size_t i = 0; i < plan.sites.size(); ++i) {
            const auto& site = plan.sites[i];
            const auto& lot = layout.lots[i];
            if (lot.view_gap) continue;
            const auto q = site.local(p);
            lot.solids([&](buildings::Rect r, float, float high) {
                if (q.x >= r.left && q.x <= r.right && q.y >= r.front && q.y <= r.back)
                    top = std::max(top, site.level + high);
            });
            if (ground + 1.65f > site.level + lot.height() + 2.f) continue;
            const auto b = lot.base;
            const float distance = std::hypot(q.x - std::clamp(q.x,b.left,b.right),
                                              q.y - std::clamp(q.y,b.front,b.back));
            const float t = std::max(0.f, 1.f - distance / 9.f);
            enclosure = std::max(enclosure, t*t*(3-2*t)*std::min(1.f,lot.height()/4.f));
        }
        require(std::abs(soundscape::shelter_at({p.x,ground+1.65f,p.y},&field)-enclosure) < .0001f,
                "All facades within acoustic range");
        require(weather::surface_height(field,p) == top, "Highest cover at particle position");
    };
    probe({120,-210});
    probe({5.7f,-185});
    for (std::size_t i = 0; i < plan.sites.size(); ++i) {
        const auto& site = plan.sites[i];
        const auto& lot = layout.lots[i];
        probe(site.at(0,site.depth*.5f));
        probe(site.at(site.width*.5f,0));
        lot.solids([&](buildings::Rect r,float,float) {
            probe(site.at(r.left+.001f,r.front+.001f));
            probe(site.at(r.right-.001f,r.back-.001f));
        });
        const float edge = std::round(site.origin.x / 8.f)*8.f;
        for (float dx : {-.001f,.001f}) probe({edge+dx,site.origin.y});
    }
    field.show_buildings(false);
    require(soundscape::shelter_at({5.7f,3.65f,-185},&field) == 0 &&
            weather::surface_height(field,{5.7f,-185}) == field.ground(5.7f,-185), "No architecture");
}
}

int main() {
    district(42);
    district(305);
}
