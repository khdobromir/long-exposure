#include "photography.hpp"
#include "life.hpp"
#include "road_surface.hpp"
#include <raymath.h>

#include <raylib.h>
#include <external/glad.h>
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

namespace photography {
struct CameraCheck {
    static void tram(const std::filesystem::path& output) {
        const auto terrain=terrain::generate(42);
        const auto network=roads::generate(terrain);
        const auto district=roads::integrate(terrain,network.graph,terrain::coast);
        life::System city;
        city.rebuild(district.field,network.graph,42);
        life::Renderer renderer;
        require(renderer.valid() && city.actors().size()>=2, "Tram test service");
        Camera camera;
        camera.enter();
        camera.change_shutter(3); // one second
        const auto shoot = [&](int hz, bool pole) {
            const auto target=life::tram_lights(city.sample_at(1,city.seconds()+.5)).left;
            const View view{target+Vector3{6,0,6},-45,0,28};
            camera.cancel();
            require(camera.start(view,42,{},0), "Tram exposure");
            auto service=city;
            Lighting light;
            light.sky_horizon={};
            light.sunlight={};
            const float dt=1.f/static_cast<float>(hz);
            for (int i=0; i<hz; ++i) {
                service.update(dt,true);
                BeginDrawing();
                light.photo=camera.begin_scene(dt);
                require(light.photo, "Tram sample");
                ClearBackground(BLACK);
                BeginMode3D({view.position,target,{0,1,0},view.fov,CAMERA_PERSPECTIVE});
                if (pole) DrawCube((target+view.position)*.5f,.12f,2,.12f,BLACK);
                renderer.draw(service,view,light,true,{});
                EndMode3D();
                camera.end_scene();
                EndDrawing();
            }
            require(camera.reviewing(), "Tram review");
            if (hz==30) {
                require(camera.save(output / (pole ? "pole" : "clear")) && camera.finish_save(true),
                        "Tram test export");
            }
            std::array<float,720> row{};
            glBindFramebuffer(GL_READ_FRAMEBUFFER,camera.integral_.id);
            glReadPixels(0,120,360,1,GL_RED,GL_FLOAT,row.data());
            glReadPixels(0,190,360,1,GL_RED,GL_FLOAT,row.data()+360); // windows
            glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
            return row;
        };
        const auto clear=shoot(30,false), slow=shoot(30,true), fast=shoot(60,true);
        float energy=0, error=0, minimum=100, leak=0;
        for (std::size_t x=126; x<232; ++x) {
            minimum=std::min(minimum,clear[x]);
            if (x>174 && x<186) leak=std::max({leak,slow[x],fast[x]});
            energy+=fast[x];
            error+=std::abs(slow[x]-fast[x]);
        }
        float windows=0, difference=0;
        for (std::size_t x=360; x<slow.size(); ++x) {
            windows+=fast[x];
            difference+=std::abs(slow[x]-fast[x]);
        }
        std::printf("Window energy %.4f, relative error %.6f\n",windows,difference/windows);
        require(windows>1 && difference<.01f*windows, "Time-weighted tram windows at both rates");
        std::printf("Tram trail minimum %.4f, pole %.4f, relative row error %.5f\n",minimum,leak,error/energy);
        require(minimum>.3f && leak<.001f && error<.03f*energy, "Continuous depth-tested tram exposure");
        for (int i=0; i<900 && Vector3LengthSqr(city.actors()[1].velocity)>0; ++i) city.update(.1f,true);
        require(city.actors()[1].position==city.sample_at(1,city.seconds()+1).position, "Station dwell");
        const auto stopped=shoot(60,false);
        std::printf("Stationary core %.4f\n",stopped[180]);
        require(stopped[180]>25 && stopped[180]<30.1f && stopped[145]<1, "Single sharp stationary lamp");
    }

    static void hdr() {
        Camera camera;
        camera.enter();
        const auto start = [&](double duration) {
            camera.cancel();
            require(camera.start({},42,{},0), "HDR targets");
            camera.exposure_.reset(duration);
        };
        const auto sample = [&](float light, float dt) {
            BeginDrawing();
            require(camera.begin_scene(dt), "HDR scene");
            const float color[]{light,light,light,1};
            glClearBufferfv(GL_COLOR, 0, color);
            camera.end_scene();
            EndDrawing();
        };
        const auto check = [&](double expected, unsigned count) {
            float pixel[4]{};
            glBindFramebuffer(GL_READ_FRAMEBUFFER, camera.integral_.id);
            glReadPixels(32,32,1,1,GL_RGBA,GL_FLOAT,pixel);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            std::printf("%u samples, integral %.9g, mean %.9g, expected integral %.9g\n",
                        camera.samples(), pixel[0], pixel[0]/camera.exposure_.elapsed, expected);
            // Inputs are exact in half precision. Allow rounding in 480 FP32 additions.
            require(camera.reviewing() && camera.samples() == count &&
                    std::abs(pixel[0]-expected) <= .00004*expected, "Scene-linear light integral");
            GLint dst{};
            glGetIntegerv(GL_BLEND_DST_RGB, &dst);
            require(dst == GL_ONE_MINUS_SRC_ALPHA && glGetError() == GL_NO_ERROR, "Restored alpha blend");
        };
        start(.001);
        BeginDrawing();
        const auto* frame=camera.begin_scene(.2f);
        require(frame && std::abs(frame->time(2,.5)-1.9005)<1e-6 && frame->integral==0,
                "Short shutter uses only the opening millisecond of a bounded frame");
        camera.cancel();
        EndDrawing();
        start(.1);
        sample(2,.025f);
        sample(8,.075f);
        check(.65,2);
        start(.1);
        sample(2,.05f);
        sample(8,.08f);
        check(.5,2);
        start(1);
        sample(8,1);
        require(camera.exposure_.elapsed == .1, "Bounded stalled frame");
        const auto id = camera.integral_.id;
        start(8);
        require(camera.integral_.id == id, "Compatible targets reused after cancellation");
        for (int i = 0; i < 480; ++i) sample(.125f,1.f/60);
        check(1,480);
        start(8);
        for (int i = 0; i < 480; ++i) sample(i == 1 ? 32.f : 1.f/4096,1.f/60);
        check((32. + 479./4096)/60,480);
    }
};
}

int main(int argc, char** argv) {
    using namespace photography;
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(360, 240, "Actual GPU photograph validation");
    require(IsWindowReady(), "Window/context unavailable");
    CameraCheck::hdr();
    // Art test uses a strict 15-frame light path and an asymmetric static
    // marker. It's an isolated GPU fixture, not a city screenshot.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto output = argc > 1 ? std::filesystem::path(argv[1]) :
        std::filesystem::current_path() / "validation" / "photography" / ("run-" + std::to_string(stamp));
    CameraCheck::tram(output);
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
            require(camera.begin_scene(1.f/60.f), "Photo frame must have its own RT");
            ClearBackground(BLACK);
            DrawRectangle(8, 8, 25, 30, GREEN);
            DrawRectangle(8, 180, 25, 26, BLUE);
            DrawRectangle(45+static_cast<int>(tick)*18, 110, 8, 8, RED);
            camera.end_scene();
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
            require(camera.begin_scene(frame.first), "Repeat sample render target");
            ClearBackground(frame.second);
            camera.end_scene();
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
        require(camera.begin_scene(.1f), "Last scene");
        ClearBackground(RED);
        camera.end_scene();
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
