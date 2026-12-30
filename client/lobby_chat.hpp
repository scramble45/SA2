#pragma once
#include "connection.hpp"
#include <deque>
#include <optional>

namespace sa {
// Keep a lightweight subscription while browsing. Directory requests and
// matches own different sockets, so their replies cannot enter chat.
struct LobbyChat {
    struct Entry {
        std::string sender, text;
    };
    std::deque<Entry> messages;
    std::optional<Connection> link;
    std::string identity, draft, pending, status = "Connecting";
    int users = 0, filter = 0, scroll = 0;
    bool folded = false, subscribed = false, supported = true;
    Uint32 received = 0, ping = 0, retry = 0;

    void close() {
        link.reset();
        pending.clear();
        subscribed = false;
        users = 0;
    }
    void add(std::string sender, std::string text) {
        if (messages.size() == 80)
            messages.pop_front();
        messages.push_back({std::move(sender), std::move(text)});
    }
    void send() {
        if (!users || !link || !messageText(draft) || draft.find_first_not_of(' ') == std::string::npos)
            return;
        pending = draft;
        link->output += "CQ_LobbyChat " + draft + "\n";
        draft.clear();
        if (filter == 2)
            filter = 0;
        scroll = 0;
    }
    void update(const Master &master, const std::string &name, Uint32 now) {
        if (name != identity) {
            close();
            identity = name;
            retry = 0;
            supported = true;
        }
        if (!supported || (retry && !SDL_TICKS_PASSED(now, retry)) || !label(name, 16))
            return;
        if (!link) {
            status = "Connecting";
            try {
                link.emplace(master);
            } catch (const std::exception &) {
                status = "Offline";
                retry = now + 10000;
                return;
            }
            received = now;
            link->output = "SA2R4 " + name + "\n";
        }
        bool full = false;
        auto handle = [&](const std::string &line) {
            std::istringstream in(line);
            std::string tag, speaker, message;
            in >> tag;
            if (!subscribed) {
                if (tag != "W")
                    return false;
                supported = (" " + line + " ").find(" LC1 ") != std::string::npos;
                if (!supported)
                    return false;
                subscribed = true;
                link->output += "CQ_Lobby\n";
                ping = now;
            } else if (tag == "SA_Lobby") {
                int count;
                if (!(in >> count) || count < 1 || count > 32)
                    return false;
                if (!users)
                    add({}, "Connected to the public lobby as " + name);
                users = count;
                received = now;
                status = std::to_string(users) + " online";
            } else if (tag == "SN_LobbyChat") {
                if (!(in >> speaker) || !label(speaker, 16) ||
                    !std::getline(in >> std::ws, message) || !messageText(message))
                    return false;
                if (speaker == identity && message == pending)
                    pending.clear();
                add(speaker, message);
            } else if (tag == "SA_LobbyFull") {
                full = true;
                return false;
            } else if (tag == "SA_LobbySlow") {
                if (draft.empty())
                    draft = pending;
                add({}, "Please wait a moment before sending another message.");
            } else
                return false;
            return true;
        };
        if (subscribed && now - ping >= 3000) {
            link->output += "CQ_Lobby\n";
            ping = now;
        }
        if (!link->flush() || !link->receive(512, handle) || now - received > 15000) {
            close();
            status = full ? "Lobby full" : supported ? "Offline" : "Unavailable";
            retry = now + (full ? 25000 : 10000);
        }
    }
};
} // namespace sa
