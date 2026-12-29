#include "ui_text.hpp"
#include "scene.hpp"
#include "climate.hpp"
#include "journal.hpp"
#include "life.hpp"
#include "photography.hpp"
#include "gallery.hpp"
#include "soundscape.hpp"
#include "transformation_render.hpp"
#include "waterfront.hpp"
#include "diagnostics.hpp"
#include "options.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string_view>
#include <system_error>
#include <optional>
#include <utility>
#include <vector>

namespace {
class Window {
public:
    Window() {
        SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
        InitWindow(1280, 720, "Long Exposure");
    }
    ~Window() {
        if (IsWindowReady()) CloseWindow();
    }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
};

Input sample_input() {
    return {.forward = IsKeyDown(KEY_W),
            .back = IsKeyDown(KEY_S),
            .left = IsKeyDown(KEY_A),
            .right = IsKeyDown(KEY_D),
            .up = IsKeyDown(KEY_E),
            .down = IsKeyDown(KEY_Q),
            .fast = IsKeyDown(KEY_LEFT_SHIFT),
            .precise = IsKeyDown(KEY_LEFT_CONTROL),
            .toggle = IsKeyPressed(KEY_TAB),
            .reset = IsKeyPressed(KEY_R),
            .reset_fov = IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE),
            .mouse = GetMouseDelta(),
            .wheel = GetMouseWheelMove()};
}

constexpr const char* modes[]{"Shaded", "Elevation", "Slope", "Normals"};

void draw_legend(const TerrainScene& scene, TerrainDisplay display) {
    constexpr Color ink{235, 241, 245, 255};
    int y = GetScreenHeight() - 52;
    const auto item = [&](int x, Color swatch, const char* text) {
        DrawRectangle(x, y + 11, 16, 16, swatch);
        ui::text(text, x + 24, y + 10, 18, ink);
    };
    if (scene.field().development() && (display.parcel != ParcelMode::off || scene.preview())) {
        constexpr const char* labels[]{
            "Preview volumes    /    M  Hide",
            "Blocks    /    Region colors    Navy  buffer    Green  reserves and views    Brown  steep",
            "Sites    /    Amber  shops    Red  mixed    Blue  residential    Violet  hillside",
            "Frontage and access    /    Blue  vehicle    Gold  walking    White  entry    Navy  footprint",
            "Platform elevation    /    Blue  low    Yellow  high",
            "Net earthwork    /    Blue  cut    Orange  fill    Dark  balanced",
            "Wall exposure    /    Yellow  low    Red  2 m or higher",
            ("Rejected    /    Orange  space    Red  taken    Purple  access    Wine  relief    Lime  gap    "
             "Yellow  bend")};
        auto text = labels[static_cast<int>(display.parcel)];
        DrawRectangle(14, y, ui::measure(text, 17) + 24, 38, {23, 33, 45, 218});
        ui::text(text, 26, y + 10, 17, ink);
        y -= 42;
    }
    if (scene.streets() && (scene.comparing() || display.road != RoadMode::final)) {
        const auto bar = [&](int width) { DrawRectangle(14, y, width, 38, {23, 33, 45, 218}); };
        if (scene.comparing()) {
            bar(360);
            ui::text("Original terrain   /   F10  Restore scene", 26, y + 10, 18, ink);
        } else if (display.road == RoadMode::grade) {
            bar(572);
            ui::text("Road grade", 26, y + 10, 18, ink);
            item(156, {59, 222, 140, 255}, "<5%");
            item(246, {255, 219, 59, 255}, "5-8%");
            item(348, {255, 125, 36, 255}, "8-12%");
            item(466, {245, 41, 59, 255}, ">12%");
        } else if (display.road == RoadMode::earthwork) {
            bar(460);
            item(26, {36, 153, 255, 255}, "Cut 1 m+");
            item(163, {59, 70, 80, 255}, "Unchanged");
            item(326, {255, 120, 36, 255}, "Fill 1 m+");
        } else if (display.road == RoadMode::classes || display.road == RoadMode::graph) {
            bar(scene.district() ? 848 : 402);
            item(26, {255, 173, 46, 255}, "Tram");
            item(116, {33, 222, 250, 255}, "Collector");
            item(248, {255, 125, 163, 255}, "Residential");
            if (scene.district()) {
                item(401, {153, 216, 83, 255}, "Local");
                item(501, {252, 146, 69, 255}, "Lane");
                item(598, {103, 244, 180, 255}, "Passage");
                item(726, {202, 153, 255, 255}, "Stairs");
            }
            if (display.road == RoadMode::graph) {
                y -= 42;
                bar(402);
                DrawCircle(34, y + 19, 8, WHITE);
                DrawCircle(34, y + 19, 4, {23, 33, 45, 255});
                ui::text("Junction", 50, y + 10, 18, ink);
                item(156, WHITE, "End");
                DrawCircle(258, y + 19, 6, {255, 201, 97, 255});
                ui::text("Via", 275, y + 10, 18, ink);
            }
        } else {
            bar(display.road >= RoadMode::orientation ? 622 : 316);
            if (display.road == RoadMode::orientation) {
                item(26, {97, 244, 249, 255}, "Corridor axis");
                item(240, {254, 204, 86, 255}, "Hillside contour axis");
            }
            if (display.road == RoadMode::suitability) {
                item(26, {64, 236, 148, 255}, "Potential depth");
                item(218, {255, 176, 77, 255}, "Difficult");
                item(380, {99, 112, 134, 255}, "Shallow / distant");
            }
            if (display.road == RoadMode::pedestrian) {
                item(26, {103, 244, 180, 255}, "Pedestrian passage");
                item(300, {202, 153, 255, 255}, "Stair connection");
            }
            if (display.road == RoadMode::landings) {
                item(26, {202, 153, 255, 255}, "Stairs");
                item(180, GOLD, "Landings and ends");
            }
            if (display.road == RoadMode::savings) {
                item(26, {102, 232, 181, 255}, "Saved 60-150 m");
                item(240, {255, 194, 61, 255}, "Saved 150 m or more");
            }
            if (display.road == RoadMode::anchors) item(26, {255, 201, 97, 255}, "Geographical anchors");
            if (display.road == RoadMode::raw) item(26, {255, 135, 69, 255}, "Search path and samples");
            if (display.road == RoadMode::refined) item(26, {107, 248, 219, 255}, "Refined centrelines");
        }
        y -= 42;
    }
    if (display.features) {
        DrawRectangle(14, y, 450, 38, {23, 33, 45, 218});
        item(26, {255, 175, 69, 255}, "Ridge");
        item(144, {74, 229, 255, 255}, "Valley");
        item(266, {255, 240, 174, 255}, "Protected");
        y -= 42;
    }
    if (!scene.comparing() && display.road == RoadMode::earthwork) return;
    if (display.mode == TerrainMode::slope) {
        DrawRectangle(14, y, 450, 38, {23, 33, 45, 218});
        item(26, {51, 117, 140, 255}, "<5%");
        item(116, {130, 194, 138, 255}, "5-15%");
        item(226, {245, 194, 105, 255}, "15-30%");
        item(350, {212, 87, 71, 255}, ">30%");
    } else if (display.mode == TerrainMode::elevation) {
        DrawRectangle(14, y, 450, 38, {23, 33, 45, 218});
        item(26, {31, 71, 120, 255}, TextFormat("%.1f m", scene.field().minimum()));
        item(174, {84, 184, 163, 255}, "Mid");
        item(322, {255, 217, 143, 255}, TextFormat("%.1f m", scene.field().maximum()));
    }
}

