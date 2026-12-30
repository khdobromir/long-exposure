#pragma once

#include "photography.hpp"

namespace photography {
// Immutable RGBA8 readback. The camera retains the allocation until completion.
std::optional<Saved> write_photo(std::filesystem::path directory, Saved record,
                                 climate::Sample surroundings, double weather_seconds,
                                 bool dynamic_lighting, const unsigned char* pixels);
}
