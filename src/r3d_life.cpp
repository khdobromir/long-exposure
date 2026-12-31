#include "r3d_life.hpp"
#include "exploration.hpp"

#include <raymath.h>

namespace coastal {
namespace {
constexpr char vehicle[] = R"(
#pragma usage opaque shadow
uniform float night;
void fragment() {
    int finish = int(round(TEXCOORD.x));
    ROUGHNESS = .47;
    METALNESS = .08;
    if (finish == 195) {
        ROUGHNESS = .13;
        SPECULAR = .78;
        EMISSION = vec3(.71, .31, .083) * night;
    } else if (finish == 40 || finish == 60) {
        bool head = (finish == 40) == (TEXCOORD.y > 0.);
        EMISSION = head ? vec3(1.,.61,.21) * (2. + 28.*night)
                        : vec3(1.,.028,.008) * (.82 + 6.*night);
    } else if (finish == 145 || finish == 173) {
        EMISSION = ALBEDO * (.7 + 1.3*night);
    }
}
)";

R3D_Mesh upload(const Mesh& src, bool overlay) {
    if (!src.vertices || !src.normals || !src.colors || src.vertexCount <= 0) return {};
    auto data = R3D_LoadMeshData(src.vertexCount, 0);
    if (!data.vertices) return {};
    data.vertexCount = src.vertexCount;
    for (int i = 0; i < src.vertexCount; ++i) {
        const auto* p = src.vertices + 3 * i;
        const auto* n = src.normals + 3 * i;
        const auto* c = src.colors + 4 * i;
        const Vector3 normal{n[0], n[1], n[2]};
        const auto tangent = Vector3Normalize(Vector3Perpendicular(normal));
        // Only contact patches and foam use real transparency. Body alpha selects a finish.
        const Color color{c[0], c[1], c[2], overlay ? c[3] : static_cast<unsigned char>(255)};
        data.vertices[i] = R3D_MakeVertex({p[0], p[1], p[2]}, {static_cast<float>(c[3]), 0}, normal,
                                          {tangent.x, tangent.y, tangent.z, 1}, color);
    }
    auto mesh = R3D_LoadMesh(R3D_PRIMITIVE_TRIANGLES, data, nullptr);
    mesh.layerMask = R3D_LAYER_02;
    R3D_UnloadMeshData(data);
    if (overlay) mesh.shadowCastMode = R3D_SHADOW_CAST_DISABLED;
    return mesh;
}
} // namespace

Actors::~Actors() {
    for (const auto& entry : meshes_) R3D_UnloadMesh(entry.second);
    if (shader_) R3D_UnloadSurfaceShader(shader_);
}

bool Actors::draw(const life::Renderer& renderer, const life::System& system, const View& view,
                  const Lighting& lighting, bool coastal) {
    if (!renderer.valid()) return false;
    if (!shader_) shader_ = R3D_LoadSurfaceShaderFromMemory(vehicle);
    if (!shader_) return false;
    const float luma = Vector3DotProduct(lighting.sky_horizon, {.2126f, .7152f, .0722f});
    const float t = Clamp((.53f - luma) / .36f, 0, 1);
    const float night = t * t * (3 - 2 * t);
    R3D_SetSurfaceShaderUniform(shader_, "night", &night);
    for (const auto& actor : system.actors()) {
        const bool ferry = actor.kind == life::Kind::ferry;
        const bool walker = actor.kind == life::Kind::walker;
        if (!actor.visible || (ferry && !coastal)) continue;
        const float distance = Vector3Distance(actor.position, view.position);
        if (distance > (walker ? 205.f : 680.f)) continue;
        const auto rotation = MatrixRotateY(actor.yaw * DEG2RAD);
        const float end = actor.forward ? 1.f : -1.f;
        for (bool overlay : {false, true}) {
            if (overlay && distance >= (walker ? 65.f : 420.f)) continue;
            const Mesh& source = renderer.mesh(actor, overlay);
            auto& mesh = meshes_[source.vaoId];
            if (!R3D_IsMeshValid(mesh)) mesh = upload(source, overlay);
            if (!R3D_IsMeshValid(mesh)) return false;
            auto material = R3D_GetDefaultMaterial();
            if (overlay) {
                material.alphaCutoff = 0;
                material.transparencyMode = R3D_TRANSPARENCY_BLEND;
                material.unlit = !ferry;
            } else if (!walker) {
                material.shader = shader_;
                material.uvOffset.y = end;
            }
            auto p = actor.position;
            p.y += overlay ? (ferry ? .048f : .026f) : (walker ? .022f : 0.f);
            R3D_DrawMeshPro(mesh, material, MatrixMultiply(rotation, MatrixTranslate(p.x, p.y, p.z)));
        }
        if (actor.kind != life::Kind::tram) continue;
        const auto direction = Vector3Normalize(Vector3Transform({0, -.18f, end}, rotation));
        for (float x : {-.63f, .63f}) {
            const auto lens = actor.position + Vector3Transform({x, 1.12f, end * 5.345f}, rotation);
            auto beam = R3D_CreateSpotLight(lens, direction, 16, {255, 205, 127, 255}, .35f + 11.f * night);
            beam.innerCutOff = 14;
            beam.outerCutOff = 57;
            beam.falloff = 2;
            beam.specular = 1.1f;
            R3D_PushLight(beam);
        }
    }
    return true;
}
} // namespace coastal
