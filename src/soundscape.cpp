#include "soundscape.hpp"

#include "buildings.hpp"
#include "climate.hpp"
#include "parcels.hpp"
#include "roads.hpp"
#include "terrain.hpp"
#include "waterfront.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <system_error>

namespace soundscape {
namespace {

constexpr float pi = 3.14159265358979323846f;
constexpr std::array bed_names{"wind", "surf", "rain", "roof_rain", "leaves", "alley",
                               "cicadas", "crickets", "tram", "ferry", "train", "vehicle"};
constexpr std::array step_names{"asphalt", "stone", "soil", "timber", "wet", "walker"};
constexpr float unit(float value) noexcept { return std::clamp(value, 0.0f, 1.0f); }
constexpr std::size_t ix(Bed key) noexcept { return static_cast<std::size_t>(key); }
constexpr std::size_t ix(Surface key) noexcept { return static_cast<std::size_t>(key); }
float finite_or(float value, float fallback = 0.0f) noexcept {
    return std::isfinite(value) ? value : fallback;
}
float blend(float a, float b, float t) noexcept { return a + (b - a) * unit(t); }
float smooth(float x) noexcept {
    x = unit(x);
    return x*x*(3.0f-2.0f*x);
}
float length2(float x, float y) noexcept { return std::sqrt(x*x+y*y); }
float length3(Vector3 v) noexcept { return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z); }
float approach(float current, float target, float seconds, float response) noexcept {
    return std::lerp(current, target, -std::expm1(-seconds/response));
}
float season_window(float day, float start, float stop, float shoulder) noexcept {
    return smooth((day-start)/shoulder)*smooth((stop-day)/shoulder);
}
float pan_towards(const Listener& l, const Vector3& p) noexcept {
    const float x=p.x-l.position.x, z=p.z-l.position.z;
    const float d=length2(x,z);
    if (!std::isfinite(d)||d<0.25f) return 0.0f;
    const float angle=finite_or(l.yaw)*pi/180.0f;
    return std::clamp((x*std::cos(angle)+z*std::sin(angle))/d*0.78f,-0.78f,0.78f);
}
float distance_weight(float distance, float near, float far) noexcept {
    if (!std::isfinite(distance)) return 0.0f;
    const float d = 1.0f-smooth((distance-near)/(far-near));
    // A soft free-field-like falloff inside the broad fade. No abrupt cull.
    return d/(1.0f+std::max(0.0f,distance-near)/(near+4.0f));
}
std::size_t emitter_bed(Kind kind) noexcept {
    switch (kind) {
        case Kind::tram: return ix(Bed::tram);
        case Kind::train: return ix(Bed::train);
        case Kind::ferry: return ix(Bed::ferry);
        case Kind::vehicle: return ix(Bed::vehicle);
        case Kind::pedestrian: break;
    }
    return bed_names.size();
}
void master_processor(void* output, unsigned int frames) noexcept {
    // raylib 6.2's mixed processor receives interleaved stereo float samples.
    auto data=static_cast<float*>(output);
    for (unsigned int i=0;i<frames*2u;++i) data[i]=safe_sample(data[i]);
}
float distance_to_road(Vector2 p, const roads::Edge& edge) noexcept {
    float best=std::numeric_limits<float>::max();
    for (std::size_t i=1;i<edge.line.size();++i) {
        auto a=edge.line[i-1].xz, b=edge.line[i].xz;
        const float dx=b.x-a.x,dz=b.y-a.y;
        const float denominator=dx*dx+dz*dz;
        const float t=denominator>1e-8f?unit(((p.x-a.x)*dx+(p.y-a.y)*dz)/denominator):0.0f;
        const float ex=p.x-a.x-t*dx, ez=p.y-a.y-t*dz;
        best=std::min(best,ex*ex+ez*ez);
    }
    return std::sqrt(best);
}

} // namespace

