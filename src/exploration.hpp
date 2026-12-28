#pragma once

#include <raylib.h>

#include <array>
#include <optional>
#include <span>

namespace terrain {
class Field;
}

namespace district {
constexpr float limit = 90;
// North to south: tram plain, lower incline, cross street, upper incline, crest.
struct Contour {
    float z, height;
};
constexpr std::array profile{Contour{-limit, 0}, Contour{-12, 0}, Contour{36, 10},
                             Contour{44, 10},    Contour{80, 18}, Contour{limit, 18}};
float height(float z);
} // namespace district

namespace tuning {
constexpr float eye = 1.65f, radius = 0.3f, ceiling = 120;
constexpr float walk = 2, fast = 4, precision = 0.45f, fly = 6, fly_fast = 16;
constexpr float acceleration = 40, braking = 100; // ground, metres per second squared
constexpr float sensitivity = 0.11f;              // degrees per mouse unit
constexpr float fov = 60, min_fov = 20, max_fov = 85;
} // namespace tuning

struct View {
    Vector3 position{0, district::height(74) + tuning::eye, 74};
    float yaw{}, pitch{-7}, fov{tuning::fov};
    [[nodiscard]] Vector3 direction() const;
};

struct Input {
    bool forward{}, back{}, left{}, right{}, up{}, down{}, fast{}, precise{};
    bool toggle{}, reset{}, reset_fov{};
    Vector2 mouse{};
    float wheel{};
};

class Observer {
public:
    Observer() = default;
    explicit Observer(const terrain::Field& field);
    Observer(const terrain::Field& field, View start);
    void resettle(const terrain::Field& field);
    void update(Input input, float seconds, bool active, std::span<const BoundingBox> obstacles,
                const terrain::Field* field = nullptr);
    [[nodiscard]] const View& view() const { return view_; }
    [[nodiscard]] bool aerial() const { return aerial_; }
    [[nodiscard]] float speed() const { return speed_; }
    [[nodiscard]] float fade() const { return fade_; }

private:
    struct CoastalPose {
        View view, ground;
        bool aerial;
    };
    std::optional<CoastalPose> suspended_;
    bool coastal_{};
    View view_, ground_;
    Vector3 velocity_{};
    bool aerial_{}, returning_{};
    float speed_{}, lift_{}, fade_{};
};