void draw_stats(const Pacing& pacing, const FrameHistory& frames, const Observer& observer, int triangles,
                const TerrainScene* scene, TerrainDisplay display) {
    const auto& view = observer.view();
    constexpr Color ink{223, 233, 238, 255};
    const auto* streets = scene && !scene->comparing() ? scene->streets() : nullptr;
    if (scene && scene->field().coastal()) {
        const auto p = view.position;
        const auto gates = scene->approaches();
        DrawRectangle(14, 404, 540, 98, {23, 33, 45, 218});
        ui::text(TextFormat("%s   Sea 0 m    Grid 1 / 5 / 15 / 30 / 60 m", p.z >= -200 ? "District"
                                                                           : p.z >= coast::quay(p.x)
                                                                               ? "Quay"
                                                                               : "Channel"),
                 26, 412, 16, ink);
        ui::text(TextFormat("Coast %.1f ms    Land %d    Water %d triangles", scene->timings().regional,
                            scene->landscape_triangles(), scene->water_triangles()),
                 26, 434, 16, ink);
        ui::text(TextFormat("Quay paths X %.1f / %.1f    C  District only", gates.x, gates.y), 26, 456, 16,
                 GOLD);
        auto look = scene->lookout();
        ui::text(TextFormat("Lookout %.0f, %.0f    Basin 120, -210", look.x, look.y), 26, 478, 16, ink);
    }
    DrawRectangle(14, 14, 540,
                  streets     ? (scene->field().architecture() ? 386
                                 : scene->parcel_scene()       ? 320
                                                               : 298)
                  : scene     ? 212
                  : triangles ? 124
                              : 58,
                  {23, 33, 45, 218});
    ui::text(TextFormat("%d FPS   %.2f ms   avg %.2f   p95 %.2f", GetFPS(), GetFrameTime() * 1000,
                        frames.average(), frames.p95()),
             26, 23, 17, ink);
    const char* mode = pacing.benchmark ? "BENCHMARK / uncapped" : TextFormat("limit %d FPS", pacing.limit());
    ui::text(TextFormat("VSync %s    %s", pacing.vsync() ? "on" : "off", mode), 26, 45, 17,
             pacing.benchmark ? GOLD : ink);
    if (!scene && !triangles) {
        ui::text("Reference", 430, 45, 17, ink);
        return;
    }
    ui::text(TextFormat("%s    XYZ  %.2f   %.2f   %.2f m", observer.aerial() ? "Aerial" : "Ground",
                        view.position.x, view.position.y, view.position.z),
             26, 67, 17, ink);
    ui::text(TextFormat("Yaw %.1f    Pitch %.1f    vFOV %.1f", view.yaw, view.pitch, view.fov), 26, 89, 17,
             ink);
    if (!scene) {
        ui::text(TextFormat("%.2f m/s    %d triangles    1 graybox mesh", observer.speed(), triangles), 26,
                 111, 17, ink);
        return;
    }
    const auto grid = scene->field().grid();
    const auto ground = scene->field().sample(view.position.x, view.position.z);
    const auto floor = scene->field().ground(view.position.x, view.position.z);
    const auto timing = scene->timings();
    ui::text(TextFormat("%s   Seed %u   %s%s%s",
                        scene->field().architecture()  ? (scene->detailed() ? "Buildings" : "Massing")
                        : scene->field().development() ? "Parcels"
                        : streets                      ? (scene->district() ? "Streets" : "Roads")
                                                       : "Terrain",
                        static_cast<unsigned>(scene->seed()), modes[static_cast<int>(display.mode)],
                        display.contours ? " + lines" : "", display.features ? " + controls" : ""),
             26, 111, 17, ink);
    ui::text(TextFormat("Ground %.2f m   AGL %.2f m   %.1f%% (%.1f deg)", floor, view.position.y - floor,
                        ground.grade() * 100, std::atan(ground.grade()) * RAD2DEG),
             26, 133, 17, ink);
    if (streets) {
        const auto& g = scene->graph();
        const auto ms = streets->ms;
        double planning = ms.routing + ms.anchors + ms.profile + ms.refinement + ms.network;
        if (auto d = scene->district())
            planning += d->field_ms + d->growth_ms + d->analysis_ms + d->path_ms + d->stair_ms;
        constexpr const char* classes[]{"Tram", "Collector", "Residential", "Local",
                                        "Lane", "Passage",   "Stairs"};

        ui::text(TextFormat("%.2f m/s    %zu nodes    %zu edges    %.0f m    loops %d", observer.speed(),
                            g.nodes.size(), g.edges.size(), g.length(),
                            static_cast<int>(g.edges.size()) - static_cast<int>(g.nodes.size()) +
                                scene->components()),
                 26, 155, 17, ink);
        if (auto d = scene->district()) {
            ui::text(TextFormat("%d local routes   %zu links   %zu stairs   %d unresolved", d->streets,
                                d->shortcuts.size(), d->stairs.size(), streets->unresolved()),
                     26, 177, 17, streets->unresolved() ? GOLD : ink);
        } else {
            std::array<int, 3> counts{};
            for (const auto& edge : g.edges)
                ++counts[static_cast<std::size_t>(edge.kind)];
            ui::text(TextFormat("T/C/R   %d / %d / %d    components %d    unresolved %d", counts[0],
                                counts[1], counts[2], scene->components(), streets->unresolved()),
                     26, 177, 17, streets->unresolved() ? GOLD : ink);
        }
        ui::text(TextFormat("%d triangles   %d road + shoulder    %d batches", scene->triangles(),
                            scene->road_triangles(), scene->sections()),
                 26, 199, 17, ink);
        ui::text(TextFormat("ms    Roads %.1f    Earthwork %.1f    %s %.1f", planning, timing.integration,
                            scene->field().development() ? "Roads + sites" : "Road mesh", timing.road_mesh),
                 26, 221, 17, ink);
        ui::text(TextFormat("ms    Terrain %.1f    Mesh %.1f    Upload %.1f    All %.1f", timing.generation,
                            timing.construction, timing.upload, timing.total),
                 26, 243, 17, ink);
        const auto near = roads::nearest(g, {view.position.x, view.position.z});
        if (near.edge != roads::missing) {
            const auto& road = g.edges[near.edge];
            ui::text(TextFormat("%s   %.1f m wide    %.1f%% grade    %.1f m to axis",
                                classes[static_cast<std::size_t>(road.kind)], road.design.width,
                                100 * std::abs(near.grade), near.distance),
                     26, 265, 17, {255, 221, 143, 255});
        }
        if (scene->parcel_scene()) {
            auto plan = scene->field().development();
            if (auto layout = scene->field().architecture()) {
                std::size_t nearest = 0;
                float distance = roads::blocked;
                for (roads::Id i = 0; i < plan->sites.size(); ++i) {
                    const auto& site = plan->sites[i];
                    const auto gate = site.at(site.gate.x, layout->lots[i].base.front);
                    const float d = Vector2DistanceSqr(gate, {view.position.x, view.position.z});
                    if (d < distance) {
                        nearest = i;
                        distance = d;
                    }
                }
                const auto& b = layout->lots[nearest];
                const auto& site = plan->sites[nearest];
                const auto door = site.at(site.gate.x, b.base.front);
                ui::text(TextFormat("%zu built   %d view gaps   %d/41 rim   N  Plots   B  Streets",
                                    plan->sites.size() - static_cast<std::size_t>(layout->gaps), layout->gaps,
                                    layout->rim_openings),
                         26, 309, 16, ink);
                if (b.view_gap)
                    ui::text("Nearest site left open for a view", 26, 331, 16, GOLD);
                else
                    ui::text(TextFormat("%s   %dF   %s   %.1f x %.1f m   Door %.1f, %.1f",
                                        buildings::families[static_cast<int>(b.family)], b.floors,
                                        buildings::roofs[static_cast<int>(b.roof)], b.base.width(),
                                        b.base.depth(), door.x, door.y),
                             26, 331, 16, GOLD);
                ui::text("Nearest frontage    L  Layers    M  Preview", 26, 353, 16, ink);
            } else if (plan)
                ui::text(TextFormat("%zu sites    %zu regions    B  Streets    L  Layers    M  Preview",
                                    plan->sites.size(), plan->map.regions.size()),
                         26, 309, 16, ink);
            else
                ui::text(scene->primary_only() ? "P  Return to district" : "B  Restore parcels", 26, 309, 16,
                         ink);
        }
        ui::text(scene->district()       ? "F9  Views    P  Primary roads    F10  Terrain"
                 : scene->primary_only() ? "F9  Views    P  Restore    F10  Terrain"
                                         : "F9  Road view      F10  Original terrain",
                 26, 287, 17, ink);
        return;
    }
    ui::text(TextFormat("%.0f x %.0f m   %d x %d samples   %.2f m/s", grid.half_x() * 2, grid.half_z() * 2,
                        grid.nx + 1, grid.nz + 1, observer.speed()),
             26, 155, 17, ink);
    ui::text(TextFormat("%d triangles   %d sections", scene->triangles(), scene->sections()), 26, 177, 17,
             ink);
    ui::text(TextFormat("ms    Generate %.2f    Mesh %.2f    Upload %.2f", timing.generation,
                        timing.construction, timing.upload),
             26, 199, 17, ink);
}
// Landmarks are tied to the generated layout rather than hard-coded seed42
// scenery. The optional journal never blocks the player's existing free flight.
void open_notebook(journal::Notebook& notebook, const TerrainScene& scene) {
    std::array<journal::Spot, journal::count> spots{};
    std::size_t n = 0;
    const auto add = [&](journal::Place id, std::string_view title, std::string_view hint,
                         Vector2 xz, float radius) {
        spots[n++] = {id, title, hint, {xz.x, scene.field().ground(xz.x, xz.y), xz.y}, radius};
    };
    const auto first = scene.spawn().view().position;
    add(journal::Place::lookout, "The hillside lookout", "Begin high above the roofs.", {first.x, first.z}, 15);
    if (const auto* local = scene.district(); local && !local->stairs.empty()) {
        const auto& stairs = *std::ranges::max_element(local->stairs, {}, &streets::Stairway::run);
        add(journal::Place::staircase, "The long stair", "Follow a hillside lane to the longest stair.",
            stairs.at(stairs.run() * .5f), 11);
    }
    if (scene.streets()) {
        const auto it = std::ranges::find_if(scene.graph().edges, [](const auto& edge) {
            return edge.kind == roads::Class::tram && edge.line.size() > 2;
        });
        if (it != scene.graph().edges.end())
            add(journal::Place::tram, "The tram avenue", "Descend to the long tracks and overhead wires.",
                it->line[it->line.size()/2].xz, 19);
    }
    if (scene.field().coastal()) {
        const auto approach = scene.approaches();
        const Vector2 quay{approach.x, coast::quay(approach.x) + 1.f};
        add(journal::Place::quay, "The waterfront passage", "Walk south through a gap to the channel.", quay, 19);
        add(journal::Place::basin, "The eastern basin", "Follow the waterfront toward the basin.",
            {120.f, -210.f}, 20);
    }
    notebook.reset(scene.seed(), std::span(spots).first(n));
    static_cast<void>(notebook.load(journal::journal_file(scene.seed())));
}

