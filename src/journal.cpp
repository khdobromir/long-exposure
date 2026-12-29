#include "journal.hpp"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <string>
#include <system_error>

namespace journal {
namespace {
constexpr unsigned valid_bits = (1u << count) - 1u;
bool close(Vector3 eye, const Spot& spot, float range) {
    const float dx = eye.x - spot.ground.x, dz = eye.z - spot.ground.z;
    return dx * dx + dz * dz <= range * range;
}
} // namespace

void Notebook::reset(std::uint32_t seed, std::span<const Spot> spots) {
    seed_ = seed;
    entries_ = {};
    for (const auto& spot : spots) {
        const auto i = static_cast<std::size_t>(spot.id);
        if (i < count && spot.radius > 0) entries_[i] = {spot, true, false, false};
    }
}

bool Notebook::visit(Vector3 eye, bool aerial) {
    if (aerial) return false;
    bool changed = false;
    for (auto& entry : entries_) {
        if (entry.available && !entry.visited && close(eye, entry.spot, entry.spot.radius) &&
            std::abs(eye.y - entry.spot.ground.y - 1.65f) <= 8.f) {
            entry.visited = true;
            changed = true;
        }
    }
    return changed;
}

bool Notebook::photograph(Vector3 eye) {
    Entry* closest = nullptr;
    float best = 0.f;
    for (auto& entry : entries_) {
        if (!entry.available || !entry.visited || entry.photographed ||
            !close(eye, entry.spot, 1.7f * entry.spot.radius) ||
            std::abs(eye.y - entry.spot.ground.y) > 85.f) continue;
        const float dx = eye.x - entry.spot.ground.x, dz = eye.z - entry.spot.ground.z;
        const float distance = dx * dx + dz * dz;
        if (!closest || distance < best) {
            closest = &entry;
            best = distance;
        }
    }
    if (!closest) return false;
    closest->photographed = true;
    return true;
}

int Notebook::visited() const {
    int result = 0;
    for (const auto& entry : entries_) result += entry.available && entry.visited;
    return result;
}

int Notebook::photographed() const {
    int result = 0;
    for (const auto& entry : entries_) result += entry.available && entry.photographed;
    return result;
}

bool Notebook::load(const std::filesystem::path& file) {
    std::ifstream in(file);
    std::string magic;
    std::uint32_t seed{};
    unsigned visits{}, photos{};
    if (!(in >> magic >> seed >> visits >> photos) || magic != "LE-JOURNAL-1" || seed != seed_ ||
        (visits & ~valid_bits) || (photos & ~visits)) return false;
    std::string trailing;
    if (in >> trailing) return false;
    for (std::size_t i = 0; i < count; ++i) {
        auto& entry = entries_[i];
        entry.visited = entry.available && ((visits & (1u << i)) != 0);
        entry.photographed = entry.available && ((photos & (1u << i)) != 0);
    }
    return true;
}

bool Notebook::save(const std::filesystem::path& file) const {
    std::error_code ec;
    if (file.empty()) return false;
    std::filesystem::create_directories(file.parent_path(), ec);
    if (ec) return false;
    const bool present = std::filesystem::exists(file, ec);
    if (ec) return false;
    if (present) {
        auto validation = *this;
        if (!validation.load(file)) return false; // preserve corrupt/future data
    }
    const auto temporary = file.string() + ".tmp";
    unsigned visits{}, photos{};
    for (std::size_t i = 0; i < count; ++i) {
        if (entries_[i].available && entries_[i].visited) visits |= 1u << i;
        if (entries_[i].available && entries_[i].photographed) photos |= 1u << i;
    }
    {
        std::ofstream out(temporary, std::ios::trunc);
        if (!(out << "LE-JOURNAL-1 " << seed_ << ' ' << visits << ' ' << photos << '\n')) return false;
        out.close();
        if (!out) return false;
    }
    std::filesystem::rename(temporary, file, ec);
    if (ec) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return false;
    }
    return true;
}

std::filesystem::path data_directory() {
#ifdef _WIN32
    if (const char* path = std::getenv("LOCALAPPDATA"); path && *path)
        return std::filesystem::path(path) / "Long Exposure";
#else
    if (const char* path = std::getenv("XDG_DATA_HOME"); path && *path)
        return std::filesystem::path(path) / "long-exposure";
    if (const char* path = std::getenv("HOME"); path && *path)
        return std::filesystem::path(path) / ".local/share/long-exposure";
#endif
    // Do not silently save relative to an unpredictable process cwd.
    return {};
}

std::filesystem::path journal_file(std::uint32_t seed) {
    auto root = data_directory();
    if (root.empty()) return {};
    return root / "journal" / (std::to_string(seed) + ".txt");
}
} // namespace journal