float safe_sample(float sample) noexcept {
    if (!std::isfinite(sample)) return 0.0f;
    constexpr float knee=.84f, ceiling=.995f;
    const float a=std::abs(sample);
    if (a<=knee) return sample;
    const float d=a-knee;
    return std::copysign(knee+(ceiling-knee)*d/(d+(ceiling-knee)),sample);
}

Spatial spatial(const Listener& listener, const Emitter& emitter) noexcept {
    const float d=length3({emitter.position.x-listener.position.x,
                          emitter.position.y-listener.position.y,
                          emitter.position.z-listener.position.z});
    const float speed=std::max(0.f,finite_or(emitter.speed));
    const float shelter=unit(finite_or(listener.shelter));
    float near=6.f, far=60.f, level=.25f, pitch=1.f;
    switch (emitter.kind) {
        case Kind::tram: near=8.f;far=125.f;level=blend(.12f,.45f,speed/9.f);
            pitch=blend(.84f,1.10f,speed/10.f);break;
        case Kind::train: near=11.f;far=165.f;level=blend(.15f,.46f,speed/18.f);
            pitch=blend(.84f,1.14f,speed/18.f);break;
        case Kind::ferry: near=20.f;far=235.f;level=blend(.10f,.36f,speed/8.f);
            pitch=blend(.91f,1.08f,speed/8.f);break;
        case Kind::vehicle: near=5.f;far=70.f;level=blend(.07f,.26f,speed/10.f);
            pitch=blend(.87f,1.12f,speed/12.f);break;
        case Kind::pedestrian: near=1.6f;far=16.f;level=blend(.20f,.30f,speed/2.f);
            pitch=blend(.94f,1.06f,speed/2.f);if(speed<.10f) level=0.f;break;
    }
    const float exposed=listener.aerial?1.f:blend(1.f,.55f,shelter);
    return {level*distance_weight(d,near,far)*exposed,pan_towards(listener,emitter.position),pitch};
}

Mix weights(const Listener& listener, const climate::Sample& surrounding,
            std::span<const Emitter> emitters) noexcept {
    Mix result;
    const auto& w=surrounding.weather;
    const float shelter=listener.aerial?0.f:unit(finite_or(listener.shelter));
    const float wind=unit(length2(finite_or(w.wind.x),finite_or(w.wind.y))/10.f);
    const float rain=unit(finite_or(w.rain));
    const float snow=unit(finite_or(w.snow));
    const float wet=unit(finite_or(w.wetness));
    const float day=finite_or(surrounding.season.day,104.f);
    const float light=unit(finite_or(surrounding.solar.daylight));
    const float twilight=unit(finite_or(surrounding.solar.twilight));
    const float night=1.f-unit(light+twilight*.65f);
    const float warm=unit((finite_or(w.temperature)-13.f)/16.f);
    const float vegetation=unit(finite_or(surrounding.season.foliage_density,1.f));
    const float altitude=std::max(0.f,finite_or(listener.position.y));

    result.beds[ix(Bed::wind)].gain=(.055f+.28f*smooth(wind))*(1.f-.62f*shelter);
    if(listener.aerial) result.beds[ix(Bed::wind)].gain=std::min(.34f,result.beds[ix(Bed::wind)].gain+.08f);
    if(listener.coastal) {
        const float shore=coast::quay(finite_or(listener.position.x)), z=finite_or(listener.position.z);
        const float distance=std::max(0.f,z-shore);
        const float height_loss=std::exp(-altitude/120.f);
        result.beds[ix(Bed::surf)]={.46f*std::exp(-distance/52.f)*height_loss*(1.f-.56f*shelter),
            pan_towards(listener,{listener.position.x,0.f,shore-12.f}),1.f};
    }
    // A local shower is heard at its physical intensity, never accelerated with daylight.
    const float shower=std::sqrt(rain);
    result.beds[ix(Bed::rain)].gain=.52f*shower*(1.f-.68f*shelter);
    result.beds[ix(Bed::roof_rain)].gain=.48f*shower*shelter*(listener.aerial?0.f:1.f);
    result.beds[ix(Bed::leaves)].gain=(.025f+.14f*wind)*vegetation*(1.f-.62f*rain)*
        (1.f-.70f*snow)*(listener.aerial?.32f:1.f);
    result.beds[ix(Bed::alley)].gain=(.045f+.15f*shelter)*(1.f-.60f*night)*
        (listener.aerial?std::exp(-altitude/65.f):1.f)*(1.f-.30f*rain);
    const float insect_distance=listener.aerial?std::exp(-altitude/19.f):1.f;
    const float dry=(1.f-rain)*(1.f-snow)*(1.f-.24f*wet);
    result.beds[ix(Bed::cicadas)].gain=.34f*season_window(day,144.f,263.f,28.f)*warm*
        light*dry*vegetation*insect_distance*(1.f-.28f*shelter);
    result.beds[ix(Bed::crickets)].gain=.24f*season_window(day,128.f,301.f,32.f)*warm*
        night*dry*insect_distance;

    // Sum energy rather than amplitudes when multiple vehicles share a bed,
    // keeping its apparent source at the energy-weighted bearing. Bounded and order-independent.
    std::array<float,bed_names.size()> energy{}, pan_sum{}, pitch_sum{};
    for(const auto& actor:emitters) {
        const auto key=emitter_bed(actor.kind);
        if(key>=bed_names.size())continue;
        const auto cue=spatial(listener,actor);
        const float e=cue.gain*cue.gain;
        energy[key]+=e;
        pan_sum[key]+=e*cue.pan;
        pitch_sum[key]+=e*cue.pitch;
    }
    for(std::size_t key=ix(Bed::tram);key<bed_names.size();++key) {
        if(energy[key]<=1e-10f)continue;
        result.beds[key]={std::min(.54f,std::sqrt(energy[key])),
                          std::clamp(pan_sum[key]/energy[key],-.78f,.78f),pitch_sum[key]/energy[key]};
    }
    return result;
}

