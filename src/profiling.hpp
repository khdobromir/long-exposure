#pragma once

#ifdef TRACY_ENABLE
#include <raylib.h>
#include <external/glad.h>
#include <tracy/Tracy.hpp>
#include <tracy/TracyOpenGL.hpp>

#define LE_ZONE(name) ZoneNamedN(TracyConcat(cpuZone, __LINE__), name, true)
#define LE_GPU_ZONE(name) TracyGpuNamedZone(TracyConcat(gpuZone, __LINE__), name, tracy::GetGpuCtx().ptr != nullptr)
#else
#define LE_ZONE(name)
#define LE_GPU_ZONE(name)
#endif

// One per current raylib context, on its owning thread.
class FrameProfiler {
public:
    FrameProfiler() {
#if defined(TRACY_ENABLE) && !defined(TRACY_OPENGL_DISABLE)
        GLint bits = 0;
        glGetQueryiv(GL_TIMESTAMP, GL_QUERY_COUNTER_BITS, &bits);
        if (bits > 0) {
            TracyGpuContext;
        } else TraceLog(LOG_WARNING, "GPU timestamps unavailable, profiling CPU only");
#endif
    }
    FrameProfiler(const FrameProfiler&) = delete;
    FrameProfiler& operator=(const FrameProfiler&) = delete;
    ~FrameProfiler() {
#if defined(TRACY_ENABLE) && !defined(TRACY_OPENGL_DISABLE)
        // The GL context reclaims query names. Tracy 0.15.1 has no GL destroy macro.
        auto& gpu = tracy::GetGpuCtx().ptr;
        if (gpu) {
            gpu->~GpuCtx();
            tracy::tracy_free(gpu);
            gpu = nullptr;
        }
#endif
    }
    void end_frame() const {
#ifdef TRACY_ENABLE
#ifndef TRACY_OPENGL_DISABLE
        if (tracy::GetGpuCtx().ptr) { TracyGpuCollect; }
#endif
        FrameMark;
#endif
    }
};
