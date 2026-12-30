#include "climate.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numbers>

namespace {
int failures=0;
int cases=0;
void expect(bool pass,const char* name) {
    ++cases;
    if (!pass) {
        ++failures;
        std::printf("FAIL: %s\n",name);
    }
}
constexpr double degree=180.0/std::numbers::pi_v<double>;
double len(Vector3 v) noexcept {return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);}
float distance(Vector3 a,Vector3 b) noexcept {
    return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
}
bool in01(float x) noexcept { return std::isfinite(x) && x>=0.0f && x<=1.0f; }
bool finite(Vector3 a) noexcept { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }
bool display(Vector3 a) noexcept { return in01(a.x)&&in01(a.y)&&in01(a.z); }
bool nonnegative(Vector3 a) noexcept { return finite(a)&&a.x>=0&&a.y>=0&&a.z>=0; }
float max_difference(const climate::Weather& a,const climate::Weather& b) noexcept {
    return std::max({std::abs(a.cloud-b.cloud),std::abs(a.rain-b.rain),std::abs(a.snow-b.snow),
        std::abs(a.fog-b.fog),std::abs(a.wetness-b.wetness),std::abs(a.humidity-b.humidity),
        std::abs(a.snow_cover-b.snow_cover),std::abs(a.temperature-b.temperature)*.05f,
        std::abs(a.wind.x-b.wind.x)*.1f,std::abs(a.wind.y-b.wind.y)*.1f});
}
bool valid(const climate::Weather& w) noexcept {
    return in01(w.cloud)&&in01(w.rain)&&in01(w.snow)&&in01(w.fog)&&in01(w.wetness)
        &&in01(w.humidity)&&in01(w.snow_cover)&&std::isfinite(w.temperature)
        &&std::isfinite(w.wind.x)&&std::isfinite(w.wind.y)
        &&w.rain+w.snow<=1.00001f && w.rain+w.snow<=w.cloud+0.00001f;
}

// Astronomical independently known geometric expectations, not screenshots.
// DST is not used in Japan and local east = -X, north = +Z.
void solar_checks() {
    climate::System c;
    for (const auto& test:std::array{
        std::array<double,3>{79,55.59,1.3},
        std::array<double,3>{171,79.03,1.0},
        std::array<double,3>{354,32.15,1.0}}) {
        c.set_season_day(test[0]);
        c.set_hour(12.1);
        const auto sun=c.sample_solar();
        expect(std::abs(sun.elevation*degree-test[1])<test[2],"solar-noon elevation appropriate to latitude and season");
        expect(sun.direction.z<0,"sun due geographical south around solar noon");
        expect(std::abs(len(sun.direction)-1.0)<1e-6,"sun unit direction");
        expect(sun.daylight>.9f,"sun above horizon provides direct light");
    }
    const auto summer_day=[&](double day) {
        c.set_season_day(day);
        int daytime=0;
        for(int minute=0;minute<1440;++minute) {
            c.set_hour(static_cast<double>(minute)/60.0);
            daytime+=c.sample_solar().direction.y>0 ? 1:0;
        }
        return static_cast<double>(daytime)/60.0;
    };
    const double june=summer_day(171), dec=summer_day(354);
    expect(june>14.1&&june<14.5&&dec>9.6&&dec<10.0&&june-dec>4.0,
           "geographical summer and winter daylight lengths");
    c.set_season_day(79);
    c.set_hour(8);const auto morning=c.sample_solar();
    c.set_hour(16);const auto evening=c.sample_solar();
    expect(morning.direction.x<-.5f && evening.direction.x>.5f,"east/west correctly reversed into district coordinates");
    c.set_season_day(171);c.set_hour(5.1);const auto early=c.sample_solar();
    c.set_season_day(354);c.set_hour(7.5);const auto winter=c.sample_solar();
    expect(early.direction.x<0&&early.direction.z>.2f&&winter.direction.x<0&&winter.direction.z<-.2f,
           "seasonal sunrise bearing: northeast vs southeast");
    c.set_hour(0);const auto night=c.sample({0,0});const auto nlight=climate::lighting(night,0);
    expect(night.solar.direction.y<0&&night.solar.daylight==0&&len(nlight.sunlight)==0.0,
           "no direct sunlight at midnight");
    expect(len(nlight.ambient)>0.0&&len(nlight.ambient)<.20,"night retains faint blue ambient");
    c.set_hour(23.99999);const auto before=c.sample_solar();
    c.set_hour(0);const auto after=c.sample_solar();
    expect(distance(before.direction,after.direction)<2e-5f,"fixed seasonal day wraps without solar-angle jump");
    c.set_season_day(364.99999);const auto year_before=c.sample_solar();
    c.set_season_day(0);const auto year_after=c.sample_solar();
    expect(distance(year_before.direction,year_after.direction)<2e-5f,"solar year seam continuous");
    for(int d=0; d<365; d+=11) for(int h=0;h<24;++h) {
        c.set_season_day(d);c.set_hour(h);
        const auto s=c.sample_solar();
        if(!(std::abs(len(s.direction)-1.0)<1e-6&&std::isfinite(s.elevation)
            &&nonnegative(s.color)&&in01(s.daylight)&&in01(s.twilight)
            &&display(s.sky_horizon)&&display(s.sky_zenith))) {
            expect(false,"finite solar domain"); return;
        }
    }
    expect(true,"finite solar domain across year/hour sweep");
    std::printf("Geographic day lengths: June %.2f h, December %.2f h\n",june,dec);
}

