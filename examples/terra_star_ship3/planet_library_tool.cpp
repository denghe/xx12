#include "planet.h"
#include <cstdio>

using namespace terra_star;

int main(int argc, char** argv) {
    std::filesystem::path path = "planet-library.ts2l";
    int add = 0;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--path" && i + 1 < argc) path = argv[++i];
        else if (arg == "--add" && i + 1 < argc) add = std::atoi(argv[++i]);
        else {
            std::fprintf(stderr, "usage: terra_star_ship3_planet_library [--path FILE] [--add COUNT]\n");
            return 1;
        }
    }
    try {
        auto library = PlanetLibrary::LoadOrBuild(path);
        library->AddGenerated(add);
        library->SaveTo(path);
        std::printf("planet library: %zu assets\n", library->Assets().size());
        return 0;
    } catch (std::exception const& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
