#pragma once

#include "terrain.hpp"

#include <charconv>
#include <optional>
#include <string_view>

enum class Scene { coast, buildings, parcels, streets, roads, terrain, graybox, reference };
struct Options {
    Scene scene{Scene::coast};
    terrain::Seed seed{terrain::default_seed};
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
    if (seed && (result.scene == Scene::graybox || result.scene == Scene::reference)) return {};
    return result;
}
