#include "life.hpp"
#include "photography.hpp"
#include "profiling.hpp"
#include "scene.hpp"
#include "ui_text.hpp"

#include <external/glad.h>
#include <rlgl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
constexpr unsigned seed = 42;
constexpr int warmup = 60;

struct Case {
    std::string_view name;
    View pose;
    double weather, hour = 21.2, day = 188;
};

constexpr View tram{{15.5f, 0, -161.68f}, -57, -5, 59};
constexpr Case cases[]{
    {"day", {{-16, 0, -165}, 67, -4, 57}, 1470, 16, 104},
    {"wet", tram, 195}, {"rain", tram, 0}, {"street", tram, 360},
    {"low", {{12, 2.95f, -167.1f}, -70, -9, 48}, 195},
    {"shutters", {{19, 0, -180}, 41, -4, 51}, 1470, 16, 104},
    {"glaze", {{-72.6f, 30.5f, -1.8f}, 17, -26, 49}, 1470, 16, 104},
    {"shop", {{3, 0, -180}, -6, -10, 59}, 195},
    {"passage", {{5.7f, 0, -181}, 0, -5, 54}, 195},
    {"exit", {{5.7f, 0, -191}, 0, -5, 54}, 3320, 16, 104},
    {"elevated", {{15.5013f, 6.9f, -161.68f}, -51.6592f, -11.6829f, 62}, 360},
    {"harbour", {{-38, 22, -153}, 28, -10, 56}, 3320, 17, 104},
    {"stairs", {{-73.1598f, 0, 12.2873f}, 31.618f, -11, 50}, 3320, 16, 104},
};

double ms(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

double thread_ms() {
#ifdef CLOCK_THREAD_CPUTIME_ID
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) == 0)
        return static_cast<double>(t.tv_sec) * 1000 + static_cast<double>(t.tv_nsec) * 1e-6;
#endif
    return NAN;
}

struct Frame {
    double cpu, submit, present, wall;
};

// One delayed query per sample, including the last frame before a cancelled run.
struct Timers {
    std::vector<GLuint> ids;
    explicit Timers(std::size_t count) {
        GLint bits = 0;
        if (!LE_TRACY_ENABLED && !LE_MARKERS_ENABLED)
            glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &bits);
        if (bits) {
            ids.resize(count);
            glGenQueries(static_cast<GLsizei>(count), ids.data());
        }
    }
    ~Timers() {
        if (!ids.empty()) glDeleteQueries(static_cast<GLsizei>(ids.size()), ids.data());
    }
    Timers(const Timers&) = delete;
    Timers& operator=(const Timers&) = delete;
};

