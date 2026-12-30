#pragma once
#include "shared.hpp"
#include <SDL.h>
#include <filesystem>
#include <map>

namespace sa {
// Menu card numbers change when the catalog grows. Store the same names and
// family keys used by the command line, independently of video/input options.
struct Equipment {
    static constexpr int akCard = 3, m16Card = 4, trgCard = 5, magnumCard = 6, mp5Card = 7, cmCard = 8, firstPistol = 9;
    static constexpr int firstPrimary = firstPistol + std::size(extraPistols);
    static constexpr int firstBlade = firstPrimary + std::size(primaries);
    static constexpr int cardCount = firstBlade + std::size(blades) - 1;
    static int weaponCategory(int id) {
        if (id >= firstPrimary)
            return id >= firstBlade ? Gurkha : M4A1;
        return id >= firstPistol || id == magnumCard ? USP45 : id >= akCard ? M4A1 : id;
    }
    static const Tuning &card(int id) {
        if (id >= firstBlade)
            return blades[id - firstBlade + 1].item;
        if (id >= firstPrimary)
            return primaries[id - firstPrimary].item;
        if (id >= firstPistol)
            return extraPistols[id - firstPistol];
        static constexpr const Tuning *legacy[] = {&loadout[M4A1], &loadout[USP45], &loadout[Gurkha],
            &ak47Tuning, &m16Tuning, &trgTuning, &magnumTuning, &mp5Tuning, &cm901Tuning};
        return *legacy[id];
    }
    static int weaponID(int category, const std::string &value) {
        for (int id = 0; id < cardCount; ++id)
            if (weaponCategory(id) == category && value == card(id).name)
                return id;
        return -1;
    }
    static int familyID(const std::string &value) {
        for (size_t id = 0; id < families.size(); ++id)
            if (value == families[id].key)
                return int(id);
        return -1;
    }
    struct Overrides {
        int character = -1;
        int weapons[3] = {-1, -1, -1};
        void select(int category, const std::string &name) {
            int id = weaponID(category, name);
            if (id < 0)
                throw std::runtime_error(std::string("Unknown ") + slots[category] + " weapon " + name);
            weapons[category] = id;
        }
    };
    int team = 0, equipped[2] = {0, 1};
    int primary = M4A1, secondary = USP45, melee = Gurkha;
    int character() const { return equipped[team]; }
    int &weapon(int category) {
        return category == M4A1 ? primary : category == USP45 ? secondary : melee;
    }
    static std::string path() {
        const char *env = SDL_getenv("SA2_SETTINGS");
        return env ? std::string(env) + ".loadout" : "sa2-loadout.ini";
    }
    template <class HasWeapon, class HasFamily>
    void restore(const Overrides &cli, bool automated, HasWeapon available, HasFamily installed) {
        *this = Equipment{};
        if (!automated) {
            file = path();
            std::ifstream in(file);
            std::string line;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                auto sep = line.find('=');
                if (sep != std::string::npos)
                    saved[line.substr(0, sep)] = line.substr(sep + 1);
            }
            team = saved["team"] == "blue";
            for (int side : {0, 1}) {
                int id = familyID(saved[sides[side]]);
                if (id >= 0 && families[id].team == side && installed(id))
                    equipped[side] = id;
            }
        }
        if (cli.character >= 0) {
            team = families.at(cli.character).team;
            equipped[team] = cli.character;
        }
        for (int category : {M4A1, USP45, Gurkha}) {
            int id = cli.weapons[category];
            if (id < 0) {
                id = weaponID(category, saved[slots[category]]);
                if (id < 0 || !available(id))
                    continue;
            } else if (!available(id))
                throw std::runtime_error(std::string("Update game data for ") + card(id).name);
            weapon(category) = id;
        }
    }
    bool equipWeapon(int id) {
        int category = weaponCategory(id);
        weapon(category) = id;
        saved[slots[category]] = card(id).name;
        return write();
    }
    bool equipCharacter(int id) {
        team = families.at(id).team;
        equipped[team] = id;
        saved[sides[team]] = families[id].key;
        saved["team"] = sides[team];
        return write();
    }
    bool swapTeam() {
        team ^= 1;
        saved["team"] = sides[team];
        return write();
    }

  private:
    static constexpr const char *slots[] = {"primary", "secondary", "melee"};
    static constexpr const char *sides[] = {"red", "blue"};
    // Keep the original values of untouched slots, even when this installation
    // lacks their assets or a one-off command line override was used.
    std::map<std::string, std::string> saved;
    std::string file;
    bool write() const {
        if (file.empty())
            return true;
        std::string temp = file + ".tmp";
        std::ofstream out(temp);
        for (const auto &[key, value] : saved)
            if (!value.empty())
                out << key << '=' << value << '\n';
        out.close();
        if (!out)
            return false;
        std::error_code ec;
        std::filesystem::rename(temp, file, ec);
        return !ec;
    }
};
} // namespace sa
