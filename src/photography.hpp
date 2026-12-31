#pragma once

#include "climate.hpp"
#include "exploration.hpp"
#include "photo_exposure.hpp"

#include <filesystem>
#include <optional>
#include <future>
#include <string>

namespace photography {
struct Saved {
    std::filesystem::path image, metadata;
    View pose;
    std::uint32_t seed{};
    double shutter_seconds{}, sampled_seconds{};
    unsigned samples{};
    int iso{}, width{}, height{};
    bool linear{};
};

class Camera {
public:
    Camera() = default;
    ~Camera();
    Camera(const Camera&) = delete;
    Camera& operator=(const Camera&) = delete;

    void enter();
    void leave();
    void cancel(); // cancel exposure/review, stay in viewfinder
    [[nodiscard]] bool active() const { return state_ != State::inactive; }
    [[nodiscard]] bool capturing() const { return state_ == State::exposing; }
    [[nodiscard]] bool reviewing() const { return state_ == State::review; }
    [[nodiscard]] bool composing() const { return state_ == State::composing; }
    [[nodiscard]] const View& pose() const { return pose_; }
    [[nodiscard]] bool saved() const { return saved_; }

    void change_shutter(int steps);
    void change_iso(int steps);
    [[nodiscard]] double shutter_seconds() const { return shutter_values[static_cast<std::size_t>(shutter_)]; }
    [[nodiscard]] int iso() const { return iso_values[static_cast<std::size_t>(iso_)]; }
    [[nodiscard]] float progress() const { return exposure_.progress(); }
    [[nodiscard]] unsigned samples() const { return exposure_.samples; }
    [[nodiscard]] const std::string& message() const { return message_; }

    // Start from the current actual render size, capped to 1920x1080 while
    // preserving aspect. Compatible targets live until leaving the viewfinder.
    [[nodiscard]] bool start(const View&, std::uint32_t seed, const climate::Sample&,
                             double weather_seconds, bool dynamic_lighting = true);
    // Called inside BeginDrawing/EndDrawing. No nested shadow rendering or
    // diagnostics/HUD inside the pair; lock the observer to pose() and keep
    // world clocks active while capturing. Calls outside exposing do nothing.
    [[nodiscard]] bool begin_scene();
    void end_scene(float real_frame_seconds, bool linear = false);
    void draw_review() const;
    void draw_overlay() const;
    // One readback and worker per camera. Poll from the GL thread or wait at shutdown.
    [[nodiscard]] bool saving() const { return pending_.valid(); }
    [[nodiscard]] bool saving_review() const { return saving_review_; }
    [[nodiscard]] std::optional<Saved> finish_save(bool wait = false);
    [[nodiscard]] bool save(const std::filesystem::path& data_directory);

private:
    friend struct CameraCheck;
    bool linear_{};
    enum class State { inactive, composing, exposing, review };
    State state_{State::inactive};
    int shutter_{default_shutter}, iso_{default_iso};
    int width_{}, height_{}, head_{};
    bool inside_scene_{}, saved_{}, dynamic_lighting_{true};
    Exposure exposure_{};
    View pose_{};
    std::uint32_t seed_{};
    climate::Sample surroundings_{};
    double weather_seconds_{};
    std::string message_;
    Image readback_{};
    std::future<std::optional<Saved>> pending_;
    bool saving_review_{};
    RenderTexture2D scene_{}, buffers_[2]{}, final_{};
    Shader integrate_{}, present_{};
    int old_location_{-1}, weight_location_{-1}, elapsed_location_{-1}, gain_location_{-1};

    bool prepare_shaders();
    [[nodiscard]] bool allocate();
    void release();
    void draw_texture(Texture2D) const;
    void bake_review();
};
} // namespace photography
