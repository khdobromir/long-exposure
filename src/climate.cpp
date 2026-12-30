#include "climate.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace climate {
namespace {
constexpr double tau = 2.0 * std::numbers::pi_v<double>;
constexpr double rad = std::numbers::pi_v<double> / 180.0;
constexpr float one = 1.0f;
constexpr float zero = 0.0f;

constexpr float saturate(float n) noexcept { return std::clamp(n,zero,one); }
constexpr float smooth(float low, float high, float value) noexcept {
    const float t = saturate((value-low)/(high-low));
    return t*t*(3.0f-2.0f*t);
}
constexpr float lerp(float a, float b, float t) noexcept { return a+(b-a)*t; }
constexpr Vector3 mix(Vector3 a, Vector3 b, float t) noexcept {
    return {lerp(a.x,b.x,t),lerp(a.y,b.y,t),lerp(a.z,b.z,t)};
}
constexpr Vector3 scale(Vector3 a, float f) noexcept { return {a.x*f,a.y*f,a.z*f}; }
double wrap(double n, double period) noexcept {
    const double r = std::fmod(n, period);
    return r < 0.0 ? r+period : r;
}

std::uint32_t scramble(std::uint32_t x) noexcept {
    x ^= x >> 16;
    x *= UINT32_C(0x7feb352d);
    x ^= x >> 15;
    x *= UINT32_C(0x846ca68b);
    return x ^ (x >> 16);
}
float unit(std::uint32_t bits) noexcept {
    // Exactly representable 24-bit values, independent of std::uniform_real_distribution.
    return static_cast<float>(scramble(bits) >> 8U) * (1.0f / 16777215.0f);
}
float corner(std::uint32_t seed, std::int64_t x, std::int64_t z, std::int64_t epoch) noexcept {
    // Conversion to unsigned is specified modulo 2^32, including negative positions.
    return unit(seed ^ scramble(static_cast<std::uint32_t>(x)*UINT32_C(0x9e3779b9))
        ^ scramble(static_cast<std::uint32_t>(z)*UINT32_C(0x85ebca6b))
        ^ scramble(static_cast<std::uint32_t>(epoch)*UINT32_C(0xc2b2ae35)));
}

// Smooth 3D lattice noise: two independently hashed regional maps interpolate in
// time. Space and time derivatives vanish at the lattice seam; there is no seam,
// nearest-cell jump, or mutable weather object to create or destroy.
float noise(std::uint32_t seed, double x, double z, double epoch) noexcept {
    const auto ix = static_cast<std::int64_t>(std::floor(x));
    const auto iz = static_cast<std::int64_t>(std::floor(z));
    const auto it = static_cast<std::int64_t>(std::floor(epoch));
    const float fx = smooth(zero,one,static_cast<float>(x-static_cast<double>(ix)));
    const float fz = smooth(zero,one,static_cast<float>(z-static_cast<double>(iz)));
    const float ft = smooth(zero,one,static_cast<float>(epoch-static_cast<double>(it)));
    const auto plane = [&](std::int64_t t) noexcept {
        return lerp(lerp(corner(seed,ix,iz,t),corner(seed,ix+1,iz,t),fx),
                    lerp(corner(seed,ix,iz+1,t),corner(seed,ix+1,iz+1,t),fx),fz);
    };
    return lerp(plane(it),plane(it+1),ft);
}

float seasonal_gaussian(double day, double peak, double width) noexcept {
    const double distance = std::abs(std::remainder(day-peak,year_days));
    // Compact and periodic bell: no nonzero seam at New Year.
    return 1.0f-smooth(zero,one,static_cast<float>(distance/width));
}

struct Air {
    float cloud{}, precip{}, humidity{}, fog{}, cold{};
    float temperature{};
};
struct WindField {
    double x{}, z{};
    float gust_base{};
};

WindField prevailing_wind(std::uint32_t seed) noexcept {
    const double heading = tau*static_cast<double>(unit(seed ^ UINT32_C(0x6a09e667)));
    const float speed = lerp(2.2f,4.8f,unit(seed ^ UINT32_C(0xbb67ae85)));
    // A slowly advancing front relative to gameplay (about 0.5–1 m/s). Local
    // gusts are faster than that translation; the entire cloud deck does not
    // instantly race past a player waiting for a photograph.
    return {std::cos(heading)*speed,std::sin(heading)*speed,speed};
}

Air air_at(std::uint32_t seed, Vector2 p, double seconds, double day,
           const WindField& wind) noexcept {
    // All positions are in metres; these are neighbourhood fronts, distant
    // maritime systems and broken local cloud, not a planet or weather grid.
    const double x=static_cast<double>(p.x)-wind.x*0.22*seconds;
    const double z=static_cast<double>(p.y)-wind.z*0.22*seconds;
    const float large=noise(seed ^ UINT32_C(0x243f6a88),x/720.0,z/720.0,seconds/900.0);
    const float region=noise(seed ^ UINT32_C(0x13198a2e),x/205.0,z/205.0,seconds/660.0);
    const float detail=noise(seed ^ UINT32_C(0xa4093822),x/86.0,z/86.0,seconds/420.0);
    const float rainy_season=seasonal_gaussian(day,171.0,42.0);
    const float shore=1.0f-smooth(-175.0f,210.0f,p.y);
    // Seasonal tendencies are biases, not exclusive global weather presets.
    const float moisture=saturate(0.20f*large+0.69f*region+0.11f*detail+0.06f*rainy_season);
    const float cloud=smooth(0.19f,0.79f,moisture);
    const float humidity=saturate(0.27f+0.62f*moisture+0.08f*shore+0.05f*rainy_season);
    // A cloud must exist before rain reaches the surface. The two thresholds
    // leave coherent overcast but dry neighbourhoods and a rain-free fringe.
    const float precipitation=smooth(0.54f,0.83f,moisture)*smooth(0.35f,0.83f,cloud);
    const float fog=saturate(0.10f+0.52f*smooth(0.61f,0.90f,humidity)
                          +0.28f*shore*smooth(0.38f,0.75f,large)+0.13f*precipitation);

    // Climate envelope peaks after the solstice. It is an artistic maritime
    // model (not a weather forecast). Regional departures allow winter snow
    // beside milder rain, without turning all of town into midwinter.
    const double annual=std::cos(tau*(day-209.0)/year_days);
    const float temp=static_cast<float>(16.5+11.8*annual)
        +8.0f*(region-0.5f)+10.0f*(large-0.5f)-2.5f*precipitation;
    const float cold=1.0f-smooth(0.3f,3.8f,temp);
    return {cloud,precipitation,humidity,fog,cold,temp};
}
float rain_amount(const Air& a) noexcept { return a.precip*(1.0f-a.cold); }
float snow_amount(const Air& a) noexcept { return a.precip*a.cold; }
} // namespace

