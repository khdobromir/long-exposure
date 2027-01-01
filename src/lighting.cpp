#include "lighting.hpp"

void Illumination::bind(Shader source) {
    shader = source;
    constexpr const char* names[]{"sunDirection","sunlight","ambientLight","skyZenith",
                                  "skyHorizon","fogColor","foliageTint"};
    for (std::size_t i = 0; i < colors.size(); ++i)
        colors[i] = GetShaderLocation(shader, names[i]);
    weather = GetShaderLocation(shader, "climateVisual");
    fog = GetShaderLocation(shader, "fogDensity");
    time = GetShaderLocation(shader, "cloudSeconds");
    exposure = GetShaderLocation(shader, "sceneExposure");
    blossom = GetShaderLocation(shader, "seasonBlossom");
    region = GetShaderLocation(shader, "regionalEnabled");
    shader.locs[SHADER_LOC_MAP_ROUGHNESS] = GetShaderLocation(shader, "weatherMap");
    shopfronts = GetShaderLocation(shader, "shopfronts");
    trams = GetShaderLocation(shader, "trams[0]");
    tram_count = GetShaderLocation(shader, "tramCount");
    shader.locs[SHADER_LOC_MAP_OCCLUSION] = GetShaderLocation(shader, "lightGrid");
    linear_output = GetShaderLocation(shader, "linearOutput");
    shadow_enabled = GetShaderLocation(shader, "shadowsEnabled");
    shadow_transform = GetShaderLocation(shader, "worldToShadow");
    // DrawMesh binds this explicit map slot, not a per-frame dynamic texture unit.
    shader.locs[SHADER_LOC_MAP_EMISSION] = GetShaderLocation(shader, "shadowMap");
}

void Illumination::apply(const Lighting& light, const LightingMaps& maps) const {
    if (!shader.id) return;
    const auto set = [&](int location, const void* value, int type) {
        if (location >= 0) SetShaderValue(shader, location, value, type);
    };
    const std::array values{light.sun_direction, light.sunlight, light.ambient, light.sky_zenith,
                            light.sky_horizon, light.fog_color, light.foliage_tint};
    for (std::size_t i = 0; i < colors.size(); ++i)
        set(colors[i], &values[i], SHADER_UNIFORM_VEC3);
    const Vector4 weather_values{light.cloud_cover, light.wetness, light.snow, light.wind};
    set(weather, &weather_values, SHADER_UNIFORM_VEC4);
    set(fog, &light.fog_density, SHADER_UNIFORM_FLOAT);
    set(time, &light.cloud_seconds, SHADER_UNIFORM_FLOAT);
    set(exposure, &light.exposure, SHADER_UNIFORM_FLOAT);
    set(blossom, &light.blossom, SHADER_UNIFORM_FLOAT);
    const int has_grid = maps.weather.id != 0, cast = maps.shadow.id != 0;
    const int shops = maps.shopfronts, count = static_cast<int>(maps.tram_count);
    set(shopfronts, &shops, SHADER_UNIFORM_INT);
    set(tram_count, &count, SHADER_UNIFORM_INT);
    static_assert(sizeof(TramLights) == 9 * sizeof(float));
    if (count && trams >= 0) SetShaderValueV(shader, trams, maps.trams.data(), SHADER_UNIFORM_VEC3, 3*count);
    const int linear = light.photo != nullptr;
    set(linear_output, &linear, SHADER_UNIFORM_INT);
    set(region, &has_grid, SHADER_UNIFORM_INT);
    set(shadow_enabled, &cast, SHADER_UNIFORM_INT);
    if (cast && shadow_transform >= 0)
        SetShaderValueMatrix(shader, shadow_transform, maps.transform);
}
