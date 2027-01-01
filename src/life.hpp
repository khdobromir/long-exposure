#pragma once

#include "roads.hpp"
#include "lighting.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

struct View;

namespace life {
enum class Kind { tram, walker, ferry };

struct Actor {
    std::uint64_t id{};
    Kind kind{};
    Vector3 position{}, velocity{}; // actual feet, rail datum or waterline
    float yaw{};    // degrees, model +Z forward; a reversible tram retains its body orientation
    float gait{};   // cycles, 0..1, sampled from distance rather than frame count
    std::uint8_t style{};
    bool visible{true};
    bool forward{true}; // active end of a double-ended vehicle
};

[[nodiscard]] TramLights tram_lights(const Actor& tram);

struct Route {
    Kind kind{};
    roads::Id source{roads::missing}; // edge backing a pedestrian path, if applicable
    std::vector<Vector3> samples;
    std::vector<float> stations; // horizontal cumulative distance, metres
    bool closed{};
    [[nodiscard]] float length() const { return stations.empty() ? 0.f : stations.back(); }
};

class System {
public:
    static constexpr std::size_t capacity = 24;

    // Copy the relevant ground-aligned paths once. Do not retain references to
    // a procedural district that may be replaced during a seed change.
    void rebuild(const terrain::Field& field, const roads::Graph& graph, terrain::Seed seed);
    void update(float seconds, bool focused);
    [[nodiscard]] std::span<const Actor> actors() const { return actors_; }
    [[nodiscard]] std::span<const Route> routes() const { return routes_; }
    [[nodiscard]] Actor sample_at(std::size_t index, double seconds) const;
    [[nodiscard]] double seconds() const { return seconds_; }

private:
    struct Leg {
        float from{}, to{}, acceleration{}, acceleration_time{}, cruise{}, peak{};
        double begin{}, moving{}, end{};
    };
    struct Journey {
        std::vector<Leg> legs;
        double period{}, offset{};
        float speed{};
    };
    void add(Route route, terrain::Seed seed, std::uint64_t id, unsigned style,
             std::span<const float> stops, float speed, float acceleration, float pause,
             double offset = 0);
    void sample();

    double seconds_{};
    std::vector<Route> routes_;
    std::vector<Journey> journeys_;
    std::vector<Actor> actors_;
};

// Owns only uploaded meshes and the dynamic actor material. Construct after
// InitWindow, destroy before CloseWindow. A headless System never uses this.
class Renderer {
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    [[nodiscard]] bool valid() const;
    void draw(const System& system, const View& view, const Lighting& lighting,
              bool coastal, const LightingMaps& maps) const;

private:
    struct State;
    std::unique_ptr<State> state_;
};
} // namespace life