Surface surface_at(Vector3 pos,const terrain::Field* field,const roads::Graph* graph) noexcept {
    if(!field) return Surface::stone;
    const Vector2 p{pos.x,pos.z};
    const auto grid=field->grid();
    if(!grid.contains(p.x,p.y)) {
        return field->coastal()&&p.y>=coast::quay(p.x)?Surface::stone:Surface::soil;
    }
    if(const auto* plan=field->development()) {
        if(const auto* site=plan->platform(p)) {
            const auto v=site->local(p);
            if(v.y<site->clearance+site->gate.run+.75f) return Surface::stone;
            return site->use==parcels::Use::shop||site->use==parcels::Use::mixed?Surface::stone:Surface::soil;
        }
        const int x=std::clamp(static_cast<int>((p.x+plan->map.grid.half_x())/plan->map.grid.spacing),0,
                               plan->map.grid.nx-1);
        const int z=std::clamp(static_cast<int>((p.y+plan->map.grid.half_z())/plan->map.grid.spacing),0,
                               plan->map.grid.nz-1);
        const auto& cell=plan->map.at(x,z);
        if(cell.kind==parcels::Land::circulation) {
            if(graph&&cell.edge<graph->edges.size()) {
                const auto& edge=graph->edges[cell.edge];
                if(edge.kind==roads::Class::passage||edge.kind==roads::Class::stair)
                    return Surface::stone;
                const float lateral=distance_to_road(p,edge);
                const float painted=edge.design.width*.5f-
                    (edge.kind==roads::Class::tram?2.7f:(edge.kind==roads::Class::collector?0.85f:0.23f));
                return lateral>painted?Surface::stone:Surface::asphalt;
            }
            return Surface::asphalt;
        }
        if(cell.kind==parcels::Land::buffer||cell.kind==parcels::Land::reserve||cell.kind==parcels::Land::view)
            return Surface::stone;
    }
    return Surface::soil;
}

