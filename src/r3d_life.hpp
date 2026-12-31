#pragma once

#include "life.hpp"
#include <r3d/r3d.h>
#include <unordered_map>

namespace coastal {
class Actors {
  public:
    Actors() = default;
    ~Actors();
    Actors(const Actors&) = delete;
    Actors& operator=(const Actors&) = delete;
    [[nodiscard]] bool draw(const life::Renderer&, const life::System&, const View&, const Lighting&,
                            bool coastal);

  private:
    R3D_SurfaceShader* shader_{};
    std::unordered_map<unsigned, R3D_Mesh> meshes_;
};
} // namespace coastal
