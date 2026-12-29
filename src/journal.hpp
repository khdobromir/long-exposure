#pragma once

#include <raylib.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>

namespace journal {
enum class Place : std::uint8_t { lookout, staircase, tram, quay, basin, count };
inline constexpr std::size_t count = static_cast<std::size_t>(Place::count);

struct Spot {
    Place id{};
    std::string_view title, hint;
    Vector3 ground{};
    float radius{15.f};
};

struct Entry {
    Spot spot{};
    bool available{}, visited{}, photographed{};
};

// A quiet optional field notebook. Visits record actual ground contact; a
// photograph can also be taken from the air near an already visited place.
class Notebook {
public:
    void reset(std::uint32_t seed, std::span<const Spot> spots);
    [[nodiscard]] bool visit(Vector3 eye, bool aerial);
    [[nodiscard]] bool photograph(Vector3 eye);
    [[nodiscard]] std::span<const Entry> entries() const { return entries_; }
    [[nodiscard]] std::uint32_t seed() const { return seed_; }
    [[nodiscard]] int visited() const;
    [[nodiscard]] int photographed() const;
    [[nodiscard]] bool load(const std::filesystem::path& file);
    [[nodiscard]] bool save(const std::filesystem::path& file) const;

private:
    std::uint32_t seed_{};
    std::array<Entry, count> entries_{};
};

// Resolves the platform-appropriate per-user application data directory.
std::filesystem::path data_directory();
std::filesystem::path journal_file(std::uint32_t seed);
} // namespace journal