float shelter_at(Vector3 pos,const terrain::Field* field) noexcept {
    if(!field||!field->architecture()||!field->development()) return 0.f;
    const auto& layout=*field->architecture();
    const auto& plan=*field->development();
    const Vector2 p{pos.x,pos.z};
    float enclosure=0.f;
    // Visit every bin touching the falloff square, including diagonal
    // neighbours. A site may occur in multiple bins, but max is idempotent.
    constexpr Vector2 radius{9.f,9.f};
    plan.visit({p-radius,p-radius,p+radius,p+radius}, [&](roads::Id bin) {
        for(auto id:plan.bins[bin]) {
            if(id>=plan.sites.size()||id>=layout.lots.size())continue;
            const auto& site=plan.sites[id];
            const auto& lot=layout.lots[id];
            if(lot.view_gap||pos.y>site.level+lot.height()+2.f)continue;
            const auto local=site.local(p);
            const float dx=std::max({lot.base.left-local.x,0.f,local.x-lot.base.right});
            const float dz=std::max({lot.base.front-local.y,0.f,local.y-lot.base.back});
            const float distance=length2(dx,dz);
            enclosure=std::max(enclosure,(1.f-smooth(distance/9.f))*unit(lot.height()/4.f));
        }
    });
    return enclosure;
}

bool StepClock::update(const Listener& listener,float seconds,bool focused) noexcept {
    const float dt=std::clamp(finite_or(seconds),0.f,.1f);
    if(!initialized_||!focused||listener.aerial||dt<=0.f) {
        previous_=listener.position;
        initialized_=focused&&!listener.aerial;
        distance_=0.f;
        return false;
    }
    const float d=length2(listener.position.x-previous_.x,listener.position.z-previous_.z);
    previous_=listener.position;
    const float speed=std::max(0.f,finite_or(listener.speed));
    // Spawn/reset/zoom return may relocate on the same frame.
    if(!std::isfinite(d)||d>std::max(.95f,speed*dt*2.7f)||d<.00001f) {
        if(d>0.94f||!std::isfinite(d))distance_=0.f;
        return false;
    }
    if(speed<.10f) {
        // Brief collision stalls do not invent impacts nor forget the last half-stride.
        return false;
    }
    const float stride=blend(.40f,.79f,speed/4.f);
    distance_+=d;
    if(distance_<stride)return false;
    distance_=std::fmod(distance_,stride);
    return true;
}

Soundscape::Soundscape(bool enabled,std::filesystem::path assets) {
    if(!enabled)return;
    if(!IsAudioDeviceReady()) {
        InitAudioDevice();
        owns_device_=IsAudioDeviceReady();
    }
    if(!IsAudioDeviceReady()) {
        TraceLog(LOG_INFO,"SOUND: no playback device; continuing without audio");
        return;
    }
    available_=true;
    AttachAudioMixedProcessor(master_processor);
    SetAudioStreamBufferSizeDefault(8192); // ~0.26 s at 32 kHz, resilient to an occasional slow frame
    set_master();
    if(assets.empty())assets=std::filesystem::path(GetApplicationDirectory())/"assets"/"audio";
    for(std::size_t i=0;i<beds_.size();++i) {
        const auto path=(assets/"bed"/(std::string(bed_names[i])+".ogg")).string();
        if(!FileExists(path.c_str()))continue;
        auto& bed=beds_[i];
        bed.music=LoadMusicStream(path.c_str());
        if(IsMusicValid(bed.music)) {
            bed.music.looping=true;
            SetMusicVolume(bed.music,0.f);
            ++loaded_assets_;
        }
    }
    for(std::size_t g=0;g<steps_.size();++g) {
        for(std::size_t i=0;i<variants;++i) {
            char filename[64]{};
            std::snprintf(filename,sizeof(filename),"%s_%02zu.wav",step_names[g],i+1);
            const auto path=(assets/"events"/filename).string();
            if(FileExists(path.c_str())) {
                steps_[g][i]=LoadSound(path.c_str());
                if(IsSoundValid(steps_[g][i]))++loaded_assets_;
            }
        }
    }
    for(std::size_t i=0;i<shutter_.size();++i) {
        const auto path=(assets/"events"/(i==0?"shutter_open.wav":"shutter_close.wav")).string();
        if(FileExists(path.c_str())) {
            shutter_[i]=LoadSound(path.c_str());
            if(IsSoundValid(shutter_[i])) {
                ++loaded_assets_;
                SetSoundVolume(shutter_[i],.44f);
            }
        }
    }
    // Warm the library's one shared streaming scratch buffer outside the frame loop.
    // All beds use the same decoder format; later activations reuse this capacity.
    for(auto& bed:beds_) {
        if(!IsMusicValid(bed.music))continue;
        PlayMusicStream(bed.music);
        UpdateMusicStream(bed.music);
        PauseMusicStream(bed.music);
        bed.started=true;
        break;
    }
    constexpr auto expected=bed_names.size()+step_names.size()*variants+2;
    if(loaded_assets_!=expected)
        TraceLog(LOG_WARNING,"SOUND: loaded %zu of %zu authored entries; absent media stay silent",loaded_assets_,expected);
}

