#include "life.hpp"
#include "road_surface.hpp"
#include "buildings.hpp"
#include "waterfront.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <set>
#include <string_view>

#include <raymath.h>

namespace {
int errors{};
void check(bool valid, std::string_view message) {
    if (!valid) { std::cerr << "Life: " << message << '\n'; ++errors; }
}
float horizontal(Vector3 v) { return std::hypot(v.x,v.z); }

void check_city(terrain::Seed seed) {
    const auto raw=terrain::generate(seed);
    const auto base=roads::generate(raw);
    const auto district=streets::grow(raw,base.graph,seed);
    auto integrated=roads::integrate(raw,district.graph,terrain::coast,{},district.stairs);
    auto& field=integrated.field;
    field.develop(parcels::develop(field,district,seed)); field.build(district,seed);
    field.show_coast(true);

    life::System life, duplicate;
    life.rebuild(field,district.graph,seed); duplicate.rebuild(field,district.graph,seed);
    check(life.actors().size()<=life::System::capacity && life.actors().size()>=7,
          "bounded but useful actor population");
    std::set<std::uint64_t> ids;
    int tram{},walker{},ferry{};
    for (std::size_t n=0;n<life.actors().size();++n) {
        const auto& a=life.actors()[n]; const auto& b=duplicate.actors()[n];
        check(ids.insert(a.id).second && a.id==b.id && a.position==b.position && a.style==b.style,
              "stable unique identities and initial poses");
        const auto& route=life.routes()[n];
        check(route.samples.size()==route.stations.size() && route.length()>2.f,"usable route");
        tram+=a.kind==life::Kind::tram;walker+=a.kind==life::Kind::walker;ferry+=a.kind==life::Kind::ferry;
        for (auto v:route.samples) {
            check(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z),"finite path");
            if (a.kind==life::Kind::ferry) {
                check(v.y==coast::sea && v.z+8.f<coast::quay(v.x) && std::abs(v.x)<160 &&
                          v.z>=-330.f && v.z<=-274.f,"ferry path over protected channel");
            } else {
                check(std::abs(v.y-field.ground(v.x,v.z))<.002f,"path follows final walking ground");
                if (a.kind==life::Kind::tram) {
                    check(std::abs(std::abs(v.z+172.f)-roads::track_offset)<.002f,
                          "tram sits on the existing track centre, not roadway/shoulder");
                    check(v.x>=-194 && v.x<=194,"whole tram stays in detailed route");
                } else if (route.source!=roads::missing) {
                    const auto& e=district.graph.edges[route.source];
                    check(e.kind>=roads::Class::local,"walker selected a major motor road");
                } else check(std::abs(std::abs(v.z+172.f)-7.24f)<.002f,"avenue walker in real sidewalk");
            }
        }
        check(route.closed==(a.kind==life::Kind::ferry),"only the harbour launch circulates");
    }
    check(tram==2 && walker>=5 && ferry==1,"missing transit or pedestrians in generated city");
    std::vector<Vector3> prev;
    for (auto a:life.actors()) prev.push_back(a.position);
    std::vector<bool> moved(prev.size()),stopped(prev.size()),back(prev.size()),out(prev.size());
    // More than two end-to-end tram services. Check continuous displacement,
    // a full slowdown and reversal, and a complete ferry circuit.
    for (int tick=0;tick<3900;++tick) {
        life.update(.1f,true);
        const auto actors=life.actors();
        for (std::size_t n=0;n<actors.size();++n) {
            const auto& a=actors[n];const float limit=a.kind==life::Kind::tram?6.2f:
                                                    a.kind==life::Kind::ferry?3.8f:1.55f;
            const auto vel=horizontal(a.velocity);
            const float dx=horizontal(a.position-prev[n]);
            check(dx<=limit*.1f+.012f && vel<=limit+.035f,"motion teleported or exceeded speed limit");
            check(std::isfinite(a.yaw) && a.gait>=0 && a.gait<1.f,"pose phase invalid");
            moved[n]=moved[n]||dx>.018f;stopped[n]=stopped[n]||vel<.002f;
            back[n]=back[n]||!a.forward;out[n]=out[n]||a.forward;
            if (a.kind==life::Kind::tram) {
                const auto begin=life.sample_at(n,life.seconds()-.1f);
                const auto mid=life.sample_at(n,life.seconds()-.05f);
                check(begin.position==prev[n] && mid.id==a.id &&
                      horizontal(mid.position-prev[n])+horizontal(a.position-mid.position)<=dx+.001f,
                      "render-only poses must stay on the same continuous service");
                const auto pair=life::tram_lights(a);
                const auto offset=(pair.left+pair.right)*.5f-a.position;
                check(std::abs(offset.x-(a.forward?5.345f:-5.345f))<.001f &&
                      std::abs(offset.y-1.12f)<.001f && std::abs(offset.z)<.001f &&
                      std::abs(Vector3Distance(pair.left,pair.right)-1.26f)<.001f,
                      "headlight pair detached from active cab");
            }
            prev[n]=a.position;
            if (a.kind==life::Kind::walker) {
                for (std::size_t k=n+1;k<actors.size();++k) {
                    if (actors[k].kind==life::Kind::walker)
                        check(horizontal(a.position-actors[k].position)>.74f,"overlapping pedestrian routes");
                }
            }
        }
    }
    for (std::size_t i=0;i<prev.size();++i)
        check(moved[i] && (life.actors()[i].kind==life::Kind::ferry || (stopped[i]&&back[i]&&out[i])),
              "service never moved, dwelled or reversed");

    const double seconds=life.seconds();auto before=life.actors().front().position;
    life.update(.2f,false);life.update(-1.f,true);life.update(std::numeric_limits<float>::quiet_NaN(),true);
    check(life.seconds()==seconds && life.actors().front().position==before,"focus/invalid input advanced clock");
    life.update(10.f,true);check(std::abs(life.seconds()-seconds-.1)<1e-5,"stalled frame overloaded the clock");
    // Match partitioned updates: same real time, independent of render FPS.
    duplicate.rebuild(field,district.graph,seed);life.rebuild(field,district.graph,seed);
    for (int i=0;i<600;++i) life.update(1.f/60.f,true);
    for (int i=0;i<100;++i) duplicate.update(.1f,true);
    for (std::size_t i=0;i<life.actors().size();++i)
        check(Vector3Distance(life.actors()[i].position,duplicate.actors()[i].position)<.001f,
              "simulation depends materially on render frame rate");

    // Visibility toggles must not change service identity or reset a route.
    // The coastal actor remains latent while renderer/audio hide the coast.
    life.rebuild(field,district.graph,seed);
    const auto visible=life.actors().back();
    field.show_coast(false);
    duplicate.rebuild(field,district.graph,seed);
    const auto hidden=duplicate.actors().back();
    check(visible.kind==life::Kind::ferry && hidden.id==visible.id &&
              hidden.position==visible.position,"coast-hidden rebuild lost the future water service");
    std::cout << "seed " << seed << ": " << tram << " trams, " << walker << " walkers, "
              << ferry << " launch; " << district.graph.edges.size() << " graph edges\n";
}
}

int main(int argc,char** argv) {
    if (argc>1) for (int i=1;i<argc;++i) check_city(static_cast<terrain::Seed>(std::strtoul(argv[i],nullptr,10)));
    else for (auto seed:{terrain::Seed{42},terrain::Seed{24},terrain::Seed{60},terrain::Seed{305}})
        check_city(seed);
    return errors ? 1 : 0;
}