void System::set_hour(double jst_hours) noexcept {
    if (std::isfinite(jst_hours)) hour_=wrap(jst_hours,24.0);
}
void System::set_season_day(double day) noexcept {
    if (std::isfinite(day)) season_day_=wrap(day,year_days);
}
void System::set_day_rate(double virtual_minutes_per_second) noexcept {
    if (std::isfinite(virtual_minutes_per_second))
        day_rate_=std::clamp(virtual_minutes_per_second,0.0,60.0);
}
void System::set_weather_seconds(double elapsed) noexcept {
    if (std::isfinite(elapsed)) weather_seconds_=std::clamp(elapsed,0.0,max_weather_seconds);
}
void System::update(float seconds, bool focused) noexcept {
    if (!focused || !std::isfinite(seconds) || seconds<=0.0f) return;
    const double dt=static_cast<double>(std::min(seconds,0.1f));
    set_hour(hour_+dt*day_rate_/60.0);
    // The chosen season does not jump when an accelerated day wraps. Cloud,
    // rain and drying continue at normal simulation speed even if sunlight
    // is frozen or scrubbed by the observer.
    set_weather_seconds(weather_seconds_+dt);
}

Solar System::sample_solar() const noexcept {
    // NOAA compact annual Fourier approximation. The hour is Japanese civil
    // time, not true solar time: longitude relative to JST's 135E meridian
    // and equation of time must both be included.
    // The selected seasonal date repeats, so declination and equation of time
    // use its noon and do not jump when the civil hour wraps.
    const double g=tau/year_days*season_day_;
    const double eq=229.18*(0.000075+0.001868*std::cos(g)-0.032077*std::sin(g)
                            -0.014615*std::cos(2*g)-0.040849*std::sin(2*g));
    const double decl=0.006918-0.399912*std::cos(g)+0.070257*std::sin(g)
                       -0.006758*std::cos(2*g)+0.000907*std::sin(2*g)
                       -0.002697*std::cos(3*g)+0.00148*std::sin(3*g);
    const double h=rad*((hour_*60.0+eq+4.0*(longitude-135.0))/4.0-180.0);
    const double lat=latitude*rad;
    const double east=-std::cos(decl)*std::sin(h);
    const double north=std::cos(lat)*std::sin(decl)-std::sin(lat)*std::cos(decl)*std::cos(h);
    const double up=std::clamp(std::sin(lat)*std::sin(decl)+std::cos(lat)*std::cos(decl)*std::cos(h),-1.0,1.0);
    const auto degrees=static_cast<float>(std::asin(up)/rad);
    const float daylight=smooth(-0.15f,5.0f,degrees)*lerp(0.71f,1.0f,smooth(0.0f,30.0f,degrees));
    const float twilight=smooth(-17.0f,3.0f,degrees);
    const float clean_blue=smooth(-3.0f,22.0f,degrees);
    const float warm_horizon=twilight*(1.0f-smooth(3.0f,17.0f,degrees));
    const auto color=mix({2.72f,0.88f,0.21f},{1.72f,1.48f,1.14f},smooth(4.0f,53.0f,degrees));
    const auto zenith=mix(mix({0.012f,0.021f,0.055f},{0.075f,0.145f,0.36f},twilight),
                          {0.036f,0.36f,0.81f},clean_blue);
    auto horizon=mix(mix({0.027f,0.044f,0.09f},{0.34f,0.38f,0.57f},twilight),
                     {0.71f,0.91f,0.97f},clean_blue);
    horizon=mix(horizon,{1.00f,0.46f,0.21f},0.81f*warm_horizon);
    return {{static_cast<float>(-east),static_cast<float>(up),static_cast<float>(north)},
            color,zenith,horizon,static_cast<float>(std::asin(up)),daylight,twilight,static_cast<float>(hour_)};
}

