#pragma once
#include "grpp/presentation_clock.hpp"
#include <algorithm>
#include <cstdint>
namespace grpp {
// Feedback comes from an older frame. Neither the simulation nor the renderer
// waits for the compositor to return a timestamp.
class DisplayPacer {
    int64_t lastLatch_ = 0, lastPresent_ = 0;
    unsigned queued_ = 0, attempts_ = 0;
    int64_t ignoreUntil_ = 0;

  public:
    void observe(PresentationClock &clock, int64_t hostNow, int64_t monoNow, int64_t start,
                 int64_t latch, int64_t shown) {
        if (start <= 0 || latch <= start || shown <= latch || shown > monoNow ||
            monoNow - start > 250000000 || latch <= lastLatch_ || shown <= lastPresent_)
            return;
        const int64_t period = 1000000000LL * clock.denominator() / clock.numerator();
        if (period < 16000000 || period > 17200000)
            return;
        lastLatch_ = latch;
        lastPresent_ = shown;
        const int64_t next = int64_t(clock.deadline()) - hostNow + monoNow;
        if (next < monoNow || next - monoNow > period * 2)
            return;
        // Aim a quarter period after a latch, leaving most of a refresh
        // available for rendering. Ease into phase to avoid short intervals.
        const int64_t offset = period / 4;
        const int64_t phase = (next - latch + period - offset) % period;
        const int64_t error = phase > period / 2 ? period - phase : -phase;
        clock.shift(std::clamp(error / 3, -period / 16, period / 16));
        // A missed refresh can leave a complete extra frame in the Android
        // queue. Confirm sustained delay and only act on fresh observations.
        if (start < ignoreUntil_)
            return;
        // Some compositors always keep extra frames. If two corrections
        // fail, leave that depth alone until a shallower queue is observed.
        if (shown - latch < period * 5 / 4 || shown - start < period * 2) {
            attempts_ = 0;
            queued_ = 0;
            return;
        }
        if (attempts_ < 2 && ++queued_ >= 3) {
            ++attempts_;
            clock.shift(period);
            ignoreUntil_ = next + 2 * period;
            queued_ = 0;
        }
    }
};
} // namespace grpp
