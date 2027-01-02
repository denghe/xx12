#include "legacy_migration.h"
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <exception>

int wmain(int argc, wchar_t** argv) {
    if (argc > 2) {
        std::fputs("Usage: terra_star_ship3_migrate [data-root]\n", stderr);
        return 2;
    }
    std::filesystem::path root;
    if (argc == 2) {
        root = argv[1];
    } else {
        wchar_t* local{};
        size_t length{};
        if (!_wdupenv_s(&local, &length, L"LOCALAPPDATA") && local) {
            root = std::filesystem::path(local) / "xx12" / "TerraStarShip3";
            std::free(local);
        } else {
            root = "terra-star-ship3-data";
        }
    }
    try {
        auto result = terra_star::MigrateLegacyData(root);
        if (!result.Migrated()) {
            std::puts("No legacy data to migrate.");
            return 0;
        }
        std::printf("Migration complete: settings=%s planets=%s maps=%s (%d maps)\n",
                     result.settings ? "yes" : "no",
                     result.planets ? "yes" : "no",
                     result.maps ? "yes" : "no",
                     result.mapCount);
        return 0;
    } catch (std::exception const& e) {
        std::fprintf(stderr, "Migration failed: %s\n", e.what());
        return 1;
    }
}
