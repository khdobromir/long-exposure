#pragma once

#include <raylib.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

namespace climate { struct Sample; }
namespace terrain { class Field; }
namespace roads { struct Graph; }

namespace soundscape {

enum class Surface : std::uint8_t { asphalt, stone, soil, timber, count };
enum class Kind : std::uint8_t { vehicle, tram, train, ferry, pedestrian };
enum class Bed : std::uint8_t {
    wind, surf, rain, roof_rain, leaves, alley, cicadas, crickets,
    tram, ferry, train, vehicle, count
};

struct Listener {
    Vector3 position{}; // eye coordinates in metres
    float yaw{};        // observer convention: zero looks toward -Z
    bool aerial{};
    float speed{};      // measured actual displacement, not input speed
    Surface surface{Surface::soil};
    bool coastal{};
    float shelter{};    // [0,1] nearby architecture, zero in an exposed place
};

struct Emitter {
    std::uint64_t id{};
    Kind kind{};
    Vector3 position{};
    float speed{};
};

struct Spatial {
    float gain{}, pan{}, pitch{1.0f};
};

struct Mix {
    std::array<Spatial, static_cast<std::size_t>(Bed::count)> beds{};
};

// Pure spatial/weather calculations. They need no audio device nor random global state.
[[nodiscard]] Mix weights(const Listener& listener, const climate::Sample& surrounding,
                          std::span<const Emitter> emitters = {}) noexcept;
[[nodiscard]] Spatial spatial(const Listener& listener, const Emitter& emitter) noexcept;
[[nodiscard]] Surface surface_at(Vector3 pos, const terrain::Field* field,
                                 const roads::Graph* graph = nullptr) noexcept;
[[nodiscard]] float shelter_at(Vector3 pos, const terrain::Field* field) noexcept;
[[nodiscard]] float safe_sample(float sample) noexcept;

// Foot noise follows walked distance. Flight, focus changes and relocation do not
// produce a burst of footsteps. Exposed for display/audio-device-free tests.
class StepClock {
public:
    bool update(const Listener& listener, float seconds, bool focused) noexcept;
    void reset() noexcept { initialized_ = false; distance_ = 0; }

private:
    Vector3 previous_{};
    bool initialized_{};
    float distance_{};
};

// This is the sole owner of the application's optional raylib audio device, media
// and processor. Construct after option parsing; destroy before closing the game.
// No music is added: bed streams are independently produced environmental loops.
class Soundscape {
public:
    explicit Soundscape(bool enabled = true, std::filesystem::path assets = {});
    ~Soundscape();
    Soundscape(const Soundscape&) = delete;
    Soundscape& operator=(const Soundscape&) = delete;
    Soundscape(Soundscape&&) = delete;
    Soundscape& operator=(Soundscape&&) = delete;

    [[nodiscard]] bool available() const noexcept { return available_; }
    [[nodiscard]] bool muted() const noexcept { return muted_; }
    [[nodiscard]] float volume() const noexcept { return volume_; }
    [[nodiscard]] std::size_t loaded_assets() const noexcept { return loaded_assets_; }
    void set_muted(bool muted) noexcept;
    void set_volume(float volume) noexcept;
    void reset_position() noexcept;
    void update(const Listener& listener, const climate::Sample& surrounding, float seconds,
                bool focused, std::span<const Emitter> emitters = {}) noexcept;
    void capture_start() noexcept;
    void capture_end() noexcept;

private:
    struct Loop {
        Music music{};
        bool started{}, active{};
        float gain{}, pan{}, pitch{1.0f};
    };

    struct Walker {
        std::uint64_t id{};
        float distance{};
        bool occupied{};
    };

    static constexpr std::size_t variants = 6;
    static constexpr std::size_t groups = static_cast<std::size_t>(Surface::count) + 2;
    std::array<Loop, static_cast<std::size_t>(Bed::count)> beds_{};
    std::array<std::array<Sound, variants>, groups> steps_{};
    std::array<Sound, 2> shutter_{};
    std::array<Walker, 2> walkers_{};
    StepClock clock_;
    std::array<std::uint32_t,groups> sequences_{};
    std::size_t loaded_assets_{};
    float volume_{0.85f};
    bool owns_device_{}, available_{}, muted_{}, focused_{true};
    void pause_all() noexcept;
    void stop_events() noexcept;
    void set_master() noexcept;
    void play_step(std::size_t group, float gain, float pan, float pitch) noexcept;
    void update_walkers(const Listener& listener, float seconds,
                        std::span<const Emitter> emitters) noexcept;
};

} // namespace soundscape
