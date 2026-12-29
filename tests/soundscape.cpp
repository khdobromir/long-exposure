#include "soundscape.hpp"

#include "climate.hpp"
#include "parcels.hpp"
#include "roads.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string_view>
#include <thread>
#include <vector>

namespace {
int errors=0;
void check(bool ok, std::string_view what) {
    if(!ok){std::cerr<<"FAIL "<<what<<'\n';++errors;}
}

float gain(const soundscape::Mix& mix,soundscape::Bed key) {
    return mix.beds[static_cast<std::size_t>(key)].gain;
}

void weights_and_space() {
    using namespace soundscape;
    climate::Sample clear{};
    clear.solar.daylight=1.f;clear.season.day=207.f;
    clear.weather.temperature=29.f;clear.weather.wind={5.f,1.f};
    Listener quay{.position={0.f,3.7f,-217.f},.coastal=true};
    Listener hillside=quay;hillside.position={30.f,44.f,110.f};
    hillside.shelter=.72f;
    const auto shore=weights(quay,clear);
    const auto hill=weights(hillside,clear);
    check(gain(shore,Bed::surf)>gain(hill,Bed::surf)*15.f,"distant surf fades into the hillside");
    check(gain(shore,Bed::wind)>gain(hill,Bed::wind),"shelter reduces wind");
    check(gain(hill,Bed::alley)>gain(shore,Bed::alley),"nearby architecture shifts ambience");
    check(gain(shore,Bed::cicadas)>.1f&&gain(shore,Bed::crickets)==0.f,"summer insect timing");
    const auto empty=weights(quay,clear);
    check(gain(empty,Bed::tram)==0.f&&gain(empty,Bed::ferry)==0.f,"no transport absent from world");
    climate::Sample wet=clear;wet.weather.rain=.75f;wet.weather.wetness=.91f;
    const auto open_rain=weights(quay,wet);
    const auto covered_rain=weights(hillside,wet);
    check(gain(open_rain,Bed::rain)>.4f&&gain(covered_rain,Bed::rain)<gain(open_rain,Bed::rain),
          "rain follows local intensity and attenuation");
    check(gain(covered_rain,Bed::roof_rain)>.20f&&gain(open_rain,Bed::roof_rain)==0.f,
          "canopy detail only in shelter");
    check(gain(covered_rain,Bed::cicadas)<gain(hill,Bed::cicadas)*.25f,"rain damps insects");
    climate::Sample night=clear;night.solar.daylight=0.f;night.solar.twilight=0.f;
    check(gain(weights(quay,night),Bed::crickets)>.1f&&gain(weights(quay,night),Bed::cicadas)==0.f,
          "night acoustic identity");
    auto winter=clear;winter.season.day=8.f;winter.weather.temperature=3.f;winter.weather.snow=.6f;
    check(gain(weights(quay,winter),Bed::cicadas)==0.f&&gain(weights(quay,winter),Bed::crickets)==0.f,
          "winter and snow don't invent insects");
    auto aerial=quay;aerial.aerial=true;aerial.position.y=180.f;
    check(gain(weights(aerial,clear),Bed::surf)<gain(shore,Bed::surf)*.4f,
          "altitude suppresses quay foam");
    const Emitter tram{1,Kind::tram,{9.f,2.f,-217.f},8.f};
    const auto near=spatial(quay,tram);
    check(near.gain>.2f&&near.pan>.7f,"rightward nearby moving tram");
    auto opposite=quay;opposite.yaw=180.f;
    check(spatial(opposite,tram).pan<-.7f,"listener yaw reverses stereo bearing");
    auto distant=tram;distant.position.x=190.f;
    check(spatial(quay,distant).gain==0.f,"distance cull");
    auto stopped=tram;stopped.speed=0.f;
    check(spatial(quay,stopped).gain<near.gain&&spatial(quay,stopped).pitch<near.pitch,"vehicle speed changes cue");
    const Emitter walker{2,Kind::pedestrian,{0.f,2.f,-217.f},0.f};
    check(spatial(quay,walker).gain==0.f,"stationary pedestrians don't walk sonically");
    const std::array pair{tram,Emitter{3,Kind::tram,{-9.f,2.f,-217.f},8.f}};
    auto merged=weights(quay,clear,pair).beds[static_cast<std::size_t>(Bed::tram)];
    check(std::abs(merged.pan)<.001f&&merged.gain>near.gain&&merged.gain<=.54f,
          "multiple emitters sum energy, not pan bias");
    auto invalid=tram;invalid.position.x=std::numeric_limits<float>::quiet_NaN();
    const std::array invalid_pair{tram,invalid};
    check(std::isfinite(weights(quay,clear,invalid_pair).beds[static_cast<std::size_t>(Bed::tram)].pan),
          "invalid external emitter cannot poison mix");
    check(safe_sample(.3f)==.3f&&safe_sample(1.7f)<1.f&&safe_sample(-1.7f)>-1.f,
          "transparent soft peak safety");
    check(safe_sample(std::numeric_limits<float>::infinity())==0.f,"invalid peak suppressed");
}

void steps_and_ground() {
    using namespace soundscape;
    StepClock clock;
    Listener l{.position={0.f,1.65f,0.f},.speed=2.f};
    constexpr float dt=1.f/60.f;
    check(!clock.update(l,dt,true),"first contact initializes");
    int steps=0;
    for(int i=0;i<120;++i) {
        l.position.x+=2.f*dt;
        if(clock.update(l,dt,true))++steps;
    }
    check(steps>=6&&steps<=8,"two seconds at walking speed yields distance-based cadence");
    for(int i=0;i<60;++i)check(!clock.update(l,dt,true),"stationary feet silent");
    l.position.x+=40.f;
    check(!clock.update(l,dt,true),"teleported pose isn't a step");
    l.aerial=true;
    for(int i=0;i<50;++i){l.position.x+=.1f;check(!clock.update(l,dt,true),"flight silent");}
    l.aerial=false;
    check(!clock.update(l,dt,true),"walking return resets stride");
    l.position.x+=2.f*dt;
    check(!clock.update(l,dt,false),"unfocused distance suppressed");
    check(!clock.update(l,dt,true),"focus return resets stride");

    terrain::Grid grid{12,12,1};
    terrain::Field field(grid,std::vector<float>(grid.count(),1.f));
    check(surface_at({0,2,0},&field)==Surface::soil,"raw field soil");
    field.show_coast(true);
    check(surface_at({0,4,-202},&field)==Surface::stone,"quay contact stone");
    check(surface_at({0,4,-300},&field)==Surface::soil,"not walking on water as pavement");
    check(shelter_at({0,2,0},&field)==0.f,"undeveloped field exposed");
    parcels::Plan plan;
    plan.map.grid=grid;
    plan.map.cells.resize(static_cast<std::size_t>(grid.nx*grid.nz));
    plan.bins.resize(4);
    roads::Graph graph;
    roads::Edge edge{};
    edge.kind=roads::Class::collector;
    edge.design=roads::designs[1];
    edge.line={{{-6,0},1.f},{{6,0},1.f}};
    graph.edges.push_back(edge);
    plan.map.cells[static_cast<std::size_t>(6*grid.nx+6)]={parcels::Land::circulation,0,0};
    plan.map.cells[static_cast<std::size_t>(9*grid.nx+6)]={parcels::Land::circulation,0,0};
    field.develop(std::move(plan));
    check(surface_at({0.1f,2,.1f},&field,&graph)==Surface::asphalt,"centre of collector asphalt");
    check(surface_at({0.1f,2,3.1f},&field,&graph)==Surface::stone,"sidewalk near collector edge");
    graph.edges[0].kind=roads::Class::stair;
    check(surface_at({0.1f,2,.1f},&field,&graph)==Surface::stone,"stair footstep surface");
}

std::atomic<std::uint64_t> mixed_frames{}, nonzero{};
std::atomic<float> peak{};
void monitor(void* data,unsigned int frames) {
    const auto* samples=static_cast<const float*>(data);
    float max=0;
    std::uint64_t audible=0;
    for(unsigned int i=0;i<frames*2u;++i) {
        const float a=std::abs(samples[i]);
        max=std::max(max,a);
        if(a>1e-5f)++audible;
    }
    auto prev=peak.load(std::memory_order_relaxed);
    while(max>prev&&!peak.compare_exchange_weak(prev,max,std::memory_order_relaxed)) {}
    mixed_frames.fetch_add(frames,std::memory_order_relaxed);
    nonzero.fetch_add(audible,std::memory_order_relaxed);
}

void device_cycle(const std::filesystem::path& assets) {
    using namespace soundscape;
    Soundscape sound(true,assets);
    if(!sound.available()) {
        check(sound.loaded_assets()==0,"no-device fallback remains inert");
        std::cout<<"Audio device unavailable; hardware-free fallback verified.\n";
        return;
    }
    check(sound.loaded_assets()==50,"all bank entries loaded in actual raylib audio device");
    AttachAudioMixedProcessor(monitor);
    climate::Sample sample{};
    sample.solar.daylight=1.f;
    sample.season.day=218.f;
    sample.weather.rain=.72f;sample.weather.wetness=.88f;sample.weather.temperature=27.f;
    sample.weather.wind={3,1};
    Listener listener{.position={0,3.7f,-217.f},.yaw=0,.speed=2.f,
                      .surface=Surface::stone,.coastal=true};
    std::array emitters{Emitter{1,Kind::tram,{15,2,-212},5.5f},
                        Emitter{2,Kind::ferry,{-15,0,-253},5.1f},
                        Emitter{3,Kind::pedestrian,{3,2,-216},1.6f}};
    constexpr float dt=1.f/60.f;
    for(int i=0;i<155;++i) {
        listener.position.x+=2.f*dt;
        emitters[0].position.x-=5.5f*dt;
        emitters[2].position.z-=1.6f*dt;
        if(i==40)sound.capture_start();
        if(i==47)sound.capture_end();
        if(i==74)sound.set_muted(true);
        if(i==86)sound.set_muted(false);
        sound.update(listener,sample,dt,i<107||i>117,emitters);
        std::this_thread::sleep_for(std::chrono::milliseconds(17));
    }
    DetachAudioMixedProcessor(monitor);
    std::cout<<"Mixed "<<mixed_frames.load()<<" playback frames, "<<nonzero.load()
             <<" audible samples; peak "<<peak.load()<<'\n';
    check(mixed_frames.load()>1000,"actual raylib mixing callback ran");
    check(nonzero.load()>1000,"actual assets reached backend");
    check(peak.load()<1.f,"actual mix peak below clipping");
    sound.set_volume(.0f);
    sound.set_muted(true);
}
} // namespace

int main(int argc,char** argv) {
    weights_and_space();
    steps_and_ground();
    {
        soundscape::Soundscape disabled(false);
        climate::Sample sample{};
        const soundscape::Listener listener{};
        disabled.update(listener,sample,.016f,true);
        disabled.set_volume(1.7f);disabled.set_muted(true);
        disabled.capture_start();disabled.capture_end();
        check(!disabled.available()&&disabled.loaded_assets()==0&&disabled.muted()&&disabled.volume()==1.0f,
              "disabled audio is safe, options still work");
    }
    if(argc>1)device_cycle(argv[1]);
    std::cout<<"Soundscape errors="<<errors<<'\n';
    return errors?EXIT_FAILURE:EXIT_SUCCESS;
}
