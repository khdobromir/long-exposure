#include "photography.hpp"
#include "r3d_frame.hpp"
#include <external/glad.h>
#include <cstdio>
#include <cstdlib>

namespace photography {
struct CameraCheck {
    static void run() {
        coastal::Frame renderer;
        if (!renderer.valid()) std::abort();
        Camera camera;
        camera.enter();
        auto start = [&](double duration) {
            camera.cancel();
            if (!camera.start({},42,{},0)) std::abort();
            camera.exposure_.reset(duration);
        };
        const auto sample = [&](float radiance, float dt) {
            BeginDrawing();
            if (!camera.begin_scene()) std::abort();
            auto& bg = R3D_GetEnvironment(nullptr)->background;
            bg.color = WHITE;
            bg.energy = radiance;
            renderer.begin(R3D_CameraFromRL({{}, {0,0,-1}, {0,1,0}, 60, CAMERA_PERSPECTIVE}), true);
            R3D_End();
            camera.end_scene(dt, true);
            EndDrawing();
        };
        const auto check = [&](double expected) {
            float pixel[4]{};
            glBindFramebuffer(GL_READ_FRAMEBUFFER, camera.buffers_[camera.head_].id);
            glReadPixels(32, 32, 1, 1, GL_RGBA, GL_FLOAT, pixel);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            std::printf("%u samples, %.9g integral, %.9g mean, expected %.9g\n", camera.samples(),
                        pixel[0], pixel[0]/camera.exposure_.elapsed, expected);
            std::fflush(stdout);
            // Binary inputs are exact in half precision. Allow FP32 summation error over 480 steps.
            if (!camera.reviewing() || !(std::abs(pixel[0]-expected) <= .00004 * expected) ||
                glGetError() != GL_NO_ERROR) std::abort();
        };
        start(.1);
        BeginDrawing();
        if (!camera.begin_scene()) std::abort();
        auto& control = R3D_GetEnvironment(nullptr)->background;
        control.color = WHITE;
        control.energy = 8;
        renderer.begin(R3D_CameraFromRL({{}, {0,0,-1}, {0,1,0}, 60, CAMERA_PERSPECTIVE}), false);
        R3D_End();
        float mapped[4]{};
        glReadPixels(32,32,1,1,GL_RGBA,GL_FLOAT,mapped);
        std::printf("Plain linear operator, sRGB output for 8 = %.8g\n", mapped[0]);
        if (!(mapped[0] > 1 && mapped[0] < 4)) std::abort();
        camera.cancel();
        EndDrawing();
        start(.1);
        sample(2,.025f);
        sample(8,.075f);
        check(.65);
        start(.1);
        sample(2,.05f);
        sample(8,.08f);
        check(.5);
        start(1);
        sample(8,1);
        if (camera.exposure_.elapsed != .1) std::abort();
        for (int hz : {30,60}) for (int duration : {2,8}) {
            start(duration);
            for (int i = 0; i < hz*duration; ++i)
                sample(i == 1 ? 32.f : 1.f/4096, 1.f/static_cast<float>(hz));
            check((32. + (hz*duration-1)/4096.)/hz);
        }
        start(8);
        for (int i = 0; i < 480; ++i) sample(.125f,1.f/60);
        check(1);
        camera.cancel();
        camera.change_iso(1);
        start(1./60);
        sample(.125f,1.f/30);
        check(.125/60);
        unsigned char pixel[4]{};
        glBindFramebuffer(GL_READ_FRAMEBUFFER, camera.final_.id);
        glReadPixels(32,32,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
        if (std::abs(int(pixel[0])-136)>1) std::abort();
    }
};
}

int main() {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(96, 80, "HDR integration");
    if (!IsWindowReady()) return 1;
    photography::CameraCheck::run();
    CloseWindow();
}
