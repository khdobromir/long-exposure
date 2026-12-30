#include "scene.hpp"
#include "transformation_render.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <raymath.h>
#include <rlgl.h>

namespace {
Image capture(const TerrainScene& scene,const View& view,TerrainDisplay display,
              const Lighting& lighting) {
    scene.prepare_photo(view,lighting,display.transformations);
    BeginDrawing();
    scene.draw(view,display,lighting);
    rlDrawRenderBatchActive();
    Image result=LoadImageFromScreen();
    EndDrawing();
    return result;
}
int inspect(const char* export_prefix) {
    TerrainScene scene(Scene::coast);
    if(!scene.rebuild(42))return 1;
    transformation::System changes;
    transformation::Renderer renderer;
    if(!changes.sync(scene.field(),42))return 2;
    const auto fs=changes.features();
    const auto feature=std::ranges::max_element(fs,[](const auto& a,const auto& b) {
        const auto weight=[](const auto& f) {
            return f.kind==transformation::Kind::dormer?f.center.y:-1000.f;
        };
        return weight(a)<weight(b);
    });
    if(feature==fs.end()||feature->kind!=transformation::Kind::dormer)return 3;
    // Near the eave on the actual dormer's side, looking down enough to see
    // both the existing ceramic pitch and the newly emerged architecture.
    const auto q=feature->envelope;
    const Vector2 middle=feature->origin+feature->tangent*((q.left+q.right)*.5f)
        +feature->inward*((q.front+q.back)*.5f);
    const auto outward=Vector2Normalize(Vector2{feature->center.x,feature->center.z}-middle);
    const auto eye=feature->center+Vector3{outward.x*7.0f,5.5f,outward.y*7.0f};
    const auto toward=Vector3Normalize(feature->center-eye);
    const View view{eye,std::atan2(toward.x,-toward.z)*RAD2DEG,std::asin(toward.y)*RAD2DEG,48.f};
    const auto time_at=[&](double fraction) {
        double seconds=std::fmod(feature->period*fraction-feature->offset,feature->period);
        return seconds<0?seconds+feature->period:seconds;
    };
    TerrainDisplay display{};display.transformations=&renderer;
    const Lighting lighting{};
    const double rest=time_at(.10),raised=time_at(.57);
    changes.set_elapsed(rest);
    if(feature->progress!=0||!renderer.update(changes)||renderer.triangles()==0)return 4;
    const auto old_rev=renderer.revision();
    changes.set_elapsed(rest);
    if(!renderer.update(changes)||renderer.revision()!=old_rev)return 5;
    Image before=capture(scene,view,display,lighting);
    transformation::ShadowPose cached;
    renderer.remember(cached);
    changes.update(1.f/60.f,eye,true);
    if(!renderer.update(changes) || renderer.displaced(cached,.04f))return 10;
    changes.set_elapsed(raised);
    if(feature->progress!=1||!renderer.update(changes)||renderer.revision()<=old_rev) {
        UnloadImage(before);return 6;
    }
    if(!renderer.displaced(cached,.04f))return 11;
    Image after=capture(scene,view,display,lighting);
    if(!IsImageValid(before)||!IsImageValid(after)||before.width!=after.width||before.height!=after.height) {
        UnloadImage(before);UnloadImage(after);return 7;
    }
    if(export_prefix) {
        const auto base=std::filesystem::path(export_prefix).string();
        ExportImage(before,(base+"-rest.png").c_str());
        ExportImage(after,(base+"-raised.png").c_str());
    }
    const Color* first=LoadImageColors(before);
    const Color* second=LoadImageColors(after);
    int changed=0,central=0;
    for(int y=0;y<before.height;++y)for(int x=0;x<before.width;++x) {
        const auto index=static_cast<std::size_t>(y)*static_cast<std::size_t>(before.width)+static_cast<std::size_t>(x);
        const auto a=first[index], b=second[index];
        const int difference=std::abs(static_cast<int>(a.r)-b.r)+std::abs(static_cast<int>(a.g)-b.g)
                           +std::abs(static_cast<int>(a.b)-b.b);
        if(difference>32) {
            ++changed;
            if(x>before.width/4&&x<before.width*3/4&&y>before.height/4&&y<before.height*3/4)++central;
        }
    }
    UnloadImageColors(const_cast<Color*>(first));UnloadImageColors(const_cast<Color*>(second));
    UnloadImage(before);UnloadImage(after);
    std::printf("Actual dormer %llu, matched camera %.2f %.2f %.2f, geometry %d triangles, altered %d pixels (%d central), phases %.3f / %.3f s\n",
        static_cast<unsigned long long>(feature->site),eye.x,eye.y,eye.z,renderer.triangles(),changed,central,rest,raised);
    // Geometry validation is independent; this guards the real render path
    // being accidentally omitted or drawing an unchanged city.
    return changed>100&&central>40?0:8;
}
} // namespace

int main(int argc,char** argv) {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(1280,720,"Long Exposure transforming architecture check");
    if(!IsWindowReady())return 9;
    SetTargetFPS(0);
    const int result=inspect(argc==2?argv[1]:nullptr);
    CloseWindow();
    return result;
}