Season System::sample_season() const noexcept {
    const double day=season_day_;
    const float blossom=seasonal_gaussian(day,94.0,19.0);
    const float green=seasonal_gaussian(day,190.0,110.0);
    const float autumn=seasonal_gaussian(day,305.0,67.0);
    const float snow=seasonal_gaussian(day,26.0,63.0);
    const float spring=seasonal_gaussian(day,121.0,57.0);
    const auto base=mix({0.77f,0.81f,0.83f},{1.0f,1.0f,1.0f},green);
    auto tint=mix(base,{1.14f,1.06f,0.88f},spring*0.72f);
    tint=mix(tint,{1.56f,0.68f,0.34f},autumn*0.82f);
    tint=mix(tint,{1.24f,1.03f,0.97f},blossom*0.28f);
    const float density=std::clamp(0.76f+green*0.24f+spring*0.17f-autumn*0.09f-snow*0.17f,0.55f,1.0f);
    return {static_cast<float>(day),blossom,green,autumn,snow,density,tint};
}

Weather System::sample_weather(Vector2 district_xz) const noexcept {
    if (!std::isfinite(district_xz.x) || !std::isfinite(district_xz.y)) return {};
    // The regional scene is at most 11 km; bound external queries so the
    // lattice's integer conversions stay defined for every finite float.
    const Vector2 p{std::clamp(district_xz.x,-1e7f,1e7f),std::clamp(district_xz.y,-1e7f,1e7f)};
    const auto wind=prevailing_wind(seed_);
    const auto now=air_at(seed_,p,weather_seconds_,season_day_,wind);
    const auto past=air_at(seed_,p,weather_seconds_-48.0,season_day_,wind);
    const auto old=air_at(seed_,p,weather_seconds_-126.0,season_day_,wind);
    // Stateless trailing wet patches and snow retained after precipitation.
    // Looking at the same place after leaving it yields the same answer; no
    // memory depends on whether that tile was rendered.
    const float wet=saturate(std::max({rain_amount(now),0.79f*rain_amount(past),0.45f*rain_amount(old)})
        +0.15f*now.humidity*smooth(0.62f,0.88f,now.humidity));
    const float snow_cover=saturate(std::max({snow_amount(now)*.78f,
        snow_amount(past)*.92f,snow_amount(old)*0.82f})*(0.4f+0.6f*now.cold));
    const float gust=lerp(0.70f,1.48f,noise(seed_^UINT32_C(0x3c6ef372),
        static_cast<double>(p.x)/310.0,static_cast<double>(p.y)/310.0,weather_seconds_/115.0));
    const auto wind_vector=Vector2{static_cast<float>(wind.x)*gust,static_cast<float>(wind.z)*gust};
    return {now.cloud,rain_amount(now),snow_amount(now),now.fog,wet,now.humidity,snow_cover,now.temperature,wind_vector};
}