std::filesystem::path architecture_file(terrain::Seed seed) {
    auto root = journal::data_directory();
    if (root.empty()) return {};
    return root / "architecture" / (std::to_string(seed) + ".txt");
}

void draw_notebook(const journal::Notebook& notebook, const View& view) {
    constexpr Color paper{231, 236, 228, 255}, soft{159, 180, 184, 255};
    const int width = std::min(530, std::max(320, GetScreenWidth() - 24));
    const int x = (GetScreenWidth() - width) / 2;
    const int y = std::max(12, GetScreenHeight() / 2 - 182);
    DrawRectangle(x, y, width, 365, {16, 29, 34, 240});
    DrawRectangleLines(x, y, width, 365, {130, 176, 176, 150});
    ui::text("FIELD NOTES", x + 20, y + 18, 24, paper);
    ui::text(TextFormat("%d places observed, %d photographed", notebook.visited(), notebook.photographed()),
             x + 20, y + 49, 17, soft);
    int line = y + 82;
    for (const auto& entry : notebook.entries()) {
        if (!entry.available) continue;
        const auto& spot = entry.spot;
        const float dx = spot.ground.x - view.position.x, dz = spot.ground.z - view.position.z;
        DrawCircle(x + 24, line + 8, 4, entry.photographed ? GOLD : entry.visited ? paper : soft);
        ui::text(spot.title.data(), x + 40, line, 18, paper);
        const auto status = entry.photographed ? "Photo recorded" : entry.visited ?
            TextFormat("Observed  %.0f m  (%+.0f, %+.0f)", std::hypot(dx, dz), spot.ground.x, spot.ground.z) : spot.hint.data();
        ui::text(status, x + 40, line + 22, 14, soft);
        line += 47;
    }
    ui::text("J  close  |  Gold: photographed   Pale: observed", x + 20, y + 335, 14, soft);
}

