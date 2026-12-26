// Only included in the Windows osk-maps build. index58.py accepts 8..128.
#pragma once
#include <cstdlib>
#include <string>

static unsigned map_limit95(const std::string &name) {
    const char *profile = std::getenv("OSK_CTR_PROFILE");
    if (!profile || name.rfind("textures/interface/", 0) == 0) return 128;
    const std::string choice(profile);
    if (choice == "Performance") return 64;
    if (choice == "Balanced" && (name.rfind("textures/terrain/", 0) == 0 ||
                                 name.rfind("textures/lod/", 0) == 0)) return 64;
    return 128;
}
