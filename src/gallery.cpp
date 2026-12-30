#include "ui_text.hpp"
#include "gallery.hpp"

#include <algorithm>
#include <functional>
#include <string>
#include <system_error>

namespace photography {
namespace {
std::string utf8(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}
}

Gallery::~Gallery() { close(); }

void Gallery::close() {
    if (texture_.id) UnloadTexture(texture_);
    texture_ = {};
    paths_.clear();
    selected_ = 0;
    active_ = false;
}

void Gallery::open(const std::filesystem::path& root) {
    close();
    active_ = true;
    if (root.empty()) return;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(root / "photographs", ec), end;
         it != end && !ec; it.increment(ec)) {
        const auto candidate = it->path();
        const auto filename = utf8(candidate.filename());
        if (it->is_regular_file(ec) && !ec && candidate.extension() == ".png" &&
            filename.starts_with("exposure-") && !filename.ends_with(".writing.png"))
            paths_.push_back(candidate);
        if (ec) ec.clear(); // an unreadable individual entry is not a photograph
    }
    std::ranges::sort(paths_, std::greater<>{});
    // Limit retained filenames, not permanent storage, to the most recent 128.
    if (paths_.size() > 128) paths_.resize(128);
    load();
}

void Gallery::include(const std::filesystem::path& image) {
    if (!active_ || std::ranges::find(paths_, image) != paths_.end()) return;
    paths_.insert(paths_.begin(), image);
    if (paths_.size() == 1) load();
    else {
        ++selected_; // Preserve the photograph being viewed.
        if (paths_.size() > 128) {
            if (selected_ == 128) {
                paths_.erase(paths_.end() - 2);
                --selected_;
            } else paths_.pop_back();
        }
    }
}

void Gallery::load() {
    if (texture_.id) UnloadTexture(texture_);
    texture_ = {};
    if (paths_.empty()) return;
    const auto path = utf8(paths_[selected_]);
    texture_ = LoadTexture(path.c_str());
    if (IsTextureValid(texture_)) SetTextureFilter(texture_, TEXTURE_FILTER_BILINEAR);
}

void Gallery::step(int direction) {
    if (!active_ || paths_.size() < 2 || !direction) return;
    const auto next = direction > 0 ? (selected_ + 1) % paths_.size() :
                                      (selected_ + paths_.size() - 1) % paths_.size();
    if (next != selected_) {
        selected_ = next;
        load();
    }
}

void Gallery::draw() const {
    if (!active_) return;
    const int w = GetScreenWidth(), h = GetScreenHeight();
    ClearBackground({10, 18, 22, 255});
    constexpr Color paper{231, 236, 228, 255}, soft{159, 180, 184, 255};
    ui::text("PHOTOGRAPHS", 24, 15, 23, paper);
    if (paths_.empty() || !IsTextureValid(texture_)) {
        const char* message = paths_.empty() ? "No photographs yet. U Return, then F Camera." :
                                               "This photograph could not be opened.";
        ui::text(message, std::max(16, (w - ui::measure(message, 22)) / 2), h / 2, 22, soft);
    } else {
        const float tw = static_cast<float>(texture_.width), th = static_cast<float>(texture_.height);
        const float canvas_w = static_cast<float>(std::max(1, w - 48));
        const float canvas_h = static_cast<float>(std::max(1, h - 110));
        const float scale = std::min(canvas_w / tw, canvas_h / th);
        const float dw = tw * scale, dh = th * scale;
        DrawTexturePro(texture_, {0, 0, tw, th}, {(static_cast<float>(w) - dw) * .5f,
            54.f + (canvas_h - dh) * .5f, dw, dh}, {}, 0, WHITE);
        const auto filename = utf8(paths_[selected_].filename());
        ui::text(filename.c_str(), 24, h - 42, 16, soft);
        const char* position = TextFormat("%zu / %zu   %d x %d", selected_ + 1, paths_.size(),
                                         texture_.width, texture_.height);
        ui::text(position, std::max(24, w - 24 - ui::measure(position, 16)), 22, 16, paper);
    }
    const char* controls = "LEFT / RIGHT  Browse     U  Return";
    ui::text(controls, std::max(16, w - 24 - ui::measure(controls, 17)), h - 42, 17, paper);
}
} // namespace photography
