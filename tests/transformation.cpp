#include "transformation.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>

namespace {
int checks{};
void require(bool ok,const char* why) {
    ++checks;
    if(!ok){std::cerr<<"FAIL: "<<why<<'\n';std::exit(1);}
}
float length(Vector3 v) noexcept {return std::hypot(v.x,v.y,v.z);}
float distance(Vector3 a,Vector3 b) noexcept {return length(a-b);}
bool finite(Vector3 a) noexcept {return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
terrain::Field city(terrain::Seed seed) {
    const auto raw=terrain::generate(seed);
    const auto roads=roads::generate(raw);
    const auto district=streets::grow(raw,roads.graph,seed);
    auto field=roads::integrate(raw,district.graph,terrain::coast,{},district.stairs).field;
    field.develop(parcels::develop(field,district,seed));
    field.build(district,seed);
    return field;
}

void geometry(const terrain::Field& field,const transformation::System& changes,terrain::Seed seed) {
    const auto& sites=field.development()->sites;
    const auto& lots=field.architecture()->lots;
    const auto features=changes.features();
    const auto vertices=changes.vertices();
    require(features.size()>sites.size()/4,"a substantial local set of moving architecture");
    require(vertices.size()>1000&&vertices.size()<=48000,"bounded architecture-only batch");
    std::set<std::uint64_t> ids;
    std::array<int,4> count{};
    bool genuine=true,safe=true,normals=true,overlap=false;
    float largest_move=0.f;
    for(std::size_t index=0;index<features.size();++index) {
        const auto& f=features[index];
        require(ids.insert(f.site).second&&f.count>0&&f.count%3==0&&f.first+f.count<=vertices.size(),
                "unique stable identity and exact contiguous feature geometry");
        ++count.at(static_cast<std::size_t>(f.kind));
        const auto site=std::ranges::find(sites,f.site,&parcels::Site::id);
        require(site!=sites.end(),"feature belongs to an actual site");
        const auto row=static_cast<std::size_t>(site-sites.begin());
        const auto& b=lots[row];
        require(!b.view_gap&&b.site==f.site,"no reserved view gap receives new architecture");
        bool authority=false;
        b.solids([&](buildings::Rect q,float low,float high){
            authority|=q==f.envelope&&std::abs(low-f.low)<.001f&&std::abs(high-f.high)<.001f;
        });
        require(authority,"feature uses existing authoritative oriented contact volume");
        float maximum=0.f;
        for(std::size_t j=f.first;j<f.first+f.count;++j) {
            const auto& v=vertices[j];
            if(v.feature!=index)safe=false;
            maximum=std::max(maximum,distance(v.rest,v.alternate));
            for(float progress:{0.f,.17f,.5f,.83f,1.f}) {
                const auto p=transformation::System::pose(v,progress);
                safe&=f.contains(p.position)&&finite(p.normal);
                normals&=std::abs(length(p.normal)-1.f)<.001f;
            }
        }
        genuine&=maximum>.08f;
        largest_move=std::max(largest_move,maximum);
        // Any p(t) is a convex combination of endpoints. No extra horizontal
        // occupation or taller silhouette is permitted; check the real
        // nearest building contacts for the extremal endpoint vertices.
        for(std::size_t j=f.first;j<f.first+f.count;++j) {
            for(const auto pt:{vertices[j].rest,transformation::System::pose(vertices[j],.5f).position,vertices[j].alternate}) {
                const auto p=Vector2{pt.x,pt.z};
                for(auto other:field.architecture()->near(*field.development(),p)) {
                    if(other>=lots.size()||static_cast<std::size_t>(other)==row||lots[other].view_gap)continue;
                    const auto& neighbour=sites[other];
                    const auto local=neighbour.local(p);
                    const auto check=[&](buildings::Rect q,float lo,float hi){
                        const float y=pt.y-neighbour.level;
                        overlap|=local.x>q.left+.02f&&local.x<q.right-.02f&&local.y>q.front+.02f&&
                            local.y<q.back-.02f&&y>lo+.02f&&y<hi-.02f;
                    };
                    lots[other].solids(check);
                }
            }
        }
    }
    require(safe&&normals,"all intermediate 3D geometry stays in existing contact and has unit normals");
    require(genuine&&largest_move>.3f,"actual geometric moves, not colour pulse");
    require(!overlap,"no endpoint introduces overlap with neighbouring owned structures");
    require(count[0]>0&&count[1]>0&&count[2]>0&&count[3]>0,"all four architectural changes represented in the generated district");
    std::cout<<"Seed "<<seed<<": "<<features.size()<<" features, "<<vertices.size()/3
             <<" triangles, types "<<count[0]<<'/'<<count[1]<<'/'<<count[2]<<'/'<<count[3]
             <<", largest vertex motion "<<largest_move<<" m\n";
}

void state_checks(terrain::Field& field,terrain::Seed seed) {
    transformation::System near,far;
    require(near.sync(field,seed)&&far.sync(field,seed),"generated authoritative field sync");
    geometry(field,near,seed);
    const auto initial=near.features().front();
    const auto center=initial.center;
    require(near.nearest(center)&&near.nearest(center)->site==initial.site,"nearest feature uses its actual location");
    for(int i=0;i<300;++i) {
        near.update(.1f,center,true);
        far.update(.1f,{13000,13000,13000},true);
    }
    const auto local=near.features().front();
    const auto remote=far.features().front();
    require(std::abs(local.elapsed-.75)<.00001&&std::abs(remote.elapsed-30)<.00001,
            "near-local age moves forty times more slowly than distant age");
    require(transformation::System::pace(18)==.025f&&transformation::System::pace(115)==1.f&&
            transformation::System::pace(70)>.025f&&transformation::System::pace(70)<1.f,
            "smooth near-to-far pace");
    const auto saved_age=local.elapsed;
    near.update(77.f,center,false);
    near.update(-1.f,center,true);
    near.update(.1f,{std::numeric_limits<float>::quiet_NaN(),0,0},true);
    require(near.features().front().elapsed==saved_age,"pause and invalid frame input");
    near.update(5.f,center,true);
    require(std::abs(near.features().front().elapsed-saved_age-.0025)<1e-7,"bounded stall near player");
    const auto age=near.features().front().elapsed;
    const auto revision=near.geometry_revision();
    field.show_buildings(false);
    require(!near.sync(field,seed)&&near.geometry_revision()==revision,"visibility comparison does not destroy history");
    field.show_buildings(true);
    require(near.sync(field,seed)&&near.features().front().elapsed==age,"same seed rebuild keeps per-site history");
    require(near.features().front().site==initial.site,"stable ordering on rebuild");

    near.set_elapsed(120.0);far.set_elapsed(120.0);
    require(near.features().size()==far.features().size(),"seek preserves stable feature population");
    bool same=true,independent=false;
    const auto phase=near.features().front().progress;
    for(std::size_t i=0;i<near.features().size();++i) {
        const auto& a=near.features()[i];const auto& b=far.features()[i];
        same&=a.site==b.site&&a.progress==b.progress&&a.elapsed==b.elapsed&&a.period==b.period;
        independent|=std::abs(a.progress-phase)>.2f;
    }
    require(same,"exact deterministic seek independent of prior observer route");
    require(independent,"buildings are not in lockstep");
    const auto seam=near.features().front().period-near.features().front().offset;
    near.set_elapsed(seam-.001);
    const auto previous=near.features().front().progress;
    near.set_elapsed(seam+.001);
    require(std::abs(near.features().front().progress-previous)<1e-5f,"periodic phase seam continuous");
    near.set_elapsed(std::numeric_limits<double>::infinity());
    require(std::isfinite(near.features().front().elapsed),"invalid seek ignored");

    // Save/restart uses a versioned state tied to exact seed and IDs.
    near.set_elapsed(77.125);
    near.update(.033f,center,true);
    const auto root=std::filesystem::temp_directory_path()/(
        "long-exposure-changes-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto path=root/"state.txt";
    require(near.save(path)&&far.load(path),"local clock state roundtrip");
    for(std::size_t i=0;i<near.features().size();++i)
        require(near.features()[i].elapsed==far.features()[i].elapsed&&
                near.features()[i].progress==far.features()[i].progress,"exact elapsed clock roundtrip");
    near.update(.1f,center,true);
    require(near.save(path)&&far.load(path),"atomic replace of an existing local state");
    const auto before_bad=far.features().front().elapsed;
    {
        std::ofstream out(path,std::ios::trunc);
        out<<"LONG_EXPOSURE_CHANGES 2\n"<<seed<<" 0\n";
    }
    require(!far.load(path)&&far.features().front().elapsed==before_bad,"unknown format preserved, no partial load");
    require(!near.save(path),"normal save does not overwrite unknown future schema");
    {
        std::ofstream out(path,std::ios::trunc);
        out<<"LONG_EXPOSURE_CHANGES 1\n"<<seed<<' '<<far.features().size()<<"\n999999 2\n";
    }
    require(!far.load(path)&&far.features().front().elapsed==before_bad,"unknown/truncated identity list rejected");
    require(!near.save(path),"normal save does not overwrite corrupt prior state");
    std::error_code fixture_error;
    require(std::filesystem::remove(path,fixture_error)&&!fixture_error,"clear only malformed test fixture");
    require(near.save(path),"restore valid fixture");
    require(far.sync(field,seed+1)&&!far.load(path)&&far.features().front().elapsed==0,
            "different seed rejects stale clock file");
    std::error_code error;
    std::filesystem::remove_all(root,error); // test-owned temporary directory only
}
} // namespace

int main() {
    auto field=city(42);
    state_checks(field,42);
    for(const terrain::Seed seed:{61u,305u}) {
        auto other=city(seed);
        transformation::System changes;
        require(changes.sync(other,seed),"additional generated terrain");
        geometry(other,changes,seed);
    }
    std::cout<<"Transformation checks: "<<checks<<", failures: 0\n";
}