void draw_climate(const climate::System& clock, const climate::Sample& sample) {
    constexpr Color ink{223, 233, 238, 255};
    constexpr int width = 337, height = 114;
    const int x = GetScreenWidth() - width - 14;
    const int y = GetScreenWidth() >= 920 ? 14 : GetScreenHeight() - height - 14;
    if (x < 0 || y < 0) return;
    const int minutes = static_cast<int>(clock.hour() * 60) % (24 * 60);
    DrawRectangle(x, y, width, height, {23, 33, 45, 218});
    ui::text(TextFormat("JST %02d:%02d    Day %03d    %s", minutes / 60, minutes % 60,
                        static_cast<int>(clock.season_day()) + 1,
                        clock.day_rate() > 0 ? "Running" : "Held"), x + 12, y + 9, 17, ink);
    ui::text(TextFormat("Cloud %d%%  Rain %d%%  Snow %d%%",
                        static_cast<int>(sample.weather.cloud * 100),
                        static_cast<int>(sample.weather.rain * 100),
                        static_cast<int>(sample.weather.snow * 100)), x + 12, y + 32, 16, ink);
    ui::text(TextFormat("Fog %d%%   Wet %d%%",
                        static_cast<int>(sample.weather.fog * 100),
                        static_cast<int>(sample.weather.wetness * 100)), x + 12, y + 53, 16, ink);
    ui::text("T  Hold day    [ / ]  Hour", x + 12, y + 76, 16, GOLD);
    ui::text(", / .  Season", x + 12, y + 95, 16, GOLD);
}
} // namespace

