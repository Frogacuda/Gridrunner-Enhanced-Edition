#include "aof_levels.hpp"
#include "grpp/assets.hpp"
#include "original_levels.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace grpp;
static void require(bool pass) {
    if (!pass)
        throw std::runtime_error("Stage page mismatch");
}
int main(int argc, char **argv) try {
    require(argc == 2);
    Assets staged, fresh;
    staged.load(argv[1]);
    int levels = 0;
    for (bool aofMode : {false, true, false}) {
        const auto &stages = aofMode ? aof::stages : original::stages;
        for (const auto &stage : stages) {
            if (levels && levels % 7 == 0)
                staged.loadCampaignImage();
            staged.prepareStage(aofMode);
            fresh.arse(aofMode);
            fresh.load(argv[1]);
            for (size_t i = 0; i < stage.orientationSources.size(); i++) {
                staged.makeOrientations(size_t(stage.orientationSources[i]), i);
                fresh.makeOrientations(size_t(stage.orientationSources[i]), i);
            }
            for (size_t i = 0; i < 10; i++) {
                const auto &a = staged.page(i), &b = fresh.page(i);
                require(a.width == b.width && a.height == b.height && a.pixels == b.pixels);
            }
            for (size_t i = 0; i < staged.spriteCount(); ++i) {
                const auto &a = staged.sprite(i), &b = fresh.sprite(i);
                require(a.sheet == b.sheet && a.x == b.x && a.y == b.y && a.width == b.width &&
                        a.height == b.height);
            }
            const auto &sheet = staged.page(5);
            const int rows = staged.generatedRows();
            require(rows > 0 && rows <= sheet.height);
            require(std::all_of(sheet.pixels.begin() + rows * sheet.width, sheet.pixels.end(),
                                [](uint16_t pixel) { return pixel == 0; }));
            ++levels;
        }
    }
    std::cout << "Page and descriptor parity across " << levels << " stage setups passed\n";
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