void clock_checks() {
    climate::System a(42),b(42);
    a.set_hour(23.95);b.set_hour(23.95);
    a.set_day_rate(60);b.set_day_rate(0);
    a.set_weather_seconds(921);b.set_weather_seconds(921);
    for(int i=0;i<30;++i) {
        a.update(1.0f/30,true);
        a.update(1.0f/30,true);
        for(int q=0;q<8;++q)b.update(1.0f/120,true);
    }
    expect(std::abs(a.weather_seconds()-b.weather_seconds())<1e-6,"weather rate independent of frame rate");
    expect(std::abs(a.hour()-1.95)<1e-6,"accelerated daylight advances through midnight");
    expect(b.hour()==23.95&&a.season_day()==b.season_day(),"day freeze holds civil hour and season only");
    const auto p=Vector2{79.0f,-118.5f};
    expect(max_difference(a.sample_weather(p),b.sample_weather(p))<2e-6f,"same real weather despite different day rates");
    const auto weather=a.sample_weather(p);
    a.set_hour(12.0);
    expect(max_difference(weather,a.sample_weather(p))==0.0f,"manual daylight seek never changes weather");
    const auto before=a.weather_seconds();const auto hour=a.hour();
    a.update(.05f,false);a.update(-1,true);a.update(std::numeric_limits<float>::quiet_NaN(),true);
    expect(a.weather_seconds()==before&&a.hour()==hour,"focus pause and invalid frame durations cannot advance clocks");
    a.update(5,true);
    expect(std::abs(a.weather_seconds()-before-.1)<1e-6&&std::abs(a.hour()-hour-.1)<1e-6,"stall bounded to one 100ms simulation step");
    a.set_hour(-1);a.set_season_day(-1);
    expect(a.hour()==23&&a.season_day()==364,"interactive backward wraps");
    a.set_day_rate(500);a.set_weather_seconds(1e40);
    expect(a.day_rate()==60&&a.weather_seconds()==climate::max_weather_seconds,"finite developer clock bounds");
    const auto finite_sample=a.sample_weather({1e30f,-1e30f});
    expect(valid(finite_sample),"finite extreme coordinate/clock sampling");
    a.set_weather_seconds(-10);a.set_day_rate(-1);
    expect(a.weather_seconds()==0&&a.day_rate()==0,"negative developer input clamps");
    a.set_hour(std::numeric_limits<double>::infinity());
    expect(a.hour()==23,"nonfinite developer clock ignored");
}

