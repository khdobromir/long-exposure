#include "photography.hpp"

#include <raylib.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <chrono>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(EXIT_FAILURE);
    }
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
        const auto result = camera.save(output);
        require(result.has_value(), "PNG+metadata export failed");
        require(std::filesystem::is_regular_file(result->image) && std::filesystem::is_regular_file(result->metadata),
                "Both files are required");
        Image im = LoadImage(result->image.string().c_str());
        require(IsImageValid(im) && im.width == result->width && im.height == result->height,
                "PNG dimensions equal metadata");
        const auto upper = read(im, 16, 16), lower = read(im, 16, 189);
        require(upper.g==GREEN.g && upper.b==GREEN.b && lower.b==BLUE.b && lower.g==BLUE.g, "Vertical orientation and static marker preserved");
        const auto empty = read(im, 160, 15);
        require(empty.r < 5 && empty.g < 5 && empty.b < 5, "HUD not baked into the photograph");
        // RED is [230,41,55] in raylib, resulting in a linear-light 1/15 exposure.
        const auto expected = 230.f * std::pow(1.f/15.f, 1.f/2.2f);
        for (int k = 0; k < 15; ++k) {
            const auto value = read(im, 48+k*18, 113);
            require(std::abs(static_cast<float>(value.r) - expected) < 5.f,
                    "Every actual moving-light position must survive at the time-weighted amplitude");
            require(read(im, 56+k*18, 113).r < 5, "No fake interpolation/smearing of the light path");
        }
        UnloadImage(im);
        require(!camera.save(output).has_value(), "One review cannot create duplicate photographs");
        camera.cancel();
        require(camera.composing() && !camera.saved(), "Cancel releases capture and remains in viewfinder");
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
        require(!camera.save({}).has_value() && !camera.saved(), "Empty destination cannot save in the working directory");
        const auto unequal = camera.save(output);
        require(unequal.has_value(), "Second exposure export");
        im = LoadImage(unequal->image.string().c_str());
        const auto response = read(im, 180, 90);
        const float weight = std::pow(2.f * .05f / .25f, 1.f / 2.2f);
        require(std::abs(static_cast<float>(response.r) - patch.r * weight) < 3.f &&
                std::abs(static_cast<float>(response.g) - patch.g * weight) < 3.f,
                "Sample time and ISO influence actual output light");
        UnloadImage(im);
        camera.cancel();
        camera.change_shutter(-2); // short shutter again
        require(camera.start(view, 42, at, 0), "Repeat exposure can allocate fresh resources");
        camera.cancel();
        require(camera.composing(), "Cancel an in-progress exposure safely");
        camera.leave();
        require(!camera.active(), "Return to ordinary scene");
        std::printf("Photo GPU fixture passed: %s (%u samples)\n", result->image.string().c_str(), result->samples);
    }
    CloseWindow();
}
