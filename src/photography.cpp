#include "ui_text.hpp"
#include "photography.hpp"

#include <raylib.h>
#include <rlgl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <system_error>

namespace photography {
namespace {
std::string path_string(const std::filesystem::path& path) {
    const auto utf8 = path.u8string();
    return {reinterpret_cast<const char*>(utf8.data()), utf8.size()};
}

Shader shader(const char* name) {
    const auto path = std::filesystem::path(GetApplicationDirectory()) / "assets" / "shaders" / name;
    const auto file = path_string(path);
    if (!FileExists(file.c_str())) return {};
    const Shader result = LoadShader(nullptr, file.c_str());
    if (!IsShaderValid(result) || result.id == rlGetShaderIdDefault()) return {};
    return result;
}

RenderTexture2D color_buffer(int width, int height, int format) {
    RenderTexture2D out{};
    out.id = rlLoadFramebuffer();
    if (!out.id) return {};
    out.texture = {rlLoadTexture(nullptr, width, height, format, 1), width, height, 1, format};
    rlFramebufferAttach(out.id, out.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    if (!out.texture.id || !rlFramebufferComplete(out.id)) {
        UnloadRenderTexture(out);
        return {};
    }
    SetTextureFilter(out.texture, TEXTURE_FILTER_POINT);
    SetTextureWrap(out.texture, TEXTURE_WRAP_CLAMP);
    return out;
}

void dispose(RenderTexture2D& target) {
    if (target.id) UnloadRenderTexture(target);
    target = {};
}

void dispose(Shader& target) {
    if (target.id && target.id != rlGetShaderIdDefault()) UnloadShader(target);
    target = {};
}

Rectangle flipped(Texture2D texture) {
    return {0.f, 0.f, static_cast<float>(texture.width), -static_cast<float>(texture.height)};
}

void fullscreen(Texture2D texture) {
    DrawTextureRec(texture, flipped(texture), {0.f, 0.f}, WHITE);
}

bool write_metadata(const std::filesystem::path& file, const Saved& info, const climate::Sample& at,
                    double weather_time, bool dynamic_lighting) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.imbue(std::locale::classic());
    out << std::setprecision(12)
        << "{\n  \"schema\": 1,\n  \"seed\": " << info.seed
        << ",\n  \"pose\": {\"position_m\": [" << info.pose.position.x << ',' << info.pose.position.y << ','
        << info.pose.position.z << "], \"yaw_deg\": " << info.pose.yaw << ", \"pitch_deg\": "
        << info.pose.pitch << ", \"vertical_fov_deg\": " << info.pose.fov << "}"
        << ",\n  \"shutter_seconds\": " << info.shutter_seconds
        << ",\n  \"sampled_seconds\": " << info.sampled_seconds
        << ",\n  \"samples\": " << info.samples << ",\n  \"iso\": " << info.iso
        << ",\n  \"gain\": " << sensitivity(info.iso) << ",\n  \"shutter_compensation\": \"automatic neutral density\""
        << ",\n  \"integration\": \"time-weighted linear display light\""
        << ",\n  \"width\": " << info.width << ",\n  \"height\": " << info.height
        << ",\n  \"jst_hour_at_open\": " << at.solar.hour
        << ",\n  \"season_day_at_open\": " << at.season.day
        << ",\n  \"dynamic_lighting\": " << (dynamic_lighting ? "true" : "false")
        << ",\n  \"weather_seconds_at_open\": " << weather_time
        << ",\n  \"weather_at_open\": {\"cloud\": " << at.weather.cloud << ", \"rain\": " << at.weather.rain
        << ", \"snow\": " << at.weather.snow << ", \"wetness\": " << at.weather.wetness
        << ", \"fog\": " << at.weather.fog << ", \"temperature_c\": " << at.weather.temperature
        << ", \"wind_m_per_s_xz\": [" << at.weather.wind.x << ',' << at.weather.wind.y << "]}\n}\n";
    out.close();
    return static_cast<bool>(out);
}
} // namespace

Camera::~Camera() {
    release();
    dispose(integrate_);
    dispose(present_);
}

void Camera::enter() {
    if (active()) return;
    state_ = State::composing;
    message_.clear();
    if (!prepare_shaders()) message_ = "Camera shaders unavailable. Check assets/shaders.";
}

void Camera::leave() {
    release();
    state_ = State::inactive;
    message_.clear();
}

void Camera::cancel() {
    if (!active()) return;
    if (inside_scene_) {
        EndTextureMode();
        inside_scene_ = false;
    }
    saved_ = false;
    state_ = State::composing;
    message_.clear();
}

void Camera::change_shutter(int steps) {
    if (composing()) shutter_ = std::clamp(shutter_ + std::clamp(steps, -9, 9), 0,
                                          static_cast<int>(shutter_values.size()) - 1);
}

void Camera::change_iso(int steps) {
    if (composing()) iso_ = std::clamp(iso_ + std::clamp(steps, -5, 5), 0,
                                      static_cast<int>(iso_values.size()) - 1);
}

bool Camera::prepare_shaders() {
    if (integrate_.id && present_.id) return true;
    integrate_ = shader("photo_accumulate.frag");
    present_ = shader("photo_present.frag");
    if (!integrate_.id || !present_.id) {
        dispose(integrate_);
        dispose(present_);
        return false;
    }
    old_location_ = GetShaderLocation(integrate_, "previousLight");
    weight_location_ = GetShaderLocation(integrate_, "sampleWeight");
    elapsed_location_ = GetShaderLocation(present_, "elapsed");
    gain_location_ = GetShaderLocation(present_, "sensorGain");
    if (old_location_ < 0 || weight_location_ < 0 || elapsed_location_ < 0 || gain_location_ < 0) {
        dispose(integrate_);
        dispose(present_);
        return false;
    }
    return true;
}

bool Camera::allocate() {
    // GetRenderWidth/Height are physical drawable pixels (not logical HiDPI size).
    const int w = GetRenderWidth(), h = GetRenderHeight();
    if (w <= 0 || h <= 0) return false;
    const double scale = std::min({1.0, 1920.0 / w, 1080.0 / h});
    const int width = std::max(1, static_cast<int>(std::lround(static_cast<double>(w) * scale)));
    const int height = std::max(1, static_cast<int>(std::lround(static_cast<double>(h) * scale)));
    if (scene_.id && width_ == width && height_ == height) return true;
    release();
    width_ = width;
    height_ = height;
    // Source is a float color+depth target; integration has no depth and uses
    // two 32-bit float targets to avoid the rounding drift of 8-bit averaging.
    scene_ = LoadRenderTextureEx(width_, height_, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16);
    buffers_[0] = color_buffer(width_, height_, PIXELFORMAT_UNCOMPRESSED_R32G32B32A32);
    buffers_[1] = color_buffer(width_, height_, PIXELFORMAT_UNCOMPRESSED_R32G32B32A32);
    final_ = color_buffer(width_, height_, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!IsRenderTextureValid(scene_) || !rlFramebufferComplete(scene_.id) || !buffers_[0].id ||
        !buffers_[1].id || !final_.id) return false;
    SetTextureFilter(scene_.texture, TEXTURE_FILTER_POINT);
    SetTextureWrap(scene_.texture, TEXTURE_WRAP_CLAMP);
    SetTextureFilter(final_.texture, TEXTURE_FILTER_BILINEAR);
    return true;
}

void Camera::release() {
    if (inside_scene_) {
        EndTextureMode();
        inside_scene_ = false;
    }
    dispose(scene_);
    dispose(buffers_[0]);
    dispose(buffers_[1]);
    dispose(final_);
    width_ = height_ = 0;
    head_ = 0;
    saved_ = false;
}

bool Camera::start(const View& view, std::uint32_t seed, const climate::Sample& at, double weather_seconds,
                   bool dynamic_lighting) {
    if (!composing()) return false;
    if (!prepare_shaders()) return false;
    if (!allocate()) {
        release();
        message_ = "Camera could not allocate its floating-point targets.";
        return false;
    }
    // Clear just the initial integral. The other targets are fully overwritten.
    BeginTextureMode(buffers_[0]);
    ClearBackground(BLACK);
    EndTextureMode();
    head_ = 0;
    saved_ = false;
    pose_ = view;
    seed_ = seed;
    surroundings_ = at;
    weather_seconds_ = weather_seconds;
    dynamic_lighting_ = dynamic_lighting;
    exposure_.reset(shutter_seconds());
    state_ = State::exposing;
    message_.clear();
    return true;
}

bool Camera::begin_scene() {
    if (!capturing() || inside_scene_) return false;
    BeginTextureMode(scene_);
    inside_scene_ = true;
    return true;
}

void Camera::end_scene(float real_frame_seconds) {
    if (!inside_scene_) return;
    EndTextureMode();
    inside_scene_ = false;
    if (!capturing()) return;
    const float weight = exposure_.sample(real_frame_seconds);
    if (weight > 0.f) {
        const int next = 1 - head_;
        BeginTextureMode(buffers_[next]);
        BeginShaderMode(integrate_);
        SetShaderValueTexture(integrate_, old_location_, buffers_[head_].texture);
        SetShaderValue(integrate_, weight_location_, &weight, SHADER_UNIFORM_FLOAT);
        fullscreen(scene_.texture);
        EndShaderMode();
        EndTextureMode();
        head_ = next;
    }
    if (exposure_.complete()) {
        bake_review();
        state_ = State::review;
        draw_review();
    } else if (exposure_.samples == 0u) {
        draw_texture(scene_.texture);
    } else {
        const float elapsed = static_cast<float>(exposure_.elapsed), gain = sensitivity(iso());
        ClearBackground(BLACK);
        BeginShaderMode(present_);
        SetShaderValue(present_, elapsed_location_, &elapsed, SHADER_UNIFORM_FLOAT);
        SetShaderValue(present_, gain_location_, &gain, SHADER_UNIFORM_FLOAT);
        draw_texture(buffers_[head_].texture);
        EndShaderMode();
    }
}

void Camera::bake_review() {
    const float elapsed = static_cast<float>(exposure_.elapsed), gain = sensitivity(iso());
    BeginTextureMode(final_);
    BeginShaderMode(present_);
    SetShaderValue(present_, elapsed_location_, &elapsed, SHADER_UNIFORM_FLOAT);
    SetShaderValue(present_, gain_location_, &gain, SHADER_UNIFORM_FLOAT);
    fullscreen(buffers_[head_].texture);
    EndShaderMode();
    EndTextureMode();
}

void Camera::draw_texture(Texture2D texture) const {
    if (!texture.id || width_ <= 0 || height_ <= 0) return;
    const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
    const float scale = std::min(w / static_cast<float>(width_), h / static_cast<float>(height_));
    const float dw = static_cast<float>(width_) * scale, dh = static_cast<float>(height_) * scale;
    DrawTexturePro(texture, flipped(texture), {(w - dw) * .5f, (h - dh) * .5f, dw, dh}, {}, 0.f, WHITE);
}

void Camera::draw_review() const {
    if (!reviewing()) return;
    ClearBackground(BLACK);
    draw_texture(final_.texture);
}

void Camera::draw_overlay() const {
    if (!active()) return;
    const int w = GetScreenWidth(), h = GetScreenHeight();
    const int margin = std::clamp(std::min(w, h) / 18, 12, 72);
    const int x = margin, y = margin, right = w - margin, bottom = h - margin;
    const Color ink{239, 242, 240, 228}, guide{239, 242, 240, 48}, dark{11, 20, 32, 184};
    const int length = std::max(13, margin / 2);
    if (!reviewing()) {
        for (auto p : {Vector2{static_cast<float>(x), static_cast<float>(y)}, Vector2{static_cast<float>(right), static_cast<float>(y)},
                       Vector2{static_cast<float>(x), static_cast<float>(bottom)}, Vector2{static_cast<float>(right), static_cast<float>(bottom)}}) {
            const int cx = static_cast<int>(p.x), cy = static_cast<int>(p.y);
            DrawLine(cx, cy, cx + (cx < w / 2 ? length : -length), cy, ink);
            DrawLine(cx, cy, cx, cy + (cy < h / 2 ? length : -length), ink);
        }
        if (composing()) {
            for (int i = 1; i <= 2; ++i) {
                DrawLine(x + (right - x) * i / 3, y, x + (right - x) * i / 3, bottom, guide);
                DrawLine(x, y + (bottom - y) * i / 3, right, y + (bottom - y) * i / 3, guide);
            }
        }
    }
    const int bar_y = std::max(0, h - 63);
    DrawRectangle(0, bar_y, w, 63, dark);
    const char* status = reviewing() ? (saved_ ? "SAVED / REVIEW" : "REVIEW") : capturing() ? "EXPOSING" : "VIEWFINDER";
    ui::text(status, 18, bar_y + 7, 17, ink);
    ui::text(TextFormat("%s    ISO %d    %s", shutter_labels[static_cast<std::size_t>(shutter_)], iso(),
                        capturing() || reviewing() ? TextFormat("%d x %d   %u samples", width_, height_, samples())
                                                    : "Auto ND"),
             18, bar_y + 31, 16, ink);
    if (capturing()) {
        const int track = std::max(0, std::min(300, w - 260));
        DrawRectangle(w - track - 18, bar_y + 16, track, 4, guide);
        DrawRectangle(w - track - 18, bar_y + 16, static_cast<int>(static_cast<float>(track) * progress()), 4, ink);
    }
    const char* controls = reviewing() ? (saved_ ? "SPACE Recompose  |  F Exit" : "ENTER Save  |  SPACE Recompose  |  F Exit")
        : capturing() ? "BACKSPACE Cancel  |  F Exit"
        : "UP/DOWN Shutter  |  LEFT/RIGHT ISO  |  SPACE Shoot  |  F Exit";
    int hint_size = 15;
    int hints = ui::measure(controls, hint_size);
    if (hints > w - 260 && composing()) {
        controls = "ARROWS Adjust  |  SPACE Shoot  |  F Exit";
        hint_size = 14; hints = ui::measure(controls, hint_size);
    }
    if (hints <= w - 260)
        ui::text(controls, w - hints - 18, bar_y + 36, hint_size, ink);
    if (!message_.empty()) {
        const int size = 16, pad = 12;
        const int text_w = ui::measure(message_.c_str(), size);
        DrawRectangle(14, 14, std::min(w - 14, text_w + 2 * pad), size + 2 * pad, dark);
        ui::text(message_.c_str(), 14 + pad, 14 + pad, size, ink);
    }
}

std::optional<Saved> Camera::save(const std::filesystem::path& data_directory) {
    if (!reviewing() || !final_.id || saved_) return {};
    if (data_directory.empty()) {
        message_ = "The application data directory is unavailable.";
        return {};
    }
    namespace fs = std::filesystem;
    std::error_code error;
    const auto dir = data_directory / "photographs";
    fs::create_directories(dir, error);
    if (error) {
        message_ = "Could not create photographs directory.";
        return {};
    }
    const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    fs::path png, json, temp_png, temp_json;
    bool found = false;
    for (unsigned attempt = 0; attempt < 1000u; ++attempt) {
        const auto stem = "exposure-" + std::to_string(timestamp) + "-" + std::to_string(attempt);
        png = dir / (stem + ".png");
        json = dir / (stem + ".json");
        temp_png = dir / (stem + ".writing.png");
        temp_json = dir / (stem + ".writing.json");
        if (!fs::exists(png, error) && !error && !fs::exists(json, error) && !error &&
            !fs::exists(temp_png, error) && !error && !fs::exists(temp_json, error) && !error) {
            found = true;
            break;
        }
        if (error) break;
    }
    if (!found) {
        message_ = "Could not reserve a unique photograph name.";
        return {};
    }
    const Saved record{png, json, pose_, seed_, shutter_seconds(), exposure_.elapsed, samples(), iso(), width_, height_};
    Image image = LoadImageFromTexture(final_.texture); // only CPU readback in the camera path
    if (!IsImageValid(image)) {
        message_ = "Could not read the completed exposure.";
        return {};
    }
    ImageFlipVertical(&image);
    const auto temp = path_string(temp_png);
    bool ok = ExportImage(image, temp.c_str());
    UnloadImage(image);
    if (ok) ok = write_metadata(temp_json, record, surroundings_, weather_seconds_, dynamic_lighting_);
    // Publish only after both temporary outputs succeed. A failed operation
    // removes only its own new files, never an existing photograph.
    bool moved_json = false;
    if (ok) {
        fs::rename(temp_json, json, error);
        moved_json = !error;
        ok = moved_json;
    }
    if (ok) {
        fs::rename(temp_png, png, error);
        ok = !error;
    }
    if (!ok) {
        fs::remove(temp_png, error);
        fs::remove(temp_json, error);
        if (moved_json) fs::remove(json, error);
        message_ = "Photo or metadata could not be saved.";
        return {};
    }
    saved_ = true;
    message_ = "Saved " + path_string(png.filename());
    return record;
}
} // namespace photography
