#pragma once
#include <array>
#include <fstream>
#include <stdexcept>
#include <string>
namespace sa {
struct Arena {
    int id;
    std::string code, title;
    std::string directory() const { return id == 1 ? "" : "maps/" + code + "/"; }
    std::string source() const { return "Final_" + code + "_P"; }
    std::string slug() const {
        auto s = code;
        for (char &ch : s)
            if (ch >= 'A' && ch <= 'Z')
                ch += 'a' - 'A';
        return s;
    }
    // Multiplayer levels containing SA2BombSiteVolume brushes.
    bool hasSites() const {
        return id == 3 || id == 4 || id == 5 || id == 8 || id == 10 || id == 11 || id == 13;
    }
    bool installed() const {
        auto root = "assets/" + directory();
        return std::ifstream(root + "warehouse.bin").good() &&
               std::ifstream(root + "warehouse.txt").good() &&
               std::ifstream(root + "light.rgb").good() && std::ifstream(root + "minimap.rgba").good();
    }
};
// Runtime IDs, preserving the two PvP IDs verified in SA2ServerDev.
inline const std::array<Arena, 13> arenas = {{{1, "WareHouse", "Warehouse"},
                                              {2, "CrossCounter", "Cross Counter"},
                                              {3, "Duo", "Duo"},
                                              {4, "3Supply", "3rd Supply Base"},
                                              {5, "ASupply", "A Supply"},
                                              {6, "CastleTown", "Castle Town"},
                                              {7, "MGarden", "Monkey Garden"},
                                              {8, "Mansion", "Mansion"},
                                              {9, "NigerDelta", "Niger Delta"},
                                              {10, "RadarSite", "Radar Site"},
                                              {11, "Salvatore", "Salvatore"},
                                              {12, "StormVill", "Storm Ville"},
                                              {13, "Waterfall", "Waterfall"}}};
inline const Arena &arena(int id) {
    if (id < 1 || id > int(arenas.size()))
        throw std::runtime_error("Invalid arena");
    return arenas[id - 1];
}
struct Family {
    std::string key, name;
    int team;
    std::string prefix() const {
        return key == "m_red01" ? "red-" : key == "m_blue01" ? "" : "characters/" + key + "/";
    }
    bool installed() const {
        return std::ifstream("assets/" + prefix() + "soldier-death.frames").good();
    }
};
inline const std::array<Family, 18> families = {{{"m_red01", "Eagle Eye", 0},
                                                 {"m_blue01", "Rock", 1},
                                                 {"m_red02", "Rider", 0},
                                                 {"m_blue02", "Flash", 1},
                                                 {"m_red03", "Pierson", 0},
                                                 {"m_blue03", "Stingray", 1},
                                                 {"f_red01", "Leona", 0},
                                                 {"f_blue01", "Geni", 1},
                                                 {"f_red02", "Viper", 0},
                                                 {"f_blue02", "Scarlet", 1},
                                                 {"f_red03", "Miya", 0},
                                                 {"f_blue03", "Miya", 1},
                                                 {"f_red04", "Niki", 0},
                                                 {"f_blue04", "Niki", 1},
                                                 {"f_red05", "Yasmin", 0},
                                                 {"f_blue05", "Yasmin", 1},
                                                 {"f_red06", "Kim Ji Yoon", 0},
                                                 {"f_blue06", "Kim Ji Yoon", 1}}};
} // namespace sa