Sample System::sample(Vector2 district_xz) const noexcept {
    return {sample_solar(),sample_weather(district_xz),sample_season()};
}

bool WeatherGrid::update(const System& system) {
    if (system.seed() == seed_ && system.season_day() == season_ &&
        std::abs(system.weather_seconds() - seconds_) < .25) return false;
    const auto channel = [](float x) { return static_cast<unsigned char>(saturate(x) * 255.f + .5f); };
    const auto position = [](int i) { return -500.f + 1000.f * static_cast<float>(i) / (side - 1); };
    for (int z = 0; z < side; ++z) {
        for (int x = 0; x < side; ++x) {
            const auto w = system.sample_weather({position(x), position(z)});
            cells[static_cast<std::size_t>(z * side + x)] =
                {channel(w.cloud), channel(w.fog), channel(w.wetness), channel(w.snow_cover)};
        }
    }
    seed_ = system.seed();
    season_ = system.season_day();
    seconds_ = system.weather_seconds();
    return true;
}

Lighting lighting(const Sample& sample,double weather_seconds) noexcept {
    const auto& solar=sample.solar;
    const auto& weather=sample.weather;
    const auto& season=sample.season;
    Lighting result;
    result.sun_direction=solar.direction;
    const float rain=saturate(weather.rain+weather.snow);
    const float cloud=saturate(weather.cloud);
    const float attenuation=1.0f-0.80f*std::max(cloud*cloud,rain);
    result.sunlight=scale(solar.color,solar.daylight*attenuation);
    const float day=smooth(.01f,.56f,solar.direction.y);
    const Vector3 diffuse=mix({.034f,.055f,.127f},
        mix({.155f,.148f,.365f},{.19f,.295f,.55f},day),solar.twilight);
    const Vector3 overcast=mix({.049f,.059f,.121f},{.35f,.39f,.49f},solar.twilight);
    result.ambient=scale(mix(diffuse,overcast,cloud*cloud*.85f),1.0f-rain*0.29f);
    const auto gray=mix({.031f,.036f,.061f},{.43f,.49f,.55f},solar.twilight);
    result.sky_zenith=mix(solar.sky_zenith,gray,cloud*0.72f);
    result.sky_horizon=mix(solar.sky_horizon,mix(gray,{.69f,.73f,.78f},solar.twilight*0.4f),
                           cloud*0.62f+rain*0.15f);
    result.fog_color=mix(result.sky_horizon,mix({.105f,.145f,.29f},{.43f,.64f,.88f},solar.twilight),
                         (1.0f-cloud*0.55f)*0.52f);
    result.fog_density=.00044f+.0026f*saturate(weather.fog*weather.fog)+.00105f*rain;
    result.cloud_cover=cloud;
    // Use real weather time, never accelerated solar time. The value stays
    // finite over the entire supported clock interval.
    result.cloud_seconds=std::isfinite(weather_seconds)
        ? static_cast<float>(std::clamp(weather_seconds,0.0,max_weather_seconds)) : 0.0f;
    result.wetness=saturate(weather.wetness);
    result.snow=saturate(weather.snow_cover);
    result.foliage_tint=season.foliage_tint;
    result.blossom=season.blossom;
    result.wind=saturate(std::hypot(weather.wind.x,weather.wind.y)/7.0f);
    result.exposure=1.0f;
    return result;
}
} // namespace climate
