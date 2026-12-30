#pragma once
#include "shared.hpp"
#include <filesystem>
#include <map>
namespace sa {
struct Master {
    std::string ip, port, tls, room = "local", name = "Player";
    void read(std::istream &file) {
        std::map<std::string, std::string *> fields = {
            {"ip", &ip}, {"port", &port}, {"tls_name", &tls}, {"name", &name}, {"room", &room}};
        std::string line;
        auto clean = [](std::string s) {
            auto i = s.find_first_not_of(" \t\r");
            return i == std::string::npos ? std::string{}
                                          : s.substr(i, s.find_last_not_of(" \t\r") - i + 1);
        };
        for (int i = 1; std::getline(file, line); ++i) {
            if (i == 1 && line.rfind("\xEF\xBB\xBF", 0) == 0)
                line.erase(0, 3);
            line = clean(line);
            if (line.empty() || line[0] == '#')
                continue;
            auto sep = line.find('=');
            auto key = clean(line.substr(0, sep));
            if (sep == std::string::npos || !fields.count(key))
                throw std::runtime_error("Unknown, duplicate or malformed master.cfg entry on line " +
                                         std::to_string(i));
            *fields.at(key) = clean(line.substr(sep + 1));
            fields.erase(key);
        }
        validate();
    }
    void validate() {
        auto address = [](const std::string &s) {
            return s.size() <= 253 &&
                   s.find_first_not_of(
                       "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.:") ==
                       std::string::npos;
        };
        std::string folded = ip;
        for (char &c : folded)
            if (c >= 'A' && c <= 'Z')
                c += 32;
        if (!folded.empty() && folded.back() == '.')
            folded.pop_back();
        if (!address(ip) || !address(tls) || (!tls.empty() && ip.empty()) ||
            (tls.empty() &&
             (folded.size() >= 8 && folded.compare(folded.size() - 8, 8, ".fly.dev") == 0)))
            throw std::runtime_error("Check ip and tls_name in master.cfg. Fly requires tls_name.");
        if (port.empty())
            port = tls.empty() ? "7450" : "7443";
        if (port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos ||
            std::stoi(port) < 1 || std::stoi(port) > 65535)
            throw std::runtime_error("Use a port between 1 and 65535");
        if (!label(name, 16) || !label(room, 40))
            throw std::runtime_error("Invalid player name or room in master.cfg");
    }
};
} // namespace sa
