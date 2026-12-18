#include "../src/display_pacer.hpp"
#include "grpp/clock.hpp"
#include <cstdio>
#include <stdexcept>
using namespace grpp;
void require(bool test) {
    if (!test)
        throw std::runtime_error("Pacing invariant failed");
}
int main() {
    constexpr int64_t period = 16666666, origin = 10000000000LL;
    for (unsigned hz : {30u, 60u, 90u, 120u, 144u}) {
        PresentationClock clock(origin);
        clock.rate(origin, hz, 1);
        DisplayPacer pacer;
        require(clock.pending(origin));
        auto unchanged = clock.deadline();
        for (int64_t invalid : {-2LL, -1LL, 0LL, 10000000001LL})
            pacer.observe(clock, origin, origin, origin - 120000000, origin - 100000000, invalid);
        pacer.observe(clock, origin, origin, origin - 260000000, origin - 230000000,
                      origin - 200000000);
        require(clock.deadline() == unchanged);
        pacer.observe(clock, origin, origin, origin - 120000000, origin - 100000000,
                      origin - 92000000);
        if (hz != 60)
            require(clock.deadline() == unchanged);
        auto adjusted = clock.deadline();
        pacer.observe(clock, origin, origin, origin - 120000000, origin - 100000000,
                      origin - 92000000);
        require(adjusted == clock.deadline());
    }
    PresentationClock clock(origin);
    DisplayPacer pacer;
    unsigned withheld = 0, updates = 0;
    FixedCadence logic(origin, 5000000, 24);
    for (int64_t now = origin; now <= origin + 1000000000; now += 100000) {
        updates += logic.pending(now);
        if (!clock.pending(now))
            continue;
        auto before = clock.deadline();
        int64_t start = now - 7 * period, latch = start + 15000000;
        // A brief queue buildup followed by delayed samples from the same episode.
        pacer.observe(clock, now, now, start, latch,
                      latch + (now < origin + 150000000 ? 25000000 : 8000000));
        int64_t delta = int64_t(clock.deadline()) - int64_t(before);
        if (delta > period / 2) {
            ++withheld;
            delta -= period;
        }
        require(std::abs(delta) <= period / 16);
        require(!clock.pending(now));
    }
    require(withheld == 1 && updates == 201);
    PresentationClock buffered(origin);
    DisplayPacer fixedDepth;
    unsigned corrections = 0;
    for (int64_t now = origin; now < origin + 5000000000LL; now += 100000) {
        if (!buffered.pending(now))
            continue;
        auto before = buffered.deadline();
        fixedDepth.observe(buffered, now, now, now - 117000000, now - 102000000, now - 77000000);
        corrections += buffered.deadline() > before + period / 2;
    }
    require(corrections == 2);
    std::puts("Pacing passed: invalid, stale and duplicate timestamps, rate isolation, queue "
              "recovery and 200 Hz logic");
}
