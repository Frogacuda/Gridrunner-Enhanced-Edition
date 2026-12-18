#pragma once
#include "grpp/presentation_clock.hpp"
#include <cmath>
#include <cstdint>

namespace grpp {
// Android may advertise a rounded refresh rate. Estimate its fractional
// part from display timestamps, counting all refreshes across a skipped frame.
class NativeRefresh {
    int64_t last_ = 0, elapsed_ = 0;
    unsigned intervals_ = 0;
    uint32_t measured_ = 0;
    double nominal_ = 0;

    void clearSamples() {
        elapsed_ = 0;
        intervals_ = 0;
    }

  public:
    void configure(double hz) {
        if (nominal_ == hz)
            return;
        nominal_ = hz;
        last_ = measured_ = 0;
        clearSamples();
    }
    void observe(int64_t shown) {
        if (nominal_ < 10 || nominal_ > 1000 || shown <= last_)
            return;
        const int64_t delta = shown - last_;
        last_ = shown;
        const double periods = double(delta) * nominal_ / 1e9;
        if (periods < .75 || periods > 6.25 || std::abs(periods - std::round(periods)) > .20) {
            clearSamples();
            return;
        }
        intervals_ += unsigned(std::lround(periods));
        elapsed_ += delta;
        if (intervals_ >= 64) {
            const double hz = 1e9 * intervals_ / double(elapsed_);
            if (std::abs(hz - nominal_) < nominal_ * .02)
                measured_ = uint32_t(std::lround(hz * 1000));
            clearSamples();
        }
    }
    void target(uint32_t &num, uint32_t &den, int cap) const {
        if (cap == 200) {
            if (measured_) {
                num = measured_;
                den = 1000;
            }
        } else if (double(num) / den > cap) {
            num = uint32_t(cap);
            den = 1;
        }
    }
};
} // namespace grpp