void season_and_weather_checks() {
    climate::System c(42);
    c.set_season_day(94); const auto spring=c.sample_season();
    c.set_season_day(190); const auto summer=c.sample_season();
    c.set_season_day(309); const auto autumn=c.sample_season();
    c.set_season_day(26); const auto winter=c.sample_season();
    expect(spring.blossom>.98f&&summer.blossom==0&&autumn.autumn>.98f&&winter.snow>.98f,
           "independent spring, autumn and cold-season tendencies");
    expect(summer.foliage_density>winter.foliage_density&&autumn.foliage_tint.x>autumn.foliage_tint.z,
           "palette and density change without moving plant roots");
    c.set_season_day(364.999);const auto before=c.sample_season();
    c.set_season_day(.001);const auto after=c.sample_season();
    expect(distance(before.foliage_tint,after.foliage_tint)<.0002f&&
           std::abs(before.foliage_density-after.foliage_density)<.0002f,"season palettes continuous across New Year");
    c.set_season_day(94);c.set_weather_seconds(850);
    int clear_count=0,rain_count=0;
    float mincloud=1,maxcloud=0,minfog=1,maxfog=0;
    climate::Weather clear{},storm{};
    for(int z=-200;z<=200;z+=10)for(int x=-200;x<=200;x+=10) {
        const auto w=c.sample_weather({static_cast<float>(x),static_cast<float>(z)});
        if(!valid(w)) {expect(false,"bounded weather components");return;}
        if(w.cloud<.25f) {++clear_count;clear=w;}
        if(w.rain>.5f) {++rain_count;storm=w;}
        mincloud=std::min(mincloud,w.cloud);maxcloud=std::max(maxcloud,w.cloud);
        minfog=std::min(minfog,w.fog);maxfog=std::max(maxfog,w.fog);
    }
    expect(clear_count>20&&rain_count>20&&maxcloud-mincloud>.6f&&maxfog-minfog>.3f,
           "dry sunny and raining foggy neighbourhoods coexist within the actual 400m district");
    const auto s=c.sample_solar();const auto season=c.sample_season();
    const auto lit=climate::lighting({s,clear,season},0), dark=climate::lighting({s,storm,season},0);
    expect(len(lit.sunlight)>len(dark.sunlight)*1.5&&dark.fog_density>lit.fog_density,
           "cloud/rain attenuate direct light and increase depth haze at identical hour");
    expect(display(lit.sky_horizon)&&display(dark.sky_zenith)&&display(dark.fog_color)&&
        in01(dark.wetness)&&in01(dark.cloud_cover)&&in01(dark.wind)&&dark.fog_density>0,
        "renderer receives bounded display atmosphere and physical ratios");
    std::printf("Seed 42, actual 400m field: %d clear and %d heavy-rain grid points of 1681 at the same instant\n",
                clear_count,rain_count);

    // Independent instances share no render/cache history. Both spatial and
    // temporal lattice boundaries are crossed, including the negative epoch used for drying.
    climate::System copy(42),different(61);
    copy.set_weather_seconds(660.001);c.set_weather_seconds(660.001);
    copy.set_season_day(94);different.set_season_day(94);different.set_weather_seconds(660.001);
    bool different_seed=false;
    for(int i=-40;i<=40;++i) {
        const Vector2 p{static_cast<float>(i)*31.7f,static_cast<float>(i)*23.9f};
        const auto first=c.sample_weather(p),second=copy.sample_weather(p);
        if(max_difference(first,second)!=0.0f){expect(false,"same seed/state exact reproducibility");return;}
        different_seed|=max_difference(first,different.sample_weather(p))>.1f;
        const auto nearby=c.sample_weather({p.x+.04f,p.y-.04f});
        if(max_difference(first,nearby)>.008f){expect(false,"smooth spatial boundary");return;}
    }
    expect(true,"same seed/state exact reproducibility and smooth spatial boundaries");
    expect(different_seed,"weather field honours seed");
    bool changed=false;
    for(double t:std::array{0.,48.,126.,115.,420.,660.,900.,3600.}) {
        c.set_weather_seconds(t-.002);
        const auto before_w=c.sample_weather({93,-190});
        c.set_weather_seconds(t+.002);
        const auto after_w=c.sample_weather({93,-190});
        expect(max_difference(before_w,after_w)<.002f,"time seam smooth, including precipitation history");
        copy.set_weather_seconds(t+120);
        changed|=max_difference(copy.sample_weather({93,-190}),before_w)>.05f;
    }
    expect(changed,"neighbourhood weather changes over ordinary minutes");
    bool snow_seen=false,wet_trail=false;
    for(double t:std::array{0.,240.,720.,1200.,1320.,1800.,2600.}) {
        c.set_weather_seconds(t);c.set_season_day(25);
        for(int z=-200;z<=200;z+=20)for(int x=-200;x<=200;x+=20) {
            const Vector2 p{static_cast<float>(x),static_cast<float>(z)};
            const auto w=c.sample_weather(p);
            if(!valid(w)){expect(false,"winter weather bounded");return;}
            snow_seen|=(w.snow>.15f&&w.snow_cover>.05f);
            wet_trail|=w.rain<.03f&&w.wetness>.25f;
        }
        c.set_season_day(190);
        for(int x=-220;x<=220;x+=30) {
            const auto w=c.sample_weather({static_cast<float>(x),-180});
            if(w.snow>0||w.snow_cover>0){expect(false,"no routine midsummer snow");return;}
        }
    }
    expect(snow_seen,"occasional local winter snow and settled cover");
    expect(wet_trail,"recent rain leaves damp ground after precipitation moves on");
    expect(true,"summer weather and winter ranges valid");
}
} // namespace

int main() {
    solar_checks();
    clock_checks();
    season_and_weather_checks();
    climate::System c(42);
    c.set_weather_seconds(850);
    climate::WeatherGrid grid;
    expect(grid.update(c) && !grid.update(c),"Rebuild the regional texture only when due");
    for (Vector2 p : {Vector2{100,-50}, {105,-58}, {100,-100}, {115,-101}}) {
        const float u = p.x / 25 + 20, v = p.y / 25 + 20;
        const int x = static_cast<int>(u), z = static_cast<int>(v);
        const auto row = [&](int j) {
            const auto index = static_cast<std::size_t>(j * grid.side + x);
            return std::lerp(grid.cells[index].b / 255.f, grid.cells[index+1].b / 255.f,
                             u-static_cast<float>(x));
        };
        const float wet = std::lerp(row(z),row(z+1),v-static_cast<float>(z));
        expect(std::abs(wet-c.sample_weather(p).wetness)<.025f,"Local wetness through a weather front");
    }
    c.set_weather_seconds(850.2);
    expect(!grid.update(c),"Stable grid between refreshes");
    c.set_weather_seconds(850.25);
    expect(grid.update(c),"Weather-time refresh");
    c.set_seed(305);
    expect(grid.update(c),"Seed change refresh");
    c.set_season_day(20);
    expect(grid.update(c),"Season change refresh");
    std::printf("Climate checks: %d, failures: %d\n",cases,failures);
    return failures==0 ? 0 : 1;
}
