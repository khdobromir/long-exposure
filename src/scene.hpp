#pragma once

#include "scene_state.hpp"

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
