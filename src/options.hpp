#pragma once

#include "terrain.hpp"

#include <charconv>
#include <cmath>
#include <optional>
#include <string_view>

enum class Scene { coast, buildings, parcels, streets, roads, terrain, graybox, reference };
struct Options {
    Scene scene{Scene::coast};
    terrain::Seed seed{terrain::default_seed};
    std::optional<double> hour, day, day_rate, weather_seconds, transform_seconds;
    bool mute{}, no_shadows{}, fixed_light{}; // static lighting for matched render comparisons
};

inline std::optional<Options> parse_options(std::span<const char* const> args) {
    Options result;
    bool scene = false, seed = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view flag = args[i];
        if (flag == "--seed") {
            if (seed || ++i == args.size()) return {};
            const std::string_view value = args[i];
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result.seed);
            if (error != std::errc{} || end != value.data() + value.size()) return {};
            seed = true;
        } else if (flag == "--mute") {
            if (result.mute) return {};
            result.mute = true;
        } else if (flag == "--no-shadows") {
            if (result.no_shadows) return {};
            result.no_shadows = true;
        } else if (flag == "--fixed-light") {
            if (result.fixed_light) return {};
            result.fixed_light = true;
        } else if (flag == "--hour" || flag == "--day" || flag == "--day-rate" ||
                   flag == "--weather-seconds" || flag == "--transform-seconds") {
            auto* target = flag == "--hour" ? &result.hour : flag == "--day" ? &result.day
                          : flag == "--day-rate" ? &result.day_rate
                          : flag == "--weather-seconds" ? &result.weather_seconds : &result.transform_seconds;
            const double limit = flag == "--hour" ? 24.0 : flag == "--day" ? 365.0
                                 : flag == "--day-rate" ? 60.0 : 31536000.0;
            if (*target || ++i == args.size()) return {};
            const std::string_view value = args[i];
            double n{};
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), n);
            if (error != std::errc{} || end != value.data() + value.size() || !std::isfinite(n) ||
                n < 0 || (flag == "--day-rate" ? n > limit : n >= limit)) return {};
            *target = n;
        } else {
            if (scene) return {};
            if (flag == "--graybox")
                result.scene = Scene::graybox;
            else if (flag == "--reference")
                result.scene = Scene::reference;
            else if (flag == "--terrain")
                result.scene = Scene::terrain;
            else if (flag == "--roads")
                result.scene = Scene::roads;
            else if (flag == "--streets")
                result.scene = Scene::streets;
            else if (flag == "--parcels")
                result.scene = Scene::parcels;
            else if (flag == "--buildings")
                result.scene = Scene::buildings;
            else if (flag != "--coast")
                return {};
            scene = true;
        }
    }
    const bool climate = result.hour || result.day || result.day_rate || result.weather_seconds;
    if ((seed || climate || result.fixed_light) &&
        (result.scene == Scene::graybox || result.scene == Scene::reference)) return {};
    if (climate && result.fixed_light) return {};
    if (result.transform_seconds && result.scene != Scene::coast && result.scene != Scene::buildings) return {};
    return result;
}