Soundscape::~Soundscape() {
    if(!available_)return;
    pause_all();
    DetachAudioMixedProcessor(master_processor);
    for(auto& bed:beds_)if(IsMusicValid(bed.music))UnloadMusicStream(bed.music);
    for(const auto& group:steps_)for(auto shot:group)if(IsSoundValid(shot))UnloadSound(shot);
    for(auto shot:shutter_)if(IsSoundValid(shot))UnloadSound(shot);
    if(owns_device_)CloseAudioDevice();
}

void Soundscape::set_master() noexcept {
    if(available_)SetMasterVolume(muted_||!focused_?0.f:volume_);
}
void Soundscape::set_muted(bool muted) noexcept {
    muted_=muted;
    set_master();
    if(muted_)pause_all();
}
void Soundscape::set_volume(float volume) noexcept {
    volume_=unit(finite_or(volume,.85f));
    set_master();
    if(volume_<=0.0001f)pause_all();
}
void Soundscape::reset_position() noexcept {
    clock_.reset();
    walkers_={};
    if(available_)stop_events();
}
void Soundscape::stop_events() noexcept {
    if(!available_)return;
    for(const auto& group:steps_)for(auto s:group)if(IsSoundValid(s))StopSound(s);
    for(auto s:shutter_)if(IsSoundValid(s))StopSound(s);
}
void Soundscape::pause_all() noexcept {
    if(!available_)return;
    for(auto& bed:beds_) {
        if(bed.active&&IsMusicValid(bed.music))PauseMusicStream(bed.music);
        bed.active=false;
        bed.gain=0.f;
        if(IsMusicValid(bed.music))SetMusicVolume(bed.music,0.f);
    }
    reset_position();
}

void Soundscape::play_step(std::size_t group,float gain,float pan,float pitch) noexcept {
    if(group>=steps_.size()||gain<=.001f)return;
    const auto offset=sequences_[group]++%variants;
    const Sound shot=steps_[group][offset];
    if(!IsSoundValid(shot))return;
    SetSoundVolume(shot,unit(gain));
    SetSoundPan(shot,std::clamp(pan,-.85f,.85f));
    SetSoundPitch(shot,std::clamp(pitch,.85f,1.19f));
    PlaySound(shot);
}

void Soundscape::update_walkers(const Listener& listener,float dt,
                                std::span<const Emitter> emitters) noexcept {
    struct Choice { const Emitter* actor{}; Spatial cue{}; };
    std::array<Choice,2> best{};
    for(const auto& actor:emitters) {
        if(actor.kind!=Kind::pedestrian)continue;
        const auto cue=spatial(listener,actor);
        if(cue.gain<.012f)continue;
        Choice next{&actor,cue};
        for(auto& slot:best) {
            if(!slot.actor||next.cue.gain>slot.cue.gain||
                (next.cue.gain==slot.cue.gain&&next.actor->id<slot.actor->id)) {
                std::swap(next,slot);
                if(!next.actor)break;
            }
        }
    }
    std::array<Walker,2> next_walkers{};
    for(std::size_t i=0;i<best.size();++i) {
        const auto& choice=best[i];if(!choice.actor)continue;
        const auto id=choice.actor->id;
        auto& walker=next_walkers[i];
        for(auto& prior:walkers_)if(prior.occupied&&prior.id==id) { walker=prior;break; }
        if(!walker.occupied) {
            walker={id,static_cast<float>((id^(id>>13u))%67u)*.006f,true};
        }
        const float speed=std::max(0.f,finite_or(choice.actor->speed));
        const float stride=blend(.42f,.66f,speed/2.5f);
        walker.distance+=speed*dt;
        if(walker.distance>=stride) {
            walker.distance=std::fmod(walker.distance,stride);
            play_step(ix(Surface::count)+1,choice.cue.gain,choice.cue.pan,choice.cue.pitch);
        }
    }
    walkers_=next_walkers;
}

