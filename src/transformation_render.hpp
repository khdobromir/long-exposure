#pragma once

#include "transformation.hpp"

namespace transformation {

// One small dynamic architecture-only batch, independent of the immutable
// district mesh and contact. Owns GL resources; destroy before CloseWindow().
class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    [[nodiscard]] bool update(const System& system);
    void draw(const Material& material) const noexcept;
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }
    [[nodiscard]] int triangles() const noexcept { return mesh_.triangleCount; }

private:
    bool rebuild(const System& system);
    Mesh mesh_{};
    std::vector<float> positions_, normals_;
    std::vector<std::uint16_t> poses_;
    std::uint64_t geometry_revision_{}, pose_revision_{}, revision_{};
};

} // namespace transformation
