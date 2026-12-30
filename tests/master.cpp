#include "master.hpp"
#include <cassert>
using namespace sa;
int main() {
    std::istringstream file(
        "\xEF\xBB\xBF# Custom endpoint\r\nip = "
        "192.0.2.10\r\nport=7443\ntls_name=game.fly.dev\nname=Friend\nroom=Trial\n");
    Master cfg;
    cfg.read(file);
    assert(cfg.ip == "192.0.2.10" && cfg.port == "7443" && cfg.tls == "game.fly.dev" &&
           cfg.name == "Friend" && cfg.room == "Trial");
    for (auto bad : {"port=0", "port=65536", "ip=abc.fly.dev", "ip=abc.FLY.dev.", "ip=a\nip=b",
                     "tls_name=x", "room=two words"}) {
        std::istringstream line(bad);
        try {
            Master{}.read(line);
            assert(false);
        } catch (const std::runtime_error &) {
        }
    }
    Master hosted;
    hosted.ip = hosted.tls = "match.example.org";
    hosted.validate();
    assert(hosted.port == "7443");
    std::ifstream example("master.example.cfg");
    assert(example);
    Master defaults;
    defaults.read(example);
    assert(defaults.ip.empty() && defaults.tls.empty() && defaults.port == "7450");
}
