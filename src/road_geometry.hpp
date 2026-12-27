#pragma once

#include "roads.hpp"

namespace roads {
float radius(Vector2 a, Vector2 b, Vector2 c);
std::vector<Point> round_corners(std::span<const Vector2> raw, Design design, float spacing, float smoothing);
bool build_profile(std::span<Point> line, float start, float end, const terrain::Field& field,
                   const Request& request, const Settings& settings);
bool valid_path(std::span<const Point> line, const terrain::Field& field, const Request& request,
                const Settings& settings, float center_cut = 0.85f);
} // namespace roads
