#pragma once

#include <raylib.h>

#include <cmath>
#include <string>

namespace ui {
inline Font regular_font{}, medium_font{};

class Typography {
public:
    Typography() {
        const std::string root = std::string(GetApplicationDirectory()) + "assets/type/";
        regular_font = load(root + "regular.ttf");
        medium_font = load(root + "medium.ttf");
    }
    Typography(const Typography&) = delete;
    Typography& operator=(const Typography&) = delete;
    ~Typography() {
        if (regular_font.texture.id) UnloadFont(regular_font);
        if (medium_font.texture.id) UnloadFont(medium_font);
        regular_font = {};
        medium_font = {};
    }

private:
    static Font load(const std::string& path) {
        if (!FileExists(path.c_str())) return {};
        auto font = LoadFontEx(path.c_str(), 48, nullptr, 0);
        // raylib may substitute its shared default font after a load error.
        if (!IsFontValid(font) || font.texture.id == GetFontDefault().texture.id) return {};
        SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
        return font;
    }
};

inline Font face(int size) {
    return size >= 22 && medium_font.texture.id ? medium_font : regular_font;
}

inline void text(const char* label, int x, int y, int size, Color ink) {
    const auto font = face(size);
    if (!font.texture.id) {
        DrawText(label, x, y, size, ink);
        return;
    }
    DrawTextEx(font, label, {static_cast<float>(x), static_cast<float>(y)},
               static_cast<float>(size), .5f, ink);
}

inline int measure(const char* label, int size) {
    const auto font = face(size);
    if (!font.texture.id) return MeasureText(label, size);
    return static_cast<int>(std::ceil(MeasureTextEx(font, label, static_cast<float>(size), .5f).x));
}
} // namespace ui
