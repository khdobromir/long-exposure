#include "profiling.hpp"
#include "photo_writer.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
#include <memory>

// Private copy of the PNG encoder bundled with the pinned raylib. No raylib
// file callbacks, log functions, GL calls or shared encoder settings here.
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <external/stb_image_write.h>

namespace photography {
namespace fs = std::filesystem;
namespace {
bool write_metadata(const std::filesystem::path& file, const Saved& info, const climate::Sample& at,
                    double weather_time, bool dynamic_lighting) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.imbue(std::locale::classic());
    out << std::setprecision(12)
        << "{\n  \"schema\": 1,\n  \"seed\": " << info.seed
        << ",\n  \"pose\": {\"position_m\": [" << info.pose.position.x << ',' << info.pose.position.y << ','
        << info.pose.position.z << "], \"yaw_deg\": " << info.pose.yaw << ", \"pitch_deg\": "
        << info.pose.pitch << ", \"vertical_fov_deg\": " << info.pose.fov << "}"
        << ",\n  \"shutter_seconds\": " << info.shutter_seconds
        << ",\n  \"sampled_seconds\": " << info.sampled_seconds
        << ",\n  \"samples\": " << info.samples << ",\n  \"iso\": " << info.iso
        << ",\n  \"gain\": " << sensitivity(info.iso) << ",\n  \"shutter_compensation\": \"automatic neutral density\""
        << ",\n  \"integration\": \"time-weighted " << (info.linear ? "scene-linear" : "linear display") << " light\""
        << ",\n  \"width\": " << info.width << ",\n  \"height\": " << info.height
        << ",\n  \"jst_hour_at_open\": " << at.solar.hour
        << ",\n  \"season_day_at_open\": " << at.season.day
        << ",\n  \"dynamic_lighting\": " << (dynamic_lighting ? "true" : "false")
        << ",\n  \"weather_seconds_at_open\": " << weather_time
        << ",\n  \"weather_at_open\": {\"cloud\": " << at.weather.cloud << ", \"rain\": " << at.weather.rain
        << ", \"snow\": " << at.weather.snow << ", \"wetness\": " << at.weather.wetness
        << ", \"fog\": " << at.weather.fog << ", \"temperature_c\": " << at.weather.temperature
        << ", \"wind_m_per_s_xz\": [" << at.weather.wind.x << ',' << at.weather.wind.y << "]}\n}\n";
    out.close();
    return static_cast<bool>(out);
}

struct Publication {
    fs::path directory, image, metadata, sidecar;
    bool linked{};

    ~Publication() {
        std::error_code ignored;
        if (linked) fs::remove(sidecar, ignored);
        fs::remove(image, ignored);
        fs::remove(metadata, ignored);
        fs::remove(directory, ignored);
    }
};
} // namespace

std::optional<Saved> write_photo(fs::path directory, Saved record, climate::Sample surroundings,
                                 double weather_seconds, bool dynamic_lighting, const unsigned char* pixels) {
#ifdef TRACY_ENABLE
    tracy::SetThreadName("Photograph export");
#endif
    LE_ZONE("Encode and save photograph");
    directory /= "photographs";
    std::error_code error;
    fs::create_directories(directory, error);
    if (error) return {};
    const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    // Read rows bottom-up directly, without a second full-size image or a GL-thread flip.
    const int stride = record.width * 4;
    int bytes = 0;
    std::unique_ptr<unsigned char, decltype(&std::free)> png(
        stbi_write_png_to_mem(pixels + (record.height - 1) * stride, -stride,
                              record.width, record.height, 4, &bytes), std::free);
    if (!png || bytes <= 0) return {};

    LE_ZONE("Publish PNG and JSON");
    for (unsigned attempt = 0; attempt < 1000; ++attempt) {
        const auto stem = "exposure-" + std::to_string(timestamp) + "-" + std::to_string(attempt);
        record.image = directory / (stem + ".png");
        record.metadata = directory / (stem + ".json");
        const auto temp = directory / (stem + ".writing");
        if (!fs::create_directory(temp, error)) {
            if (error) return {};
            continue;
        }
        Publication files{temp, temp / "image", temp / "metadata", record.metadata};
        if (fs::exists(record.image, error) || fs::exists(record.metadata, error)) continue;
        if (error) return {};
        std::ofstream out(files.image, std::ios::binary);
        out.write(reinterpret_cast<const char*>(png.get()), bytes);
        out.close();
        if (!out || !write_metadata(files.metadata, record, surroundings, weather_seconds, dynamic_lighting))
            return {};
        // Hard links publish complete files without ever replacing a concurrent
        // writer's destination. Only the final PNG makes the pair gallery-visible.
        fs::create_hard_link(files.metadata, record.metadata, error);
        if (error) return {};
        files.linked = true;
        fs::create_hard_link(files.image, record.image, error);
        if (error) return {};
        files.linked = false;
        return record;
    }
    return {};
}
} // namespace photography
