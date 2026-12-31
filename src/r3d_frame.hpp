#pragma once

#include <r3d/r3d.h>

namespace coastal {
// One instance on the owning raylib context, outliving all submitted meshes.
class Frame {
    bool initialized_{};
    R3D_ScreenBuffer* light_{};
    R3D_ScreenShader *copy_{}, *restore_{};
public:
    Frame();
    ~Frame();
    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;
    bool valid() const { return light_ && copy_ && restore_; }
    void begin(R3D_Camera camera, bool linear);
};
}
