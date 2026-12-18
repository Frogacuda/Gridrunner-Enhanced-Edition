#include "../src/native_refresh.hpp"
#include <iostream>
#include <stdexcept>
using namespace grpp;
static void require(bool pass) {
    if (!pass)
        throw std::runtime_error("Unexpected Android refresh rate");
}
int main() {
    for (double hz : {59.94, 60.168, 72.25, 90., 119.88, 144., 165., 240., 360.}) {
        NativeRefresh r;
        const unsigned label = unsigned(std::lround(hz));
        r.configure(label);
        uint32_t n = label, d = 1;
        r.target(n, d, 200);
        require(n == label && d == 1);
        for (int i = 0; i <= 200; i++) {
            if (i % 17 == 1)
                continue;
            auto sample = 1000000000LL + std::llround(i * 1e9 / hz);
            r.observe(sample);
            r.observe(sample);
            r.observe(-2);
        }
        r.target(n, d, 200);
        require(std::abs(double(n) / d - hz) < .001);
        for (int cap : {30, 60, 120}) {
            n = label;
            d = 1;
            r.target(n, d, cap);
            require(double(n) / d == std::min(int(label), cap));
        }
    }
    NativeRefresh r;
    r.configure(60);
    for (int i = 1; i < 300; i++)
        r.observe(i * 170000000LL);
    uint32_t n = 60000, d = 1001;
    r.target(n, d, 200);
    require(n == 60000 && d == 1001);
}
