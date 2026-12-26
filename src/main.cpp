#include "scene.hpp"
#include "diagnostics.hpp"

#include <cstdlib>
#include <optional>
#include <string_view>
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

void draw_stats(const Pacing& pacing, const FrameHistory& frames, const Observer& observer, int triangles) {
    const auto& view = observer.view();
    constexpr Color ink{223, 233, 238, 255};
    DrawRectangle(14, 14, 450, triangles ? 124 : 58, {23, 33, 45, 218});
    DrawText(TextFormat("%d FPS   %.2f ms   avg %.2f   p95 %.2f", GetFPS(), GetFrameTime() * 1000,
                        frames.average(), frames.p95()),
             26, 23, 17, ink);
    const char* mode = pacing.benchmark ? "BENCHMARK / uncapped" : TextFormat("limit %d FPS", pacing.limit());
    DrawText(TextFormat("VSync %s    %s", pacing.vsync() ? "on" : "off", mode), 26, 45, 17,
             pacing.benchmark ? GOLD : ink);
    if (!triangles) return;
    DrawText(TextFormat("%s    XYZ  %.2f   %.2f   %.2f m", observer.aerial() ? "Aerial" : "Ground",
                        view.position.x, view.position.y, view.position.z),
             26, 67, 17, ink);
    DrawText(TextFormat("Yaw %.1f    Pitch %.1f    vFOV %.1f", view.yaw, view.pitch, view.fov), 26, 89, 17,
             ink);
    DrawText(TextFormat("%.2f m/s    %d triangles    1 city mesh", observer.speed(), triangles), 26, 111, 17,
             ink);
}
} // namespace

int main(int argc, char** argv) {
    const Window window;
    if (!IsWindowReady()) return EXIT_FAILURE;
    std::optional<ReferenceScene> reference;
    std::optional<CityScene> city;
    std::vector<BoundingBox> solids;
    if (argc > 1 && std::string_view(argv[1]) == "--reference") {
        if (!reference.emplace().valid()) return EXIT_FAILURE;
    } else {
        auto site = district::build();
        if (!city.emplace(site).valid()) return EXIT_FAILURE;
        solids = std::move(site.solids);
    }

    SceneState state;
    Observer observer;
    Pacing pacing;
    FrameHistory frames;
    bool show_stats = true;
    bool capture = city.has_value();
    bool captured = false;
    int frame_limit = -1;
    while (!WindowShouldClose()) {
        const bool minimized = IsWindowMinimized();
        const bool focused = IsWindowFocused() && !minimized;
        const bool fullscreen = focused && IsKeyPressed(KEY_F11);
        if (fullscreen) ToggleFullscreen();
        if (focused && IsKeyPressed(KEY_F3)) show_stats = !show_stats;
        if (focused && city && IsKeyPressed(KEY_F1)) capture = !capture;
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
        if (city)
            observer.update(active ? sample_input() : Input{}, GetFrameTime(), active, solids);
        else
            state.update(GetFrameTime(), focused);
        if (minimized) {
            // Desktop raylib waits for events here unless FLAG_WINDOW_ALWAYS_RUN is set.
            PollInputEvents();
            continue;
        }
        BeginDrawing();
        if (city)
            city->draw(observer.view());
        else
            reference->draw(state);
        if (observer.fade() > 0)
            DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, observer.fade()));
        if (show_stats || pacing.benchmark)
            draw_stats(pacing, frames, observer, city ? city->triangles() : 0);
        if (city && !capture) DrawText("F1  Resume exploration", 24, GetScreenHeight() - 40, 20, WHITE);
        EndDrawing();
    }
}
