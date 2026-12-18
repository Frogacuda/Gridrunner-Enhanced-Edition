#pragma once
#include "display_pacer.hpp"
#include "native_refresh.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <SDL3/SDL.h>
#include <array>
#include <cstring>
#include <ctime>
#include <jni.h>

namespace grpp {
// Record only frame IDs and start times. Read back old composition times
// without waiting for a GPU fence or changing SDL's nonblocking swap interval.
class AndroidPacing {
    struct Frame {
        EGLuint64KHR id = 0;
        int64_t start = 0;
    };
    std::array<Frame, 8> history_{};
    size_t index_ = 0;
    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLSurface surface_ = EGL_NO_SURFACE;
    PFNEGLGETNEXTFRAMEIDANDROIDPROC next_ = nullptr;
    PFNEGLGETFRAMETIMESTAMPSANDROIDPROC read_ = nullptr;
    DisplayPacer pacer_;
    NativeRefresh refresh_;
    bool followNative_ = false;
    double displayHz_ = 0;
    bool active_ = false;
    bool allowed_ = false;
    static int64_t monotonicTime() {
        timespec t{};
        clock_gettime(CLOCK_MONOTONIC, &t);
        return int64_t(t.tv_sec) * 1000000000LL + t.tv_nsec;
    }
    bool connect() {
        const char *extensions = eglQueryString(display_, EGL_EXTENSIONS);
        if (!extensions || !std::strstr(extensions, "EGL_ANDROID_get_frame_timestamps"))
            return false;
        auto supported = reinterpret_cast<PFNEGLGETFRAMETIMESTAMPSUPPORTEDANDROIDPROC>(
            eglGetProcAddress("eglGetFrameTimestampSupportedANDROID"));
        next_ = reinterpret_cast<PFNEGLGETNEXTFRAMEIDANDROIDPROC>(
            eglGetProcAddress("eglGetNextFrameIdANDROID"));
        read_ = reinterpret_cast<PFNEGLGETFRAMETIMESTAMPSANDROIDPROC>(
            eglGetProcAddress("eglGetFrameTimestampsANDROID"));
        return supported && next_ && read_ &&
               eglSurfaceAttrib(display_, surface_, EGL_TIMESTAMPS_ANDROID, EGL_TRUE) &&
               supported(display_, surface_, EGL_COMPOSITION_LATCH_TIME_ANDROID) &&
               supported(display_, surface_, EGL_DISPLAY_PRESENT_TIME_ANDROID);
    }

  public:
    void reset() {
        active_ = false;
        surface_ = EGL_NO_SURFACE;
        display_ = EGL_NO_DISPLAY;
        history_ = {};
        index_ = 0;
        pacer_ = {};
        refresh_ = {};
        refresh_.configure(displayHz_);
    }
    // Return the display rate before applying the selected presentation cap.
    double rate(uint32_t &num, uint32_t &den, int cap) {
        const bool native = cap == 200;
        auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
        if (env) {
            auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
            if (activity) {
                auto type = env->GetObjectClass(activity);
                auto getRate = type ? env->GetMethodID(type, "gameRefresh", "(Z)F") : nullptr;
                float hz =
                    getRate ? env->CallFloatMethod(activity, getRate, native ? JNI_TRUE : JNI_FALSE)
                            : 0;
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                    hz = 0;
                }
                if (type)
                    env->DeleteLocalRef(type);
                env->DeleteLocalRef(activity);
                if (std::isfinite(hz) && hz >= 10 && hz <= 1000) {
                    num = uint32_t(std::lround(hz * 1000.0));
                    den = 1000;
                }
            }
        }
        const double hz = double(num) / den;
        const bool feedback = native || (hz >= 58.5 && hz <= 61.5 && cap >= 60);
        if (allowed_ != feedback || followNative_ != native || displayHz_ != hz) {
            displayHz_ = hz;
            followNative_ = native;
            allowed_ = feedback;
            reset();
        }
        refresh_.target(num, den, cap);
        return hz;
    }
    void begin() {
        if (!allowed_)
            return;
        const auto display = eglGetCurrentDisplay();
        const auto surface = eglGetCurrentSurface(EGL_DRAW);
        if (display != display_ || surface != surface_) {
            reset();
            display_ = display;
            surface_ = surface;
            active_ = display != EGL_NO_DISPLAY && surface != EGL_NO_SURFACE && connect();
            if (!active_)
                eglGetError();
        }
        if (!active_)
            return;
        auto &frame = history_[index_];
        frame.start = monotonicTime();
        if (!next_(display_, surface_, &frame.id)) {
            eglGetError();
            frame.id = 0;
        }
    }
    void end(PresentationClock &clock) {
        if (!active_)
            return;
        index_ = (index_ + 1) % history_.size();
        const auto &old = history_[index_];
        if (!old.id)
            return;
        constexpr EGLint keys[] = {EGL_COMPOSITION_LATCH_TIME_ANDROID,
                                   EGL_DISPLAY_PRESENT_TIME_ANDROID};
        EGLnsecsANDROID times[2]{};
        if (!read_(display_, surface_, old.id, 2, keys, times)) {
            eglGetError();
            return;
        }
        if (followNative_)
            refresh_.observe(times[1]);
        pacer_.observe(clock, SDL_GetTicksNS(), monotonicTime(), old.start, times[0], times[1]);
    }
};
} // namespace grpp
