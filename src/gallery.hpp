#pragma once

#include <raylib.h>

#include <filesystem>
#include <vector>

namespace photography {

// A local, read-only viewer for explicitly saved photographs. Only a single
// selection is uploaded; the gallery never touches the world render targets.
class Gallery {
public:
    Gallery() = default;
    ~Gallery();
    Gallery(const Gallery&) = delete;
    Gallery& operator=(const Gallery&) = delete;
    void open(const std::filesystem::path& data_directory);
    void include(const std::filesystem::path& image);
    void close();
    void step(int direction);
    void draw() const;
    [[nodiscard]] bool active() const { return active_; }

private:
    void load();
    std::vector<std::filesystem::path> paths_;
    Texture2D texture_{};
    std::size_t selected_{};
    bool active_{};
};
} // namespace photography
