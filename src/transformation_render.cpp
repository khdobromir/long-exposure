#include "transformation_render.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <raymath.h>
#include <rlgl.h>

namespace transformation {
namespace {
// Millimetre-scale vertex increments at the largest feature, far below the
// normal scene scale. Near-player clocks also change so little that identical
// quantized poses need no GL traffic.
constexpr unsigned resolution=1024;
std::uint16_t quantize(float p) noexcept {
    return static_cast<std::uint16_t>(std::lround(std::clamp(p,0.f,1.f)*static_cast<float>(resolution)));
}
float progress(std::uint16_t q) noexcept {return static_cast<float>(q)/static_cast<float>(resolution);}
void put(std::span<float> out,std::size_t vertex,Vector3 value) noexcept {
    const auto i=vertex*3;
    out[i]=value.x;out[i+1]=value.y;out[i+2]=value.z;
}
void release(Mesh& mesh) noexcept {
    if(mesh.vaoId||mesh.vboId) UnloadMesh(mesh);
    mesh={};
}
} // namespace

Renderer::~Renderer() {release(mesh_);}

bool Renderer::rebuild(const System& system) {
    const auto source=system.vertices();
    constexpr auto capacity=static_cast<std::size_t>(std::numeric_limits<int>::max())/(3*sizeof(float));
    if(source.size()>capacity||source.size()%3!=0)return false;
    std::vector<float> positions(source.size()*3),normals(source.size()*3),uv(source.size()*2);
    std::vector<unsigned char> colors(source.size()*4);
    std::vector<std::uint16_t> q(system.features().size());
    std::vector<float> travel(q.size());
    for(std::size_t i=0;i<q.size();++i)q[i]=quantize(system.features()[i].progress);
    for(std::size_t i=0;i<source.size();++i) {
        const auto& v=source[i];
        if(v.feature>=q.size())return false;
        travel[v.feature]=std::max(travel[v.feature],Vector3Distance(v.rest,v.alternate));
        const auto pose=System::pose(v,progress(q[v.feature]));
        put(positions,i,pose.position);put(normals,i,pose.normal);
        uv[i*2]=v.uv.x;uv[i*2+1]=v.uv.y;
        colors[i*4]=v.color.r;colors[i*4+1]=v.color.g;colors[i*4+2]=v.color.b;colors[i*4+3]=v.color.a;
    }
#ifdef LE_R3D
    std::vector<R3D_Vertex> packed(source.size());
    for (std::size_t i=0;i<source.size();++i) {
        const auto pose=System::pose(source[i],progress(q[source[i].feature]));
        const auto t=Vector3Normalize(Vector3Perpendicular(pose.normal));
        packed[i]=R3D_MakeVertex(pose.position,source[i].uv,pose.normal,{t.x,t.y,t.z,1},source[i].color);
    }
#endif
    Mesh pending{};
    if(!source.empty()) {
        pending.vertexCount=static_cast<int>(source.size());
        pending.triangleCount=pending.vertexCount/3;
        pending.vertices=positions.data();
        pending.normals=normals.data();
        pending.texcoords=uv.data();
        pending.colors=colors.data();
        UploadMesh(&pending,true);
        // UploadMesh borrows these arrays; UnloadMesh must not free vector storage.
        pending.vertices=nullptr;pending.normals=nullptr;pending.texcoords=nullptr;pending.colors=nullptr;
        if(!pending.vaoId||!pending.vboId||!pending.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION]||
           !pending.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL]||!pending.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_TEXCOORD]||
           !pending.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_COLOR]) {
            release(pending);return false;
        }
    }
    release(mesh_);mesh_=pending;
#ifdef LE_R3D
    packed_.swap(packed);
#endif
    positions_.swap(positions);normals_.swap(normals);poses_.swap(q);travel_.swap(travel);
    geometry_revision_=system.geometry_revision();
    pose_revision_=system.pose_revision();
    ++revision_;
    return true;
}
bool Renderer::update(const System& system) {
    if(geometry_revision_!=system.geometry_revision()) {
        if(rebuild(system))return true;
        // A newly committed city has different world coordinates. Failed
        // dynamic upload may omit its ornaments, never draw the previous
        // city's positions over it. Try again on the next active update.
        if(mesh_.vertexCount>0){release(mesh_);poses_.clear();travel_.clear();++revision_;}
        return false;
    }
    if(pose_revision_==system.pose_revision())return true;
    if(system.features().size()!=poses_.size()||system.vertices().size()*3!=positions_.size())return rebuild(system);
    const auto vertices=system.vertices();
    std::size_t begin=vertices.size(),end=0;
    for(std::size_t i=0;i<poses_.size();++i) {
        const auto& f=system.features()[i];
        const auto q=quantize(f.progress);
        if(poses_[i]==q)continue;
        poses_[i]=q;
        const auto p=progress(q);
        for(std::size_t index=f.first;index<f.first+f.count;++index) {
            const auto pose=System::pose(vertices[index],p);
#ifdef LE_R3D
            packed_[index].position=pose.position;
            R3D_PackNormal(packed_[index].normal,pose.normal);
            const auto t=Vector3Normalize(Vector3Perpendicular(pose.normal));
            R3D_PackTangent(packed_[index].tangent,{t.x,t.y,t.z,1});
#endif
            put(positions_,index,pose.position);put(normals_,index,pose.normal);
        }
        begin=std::min(begin,f.first);end=std::max(end,f.first+f.count);
    }
    if(end>begin) {
        // Only this small mutable overlay's two contiguous vertex channels are
        // updated; static houses, terrain and all other meshes remain uploaded.
        const auto offset=static_cast<int>(begin*3*sizeof(float));
        const auto bytes=static_cast<int>((end-begin)*3*sizeof(float));
        UpdateMeshBuffer(mesh_,RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION,positions_.data()+begin*3,bytes,offset);
        UpdateMeshBuffer(mesh_,RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL,normals_.data()+begin*3,bytes,offset);
        ++revision_;
    }
    pose_revision_=system.pose_revision();
    return true;
}
void Renderer::remember(ShadowPose& snapshot) const {
    snapshot.geometry=geometry_revision_;
    snapshot.poses=poses_;
}

bool Renderer::displaced(const ShadowPose& snapshot,float metres) const {
    if(snapshot.geometry!=geometry_revision_ || poses_.size()!=snapshot.poses.size())return true;
    // Each vertex interpolates linearly on its own segment. The longest
    // segment bounds movement for the whole module since the last atlas.
    for(std::size_t i=0;i<poses_.size();++i)
        if(std::abs(progress(poses_[i])-progress(snapshot.poses[i]))*travel_[i]>metres)return true;
    return false;
}

void Renderer::draw(const Material& material) const noexcept {
    if(mesh_.vertexCount>0&&mesh_.vaoId)DrawMesh(mesh_,material,MatrixIdentity());
}
} // namespace transformation
