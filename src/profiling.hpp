#pragma once

#if defined(TRACY_ENABLE) || defined(LE_GL_MARKERS)
#include <raylib.h>
#include <external/glad.h>
#endif

#ifdef TRACY_ENABLE
#include <tracy/Tracy.hpp>
#include <tracy/TracyOpenGL.hpp>

#define LE_ZONE(name) ZoneNamedN(TracyConcat(cpuZone, __LINE__), name, true)
#define LE_GPU_TIMER(name) TracyGpuNamedZone(TracyConcat(gpuZone, __LINE__), name, tracy::GetGpuCtx().ptr != nullptr)
#else
#define LE_ZONE(name)
#define LE_GPU_TIMER(name)
#endif

#ifdef LE_GL_MARKERS
#include <rlgl.h>
#include <string_view>

namespace markers {
inline PFNGLPUSHDEBUGGROUPPROC push;
inline PFNGLPOPDEBUGGROUPPROC pop;
inline PFNGLOBJECTLABELPROC label;

inline void load() {
    // raylib's GLAD only loads the core 4.3 entry points. KHR_debug also works on 3.3.
    bool supported = GLAD_GL_VERSION_4_3;
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; !supported && i < count; ++i) {
        const auto* ext = glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i));
        supported = ext && std::string_view(reinterpret_cast<const char*>(ext)) == "GL_KHR_debug";
    }
    if (supported) {
        push = reinterpret_cast<PFNGLPUSHDEBUGGROUPPROC>(rlGetProcAddress("glPushDebugGroup"));
        pop = reinterpret_cast<PFNGLPOPDEBUGGROUPPROC>(rlGetProcAddress("glPopDebugGroup"));
        label = reinterpret_cast<PFNGLOBJECTLABELPROC>(rlGetProcAddress("glObjectLabel"));
    }
    if (!push || !pop || !label) TraceLog(LOG_WARNING, "OpenGL markers unavailable or incomplete");
}

struct Group {
    explicit Group(const char* name) {
        if (push && pop) push(GL_DEBUG_SOURCE_APPLICATION, 0, -1, name);
    }
    ~Group() { if (push && pop) pop(); }
    Group(const Group&) = delete;
    Group& operator=(const Group&) = delete;
};

inline void texture(unsigned id, const char* name) {
    if (label) label(GL_TEXTURE, id, -1, name);
}
} // namespace markers

#define LE_GROUP_ID(line) glGroup##line
#define LE_GROUP(line, name) const markers::Group LE_GROUP_ID(line)(name)
#define LE_GPU_ZONE(name) LE_GPU_TIMER(name); LE_GROUP(__LINE__, name)
#else
#define LE_GPU_ZONE(name) LE_GPU_TIMER(name)
#endif

// One per current raylib context, on its owning thread.
class FrameProfiler {
public:
    FrameProfiler() {
#ifdef LE_GL_MARKERS
        markers::load();
#endif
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
