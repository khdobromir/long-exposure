#pragma once

#include "scene_state.hpp"
#include "district.hpp"

#include <raylib.h>

class ReferenceScene {
public:
    ReferenceScene();
    ~ReferenceScene();
    ReferenceScene(const ReferenceScene&) = delete;
    ReferenceScene& operator=(const ReferenceScene&) = delete;

    [[nodiscard]] bool valid() const;
    void draw(SceneState state) const;

private:
    Shader shader_{};
};

class CityScene {
public:
    explicit CityScene(const district::District& city);
    ~CityScene();
    CityScene(const CityScene&) = delete;
    CityScene& operator=(const CityScene&) = delete;

    [[nodiscard]] bool valid() const;
    [[nodiscard]] int triangles() const { return mesh_.triangleCount; }
    void draw(const View& view) const;

private:
    Mesh mesh_{};
    Material material_{};
    int eye_location_{};
};
