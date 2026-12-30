#include "photography.hpp"

#include <raylib.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <chrono>
#include <fstream>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

// Fixture colours are normalized linear intensities in the scene attachment.
float display(unsigned char channel, float weight = 1.f) {
    const float x = static_cast<float>(channel) * weight / 255.f;
    const float excess = std::max(x - .58f, 0.f);
    return 255.f * std::pow(std::min(x, .58f) + excess / (1.f + excess / .42f), 1.f/2.2f);
}

Color read(Image im, int x, int y) { return GetImageColor(im, x, y); }
}

int main(int argc, char** argv) {
    using namespace photography;
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(360, 240, "Actual GPU photograph validation");
    require(IsWindowReady(), "Window/context unavailable");
    // Art test uses a strict 15-frame light path and an asymmetric static
    // marker. It's an isolated GPU fixture, not a city screenshot.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto output = argc > 1 ? std::filesystem::path(argv[1]) :
        std::filesystem::current_path() / "validation" / "photography" / ("run-" + std::to_string(stamp));
    {
        photography::Camera camera;
        camera.enter();
        require(camera.composing(), "Viewfinder state");
        camera.change_shutter(2); // 1/4 s, fifteen samples at 60 Hz
        const View view{};
        const climate::Sample at{};
        require(camera.start(view, 42, at, 0), "Floating-point photo RT/shaders missing");
        unsigned tick = 0;
        while (camera.capturing() && tick < 17u) {
            BeginDrawing();
            require(camera.begin_scene(), "Photo frame must have its own RT");
            ClearBackground(BLACK);
            DrawRectangle(8, 8, 25, 30, GREEN);
            DrawRectangle(8, 180, 25, 26, BLUE);
            DrawRectangle(45+static_cast<int>(tick)*18, 110, 8, 8, RED);
            camera.end_scene(1.f/60.f);
            // Deliberate bright UI occluder. It must not be in exported PNG.
            DrawRectangle(125, 3, 80, 46, YELLOW);
            EndDrawing();
            ++tick;
        }
        require(camera.reviewing() && camera.samples() == 15u, "Quarter-second real integration");
        require(camera.save(output) && camera.saving(), "One export in flight");
        require(!camera.save(output), "No duplicate while exporting");
        const auto result = camera.finish_save(true);
        require(result.has_value(), "PNG+metadata export failed");
        require(std::filesystem::is_regular_file(result->image) && std::filesystem::is_regular_file(result->metadata),
                "Both files are required");
        Image im = LoadImage(result->image.string().c_str());
        require(IsImageValid(im) && im.width == result->width && im.height == result->height,
                "PNG dimensions equal metadata");
        const auto upper = read(im, 16, 16), lower = read(im, 16, 189);
        require(std::abs(upper.g-display(GREEN.g)) < 1.f && std::abs(upper.b-display(GREEN.b)) < 1.f &&
                std::abs(lower.b-display(BLUE.b)) < 1.f && std::abs(lower.g-display(BLUE.g)) < 1.f,
                "Vertical orientation and static marker preserved");
        const auto empty = read(im, 160, 15);
        require(empty.r < 5 && empty.g < 5 && empty.b < 5, "HUD not baked into the photograph");
        // RED is [230,41,55] in raylib, resulting in a linear-light 1/15 exposure.
        const auto expected = display(RED.r, 1.f/15.f);
        for (int k = 0; k < 15; ++k) {
            const auto value = read(im, 48+k*18, 113);
            require(std::abs(static_cast<float>(value.r) - expected) < 5.f,
                    "Every actual moving-light position must survive at the time-weighted amplitude");
            require(read(im, 56+k*18, 113).r < 5, "No fake interpolation/smearing of the light path");
        }
        UnloadImage(im);
        require(!camera.save(output), "One review cannot create duplicate photographs");
        camera.cancel();
        require(camera.composing() && !camera.saved(), "Cancel ends review and remains in viewfinder");
        // Unequal time intervals verify the integral, not just frame counting.
        camera.change_iso(1); // ISO 400, gain 2
        require(camera.start(view, 42, at, 0), "Repeat exposure can allocate fresh resources");
        const Color patch{128, 64, 32, 255};
        for (const auto& frame : std::array{std::pair{.10f, BLACK}, std::pair{.05f, patch}, std::pair{.10f, BLACK}}) {
            BeginDrawing();
            require(camera.begin_scene(), "Repeat sample render target");
            ClearBackground(frame.second);
            camera.end_scene(frame.first);
            EndDrawing();
        }
        require(camera.reviewing() && camera.samples() == 3u, "Irregular time-weighted exposure completed");
        require(!camera.save({}) && !camera.saved(), "Empty destination cannot save in the working directory");
        const auto blocked = output / "blocked";
        std::ofstream(blocked) << "file instead of directory";
        require(camera.save(blocked) && !camera.finish_save(true) && !camera.saved(),
                "Worker reports failed directory creation without losing review");
        require(camera.save(output), "Retry failed export");
        camera.leave();
        camera.enter();
        require(camera.start({{4,5,6}},305,at,12), "Another seed while saving");
        const auto unequal = camera.finish_save(true);
        require(unequal && unequal->seed == 42 && unequal->image != result->image &&
                !camera.saved() && camera.capturing(), "Completion belongs to the old review");
        camera.cancel();
        require(unequal.has_value(), "Second exposure export");
        im = LoadImage(unequal->image.string().c_str());
        const auto response = read(im, 180, 90);
        const float weight = 2.f * .05f / .25f;
        require(std::abs(static_cast<float>(response.r) - display(patch.r, weight)) < 3.f &&
                std::abs(static_cast<float>(response.g) - display(patch.g, weight)) < 3.f,
                "Sample time and ISO influence actual output light");
        UnloadImage(im);
        camera.cancel();
        camera.change_shutter(-2); // short shutter again
        require(camera.start(view, 42, at, 0), "Repeat exposure can allocate fresh resources");
        camera.cancel();
        require(camera.composing(), "Cancel an in-progress exposure safely");
        require(camera.start({{4,5,6}},305,at,12), "Last shot");
        BeginDrawing();
        require(camera.begin_scene(), "Last scene");
        ClearBackground(RED);
        camera.end_scene(.1f);
        EndDrawing();
        require(camera.save(output / "shutdown"), "Save on shutdown");
        camera.leave();
        require(!camera.active(), "Return to ordinary scene");
        std::printf("Photo GPU fixture passed: %s (%u samples)\n", result->image.string().c_str(), result->samples);
    }
    unsigned files = 0;
    for (const auto& entry : std::filesystem::directory_iterator(output / "shutdown" / "photographs")) {
        ++files;
        if (entry.path().extension() == ".json") {
            std::ifstream in(entry.path());
            const std::string text(std::istreambuf_iterator<char>(in), {});
            require(text.contains("time-weighted scene-linear light") && text.contains("\"seed\": 305") && text.contains("[4,5,6]") &&
                    text.contains("\"weather_seconds_at_open\": 12"), "Matching metadata");
        } else {
            auto image = LoadImage(entry.path().string().c_str());
            require(IsImageValid(image) && read(image,2,2).r > 200, "Shutdown wrote final image");
            UnloadImage(image);
        }
    }
    require(files == 2, "Shutdown completes both outputs without temporary files");
    CloseWindow();
}
