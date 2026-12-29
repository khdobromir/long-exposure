#include "transformation.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <optional>
#include <string>
#include <unordered_set>
#include <unordered_map>

namespace transformation {
namespace {
constexpr float smooth(float a,float b,float x) noexcept {
    const float t=std::clamp((x-a)/(b-a),0.f,1.f);
    return t*t*(3.f-2.f*t);
}
constexpr float lerp(float a,float b,float x) noexcept {return a+(b-a)*x;}
constexpr Vector3 mix(Vector3 a,Vector3 b,float t) noexcept {
    return {lerp(a.x,b.x,t),lerp(a.y,b.y,t),lerp(a.z,b.z,t)};
}
constexpr Vector3 minus(Vector3 a,Vector3 b) noexcept {return {a.x-b.x,a.y-b.y,a.z-b.z};}
constexpr Vector3 cross(Vector3 a,Vector3 b) noexcept {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
constexpr float dot(Vector3 a,Vector3 b) noexcept {return a.x*b.x+a.y*b.y+a.z*b.z;}
Vector3 unit_vector(Vector3 n) noexcept {
    const float l=std::sqrt(dot(n,n));
    return l>1e-8f?Vector3{n.x/l,n.y/l,n.z/l}:Vector3{0,1,0};
}
float distance(Vector3 a,Vector3 b) noexcept {
    const auto delta=minus(a,b);
    return std::sqrt(dot(delta,delta));
}
bool finite(Vector3 a) noexcept {return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
std::uint64_t hash(std::uint64_t x) noexcept {
    x+=UINT64_C(0x9e3779b97f4a7c15);
    x=(x^(x>>30U))*UINT64_C(0xbf58476d1ce4e5b9);
    x=(x^(x>>27U))*UINT64_C(0x94d049bb133111eb);
    return x^(x>>31U);
}
float random(std::uint64_t id,unsigned channel) noexcept {
    return static_cast<float>(hash(id^hash(channel))>>40U)*(1.f/16777215.f);
}
float phase(const Feature& feature) noexcept {
    const float x=static_cast<float>(std::fmod(feature.elapsed+feature.offset,feature.period)/feature.period);
    // Quiet intervals at both endpoints; a transition unfolds over tens of
    // seconds, independently of other houses. Neither end is a discrete pop.
    if(x<.20f) return 0.f;
    if(x<.43f) return smooth(.20f,.43f,x);
    if(x<.70f) return 1.f;
    if(x<.94f) return 1.f-smooth(.70f,.94f,x);
    return 0.f;
}

struct Pair {Vector3 a,b;};

class MeshBuilder {
public:
    MeshBuilder(std::vector<Vertex>& vertices,const parcels::Site& site,std::uint32_t feature) noexcept
        : vertices_(vertices),site_(site),feature_(feature) {}

    void triangle(Pair a,Pair b,Pair c,Vector3 outward,Color color,buildings::Finish finish,
                  Vector2 uv_a={0,0},Vector2 uv_b={0,1},Vector2 uv_c={1,1}) {
        a=world(a);b=world(b);c=world(c);
        const auto axis=direction(outward);
        auto n0=unit_vector(cross(minus(b.a,a.a),minus(c.a,a.a)));
        auto n1=unit_vector(cross(minus(b.b,a.b),minus(c.b,a.b)));
        if(dot(n1,axis)<0.f) {
            std::swap(b,c);std::swap(uv_b,uv_c);
            n0={-n0.x,-n0.y,-n0.z};n1={-n1.x,-n1.y,-n1.z};
        }
        color.a=static_cast<unsigned char>(finish);
        vertices_.push_back({a.a,a.b,n0,n1,uv_a,color,feature_});
        vertices_.push_back({b.a,b.b,n0,n1,uv_b,color,feature_});
        vertices_.push_back({c.a,c.b,n0,n1,uv_c,color,feature_});
    }
    void quad(Pair a,Pair b,Pair c,Pair d,Vector3 outward,Color color,buildings::Finish finish,
              float repeat=1.f) {
        triangle(a,b,c,outward,color,finish,{0,0},{0,1},{repeat,1});
        triangle(a,c,d,outward,color,finish,{0,0},{repeat,1},{repeat,0});
    }
    // A material box can slide laterally or grow in Y. Endpoints share
    // topology, so continuous interpolation cannot create new vertices.
    void box(buildings::Rect a,buildings::Rect b,float bottom_a,float top_a,
             float bottom_b,float top_b,Color color,buildings::Finish finish) {
        const auto p=[&](bool right,bool back,bool high) noexcept -> Pair {
            return {{right?a.right:a.left,high?top_a:bottom_a,back?a.back:a.front},
                    {right?b.right:b.left,high?top_b:bottom_b,back?b.back:b.front}};
        };
        const auto l=p(false,false,false),r=p(true,false,false),br=p(true,true,false),bl=p(false,true,false);
        const auto L=p(false,false,true),R=p(true,false,true),BR=p(true,true,true),BL=p(false,true,true);
        quad(l,L,R,r,{0,0,-1},color,finish);
        quad(r,R,BR,br,{1,0,0},color,finish);
        quad(br,BR,BL,bl,{0,0,1},color,finish);
        quad(bl,BL,L,l,{-1,0,0},color,finish);
        quad(L,BL,BR,R,{0,1,0},color,finish);
        quad(l,r,br,bl,{0,-1,0},color,finish);
    }
private:
    Vector3 direction(Vector3 p) const noexcept {
        return {site_.tangent.x*p.x+site_.inward.x*p.z,p.y,
                site_.tangent.y*p.x+site_.inward.y*p.z};
    }
    Vector3 world(Vector3 p) const noexcept {
        const auto v=site_.at(p.x,p.z);
        return {v.x,site_.level+p.y,v.y};
    }
    Pair world(Pair p) const noexcept {return {world(p.a),world(p.b)};}
    std::vector<Vertex>& vertices_;
    const parcels::Site& site_;
    std::uint32_t feature_;
};

struct DormerFrame {
    float x,z,sign;
    bool cross_x;
    Vector3 local(float u,float y,float v) const noexcept {
        return cross_x?Vector3{x+sign*v,y,z+u}:Vector3{x+u,y,z+sign*v};
    }
    Pair at(float u,float a,float b,float v) const noexcept {
        return {local(u,a,v),local(u,b,v)};
    }
    Vector3 normal(float u,float y,float v) const noexcept {
        return cross_x?Vector3{sign*v,y,u}:Vector3{u,y,sign*v};
    }
};

bool dormer(MeshBuilder& m,const buildings::Building& b,std::uint64_t id) {
    if(b.roof==buildings::Roof::flat||b.rise<.82f) return false;
    const auto q=b.cover();
    const float cross=b.across?q.depth():q.width(),along=b.across?q.width():q.depth();
    if(cross<2.8f||along<3.0f)return false;
    const float sign=b.roof==buildings::Roof::shed?(b.across?1.f:-1.f):(random(id,4)<.5f?-1.f:1.f);
    const float cross_center=sign*cross*.30f;
    const float along_center=(random(id,7)-.5f)*along*.12f;
    const DormerFrame f{(q.left+q.right)*.5f+(b.across?along_center:cross_center),
                       (q.front+q.back)*.5f+(b.across?cross_center:along_center),sign,!b.across};
    const float half_u=std::min(.86f,along*.17f),half_v=std::min(.80f,cross*.12f);
    const float bottom=b.deck()+.01f;
    const float low_wall=bottom+.035f,low_roof=bottom+.095f;
    const float high_wall=b.deck()+b.rise*.67f,high_roof=b.deck()+b.rise*.94f;
    const auto p=[&](float u,float v,int level) noexcept {
        switch(level) {
            case 0:return f.at(u,bottom,bottom,v);
            case 1:return f.at(u,low_wall,high_wall,v);
            default:return f.at(u,low_roof,high_roof,v);
        }
    };
    constexpr Color timber{79,63,54,255},glazing{68,90,103,255},fascia{72,72,76,255};
    using buildings::Finish;
    const auto roofing=b.tiled()?Finish::tile:Finish::seam;
    const float u=half_u,v=half_v;
    const auto lower=[](Pair x) noexcept {
        x.a.y-=.009f;x.b.y-=.037f;return x;
    };
    for(float side:{-1.f,1.f}) {
        m.quad(p(side*u,-v,0),p(side*u,-v,1),p(side*u,v,1),p(side*u,v,0),
               f.normal(side,0,0),b.plaster,Finish::siding);
        m.quad(p(-u,side*v,0),p(-u,side*v,1),p(u,side*v,1),p(u,side*v,0),
               f.normal(0,0,side),b.plaster,Finish::wall);
        m.triangle(p(-u,side*v,1),p(0,side*v,2),p(u,side*v,1),
                   f.normal(0,0,side),b.plaster,Finish::gable);
        m.quad(p(side*u,-v,1),p(0,-v,2),p(0,v,2),p(side*u,v,1),
               f.normal(0,1,0),b.cap,roofing,2.f*u);
        // A visible narrow fascia makes the two moving roof slopes read as
        // small tiled eaves rather than a paper plane.
        m.quad(lower(p(side*u,-v,1)),p(side*u,-v,1),p(side*u,v,1),lower(p(side*u,v,1)),
               f.normal(side,0,0),fascia,Finish::metal);
        for(float end:{-1.f,1.f})
            m.quad(lower(p(side*u,end*v,1)),p(side*u,end*v,1),p(0,end*v,2),lower(p(0,end*v,2)),
                   f.normal(0,0,end),fascia,Finish::metal);
    }
    // Small ridge crown inside the already bounded roof volume.
    const float crown=std::min(.045f,b.rise*.025f);
    const auto ridge=[&](float x,float z,bool top) noexcept {
        return f.at(x,low_roof+(top?.012f:-.004f),high_roof+(top?crown:-.014f),z);
    };
    m.quad(ridge(-.052f,-v,true),ridge(-.052f,v,true),ridge(.052f,v,true),ridge(.052f,-v,true),
           f.normal(0,1,0),b.cap,Finish::metal);
    for(float side:{-1.f,1.f})
        m.quad(ridge(side*.052f,-v,false),ridge(side*.052f,-v,true),ridge(side*.052f,v,true),ridge(side*.052f,v,false),
               f.normal(side,0,0),fascia,Finish::metal);
    const float face=v+.006f;
    const auto window=[&](float x,float height,float offset) noexcept {
        return f.at(x,lerp(bottom,low_wall,height),lerp(bottom,high_wall,height),face+offset);
    };
    // Opaque dark glazing and a recess-coloured frame. The old roof hides
    // the collapsed feature, exposing the little gable gradually.
    m.quad(window(-u*.54f,.16f,0),window(-u*.54f,.79f,0),
           window(u*.54f,.79f,0),window(u*.54f,.16f,0),f.normal(0,0,1),timber,Finish::timber);
    m.quad(window(-u*.43f,.24f,.004f),window(-u*.43f,.71f,.004f),
           window(u*.43f,.71f,.004f),window(u*.43f,.24f,.004f),f.normal(0,0,1),glazing,Finish::glass);
    m.quad(window(-.025f,.24f,.008f),window(-.025f,.71f,.008f),
           window(.025f,.71f,.008f),window(.025f,.24f,.008f),f.normal(0,0,1),timber,Finish::timber);
    return true;
}

bool roof_louvers(MeshBuilder& m,const buildings::Building& b,std::uint64_t id) {
    const auto q=b.upper;
    if(b.roof!=buildings::Roof::flat||b.rise<.43f||q.width()<2.3f||q.depth()<2.6f)return false;
    // The rear inner roof, away from access and front condensers. Skip the
    // feature rather than putting it through a penthouse.
    const float cx=lerp(q.left,q.right,random(id,31)<.5f?.28f:.72f);
    const float cz=lerp(q.front,q.back,.76f);
    const float width=std::min(1.48f,q.width()*.29f),depth=std::min(.62f,q.depth()*.19f);
    const buildings::Rect raised{cx-width*.5f,cz-depth*.5f,cx+width*.5f,cz+depth*.5f};
    if(b.access.width()>0&&raised.left<b.access.right&&raised.right>b.access.left&&
       raised.front<b.access.back&&raised.back>b.access.front)return false;
    const buildings::Rect tucked{cx-width*.29f,raised.front,cx+width*.29f,raised.back};
    const float y=b.deck()+.03f,top=std::min(b.deck()+b.rise-.035f,y+.72f);
    constexpr Color zinc{111,126,126,255}, dark{54,64,70,255};
    using buildings::Finish;
    m.box(tucked,raised,y,y+.09f,y,top,zinc,Finish::metal);
    for(int i=1;i<=3;++i) {
        const float h=static_cast<float>(i)/4.f;
        const buildings::Rect low{tucked.left+.09f,tucked.front-.006f,tucked.right-.09f,tucked.front};
        const buildings::Rect high{raised.left+.09f,raised.front-.006f,raised.right-.09f,raised.front};
        m.box(low,high,y+h*.09f-.012f,y+h*.09f+.012f,y+h*(top-y)-.022f,y+h*(top-y)+.022f,dark,Finish::metal);
    }
    return true;
}

bool lattice(MeshBuilder& m,const buildings::Building& b,std::uint64_t id) {
    const auto q=b.balcony;
    if(b.family==buildings::Family::apartment||q.width()<1.8f||q.depth()<.30f||
       b.variation(46)>=.53f)return false;
    const float panel=std::min(.74f,q.width()*.29f);
    const float begin=b.first+.18f,end=b.first+1.00f;
    const bool left=random(id,18)<.5f;
    constexpr Color wood{91,65,49,255},reed{149,112,74,255};
    using buildings::Finish;
    for(int i=0;i<2;++i) {
        const float tucked=left?q.left+.14f+panel*.5f:q.right-.14f-panel*.5f;
        const float open=lerp(q.left,q.right,i==0?.27f:.73f);
        const float z=q.front+.082f+static_cast<float>(i)*.055f;
        const auto member=[&](float a,float c,float low,float top,Color color) {
            const buildings::Rect r0{tucked+a,z,tucked+c,z+.027f};
            const buildings::Rect r1{open+a,z,open+c,z+.027f};
            m.box(r0,r1,low,top,low,top,color,Finish::timber);
        };
        member(-panel*.5f,panel*.5f,begin,begin+.045f,wood);
        member(-panel*.5f,panel*.5f,end-.045f,end,wood);
        for(int slat=0;slat<5;++slat) {
            const float x=lerp(-panel*.5f+.025f,panel*.5f-.025f,static_cast<float>(slat)/4.f);
            member(x-.016f,x+.016f,begin+.045f,end-.045f,slat==0||slat==4?wood:reed);
        }
    }
    return true;
}

bool canopy(MeshBuilder& m,const buildings::Building& b,std::uint64_t id) {
    const auto q=b.canopy;
    if(!b.awning()||q.depth()<.38f||q.width()<1.4f)return false;
    const float width=std::min(2.4f,q.width()*.65f);
    const float x=(q.left+q.right)*.5f;
    const float h=b.lintel();
    const buildings::Rect body{x-width*.5f,q.front+.004f,x+width*.5f,q.front+.021f};
    const auto colour=random(id,10)<.5f?Color{137,52,43,255}:Color{61,98,93,255};
    using buildings::Finish;
    // Unfolding fabric/wood fascia never enters the clearance below the
    // canopy's already-authoritative solid. It is an extra fold within it.
    m.box(body,body,h-.08f,h-.035f,h-.36f,h-.035f,colour,Finish::canvas);
    constexpr Color hem{202,172,111,255};
    m.box(body,body,h-.085f,h-.067f,h-.37f,h-.35f,hem,Finish::plain);
    return true;
}

Feature create_feature(const parcels::Site& site,const buildings::Building& b,Kind kind,
                       std::size_t first) {
    Feature f;
    f.site=site.id;f.kind=kind;f.origin=site.origin;f.tangent=site.tangent;f.inward=site.inward;
    f.base_level=site.level;f.first=first;
    switch(kind) {
        case Kind::dormer: case Kind::roof_louvers:
            f.envelope=b.cover();f.low=b.deck();f.high=b.deck()+b.rise;break;
        case Kind::balcony_lattice:
            f.envelope=b.balcony;f.low=b.first-.14f;f.high=b.first+1.14f;break;
        case Kind::shop_canopy:
            f.envelope=b.canopy;f.low=b.lintel()-.43f;f.high=b.lintel()+.30f;break;
    }
    const auto p=site.at((f.envelope.left+f.envelope.right)*.5f,(f.envelope.front+f.envelope.back)*.5f);
    f.center={p.x,site.level+(f.low+f.high)*.5f,p.y};
    f.period=lerp(210.f,390.f,random(site.id,101));
    f.offset=f.period*random(site.id,122);
    return f;
}
} // namespace

bool Feature::contains(Vector3 p,float eps) const noexcept {
    const float dx=p.x-origin.x,dz=p.z-origin.y,y=p.y-base_level;
    const float x=dx*tangent.x+dz*tangent.y;
    const float z=dx*inward.x+dz*inward.y;
    return finite(p)&&x>=envelope.left-eps&&x<=envelope.right+eps&&z>=envelope.front-eps
        &&z<=envelope.back+eps&&y>=low-eps&&y<=high+eps;
}

bool System::sync(const terrain::Field& field,terrain::Seed seed) {
    const auto* plan=field.development();
    const auto* layout=field.architecture();
    return plan&&layout&&sync(*plan,*layout,seed);
}
bool System::sync(const parcels::Plan& plan,const buildings::Layout& layout,terrain::Seed seed) {
    if(plan.sites.size()!=layout.lots.size())return false;
    std::unordered_set<std::uint64_t> identities;
    identities.reserve(plan.sites.size());
    for(std::size_t i=0;i<plan.sites.size();++i)
        if(plan.sites[i].id!=layout.lots[i].site||!identities.insert(plan.sites[i].id).second)return false;
    std::unordered_map<std::uint64_t,double> previous;
    if(initialized_&&seed==seed_) {
        previous.reserve(features_.size());
        for(const auto& f:features_)previous.emplace(f.site,f.elapsed);
    }
    // Build off to the side. The visible renderer can retain its previous
    // batch if a caller presents incomplete/mismatched layout data.
    std::vector<Feature> next;
    std::vector<Vertex> geometry;
    constexpr std::size_t feature_budget=320,vertex_budget=48000;
    next.reserve(std::min(plan.sites.size(),feature_budget));
    for(std::size_t i=0;i<plan.sites.size();++i) {
        const auto& site=plan.sites[i];
        const auto& lot=layout.lots[i];
        if(lot.view_gap||next.size()>=feature_budget)continue;
        // Limit active architecture to a useful subset; stable identity, not
        // acceptance order, decides which houses develop a moving detail.
        if(random(site.id,98)>.76f)continue;
        const auto start=geometry.size();
        const auto feature=static_cast<std::uint32_t>(next.size());
        MeshBuilder m(geometry,site,feature);
        Kind kind=Kind::dormer;
        bool made=false;
        if(random(site.id,83)<.62f&&canopy(m,lot,site.id)) {kind=Kind::shop_canopy;made=true;}
        if(!made&&random(site.id,84)<.73f&&lattice(m,lot,site.id)) {kind=Kind::balcony_lattice;made=true;}
        if(!made&&dormer(m,lot,site.id)){kind=Kind::dormer;made=true;}
        if(!made&&roof_louvers(m,lot,site.id)){kind=Kind::roof_louvers;made=true;}
        if(!made)continue;
        if(geometry.size()>vertex_budget) {
            geometry.resize(start);
            continue;
        }
        auto f=create_feature(site,lot,kind,start);
        f.count=geometry.size()-start;
        if(const auto old=previous.find(site.id);old!=previous.end())f.elapsed=old->second;
        f.progress=phase(f);
        // Safety is verified for both endpoints. Their interpolation lies in
        // the same convex oriented contact volume; every intermediate vertex
        // therefore stays there too.
        const auto added=std::span<const Vertex>(geometry).subspan(start,f.count);
        if(!std::ranges::all_of(added,[&](const Vertex& v){return f.contains(v.rest)&&f.contains(v.alternate);})) {
            geometry.resize(start);
            continue;
        }
        auto low=added.front().rest,high=low;
        for(const auto& v:added) for(const auto p:{v.rest,v.alternate}) {
            low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
            high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
        }
        f.center=mix(low,high,.5f);
        next.push_back(f);
    }
    features_.swap(next);vertices_.swap(geometry);seed_=seed;initialized_=true;
    ++geometry_revision_;++pose_revision_;
    return true;
}

float System::pace(float d) noexcept {
    return lerp(.025f,1.f,smooth(18.f,115.f,std::max(0.f,d)));
}
void System::update(float seconds,Vector3 observer,bool focused) noexcept {
    if(!focused||!std::isfinite(seconds)||seconds<=0.f||!finite(observer))return;
    const double dt=static_cast<double>(std::min(seconds,.1f));
    bool revised=false;
    for(auto& f:features_) {
        f.elapsed+=dt*pace(distance(observer,f.center));
        // Bound the local clock without a visual discontinuity even after
        // very long installations. The visible phase is periodic.
        if(f.elapsed>f.period*1024.0)f.elapsed=std::fmod(f.elapsed,f.period);
        const float p=phase(f);
        revised|=p!=f.progress;f.progress=p;
    }
    if(revised)++pose_revision_;
}
void System::set_elapsed(double seconds) noexcept {
    if(!std::isfinite(seconds))return;
    for(auto& f:features_) {
        f.elapsed=std::max(0.0,seconds);
        if(f.elapsed>f.period*1024.0)f.elapsed=std::fmod(f.elapsed,f.period);
        f.progress=phase(f);
    }
    ++pose_revision_;
}
namespace {
std::optional<std::vector<double>> read_clocks(const std::filesystem::path& path,terrain::Seed seed,
                                                std::span<const Feature> features) {
    std::error_code error;
    const auto bytes=std::filesystem::file_size(path,error);
    if(error||bytes==0||bytes>2U*1024U*1024U)return {};
    std::ifstream in(path,std::ios::binary);
    if(!in)return {};
    in.imbue(std::locale::classic());
    std::string magic;
    unsigned version{};
    terrain::Seed stored_seed{};
    std::size_t count{};
    if(!(in>>magic>>version>>stored_seed>>count)||magic!="LONG_EXPOSURE_CHANGES"||version!=1||
       stored_seed!=seed||count!=features.size())return {};
    std::unordered_map<std::uint64_t,std::size_t> index;
    index.reserve(features.size());
    for(std::size_t i=0;i<features.size();++i)
        if(!index.emplace(features[i].site,i).second)return {};
    std::vector<double> elapsed(features.size(),-1.0);
    for(std::size_t i=0;i<count;++i) {
        std::uint64_t id{};double seconds{};
        if(!(in>>id>>seconds)||!std::isfinite(seconds)||seconds<0.0)return {};
        const auto found=index.find(id);
        if(found==index.end()||elapsed[found->second]>=0.0||
           seconds>features[found->second].period*1024.0)return {};
        elapsed[found->second]=seconds;
    }
    in>>std::ws;
    if(!in.eof())return {};
    return elapsed;
}
} // namespace

bool System::save(const std::filesystem::path& path) const {
    if(!initialized_||path.empty())return false;
    std::error_code error;
    if(path.has_parent_path())std::filesystem::create_directories(path.parent_path(),error);
    if(error)return false;
    const bool present=std::filesystem::exists(path,error);
    if(error||(present&&!read_clocks(path,seed_,features_)))return false;
    auto temporary=path;temporary+=".tmp";
    {
        std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
        if(!out)return false;
        out.imbue(std::locale::classic());
        out<<"LONG_EXPOSURE_CHANGES 1\n"<<seed_<<' '<<features_.size()<<'\n'
           <<std::setprecision(std::numeric_limits<double>::max_digits10);
        for(const auto& f:features_)out<<f.site<<' '<<f.elapsed<<'\n';
        out.flush();
        if(!out)return false;
        out.close();
        if(!out)return false;
    }
    if(!read_clocks(temporary,seed_,features_))return false;
    // Same-directory rename publishes the completed file. On an OS refusing
    // replacement, return failure and keep the last published file intact.
    std::filesystem::rename(temporary,path,error);
    return !error;
}
bool System::load(const std::filesystem::path& path) {
    if(!initialized_||path.empty())return false;
    const auto elapsed=read_clocks(path,seed_,features_);
    if(!elapsed)return false;
    // Do not publish a single local clock before all identities and values
    // have been validated; a bad/truncated/future save has no side effect.
    for(std::size_t i=0;i<features_.size();++i) {
        features_[i].elapsed=(*elapsed)[i];features_[i].progress=phase(features_[i]);
    }
    ++pose_revision_;
    return true;
}
const Feature* System::nearest(Vector3 p) const noexcept {
    if(!finite(p)||features_.empty())return nullptr;
    return &*std::ranges::min_element(features_,[&](const Feature& a,const Feature& b){
        return distance(p,a.center)<distance(p,b.center);
    });
}
Pose System::pose(const Vertex& v,float progress) noexcept {
    const float t=std::clamp(progress,0.f,1.f);
    return {mix(v.rest,v.alternate,t),unit_vector(mix(v.rest_normal,v.alternate_normal,t))};
}
} // namespace transformation
