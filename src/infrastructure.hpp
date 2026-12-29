#pragma once

#include "streets.hpp"
#include <raymath.h>

namespace infrastructure {
using roads::Id;
enum class Kind { pole, mast, lamp, mirror };
enum class Line { power, communication, service, contact, suspension };

struct Support {
    Kind kind;
    Vector2 base, facing; // toward the street, or the mirror normal
    float ground, height, radius;
    bool lamp{}, transformer{}, sleeve{}, primary{};
    int links{}, drops{};

    Vector3 at(float y, float out = 0) const {
        const auto p = base + facing * out;
        return {p.x, ground + y, p.y};
    }
    bool operator==(const Support&) const = default;
};

struct Span {
    Line line;
    Id from, to; // service spans address a lot at the far end
    Vector3 a, b;
    float sag, radius;
    int segments;

    Vector3 point(float t) const {
        auto p = a + (b - a) * t;
        p.y -= 4 * sag * t * (1 - t);
        return p;
    }
    bool operator==(const Span&) const = default;
};

struct Network {
    std::vector<Support> supports;
    std::vector<Span> spans;
    std::vector<std::vector<Id>> bins;
};

constexpr float contact_height = 5.55f, cross_height = 7.1f, messenger_drop = .84f;
constexpr float upper = 9.85f, bundle = 6.85f, tap = 6.24f;
constexpr float conductors[]{-.37f, .43f, 1.23f};
} // namespace infrastructure