bool run(const Case& preset, const fs::path& out, double shutter, int hz, Clock::time_point boot) {
    const FrameProfiler profiler;
    const ui::Typography type;
    TerrainScene scene(Scene::coast);
    if (!scene.rebuild(seed)) return false;
    life::Renderer actors;
    life::System life;
    life.rebuild(scene.field(), scene.graph(), seed);
    transformation::System changes;
    transformation::Renderer buildings;
    if (!actors.valid() || !changes.sync(scene.field(), seed)) return false;
    changes.set_elapsed(0);
    if (!buildings.update(changes)) return false;
    climate::System climate(seed);
    climate.set_hour(preset.hour);
    climate.set_season_day(preset.day);
    climate.set_weather_seconds(preset.weather);
    climate.set_day_rate(0);
    TerrainDisplay display{.weather = &climate, .life = &life, .life_renderer = &actors,
                           .transformations = &buildings};
    const View pose = preset.pose.position.y > 0 ? preset.pose : Observer(scene.field(), preset.pose).view();
    const auto [x, y, z] = pose.position;
    const auto initial = climate.sample({x, z});
    photography::Camera camera;
    const auto timing = scene.timings();
    std::ofstream info(out / "run.txt");
    if (!info) return false;
    info << "init_ms=" << ms(boot) << " district_ms=" << timing.total << " upload_ms=" << timing.upload
         << "\nOpenGL " << glGetString(GL_VERSION) << " / " << glGetString(GL_RENDERER)
         << "\nbuild=" << LE_CONFIGURATION << " tracy=" << LE_TRACY_ENABLED << " markers=" << LE_MARKERS_ENABLED
         << " drawable=" << GetRenderWidth() << 'x' << GetRenderHeight() << " cap=" << hz
         << " vsync_requested=" << IsWindowState(FLAG_VSYNC_HINT)
         << "\ncase=" << preset.name << " seed=" << seed << " xyz=" << x << ',' << y << ',' << z
         << " yaw=" << pose.yaw << " pitch=" << pose.pitch << " vfov=" << pose.fov
         << "\nday=" << climate.season_day() << " jst=" << climate.hour() << " weather_s=" << climate.weather_seconds()
         << " rain=" << initial.weather.rain << " wetness=" << initial.weather.wetness
         << " actor_s=" << life.seconds() << " shutter_s=" << shutter << " iso=400\n";

    // Warm up without advancing any simulation clock. The still is outside the timing interval.
    for (int i = 0; i < warmup; ++i) {
        if (WindowShouldClose() || GetRenderWidth() != 1920 || GetRenderHeight() != 1080) return false;
        BeginDrawing();
        scene.draw(pose, display, climate::lighting(initial, climate.weather_seconds()));
        if (i == 1) {
            rlDrawRenderBatchActive();
            Image image = LoadImageFromScreen();
            const bool ok = image.width == 1920 && image.height == 1080 &&
                            ExportImage(image, (out / "view.png").string().c_str());
            UnloadImage(image);
            if (!ok) {
                EndDrawing();
                return false;
            }
        }
        EndDrawing();
        profiler.end_frame();
    }

    const float dt = 1.f / static_cast<float>(hz);
    const bool taking_photo = shutter > 0;
    const auto count = static_cast<std::size_t>(std::ceil((taking_photo ? shutter : 4) * hz));
    std::vector<Frame> frames(count);
    const Timers timers(count);
    const bool timed = !timers.ids.empty();
    double opening = 0;
    // Keep swap/event time separate from the software cap.
    SetTargetFPS(0);
    for (std::size_t i = 0; i < count; ++i) {
        if (WindowShouldClose() || GetRenderWidth() != 1920 || GetRenderHeight() != 1080) return false;
        const auto start = Clock::now();
        const double cpu = thread_ms();
        if (taking_photo && i == 0) {
            camera.enter();
            const auto& speeds = photography::shutter_values;
            const auto speed = std::ranges::find(speeds, shutter);
            if (speed == speeds.end()) return false;
            camera.change_shutter(static_cast<int>(speed - speeds.begin()) - photography::default_shutter);
            camera.change_iso(1);
            if (!camera.start(pose, seed, initial, climate.weather_seconds())) return false;
            opening = ms(start);
        }
        climate.update(dt, true);
        life.update(dt, true);
        changes.update(dt, pose.position, true);
        if (!buildings.update(changes)) return false;
        display.water_seconds += dt;
        auto light = climate::lighting(climate.sample({x, z}), climate.weather_seconds());
        if (timed) glBeginQuery(GL_TIME_ELAPSED, timers.ids[i]);
        BeginDrawing();
        if (taking_photo) {
            scene.prepare_photo(pose, light, &buildings, i == 0);
            light.photo = camera.begin_scene(dt);
            if (!light.photo) {
                if (timed) glEndQuery(GL_TIME_ELAPSED);
                EndDrawing();
                return false;
            }
        }
        scene.draw(pose, display, light);
        if (taking_photo) {
            camera.end_scene();
            camera.draw_overlay();
        }
        // Include the final UI batch. Read queries only after the measured sequence.
        rlDrawRenderBatchActive();
        if (timed) glEndQuery(GL_TIME_ELAPSED);
        const double submit = ms(start);
        const double active = thread_ms() - cpu;
        EndDrawing();
        const double presented = ms(start);
        const double remaining = 1. / hz - ms(start) * .001;
        if (remaining > 0) WaitTime(remaining);
        frames[i] = {active, submit, presented - submit, ms(start)};
        profiler.end_frame();
    }
    if (taking_photo) {
        const auto save = Clock::now();
        if (!camera.reviewing() || !camera.save(out)) return false;
        const double readback = ms(save);
        const auto result = camera.finish_save(true);
        if (!result || result->samples != count || result->sampled_seconds != shutter ||
            result->iso != 400 || result->width != 1920 || result->height != 1080) return false;
        info << "open_ms=" << opening << " readback_and_dispatch_ms=" << readback
             << " save_total_ms=" << ms(save) << '\n';
    }
    std::ofstream csv(out / "frames.csv");
    csv << "sample,cpu_ms,submit_ms,present_ms,limit_ms,wall_ms,gpu_ms\n";
    for (std::size_t i = 0; i < count; ++i) {
        const auto& f = frames[i];
        GLuint64 ns = 0;
        if (timed) glGetQueryObjectui64v(timers.ids[i], GL_QUERY_RESULT, &ns);
        csv << i << ',' << f.cpu << ',' << f.submit << ',' << f.present << ','
            << f.wall - f.submit - f.present << ',' << f.wall << ','
            << (timed ? static_cast<double>(ns) * 1e-6 : NAN) << '\n';
    }
    csv.close();
    info.close();
    return csv && info;
}
} // namespace

int main(int argc, char** argv) {
    const auto boot = Clock::now();
    const auto match = std::ranges::find(cases, argc > 1 ? argv[1] : "", &Case::name);
    const std::string_view duration = argc > 3 ? argv[3] : "0";
    const std::string_view rate = argc > 4 ? argv[4] : "60";
    if (argc < 3 || argc > 5 || match == std::end(cases) || (rate != "30" && rate != "60") ||
        (duration != "0" && duration != "1/60" && duration != "2" && duration != "8")) {
        std::cerr << "Usage: graphics-check CASE NEW_DIRECTORY [0|1/60|2|8] [30|60]\n";
        return 2;
    }
    std::error_code error;
    if (!fs::create_directories(argv[2], error)) {
        std::cerr << "Provide a new writable output directory.\n";
        return 2;
    }
    SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(1920, 1080, "Long Exposure comparison");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);
    const double shutter = duration == "1/60" ? 1. / 60 : duration[0] - '0';
    const bool success = run(*match, argv[2], shutter, rate == "30" ? 30 : 60, boot);
    CloseWindow();
    if (!success) std::cerr << "Comparison failed or interrupted. Check drawable size and output files.\n";
    return success ? 0 : 1;
}
