#pragma once

#include "transformation.hpp"
#ifdef LE_R3D
#include <r3d/r3d.h>
#endif

namespace transformation {

// One snapshot per atlas, independent of the continuous mesh uploads.
struct ShadowPose {
    std::uint64_t geometry{};
    std::vector<std::uint16_t> poses;
};

// One small dynamic architecture-only batch, independent of the immutable
// district mesh and contact. Owns GL resources; destroy before CloseWindow().
class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    [[nodiscard]] bool update(const System& system);
    void remember(ShadowPose& snapshot) const;
    [[nodiscard]] bool displaced(const ShadowPose& snapshot, float metres) const;
    void draw(const Material& material) const noexcept;
#ifdef LE_R3D
    const auto& packed() const { return packed_; }
#endif
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }
    [[nodiscard]] int triangles() const noexcept { return mesh_.triangleCount; }

private:
    bool rebuild(const System& system);
    Mesh mesh_{};
#ifdef LE_R3D
    std::vector<R3D_Vertex> packed_;
#endif
    std::vector<float> positions_, normals_, travel_;
    std::vector<std::uint16_t> poses_;
    std::uint64_t geometry_revision_{}, pose_revision_{}, revision_{};
};

} // namespace transformation