void Soundscape::update(const Listener& listener,const climate::Sample& surrounding,float seconds,
                        bool focused,std::span<const Emitter> emitters) noexcept {
    if(!available_)return;
    if(focused_!=focused) {
        focused_=focused;
        set_master();
        if(!focused_)pause_all();
    }
    const float dt=std::clamp(finite_or(seconds),0.f,.1f);
    if(!focused||muted_||volume_<=.0001f||dt<=0.f)return;
    const auto targets=weights(listener,surrounding,emitters);
    for(std::size_t i=0;i<beds_.size();++i) {
        auto& bed=beds_[i];if(!IsMusicValid(bed.music))continue;
        const auto target=targets.beds[i];
        const float gain=approach(bed.gain,target.gain,dt,.37f);
        if(target.gain>.002f&&!bed.active) {
            SetMusicVolume(bed.music,0.f);
            if(bed.started)ResumeMusicStream(bed.music);
            else { PlayMusicStream(bed.music);bed.started=true; }
            bed.active=true;
        }
        if(!bed.active)continue;
        // Decoders own their sample memory; no allocation performed by this frame path.
        // Pinned raylib lazily reserves one shared streaming scratch buffer on first refill.
        UpdateMusicStream(bed.music);
        if(gain<.001f&&target.gain<.001f) {
            SetMusicVolume(bed.music,0.f);
            PauseMusicStream(bed.music);
            bed.active=false;
            bed.gain=0.f;
            continue;
        }
        SetMusicVolume(bed.music,gain);
        bed.gain=gain;
        const float next_pan=approach(bed.pan,target.pan,dt,.32f);
        if(std::abs(next_pan-bed.pan)>.004f) {
            bed.pan=next_pan;
            SetMusicPan(bed.music,bed.pan);
        }
        const float next_pitch=approach(bed.pitch,target.pitch,dt,.50f);
        if(std::abs(next_pitch-bed.pitch)>.007f) {
            bed.pitch=next_pitch;
            SetMusicPitch(bed.music,bed.pitch);
        }
    }
    if(clock_.update(listener,dt,true)) {
        const float speed=std::max(0.f,listener.speed);
        const float intensity=blend(.28f,.49f,speed/4.f);
        const float wet=unit(surrounding.weather.wetness);
        const auto group=std::min(ix(listener.surface),ix(Surface::count)-1);
        const auto n=sequences_[group];
        constexpr std::array variations{.973f,1.024f,1.0f,.991f,1.014f,.982f};
        play_step(group,intensity*(1.f-.25f*wet),0.f,variations[n%variations.size()]);
        if(wet>.43f&&listener.surface!=Surface::timber)
            play_step(ix(Surface::count),.20f*unit((wet-.43f)/.57f),0.f,1.f);
    }
    update_walkers(listener,dt,emitters);
}

void Soundscape::capture_start() noexcept {
    if(available_&&focused_&&!muted_&&IsSoundValid(shutter_[0]))PlaySound(shutter_[0]);
}
void Soundscape::capture_end() noexcept {
    if(available_&&focused_&&!muted_&&IsSoundValid(shutter_[1]))PlaySound(shutter_[1]);
}

} // namespace soundscape