int main(int argc, char** argv) {
    const auto options = parse_options({argv + 1, static_cast<std::size_t>(argc - 1)});
    if (!options) {
        std::fputs(
            "Usage: long-exposure [[--coast | --buildings | --parcels | --streets | --roads | --terrain] "
            "[--seed UINT32] [--fixed-light | --hour H --day D --day-rate R --weather-seconds S] [--transform-seconds S] [--mute] [--no-shadows] | "
            "--graybox | "
            "--reference]\n",
            stderr);
        return EXIT_FAILURE;
    }
    const Window window;
    if (!IsWindowReady()) return EXIT_FAILURE;
    const ui::Typography typography;
    std::optional<ReferenceScene> reference;
    std::optional<CityScene> city;
    std::vector<BoundingBox> solids;
    std::optional<TerrainScene> terrain_scene;
    TerrainDisplay display;
    Observer observer;
    if (options->scene == Scene::terrain || options->scene == Scene::roads ||
        options->scene == Scene::streets || options->scene == Scene::parcels ||
        options->scene == Scene::buildings || options->scene == Scene::coast) {
        if (!terrain_scene.emplace(options->scene).rebuild(options->seed)) return EXIT_FAILURE;
        observer = terrain_scene->spawn();
    } else if (options->scene == Scene::reference) {
        if (!reference.emplace().valid()) return EXIT_FAILURE;
    } else {
        auto site = district::build();
        if (!city.emplace(site).valid()) return EXIT_FAILURE;
        solids = std::move(site.solids);
    }

    SceneState state;
    life::System life;
    std::optional<life::Renderer> life_renderer;
    std::optional<terrain::Seed> life_seed, change_seed;
    transformation::System changes;
    std::optional<transformation::Renderer> change_renderer;
    photography::Camera camera;
    photography::Gallery gallery;
    soundscape::Soundscape sound(!options->mute && terrain_scene && terrain_scene->built_scene());
    sound.set_muted(options->mute);
    journal::Notebook notebook;
    std::optional<terrain::Seed> notebook_seed;
    const bool journal_enabled = options->scene == Scene::coast;
    bool journal_open = false, journal_dirty = false, journal_save_failed = false;
    float journal_retry = 0.f, change_save_seconds = 0.f;
    const auto save_notebook = [&] {
        if (!journal_dirty || !notebook_seed) return;
        journal_save_failed = !notebook.save(journal::journal_file(*notebook_seed));
        journal_dirty = journal_save_failed;
        journal_retry = 3.f;
    };
    const auto save_changes = [&] {
        if (!change_seed || options->transform_seconds) return;
        const auto path = architecture_file(*change_seed);
        if (!path.empty() && !changes.save(path))
            TraceLog(LOG_WARNING, "Could not save local architecture ages");
        change_save_seconds = 0.f;
    };
    const auto load_changes = [&] {
        if (options->transform_seconds) changes.set_elapsed(*options->transform_seconds);
        else if (change_seed) {
            const auto path = architecture_file(*change_seed);
            std::error_code ec;
            if (!path.empty() && std::filesystem::exists(path, ec) && !changes.load(path))
                TraceLog(LOG_WARNING, "Ignoring incompatible architecture snapshot");
        }
        change_save_seconds = 0.f;
    };
    float discovery_seconds = 0, audio_notice = 0, controls_hint_seconds = 5.f;
    if (terrain_scene && terrain_scene->built_scene() && terrain_scene->streets()) {
        life.rebuild(terrain_scene->field(), terrain_scene->graph(), terrain_scene->seed());
        life_seed = terrain_scene->seed();
        life_renderer.emplace();
        display.life = &life;
        display.life_renderer = &*life_renderer;
        change_renderer.emplace();
        if (changes.sync(terrain_scene->field(), terrain_scene->seed())) {
            change_seed = terrain_scene->seed();
            load_changes();
            static_cast<void>(change_renderer->update(changes));
        }
        display.transformations = &*change_renderer;
        if (journal_enabled && terrain_scene->field().coastal()) {
            open_notebook(notebook, *terrain_scene);
            notebook_seed = terrain_scene->seed();
        }
    }
    climate::System climate(options->seed);
    if (options->hour) climate.set_hour(*options->hour);
    if (options->day) climate.set_season_day(*options->day);
    if (options->day_rate) climate.set_day_rate(*options->day_rate);
    climate.set_weather_seconds(options->weather_seconds.value_or(850.0));
    double running_day_rate = climate.day_rate() > 0 ? climate.day_rate() : 2.0;
    bool shadows = !options->no_shadows;
    const bool dynamic_light = !options->fixed_light && terrain_scene.has_value();
    if (dynamic_light) display.weather = &climate;
    Pacing pacing;
    FrameHistory frames;
    bool show_stats = options->scene != Scene::buildings && options->scene != Scene::coast;
    bool capture = !reference;
    bool captured = false;
    int frame_limit = -1;
    while (!WindowShouldClose()) {
        const bool minimized = IsWindowMinimized();
        const bool focused = IsWindowFocused() && !minimized;
        const bool fullscreen = focused && IsKeyPressed(KEY_F11);
        if (fullscreen) ToggleFullscreen();
        if (focused && IsKeyPressed(KEY_F3)) show_stats = !show_stats;
        if (focused && !reference && IsKeyPressed(KEY_F1)) capture = !capture;
        const bool changed = captured != (focused && capture);
        if (changed) {
            captured = focused && capture;
            if (captured) {
                DisableCursor();
                // Align raylib and GLFW's virtual positions even if Wayland rejects the initial warp.
                SetMousePosition(0, 0);
            } else
                EnableCursor();
        }

        pacing.update(GetTime(), focused, IsKeyPressed(KEY_F8), IsKeyPressed(KEY_V));
        if (pacing.vsync() != IsWindowState(FLAG_VSYNC_HINT)) {
            if (pacing.vsync())
                SetWindowState(FLAG_VSYNC_HINT);
            else
                ClearWindowState(FLAG_VSYNC_HINT);
        }
        if (pacing.limit() != frame_limit) {
            frame_limit = pacing.limit();
            SetTargetFPS(frame_limit);
            frames = {};
        } else
            frames.add(GetFrameTime() * 1000);

        const bool active = captured && !changed && !fullscreen;
        if (active && terrain_scene) {
            if (IsKeyPressed(KEY_K)) { sound.set_muted(!sound.muted()); audio_notice = 2.f; }
            const int volume_step = static_cast<int>(IsKeyPressed(KEY_EQUAL)) -
                                    static_cast<int>(IsKeyPressed(KEY_MINUS));
            if (volume_step) {
                sound.set_volume(sound.volume() + .10f * static_cast<float>(volume_step));
                audio_notice = 2.f;
            }
            if (!camera.active() && IsKeyPressed(KEY_U)) {
                if (gallery.active()) gallery.close();
                else { gallery.open(journal::data_directory()); journal_open = false; }
            }
            if (gallery.active()) {
                gallery.step(static_cast<int>(IsKeyPressed(KEY_RIGHT)) - static_cast<int>(IsKeyPressed(KEY_LEFT)));
            }
            if (!gallery.active() && IsKeyPressed(KEY_F)) {
                if (camera.active()) {
                    if (camera.capturing()) sound.capture_end();
                    camera.leave();
                }
                else {
                    // A viewfinder always begins with the actual visible city,
                    // not the engineering comparison or proxy volumes.
                    if (terrain_scene->comparing() && terrain_scene->compare())
                        observer.resettle(terrain_scene->field());
                    if (terrain_scene->preview()) {
                        terrain_scene->toggle_preview();
                        observer.resettle(terrain_scene->field());
                    }
                    camera.enter();
                    journal_open = false;
                    display.mode = TerrainMode::shaded;
                    display.road = RoadMode::final;
                    display.parcel = ParcelMode::off;
                    display.contours = display.features = false;
                }
            }
            if (camera.composing()) {
                camera.change_shutter(static_cast<int>(IsKeyPressed(KEY_UP)) -
                                      static_cast<int>(IsKeyPressed(KEY_DOWN)));
                camera.change_iso(static_cast<int>(IsKeyPressed(KEY_RIGHT)) -
                                  static_cast<int>(IsKeyPressed(KEY_LEFT)));
                if (IsKeyPressed(KEY_SPACE) && observer.fade() == 0.f && !terrain_scene->comparing() &&
                    !terrain_scene->preview() && display.mode == TerrainMode::shaded &&
                    display.road == RoadMode::final && display.parcel == ParcelMode::off &&
                    !display.features && !display.contours &&
                    camera.start(observer.view(), terrain_scene->seed(),
                        climate.sample({observer.view().position.x, observer.view().position.z}),
                        climate.weather_seconds(), dynamic_light)) sound.capture_start();
            } else if (camera.reviewing()) {
                if (IsKeyPressed(KEY_ENTER)) {
                    if (const auto saved = camera.save(journal::data_directory()); saved &&
                        notebook_seed && saved->seed == *notebook_seed && notebook.photograph(saved->pose.position)) {
                        journal_dirty = true;
                        save_notebook();
                    }
                }
                if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_BACKSPACE)) camera.cancel();
            } else if (camera.capturing() && IsKeyPressed(KEY_BACKSPACE)) {
                sound.capture_end();
                camera.cancel();
            }
        }
        const bool navigation = active && !gallery.active() && !camera.capturing() && !camera.reviewing();
        if (navigation && terrain_scene) {
            if (IsKeyPressed(KEY_Z)) shadows = !shadows;
            if (notebook_seed == terrain_scene->seed() && terrain_scene->field().coastal() &&
                terrain_scene->field().architecture() && !camera.active() && IsKeyPressed(KEY_J))
                journal_open = !journal_open;
            if (dynamic_light) {
                if (IsKeyPressed(KEY_T)) {
                    if (climate.day_rate() > 0) {
                        running_day_rate = climate.day_rate();
                        climate.set_day_rate(0);
                    } else climate.set_day_rate(running_day_rate);
                }
                const int hours = static_cast<int>(IsKeyPressed(KEY_RIGHT_BRACKET)) -
                                  static_cast<int>(IsKeyPressed(KEY_LEFT_BRACKET));
                const int months = static_cast<int>(IsKeyPressed(KEY_PERIOD)) -
                                   static_cast<int>(IsKeyPressed(KEY_COMMA));
                if (hours) climate.set_hour(climate.hour() + hours);
                if (months) climate.set_season_day(climate.season_day() + 30 * months);
            }
            if (!camera.active()) {
                if (IsKeyPressed(KEY_F2))
                    display.mode = static_cast<TerrainMode>((static_cast<int>(display.mode) + 1) % 4);
                if (IsKeyPressed(KEY_F4)) display.contours = !display.contours;
                if (IsKeyPressed(KEY_F7)) display.features = !display.features;
                if (options->scene == Scene::coast && IsKeyPressed(KEY_C)) {
                    terrain_scene->toggle_coast();
                    observer.resettle(terrain_scene->field());
                }
                if (terrain_scene->streets()) {
                    if (terrain_scene->field().development()) {
                        if (IsKeyPressed(KEY_G) && terrain_scene->field().architecture()) {
                            terrain_scene->toggle_plants();
                            observer.resettle(terrain_scene->field());
                        }
                        if (IsKeyPressed(KEY_H)) terrain_scene->toggle_detail();
                        if (IsKeyPressed(KEY_L)) {
                            display.road = RoadMode::final;
                            display.parcel = static_cast<ParcelMode>((static_cast<int>(display.parcel) + 1) %
                                                                     static_cast<int>(ParcelMode::count));
                        }
                        if (IsKeyPressed(KEY_M) || (terrain_scene->built_scene() && IsKeyPressed(KEY_N))) {
                            if (IsKeyPressed(KEY_M))
                                terrain_scene->toggle_preview();
                            else
                                terrain_scene->toggle_buildings();
                            observer.resettle(terrain_scene->field());
                        }
                    }
                    if (IsKeyPressed(KEY_F9) && !terrain_scene->comparing()) {
                        display.parcel = ParcelMode::off;
                        display.road = static_cast<RoadMode>((static_cast<int>(display.road) + 1) %
                                                             static_cast<int>(terrain_scene->district()
                                                                                  ? RoadMode::count
                                                                                  : RoadMode::orientation));
                    }
                    if ((IsKeyPressed(KEY_P) && terrain_scene->toggle_primary()) ||
                        (IsKeyPressed(KEY_B) && terrain_scene->toggle_parcels())) {
                        display.parcel = ParcelMode::off;
                        display.road = RoadMode::final;
                        observer.resettle(terrain_scene->field());
                    }
                    if (IsKeyPressed(KEY_F10) && terrain_scene->compare())
                        observer.resettle(terrain_scene->field());
                }
                const bool next = IsKeyPressed(KEY_F5), previous = IsKeyPressed(KEY_F6);
                if (next != previous) {
                    if (terrain_scene->rebuild(next ? terrain_scene->seed() + 1 : terrain_scene->seed() - 1)) {
                        observer.resettle(terrain_scene->field());
                        climate.set_seed(terrain_scene->seed());
                        sound.reset_position();
                        journal_open = false;
                    } else
                        TraceLog(LOG_WARNING, "Terrain rebuild failed, keeping previous seed");
                }
            }
        }
        if (terrain_scene && navigation && IsKeyPressed(KEY_R)) {
            observer = terrain_scene->spawn();
            sound.reset_position();
        } else if (!reference && navigation)
            observer.update(sample_input(), GetFrameTime(), true, solids,
                            terrain_scene ? &terrain_scene->field() : nullptr);
        else if (!reference)
            observer.update({}, GetFrameTime(), false, solids,
                            terrain_scene ? &terrain_scene->field() : nullptr);
        state.update(GetFrameTime(), reference ? focused : active);
        display.water_seconds = static_cast<float>(state.water_seconds);
        if (dynamic_light) climate.update(GetFrameTime(), active);
        if (life_renderer) {
            if (terrain_scene->field().architecture() && terrain_scene->streets() &&
                life_seed != terrain_scene->seed()) {
                life.rebuild(terrain_scene->field(), terrain_scene->graph(), terrain_scene->seed());
                life_seed = terrain_scene->seed();
            }
            display.life = life_seed == terrain_scene->seed() ? &life : nullptr;
            if (journal_enabled && terrain_scene->field().coastal() && terrain_scene->field().architecture() &&
                notebook_seed != terrain_scene->seed()) {
                save_notebook();
                if (journal_dirty) TraceLog(LOG_WARNING, "Could not save field notes for previous district");
                journal_dirty = journal_save_failed = false;
                open_notebook(notebook, *terrain_scene);
                notebook_seed = terrain_scene->seed();
            }
            if (life_seed == terrain_scene->seed()) life.update(GetFrameTime(), active);
            if (active && !terrain_scene->comparing() && terrain_scene->field().architecture() &&
                terrain_scene->field().coastal() && notebook_seed == terrain_scene->seed() && notebook.visit(observer.view().position, observer.aerial())) {
                journal_dirty = true;
                save_notebook();
                discovery_seconds = 3.f;
            }
        }
        if (change_renderer) {
            if (terrain_scene->field().architecture() && change_seed != terrain_scene->seed()) {
                save_changes();
                if (changes.sync(terrain_scene->field(), terrain_scene->seed())) {
                    change_seed = terrain_scene->seed();
                    load_changes();
                }
            }
            display.transformations = change_seed == terrain_scene->seed() ? &*change_renderer : nullptr;
            if (change_seed == terrain_scene->seed()) {
                changes.update(GetFrameTime(), observer.view().position, active);
                if (active) change_save_seconds += std::min(GetFrameTime(), .1f);
                if (change_save_seconds >= 30.f && !options->transform_seconds) save_changes();
                if (terrain_scene->field().architecture() && !gallery.active() && !camera.reviewing())
                    static_cast<void>(change_renderer->update(changes));
            }
        }
        if (active) {
            const float dt = std::min(GetFrameTime(), .1f);
            discovery_seconds = std::max(0.f, discovery_seconds - dt);
            audio_notice = std::max(0.f, audio_notice - dt);
            controls_hint_seconds = std::max(0.f, controls_hint_seconds - dt);
            journal_retry = std::max(0.f, journal_retry - dt);
            if (journal_dirty && journal_retry == 0.f) save_notebook();
        }
        if (minimized) {
            if (sound.available()) sound.update({}, {}, 0.f, false);
            // Desktop raylib waits for events here unless FLAG_WINDOW_ALWAYS_RUN is set.
            PollInputEvents();
            continue;
        }
        const auto eye = observer.view().position;
        const climate::Sample surroundings = climate.sample({eye.x, eye.z});
        if (sound.available() && terrain_scene) {
            const auto* graph = !terrain_scene->comparing() && terrain_scene->streets() ? &terrain_scene->graph() : nullptr;
            const auto& field = terrain_scene->field();
            const auto surface = !observer.aerial() && observer.speed() > .001f
                ? soundscape::surface_at(eye, &field, graph) : soundscape::Surface::soil;
            const auto shelter = observer.aerial() ? 0.f : soundscape::shelter_at(eye, &field);
            std::array<soundscape::Emitter, life::System::capacity> emitters{};
            std::size_t n = 0;
            if (life_seed == terrain_scene->seed() && field.architecture() &&
                !terrain_scene->preview() && !terrain_scene->comparing())
                for (const auto& actor : life.actors()) {
                    if (!actor.visible || n == emitters.size() || (!field.coastal() && actor.kind == life::Kind::ferry))
                        continue;
                    const auto kind = actor.kind == life::Kind::tram ? soundscape::Kind::tram :
                                      actor.kind == life::Kind::ferry ? soundscape::Kind::ferry : soundscape::Kind::pedestrian;
                    emitters[n++] = {actor.id, kind, actor.position, std::hypot(actor.velocity.x, actor.velocity.z)};
                }
            const soundscape::Listener listener{eye, observer.view().yaw, observer.aerial(), observer.speed(),
                                                surface, field.coastal(), shelter};
            auto acoustics = surroundings;
            if (!dynamic_light) acoustics.weather = {};
            sound.update(listener, acoustics, GetFrameTime(), active, std::span(emitters).first(n));
        }
        Lighting lighting = dynamic_light
            ? climate::lighting(surroundings, climate.weather_seconds()) : Lighting{};
        lighting.cast_shadows = shadows;
        BeginDrawing();
        if (gallery.active()) gallery.draw();
        else if (terrain_scene && camera.capturing()) {
            terrain_scene->prepare_photo(camera.pose(), lighting, display.transformations);
            if (camera.begin_scene()) {
                terrain_scene->draw(camera.pose(), display, lighting);
                camera.end_scene(active ? GetFrameTime() : 0.f);
                if (camera.reviewing()) sound.capture_end();
            } else terrain_scene->draw(observer.view(), display, lighting);
        } else if (camera.reviewing()) camera.draw_review();
        else if (terrain_scene) {
            terrain_scene->draw(observer.view(), display, lighting);
            if (!camera.active()) draw_legend(*terrain_scene, display);
        } else if (city)
            city->draw(observer.view());
        else
            reference->draw(state);
        if (!gallery.active() && !camera.active() && observer.fade() > 0)
            DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, observer.fade()));
        if (!gallery.active() && !camera.active() && (show_stats || pacing.benchmark))
            draw_stats(pacing, frames, observer, city ? city->triangles() : 0,
                       terrain_scene ? &*terrain_scene : nullptr, display);
        if (!gallery.active() && !camera.active() && dynamic_light && show_stats) draw_climate(climate, surroundings);
        const bool notebook_current = terrain_scene && notebook_seed == terrain_scene->seed() &&
            terrain_scene->field().architecture() && terrain_scene->field().coastal();
        if (!gallery.active() && !camera.active() && notebook_current && journal_open)
            draw_notebook(notebook, observer.view());
        else if (!gallery.active() && !camera.active() && notebook_current && discovery_seconds > 0) {
            const char* message = journal_save_failed ? "Location noted; could not save" :
                                                        "Location recorded  |  J  Field notes";
            ui::text(message, GetScreenWidth() - ui::measure(message, 16) - 20, GetScreenHeight() - 32, 16,
                     {232, 241, 238, 230});
        }
        if (camera.active()) camera.draw_overlay();
        if (controls_hint_seconds > 0 && terrain_scene && terrain_scene->built_scene() &&
            !camera.active() && !gallery.active() && !journal_open && !show_stats) {
            const char* message = "F  Viewfinder    J  Field notes    U  Photographs";
            const int width = ui::measure(message, 16);
            DrawRectangle(GetScreenWidth()-width-40, 16, width+24, 30, {16,29,34,170});
            ui::text(message, GetScreenWidth()-width-28, 23, 16, {232,241,238,240});
        }
        if (audio_notice > 0) {
            const char* msg = !sound.available() ? "Audio unavailable" : sound.muted() ? "Sound muted" :
                TextFormat("Sound %d%%", static_cast<int>(sound.volume() * 100.f));
            ui::text(msg, 20, GetScreenHeight() - 34, 18, WHITE);
        }
        if (!reference && !capture)
            ui::text("F1  Resume exploration", GetScreenWidth() - 260, GetScreenHeight() - 40, 20, WHITE);
        EndDrawing();
    }
    save_notebook();
    save_changes();
}
