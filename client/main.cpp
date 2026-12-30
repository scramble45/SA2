#include "hud.hpp"
#include "bomb_sites.hpp"
#include "footsteps.hpp"
#include "grenades.hpp"
#include "master.hpp"
#include "match_menu.hpp"
#include "net.hpp"
#include "presentation.hpp"
#include <chrono>
#include <deque>
#include <thread>
#include <set>
using namespace sa;
// Transport survives a level change. Every map-specific object (including
// GL resources, prediction history and bomb brushes) belongs to one Game.
struct RoomSession {
    Connection stream;
    int id = 0;
    bool sight = false, awards = false, impacts = false, grenades = false;
    explicit RoomSession(const Master &master) : stream(master) {}
};
struct Game {
    World world;
    View view;
    Post post;
    Hud &hud;
    Sound &sound;
    std::map<int, float> footsteps, rungs, firedAt;
    std::map<int, int> feet;
    LocalSteps localSteps;
    FootContacts contacts;
    bool serverAwards = false;
    KillAwards fallback;
    unsigned pendingAwards = 0;
    float awardDue = 0;
    KillAwards::Index award = KillAwards::None;
    int lethalFrom = -1, lethalTarget = -1, selected = 0, previous = 1,
        killWeapon = 0;
    bool walking = false, grenadeSelected = false, grenadeEnabled = false, grenadePressed = false;
    GrenadeState grenades;
    BlastShake blastShake;
    FireCamera fireCamera;
    IdleTimer idle;
    bool serverImpacts = false;
    TeamAnnouncements announcer;
    float briefingUntil = 0;
    LandingCamera landing;
    int landingLevel = 0;
    void choose(int slot) {
        grenadeSelected = grenadePressed = false;
        if (selected == slot)
            return;
        previous = selected;
        selected = slot;
    }
    Vec attackedFrom, spawnPosition;
    Vec lethalPoint;
    bool locatedKill = false;
    float equippedAt = -100;
    float spawned = -100, markTime = -100;
    int quickDelay = -1, nextSlot = M4A1;
    bool died = false;
    std::string opponent;
    int replaceSeconds() const {
        if (started < 0 || end)
            return -1;
        if (!self.hp)
            return 0;
        float left = 10.f - (clock - spawned);
        return left >= 0 && (self.pos - spawnPosition).len() <= 200 ? int(left) + 1 : -1;
    }
    float lastKill = -20;
    ScopePrediction scope;
    PrecisionAim precision;
    SpectatorAim observedAim;
    void sightSound(bool active) {
        const char *cue = active ? "ads-in" : "ads-out";
        if (sound.clips.count(cue))
            sound.play(cue, .55f);
    }
    bool sendSight = false;
    int sentSight = -1;
    bool sightMounted() const {
        return self.cm901 ? view.hasCM : prefs.m4Sight && view.fullM4 && view.hasSight && self.baseRifle();
    }
    bool sightEquipped() const {
        return self.weapon == M4A1 && sightMounted();
    }
    void aimSight(bool pressed, bool held, float delta, bool enabled) {
        bool ready = enabled && sightEquipped() && self.hp && !end && inBattle &&
                     selected == M4A1 && !grenadeSelected && grenades.hand(id).stage < 0 &&
                     !self.reload && !self.draw && (self.signalClip < 0 || self.signalAge >= 1.5f);
        if (precision.update(ready, prefs.input().hold, pressed, held, delta))
            sightSound(precision.active);
        int mode = sightMounted()
                       ? (precision.active ? 2 : 1) : 0;
        if (sendSight && inBattle && mode != sentSight) {
            stream.output += "CQ_ADS1 " + std::to_string(mode) + "\n";
            sentSight = mode;
        }
    }
    bool newRound = true;

    Connection &stream;
    int nextMap = 0;
    std::string rotationRequest;
    std::map<int, Pawn> pawns;
    TeamSpectator spectator;
    DeathCamera deathCamera;
    DeathFrames deathFrames;
    Pawn lastCamera;
    std::map<int, Vec> throwOrigins, deathSources;
    std::set<int> fell;
    const Pawn &listener() const {
        return spectator.target ? pawns.at(spectator.target) : self;
    }
    void spectate(int direction = 0) {
        if (!bomb || !inBattle || end || objective.result || self.hp)
            spectator = {};
        else
            spectator.update(self, pawns, tick, direction);
    }
    std::map<int, RemotePose> shown;
    PredictedCamera predicted;
    Reticle reticle;
    SceneClock sceneClock;
    std::deque<Input> pending;
    Pawn self;
    int id = 0, tick = 0, a = 0, b = 0, goal = 0, end = 0, seq = 0;
    float yaw = 0, pitch = 0, clock = 0, shot = -10, hurt = -10, hit = -10,
          started = -1, updated = 0;
    KillFeed killFeed;
    std::string typed;
    bool typing = false;
    struct Message {
        float time;
        std::string text;
        int color;
    };
    int radio = -1;
    float radioUntil = 0;
    static constexpr const char *commands[24] = {"Let's go!",
                                                 "Covering fire!",
                                                 "Fall back!",
                                                 "Need backup!",
                                                 "Hold this position!",
                                                 "Follow me!",
                                                 "A site!",
                                                 "B site!",
                                                 "Enemy located!",
                                                 "Taking fire!",
                                                 "Enemy down!",
                                                 "All clear!",
                                                 "Roger that!",
                                                 "Move out!",
                                                 "Negative!",
                                                 "Nice shot!",
                                                 "Bomb site entry!",
                                                 "Guard the bomb site!",
                                                 "Go away!",
                                                 "Sorry!",
                                                 "Shut up!",
                                                 "Heh!",
                                                 "I hate it!",
                                                 "Ha ha ha!"};
    std::deque<Message> messages;
    void feed(const std::string &speaker, const std::string &line, bool callout = false) {
        messages.push_back({clock, "[" + speaker + "] " + line, callout ? 0xf78a31 : hud.white});
        if (messages.size() > 10)
            messages.pop_front();
    }
    bool radioKey(int action) {
        if (clock >= radioUntil || !self.hp)
            radio = -1;
        if (radio >= 0 && action >= SDL_SCANCODE_1 && action <= SDL_SCANCODE_6) {
            stream.output += "CQ_Radio " + std::to_string(6 * radio + action - SDL_SCANCODE_1) + "\n";
            radio = -1;
            return true;
        }
        if (radio >= 0 && action == SDL_SCANCODE_ESCAPE) {
            radio = -1;
            return true;
        }
        constexpr int keys[] = {SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V};
        for (int i = 0; i < 4; i++)
            if (action == keys[i] && self.hp &&
                std::find(prefs.input().keys.begin(), prefs.input().keys.end(), action) ==
                    prefs.input().keys.end()) {
                radio = radio == i ? -1 : i;
                radioUntil = clock + 5;
                return true;
            }
        return false;
    }
    void chat(bool open) {
        typing = open;
        typed.clear();
        if (open)
            SDL_StartTextInput();
        else
            SDL_StopTextInput();
    }
    int captain = 0;
    bool inBattle = false, bomb = false;
    BombSites sites;
    ObjectiveState objective;
    ObjectivePose pose;
    float fuseTime = 0;
    ObjectiveAudio objectiveAudio;
    BombNotice notice;
    std::string bombTeam() const { return self.team ? "Bomb-Blue-" : "Bomb-Red-"; }
    void objectiveSounds() {
        if (objective.result) {
            if (!objectiveAudio.finished) {
                objectiveAudio.finished = true;
                if (objective.result == 5)
                    sound.call("Bomb-Defused");
                if (!end) {
                    bool redWon = objective.result == 1 || objective.result == 4;
                    sound.call(bombTeam() + (redWon == !self.team ? "Win" : "Defeat"), .65f, 0, 1.f);
                }
            }
        } else if (objective.site != 2) {
            if (!objectiveAudio.planted) {
                sound.call(bombTeam() + "C4Planted");
                objectiveAudio.planted = true;
            }
            if (objectiveAudio.beep(objective.fuse)) {
                auto [gain, pan] = Sound::spatial(listener(), objective.point, 100, 2300);
                sound.call("Bomb-Beep", .65f * gain, pan);
            }
        }
    }
    std::string joinRequest;
    bool needArsenal = false;
    float rosterAt = 0;
    int previousSeconds = 140;
    Game(Hud &ui, Sound &audio, RoomSession &session, const std::string &room, const std::string &name,
         int character, int listedID, int primary, int secondary, int melee, bool bombMode, const std::vector<int> &rotation)
        : world("assets/" + ui.level.directory() + "warehouse.txt"), view(ui.level), hud(ui),
          sound(audio), stream(session.stream) {
        bomb = bombMode;
        if (session.id) {
            id = session.id;
            sendSight = session.sight;
            serverAwards = session.awards;
            serverImpacts = session.impacts;
            grenadeEnabled = session.grenades;
            stream.output += "CQ_MapLoaded " + std::to_string(ui.level.id) + "\n";
            return;
        }
        for (int map : rotation)
            rotationRequest += " " + std::to_string(map);
        if (secondary >= Lobby::firstPistol)
            joinRequest += std::string("CQ_PT1\nCQ_Secondary ") + Lobby::card(secondary).name + "\n";
        if (secondary == Lobby::magnumCard)
            joinRequest += "CQ_MG1\nCQ_Secondary Magnum\n";
        needArsenal = primary >= Lobby::firstPrimary || melee != Gurkha;
        if (melee != Gurkha)
            joinRequest += std::string("CQ_Melee ") + Lobby::card(melee).name + "\n";
        if (primary == Lobby::mp5Card)
            joinRequest += "CQ_MP5\n";
        if (primary != M4A1)
            joinRequest += std::string("CQ_Primary ") + Lobby::card(primary).name + "\n";
        if (listedID)
            joinRequest +=
                "CQ_JoinRoom " + std::to_string(listedID) + " " + std::to_string(character) + "\n";
        else
            joinRequest += "CQ_CreateRoom " + room + " " + std::to_string(ui.level.id) + " " +
                             std::to_string(character) + "\n";
        stream.output = "SA2R4 " + name + "\n";
    }
    ~Game() {
        if (typing)
            chat(false);
        if (nextMap)
            return;
        stream.output += "CQ_LeaveRoom\n";
        // Drain in-flight snapshots through the leave acknowledgement.
        const Uint32 leaving = SDL_GetTicks();
        while (SDL_GetTicks() - leaving < 250 && stream.flush() &&
               stream.receive(
                   8192,
                   [](const std::string &line) { return line.compare(0, 13, "SA_LeaveRoom ") != 0; }))
            SDL_Delay(1);
    }
    void killNotice(const std::string &killer, const std::string &victim, bool head, int victimID,
                    Vec direction, bool wall = false) {
        // The preceding lethal hit identifies the shooter even for duplicate names.
        bool mine = lethalTarget == victimID ? lethalFrom == id : self.name == killer;
        view.impacts[victimID] = {direction, bool(head), lethalPoint,
                                  locatedKill && lethalTarget == victimID};
        if (!serverAwards && victimID == id) {
            fallback.died();
            fallback.revenge = lethalTarget == victimID && lethalFrom != id ? lethalFrom : -1;
        }
        auto from = pawns.find(lethalFrom), to = pawns.find(victimID);
        if (victimID == id && lethalTarget == victimID && from != pawns.end() && lethalFrom != id)
            hud.combat.killedBy(from->second, clock);
        if (killWeapon == 3 && throwOrigins.count(lethalFrom))
            deathSources[victimID] = throwOrigins.at(lethalFrom);
        else if (lethalTarget == victimID && from != pawns.end())
            deathSources[victimID] = from->second.eye();
        killFeed.add(clock, killer, victim, killWeapon, head,
                     lethalTarget == victimID && from != pawns.end() ? &from->second : nullptr,
                     to != pawns.end() ? &to->second : nullptr, mine || victimID == id, wall);
        lethalTarget = -1;
        if (victimID == id || mine) {
            died = victimID == id;
            opponent = died ? killer : victim;
            markTime = clock;
        }
        if (!serverAwards && mine && victimID != id)
            queueAwards(fallback.score(tick, victimID, !a && !b, head, killWeapon == Gurkha,
                                       false, sound.rng() % 2));
        std::cout << killer << "   " << (head ? "HEADSHOT" : killFeed.rows.back().weapon)
                  << "   " << victim << std::endl;
    }
    void queueAwards(unsigned flags) {
        if (flags) {
            pendingAwards |= flags;
            awardDue = clock + .2f; // SA2GFxHUD_Movie.TickInterval * 2
        }
    }
    void updateAwards() {
        if (!pendingAwards || clock < awardDue)
            return;
        auto event = KillAwards::choose(pendingAwards);
        pendingAwards = 0;
        if (event == KillAwards::None)
            return;
        award = event;
        lastKill = clock;
        sound.killAward(self, event);
    }
    bool grenadeMessage(std::istream &in, bool event) {
        if (!grenadeEnabled)
            return false;
        if (!event) {
            auto prev = grenades.hand(id);
            if (!grenades.read(in, clock))
                return false;
            auto hand = grenades.hand(id);
            if (!hand.available)
                grenadeSelected = grenadePressed = false;
            if (prev.stage != hand.stage) {
                if (hand.stage == 0 || hand.stage == -1)
                    equippedAt = clock;
                if (hand.stage == 0)
                    sound.call("G400-select");
                if (hand.stage == 2)
                    sound.call("G400-pinout");
            }
            return true;
        }
        GrenadeState::Event e;
        if (!e.read(in))
            return false;
        auto [gain, pan] = Sound::spatial(listener(), e.pos, 80, e.kind == 2 ? 3000 : 1300);
        if (e.kind == 0) {
            throwOrigins[e.owner] = e.pos;
            if (e.owner == id)
                std::cout << "Threw G400 at tick " << e.tick << std::endl;
            sound.call("G400-throw", gain, pan);
            if (pawns.count(e.owner) && pawns.at(e.owner).team == self.team) {
                const auto &thrower = pawns.at(e.owner);
                sound.call(Sound::voice(thrower) + "Grenade");
                feed(thrower.name, "Fire in the hole!", true);
            }
        } else if (e.kind == 1) {
            auto surface = Sound::grenadeSurface(sound.surface(e.pos));
            if (!sound.call("G400-grenade_drop_" + surface, gain, pan))
                sound.call("G400-grenade_drop_stone", gain, pan);
        } else if (e.kind == 2) {
            sound.call("G400-explosion", gain, pan);
            unsigned seed = unsigned(e.owner) + unsigned(e.tick);
            view.explosion(e.pos, sound.surface(e.pos), clock, seed, (self.eye() - e.pos).len());
            blastShake.begin(e.pos, self, clock, seed);
        } else if (pawns.count(e.victim) && pawns.count(e.owner)) {
            auto &victim = pawns.at(e.victim);
            Vec center = victim.pos + Vec{0, 0, victim.height() * .5f};
            Vec dir = (center - e.pos).unit();
            if (e.victim == id) {
                attackedFrom = e.pos;
                hurt = clock;
            } else if (e.owner == id)
                hit = clock;
            if (e.owner == id && e.victim != id && e.damage)
                hud.combat.damage(victim.name, e.damage, clock);
            if (e.kind == 4) {
                lethalFrom = e.owner;
                lethalTarget = e.victim;
                lethalPoint = center;
                locatedKill = true;
                killWeapon = e.rocket ? M4A1 : 3;
                killNotice(pawns.at(e.owner).name, victim.name, false, e.victim, dir);
                view.impacts[e.victim].scale = Impact::radialScale((center - e.pos).len(), blastRadius);
            }
        }
        return true;
    }
    bool message(const std::string &line) {
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (kind == "G4" || kind == "G4E")
            return grenadeMessage(in, kind == "G4E");
        if (kind == "SN_KillAwards") {
            unsigned flags;
            std::string extra;
            if (!serverAwards || !(in >> flags) || !flags || flags > 65535 || in >> extra)
                return false;
            queueAwards(flags);
            return true;
        }
        if (kind == "SN_BulletImpact" || kind == "SN_KnifeImpact") {
            Vec point, dir;
            float distance;
            if (!(in >> point >> dir >> distance) || !std::isfinite(point.len()) ||
                !std::isfinite(dir.len()) || std::abs(dir.len() - 1) > .001f ||
                !std::isfinite(distance) || distance < 0 || distance > 1000000)
                return false;
            int swing = -1, owner = 0;
            if (kind == "SN_KnifeImpact" && (!(in >> swing >> owner) || swing < 0 || swing > 2))
                return false;
            const auto &level = view.level;
            ImpactSurfaces::Face face;
            auto material = level.surfaces.lookup(level.receiver, point, dir, &face);
            view.bulletDecals.place(face, dir, distance, clock, swing, owner == id && prefs.hand);
            sound.bulletImpact(listener(), point, material, distance, swing >= 0);
            return true;
        }
        if (kind == "SN_BulletWhip") {
            Vec offset;
            if (!(in >> offset) || !std::isfinite(offset.len()) || offset.len() > 100.01f)
                return false;
            sound.flyby(self, offset);
            return true;
        }
        if (kind == "SN_Landing") {
            int sender, level;
            if (!(in >> sender >> level) || level < 1 || level > 3)
                return false;
            fell.insert(sender);
            if (sender == id) {
                landing = {clock, sound.rng() % 2 ? 1.f : -1.f};
                landingLevel = level;
                if (level >= 2)
                    sound.call(Sound::voice(self) + "FallDamage");
            } else if (level == 3 && pawns.count(sender)) {
                const Pawn &p = pawns.at(sender);
                auto [gain, pan] = Sound::spatial(listener(), p.eye(), 40, 1250);
                sound.call(Sound::voice(p) + "FallDamage", .65f * gain, pan);
            }
            return true;
        }
        if (kind == "SN_Radio") {
            int sender, code;
            if (!(in >> sender >> code) || code < 0 || code >= 24)
                return false;
            if (pawns.count(sender) && pawns.at(sender).team == self.team) {
                const Pawn &p = pawns.at(sender);
                sound.call(Sound::voice(p) + "ZXCV"[code / 6] + "_" + std::to_string(code % 6 + 1));
                if (code < 18 && sender != id)
                    hud.radioStart[sender] = clock;
                feed(p.name, commands[code], true);
            }
            return true;
        }
        if (kind == "SN_Chat") {
            std::string speaker, msg;
            in >> speaker;
            std::getline(in >> std::ws, msg);
            if (!label(speaker, 16) || !messageText(msg))
                return false;
            feed(speaker, msg);
            return true;
        }
        if (kind == "W") {
            if (id || !(in >> id) || id <= 0)
                return false;
            if ((" " + in.str() + " ").find(" R1 ") != std::string::npos)
                stream.output += "CQ_R1 " + std::to_string(hud.level.id) + rotationRequest + "\n";
            else if (!rotationRequest.empty())
                throw std::runtime_error("Server does not support map rotation");
            if (bomb) {
                if ((" " + in.str() + " ").find(" B1 ") == std::string::npos)
                    throw std::runtime_error("This server does not offer Bomb Mission");
                bool multi = (" " + in.str() + " ").find(" B2 ") != std::string::npos;
                if (!multi && hud.level.id != 4)
                    throw std::runtime_error("This Bomb Mission server only supports 3rd Supply Base");
                stream.output += multi ? "CQ_Bomb1 2\n" : "CQ_Bomb1 1\n";
            }
            // Request metadata before joining so the first snapshot already
            // has the right rifle. Older installations keep the stock proxy.
            if ((" " + in.str() + " ").find(" CM1 ") != std::string::npos && view.hasCM)
                stream.output += "CQ_CM1\n";
            else if (joinRequest.find("CQ_Primary CM901\n") != std::string::npos)
                throw std::runtime_error("CM901 requires updated game files and server");
            if ((" " + in.str() + " ").find(" WX1 ") != std::string::npos && view.hasWX)
                stream.output += "CQ_WX1\n";
            else if (needArsenal)
                throw std::runtime_error("This loadout requires updated game files and server");
            stream.output += joinRequest;
            std::string capability;
            while (in >> capability)
                if (capability == "SP1")
                    stream.output += "CQ_Spread\n";
                else if (capability == "ADS1" && ((view.hasSight && view.fullM4) || view.hasCM))
                    sendSight = true;
                else if (capability == "KA1") {
                    serverAwards = true;
                    stream.output += "CQ_KillAwards\n";
                } else if (capability == "KI1" && (sound.clips.count("call-Knife-Stone-1") ||
                                                  !view.bulletDecals.knifeSets.empty()))
                    stream.output += "CQ_KnifeImpact\n";
                else if (capability == "BD1" && !view.bulletDecals.sets.empty())
                    stream.output += "CQ_BulletDecal\n";
                else if (capability == "BI1" && sound.clips.count("call-Bullet-Stone-1")) {
                    serverImpacts = true;
                    stream.output += "CQ_BulletImpact\n";
                } else if (capability == "BW1" && sound.clips.count("call-Flyby-1"))
                    stream.output += "CQ_BulletWhip\n";
                else if (capability == "SS1" && view.hasTRG)
                    stream.output += "CQ_SS1\n";
                else if (capability == "SR1" && view.hasTRG)
                    stream.output += "CQ_SR1\n";
                else if (capability == "PT1" && sound.extraSidearms)
                    stream.output += "CQ_PT1\n";
                else if (capability == "MG1" && std::ifstream("assets/Magnum/weapon.bin").good())
                    stream.output += "CQ_MG1\n";
                else if (capability == "HS1" && std::ifstream("assets/movement/soldier.radio"))
                    stream.output += "CQ_HS1\n";
                else if (capability == "MP5" && view.hasMP5)
                    stream.output += "CQ_MP5\n";
                else if (capability == "M16" && view.hasM16)
                    stream.output += "CQ_M16\n";
                else if (capability == "G4" && view.hasG400) {
                    grenadeEnabled = true;
                    stream.output += "CQ_G400\n";
                }
            return true;
        }
        if (kind == "SN_BombSite")
            return bomb && sites.readBrush(in);
        if (kind == "SN_BombPose")
            return bomb && pose.read(in);
        if (kind == "SN_DefuseStart" || kind == "SN_DefuseStop") {
            int actor;
            if (!bomb || !(in >> actor) || actor <= 0)
                return false;
            const Pawn *source = kind == "SN_DefuseStart" && pawns.count(actor) ? &pawns.at(actor) : nullptr;
            sound.defuse(actor, listener(), source);
            return true;
        }
        if (kind == "B1") {
            ObjectiveState next;
            if (!bomb || !next.read(in))
                return false;
            if (next.round != objective.round) {
                newRound = true;
                killFeed = {};
                pending.clear();
            }
            if (next.site == 2 || next.round != objective.round)
                pose = {};
            fuseTime = clock;
            objective = next;
            return true;
        }
        if (kind == "SA_CreateRoom") {
            int number, code, map;
            if (!(in >> number >> code >> map) || code < 0)
                return false;
            if (map != hud.level.id)
                throw std::runtime_error("Room is on " + arena(map).title +
                                         ". Select this map to join.");
            if (number <= 0)
                return false;
            stream.output += "CQ_JoinRoom " + std::to_string(number) + "\n";
            return true;
        }
        if (kind == "SA_JoinRoom") {
            int number, code, battle;
            if (!(in >> number >> code >> captain >> battle))
                return false;
            if (code < 0)
                throw std::runtime_error("Room closed. Refresh the room list.");
            if (bomb && !battle && captain == id)
                stream.output += "CQ_RoomCurrent\n";
            else if (!battle)
                stream.output += captain == id ? "CQ_StartBattle\n" : "CQ_ChangePlayerState Ready\n";
            return true;
        }
        if (kind == "SN_ModifyRoom") {
            int map;
            if (inBattle || !id || !(in >> map) || map < 1 || map > int(arenas.size()) ||
                map == hud.level.id || (bomb && !arena(map).hasSites()))
                return false;
            if (!arena(map).installed())
                throw std::runtime_error("Missing next map " + arena(map).title);
            nextMap = map;
            return true;
        }
        if (kind == "SN_StartBattle") {
            int battle;
            if (!(in >> captain >> battle))
                return false;
            stream.output += "CQ_ReadyBattleSuccess " + std::to_string(battle) + "\n";
            return true;
        }
        if (kind == "SA_ReadyBattleSuccess") {
            int code;
            if (!(in >> code) || code < 0)
                return false;
            int delay;
            quickDelay = !bomb && (in >> delay) && delay >= 0 && delay <= autoRespawnDelay ? delay : -1;
            inBattle = true;
            return true;
        }
        if (kind == "SN_EndBattleBegin") {
            stream.output += "CQ_EndBattle\n";
            return true;
        }
        if (kind == "SN_EndBattle") {
            inBattle = false;
            sceneClock = {};
            spectator = {};
            observedAim = {};
            objective = {};
            notice = {};
            pose = {};
            pending.clear();
            newRound = true;
            killFeed = {};
            stream.output += "CQ_RoomCurrent\n";
            return true;
        }
        if (kind == "SN_RoomCurrent") {
            int battle;
            if (!(in >> captain >> battle))
                return false;
            if (bomb && !inBattle && !battle) {
                updated = clock;
                int count, pid, team;
                std::string name, state;
                if (!(in >> count) || count < 1 || count > maxPlayers)
                    return false;
                bool ready = true, teams[2] = {};
                for (int k = 0; k < count; ++k) {
                    if (!(in >> pid >> name >> team >> state) || team < 0 || team > 1)
                        return false;
                    teams[team] = true;
                    ready &= pid == captain || state == "Ready";
                    if (pid == id && pid != captain && state == "Wait")
                        stream.output += "CQ_ChangePlayerState Ready\n";
                }
                if (id == captain && ready && teams[0] && teams[1])
                    stream.output += "CQ_StartBattle\n";
                return true;
            }
            if (!inBattle && !battle)
                stream.output += captain == id ? "CQ_StartBattle\n" : "CQ_ChangePlayerState Ready\n";
            return true;
        }
        if (kind == "SA_StartBattleFail") {
            int code;
            if (!(in >> code))
                return false;
            if (code == -2)
                stream.output += "CQ_RoomCurrent\n";
            return true;
        }
        if (kind == "SN_LeaveRoomPlayer" && !inBattle)
            stream.output += "CQ_RoomCurrent\n";
        if (kind.rfind("SN_", 0) == 0 || kind.rfind("SA_", 0) == 0)
            return true;
        if (kind == "H") {
            HitEvent e;
            if (!e.read(in))
                return false;
            if (e.lethal) {
                lethalFrom = e.from;
                lethalTarget = e.to;
                lethalPoint = e.point;
                locatedKill = e.located();
            }
            if (e.located() && pawns.count(e.to)) {
                hud.combat.onHit(e, pawns.at(e.to), id, clock, e.damage, e.slot == Gurkha && self.heavy);
                view.wound(e, pawns.at(e.to), clock, id == e.to);
                if (id == e.to) {
                    attackedFrom =
                        pawns.count(e.from) ? pawns.at(e.from).eye() : e.point - e.direction * 500;
                    hurt = clock;
                }
            }
            auto from = e.from, to = e.to, slot = e.slot;
            bool critical = e.critical;
            if (prefs.hitStyle && (id == from || id == to)) {
                if (critical)
                    sound.play(sound.oldHit("kill"));
                else if (slot == Gurkha)
                    sound.play(sound.oldHit("knife-hit"));
                else if (id == from)
                    sound.play(sound.oldHit("hit"));
                else
                    sound.play(slot == USP45 ? sound.variant("hurt") : sound.oldHit("hurt"));
            }
            return true;
        }
        if (kind == "K") {
            std::string killer, victim;
            int head, victimID;
            Vec direction;
            if (!(in >> killer >> victim >> head >> killWeapon >> victimID >> direction) ||
                !std::isfinite(direction.len()) || direction.len() > 1.01f || killWeapon < 0 ||
                killWeapon > 2 || !label(killer, 16) || !label(victim, 16))
                return false;
            std::string description;
            in >> description;
            killNotice(killer, victim, head, victimID, direction, description == "Wall");
            return true;
        }
        int beforeTime = bomb ? previousSeconds : 600 - tick / 60;
        int n;
        if (kind != "S" || !(in >> tick >> a >> b >> goal >> end >> n) || n < 1 || n > maxPlayers)
            return false;
        std::map<int, Pawn> state;
        std::vector<Pawn> rows(n);
        for (auto &row : rows)
            if (!(in >> row))
                return false;
        unsigned rifles = 0, m16Mask = 0;
        std::string extension;
        Reticle authoritative;
        in >> extension;
        if (extension == "AK") {
            if (!(in >> rifles) || rifles >= (1u << n))
                return false;
            extension.clear();
            in >> extension;
        }
        if (extension == "M16") {
            if (!(in >> m16Mask) || m16Mask >= (1u << n) || (m16Mask & rifles))
                return false;
            extension.clear();
            in >> extension;
        }
        unsigned trgMask = 0, low = 0, high = 0;
        if (extension == "SR1") {
            if (!view.hasTRG || !(in >> trgMask >> low >> high) || trgMask >= (1u << n) ||
                (trgMask & (rifles | m16Mask)) || (low & high) || ((low | high) & ~trgMask))
                return false;
            extension.clear();
            in >> extension;
        }
        unsigned scopedShots = 0;
        bool hasShotScope = extension == "SS1";
        if (hasShotScope) {
            if (!trgMask || !(in >> scopedShots) || (scopedShots & ~trgMask))
                return false;
            extension.clear();
            in >> extension;
        }
        unsigned magnumMask = 0;
        if (extension == "MG1") {
            if (!(in >> magnumMask) || magnumMask >= (1u << n))
                return false;
            extension.clear();
            in >> extension;
        }
        unsigned mp5Mask = 0;
        if (extension == "MP5") {
            if (!view.hasMP5 || !(in >> mp5Mask) || mp5Mask >= (1u << n) ||
                (mp5Mask & (rifles | m16Mask | trgMask)))
                return false;
            extension.clear();
            in >> extension;
        }
        unsigned cmMask = 0;
        if (extension == "CM1") {
            if (!view.hasCM || !(in >> cmMask) || !cmMask || cmMask >= (1u << n) ||
                (cmMask & (rifles | m16Mask | trgMask | mp5Mask)))
                return false;
            extension.clear();
            in >> extension;
        }
        if (extension == "PT1") {
            unsigned mask;
            if (!sound.extraSidearms || !(in >> mask) || (n < 16 && (mask >> (2 * n))))
                return false;
            for (int i = 0; i < n; ++i) {
                rows[i].pistol = Pistol((mask >> (2 * i)) & 3);
                if (rows[i].pistol != Pistol::Standard && (magnumMask & (1u << i)))
                    return false;
            }
            extension.clear();
            in >> extension;
        }
        unsigned newGuns = 0;
        if (extension == "WX1") {
            if (!view.hasWX)
                return false;
            for (int i = 0; i < n; ++i) {
                unsigned value;
                if (!(in >> value) || value >= 1536)
                    return false;
                auto &p = rows[i];
                p.primary = value & 15;
                p.melee = (value >> 4) & 3;
                if (p.primary > std::size(primaries) || p.melee >= std::size(blades))
                    return false;
                if (p.primary)
                    newGuns |= 1u << i;
                p.shell = Pawn::ShellStage(value >> 9);
                if (p.shell != Pawn::Insert && (!p.pump() || !p.reload))
                    return false;
                if ((value & 448) && (!p.primary || !p.sniper() || !p.hp))
                    return false;
                if (p.primary) {
                    p.zoom = (value >> 6) & 3;
                    p.scopedShot = (value >> 8) & 1;
                    if (p.zoom >= p.zoomStates())
                        return false;
                }
            }
            if (newGuns & (rifles | m16Mask | trgMask | mp5Mask | cmMask))
                return false;
            extension.clear();
            in >> extension;
        }
        if (extension == "ADS1") {
            unsigned mounted, aiming;
            if (!(in >> mounted >> aiming) || mounted >= (1u << n) || (aiming & ~mounted) ||
                (mounted & (rifles | m16Mask | trgMask | mp5Mask | newGuns)))
                return false;
            for (int i = 0; i < n; ++i)
                rows[i].sight = aiming & (1u << i) ? 2 : mounted & (1u << i) ? 1 : 0;
            extension.clear();
            in >> extension;
        }
        if (extension == "HS1") {
            unsigned mask;
            if (!(in >> mask) || !mask || mask >= (1u << n))
                return false;
            for (int i = 0; i < n; ++i) {
                if (!(mask & (1u << i)))
                    continue;
                int ticks;
                auto &p = rows[i];
                if (!(in >> p.signalClip >> ticks) || p.signalClip < 0 || p.signalClip >= 60 ||
                    ticks < 0 || ticks > 97)
                    return false;
                p.signalAge = ticks * dt;
            }
            extension.clear();
            in >> extension;
        }
        bool hasSpread = extension == "SP1";
        if (!extension.empty() && (!hasSpread || !authoritative.read(in)))
            return false;
        for (int i = 0; i < n; i++) {
            Pawn &p = rows[i];
            if (!label(p.name, 16) || p.team < 0 || p.team > 1 || !std::isfinite(p.dead) ||
                p.dead > 10.1f || p.dead < 0 || !std::isfinite(p.vel.len()) || p.vel.len() > 5000 ||
                !std::isfinite(p.yaw) || !std::isfinite(p.pitch) || !std::isfinite(p.pos.len()) ||
                p.pos.len() > 100000 || p.character < 0 || p.character >= int(families.size()) ||
                families[p.character].team != p.team || p.weapon < 0 || p.weapon > 2 ||
                !std::isfinite(p.draw) || p.draw < 0 || p.draw > 1.2f || !std::isfinite(p.reload) ||
                p.reload < 0 || p.reload > reloadTime || p.hp < 0 || p.hp > 100 || p.shots < 0)
                return false;
            p.ak47 = rifles & (1u << i);
            p.cm901 = cmMask & (1u << i);
            p.mp5 = mp5Mask & (1u << i);
            p.m16 = m16Mask & (1u << i);
            p.magnum = magnumMask & (1u << i);
            p.trg = trgMask & (1u << i);
            if (!p.primary) {
                p.zoom = (low & (1u << i)) ? 1 : (high & (1u << i)) ? 2 : 0;
                if (hasShotScope)
                    p.scopedShot = (scopedShots >> i) & 1u;
            }
            if ((p.zoom || p.scopedShot == 1) && (!p.sniper() || !p.hp))
                return false;
            if (!p.baseRifle() && p.weapon == M4A1) {
                p.reload *= p.reloadDuration() / reloadTime;
                p.draw *= p.item().swap / loadout[M4A1].swap;
            }
            if (!pawns.count(p.id) || (p.hp && !pawns.at(p.id).hp))
                view.blood.skin.erase(p.id);
            if (pawns.count(p.id)) {
                auto &old = pawns.at(p.id);
                auto [gain, pan] =
                    p.id == id ? Sound::Space{1.f, 0.f} : Sound::spatial(listener(), p.eye(), 40, 1250);
                bool continuous = p.hp && old.hp && p.weapon == old.weapon && p.primary == old.primary && p.melee == old.melee && p.cm901 == old.cm901 && p.ak47 == old.ak47 && p.mp5 == old.mp5 && p.m16 == old.m16 && p.trg == old.trg;
                if (p.id == id && scope.receive(p, clock, continuous && !newRound, p.shots > old.shots))
                    sound.play(scope.level ? "trg-in" : "trg-out", .55f);
                if (!continuous || p.shots < old.shots) {
                    if (p.id == id)
                        fireCamera = {};
                    firedAt.erase(p.id);
                    view.weaponFX.forget(p.id);
                }
                if (p.weapon != old.weapon) {
                    if (p.id == id) {
                        shot = -10;
                        reticle = {};
                        equippedAt = clock;
                        std::cout << "Equipped " << p.item().name << std::endl;
                    }
                    if (p.draw > 0 && p.extended())
                        sound.extendedSound(p, "equip", gain * .65f, pan);
                    else if (p.draw > 0)
                        sound.play(p.weapon == Gurkha ? "knife-equip"
                                   : p.sniper() ? "trg-equip"
                                   : p.weapon == M4A1 && p.cm901 ? "cm901-equip"
                                   : p.weapon == M4A1 && p.mp5 ? "mp5-equip"
                                   : p.weapon == M4A1 && p.m16 ? "m16-equip"
                                   : p.weapon == M4A1 && p.ak47 && sound.clips.count("ak-equip")
                                       ? "ak-equip"
                                   : p.weapon == USP45 && p.pistol != Pistol::Standard ? std::string(p.item().name) + "-equip"
                                   : p.weapon == USP45 && p.magnum ? "magnum-equip"
                                   : p.weapon == USP45 ? "usp-equip"
                                                       : "equip",
                                   gain * .65f, pan);
                }
                if (p.shots > old.shots) {
                    sound.queueShot(listener(), p, tick, continuous ? p.shots - old.shots : 1);
                    if (continuous)
                        view.weaponFX.record(p, clock, tick, p.shots - old.shots);
                    if (p.id != id && p.hp && old.hp && p.weapon == old.weapon)
                        firedAt[p.id] = clock;
                    if (p.id == id) {
                        shot = clock;
                        if (prefs.fireEffect && p.hp && p.weapon != Gurkha)
                            fireCamera.fire(clock);
                        reticle.spread.fired = p.weapon != Gurkha;
                    }
                }
                if (p.extended() && p.reload > 0 &&
                    (old.reload < p.reload || old.weapon != p.weapon || old.shell != p.shell))
                    sound.extendedSound(p, "reload", gain * .65f, pan);
                else if (!p.extended() && p.reload > 0 && (old.reload <= 0 || old.weapon != p.weapon)) {
                    std::string cue = p.weapon == USP45
                                          ? (p.emptyReload ? "usp-empty-reload" : "usp-reload")
                                          : (p.emptyReload ? "reload" : "tactical");
                    if (p.weapon == M4A1 && p.ak47 && sound.clips.count("ak-reload"))
                        cue = p.emptyReload ? "ak-empty-reload" : "ak-reload";
                    if (p.weapon == M4A1 && p.cm901)
                        cue = p.emptyReload ? "cm901-empty-reload" : "cm901-reload";
                    if (p.weapon == M4A1 && p.mp5)
                        cue = p.emptyReload ? "mp5-empty-reload" : "mp5-reload";
                    if (p.weapon == M4A1 && p.m16)
                        cue = p.emptyReload ? "m16-empty-reload" : "m16-reload";
                    if (p.sniper())
                        cue = p.emptyReload ? "trg-empty-reload" : "trg-reload";
                    if (p.weapon == USP45 && p.magnum)
                        cue = "magnum-reload";
                    if (p.weapon == USP45 && p.pistol != Pistol::Standard)
                        cue = std::string(p.item().name) + (p.emptyReload ? "-empty-reload" : "-reload");
                    sound.play(cue, .65f * gain, pan);
                }
                if (old.hp > 0 && !p.hp) {
                    sound.call(Sound::voice(p) + "Dead", .65f * gain, pan);
                    sound.play(sound.variant("fall"), .65f * gain, pan, .38f);
                }
                if (p.hp && old.hp) {
                    bool climbing = world.onLadder(p), wasClimbing = world.onLadder(old);
                    bool legacySteps = p.id != id && !contacts.installed;
                    if (legacySteps && climbing) {
                        auto &progress = rungs[p.id];
                        if (!wasClimbing)
                            progress = 0;
                        float travel = std::abs(p.pos.z - old.pos.z);
                        if (travel > 0 && travel < 85) {
                            progress += travel;
                            if (!wasClimbing || progress >= 104) {
                                auto space = p.id == id ? Sound::Space{1.f, 0.f}
                                                        : Sound::spatial(listener(), p.eye(), 100, 1216);
                                sound.rung(hud.level.code, space.gain, space.pan);
                                progress = wasClimbing ? std::fmod(progress, 104.f) : 0;
                            }
                        }
                    }
                    if (!climbing && old.ground && !p.ground && p.vel.z > 150)
                        sound.play(sound.voiceVariant(p.character >= 6 ? "femaleJump" : "jump"), .42f * gain,
                                   pan);
                    if (!wasClimbing && !old.ground && p.ground && old.vel.z < -140)
                        sound.foot(p.pos, feet[p.id]++, gain, pan);
                    auto delta = p.pos - old.pos;
                    float dist = std::hypot(delta.x, delta.y);
                    if (legacySteps && !wasClimbing && p.ground && !p.duck && dist < 85) {
                        auto &progress = footsteps[p.id];
                        progress += dist;
                        if (progress >= 104) {
                            progress = std::fmod(progress, 104.f);
                            sound.foot(p.pos, feet[p.id]++, gain * (dist < 12 ? .33f : 1.f), pan);
                        }
                    }
                }
                if (p.id == id) {
                    if (p.hp < old.hp) {
                        if (!landingLevel && clock - hurt > .1f) {
                            hurt = clock;
                            attackedFrom = p.eye() + look(yaw) * 500;
                        }
                        if (!landingLevel && !prefs.hitStyle)
                            sound.play(sound.variant("hurt"), .52f);
                        if (p.hp && landingLevel < 2)
                            sound.play(sound.voiceVariant(p.character >= 6 ? "femalePain" : "pain"), .4f);
                    }
                    if (p.hits > old.hits) {
                        hit = clock;
                        if (p.weapon == Gurkha && !prefs.hitStyle)
                            sound.play("knife-hit" + std::to_string(1 + sound.rng() % 4));
                    }
                }
            }
            state[p.id] = p;
        }
        if (!state.count(id))
            return false;
        for (auto it = shown.begin(); it != shown.end();)
            it = state.count(it->first) ? std::next(it) : shown.erase(it);
        for (auto &[pid, p] : state)
            if (pid != id) {
                auto old = pawns.find(pid);
                shown[pid].receive(p, newRound || old == pawns.end() ? nullptr : &old->second,
                                   clock - updated);
            }
        bool spawn = newRound || (!self.hp && state[id].hp);
        int viewed = spectator.target ? spectator.target : id;
        if (state.count(viewed) && !state.at(viewed).hp &&
            (newRound || !pawns.count(viewed) || pawns.at(viewed).hp)) {
            auto source = deathSources.find(viewed);
            const Pawn &start = !newRound && lastCamera.id == viewed ? lastCamera : state.at(viewed);
            deathCamera.begin(world, start, clock,
                              source == deathSources.end() ? nullptr : &source->second,
                              fell.count(viewed) && source == deathSources.end());
            if (spectator.target)
                spectator.watchedDeath(tick);
        }
        deathSources.clear();
        fell.clear();
        if (newRound) {
            throwOrigins.clear();
            deathFrames = {};
        }
        if (bomb)
            deathFrames.receive(state, clock);
        self = state[id];
        if (spawn || end)
            scope.receive(self, clock, false, false);
        if (spawn || end || !self.hp)
            predicted.previous = self.eye();
        int remain = bomb ? objective.seconds() : 600 - tick / 60;
        previousSeconds = remain;
        if (!bomb && !end && remain > 0 && remain <= 3 && remain != beforeTime)
            sound.play("count" + std::to_string(remain));
        if (spawn) {
            reticle = {};
            if (newRound) {
                hud.radioStart.clear();
                view.bulletDecals.stamps.clear();
                idle = {};
                announcer = {};
                fallback = {};
                pendingAwards = 0;
                sound.scene(hud.level.code);
                briefingUntil = 0;
                if (bomb && !end) {
                    objectiveAudio = {};
                    sound.call(bombTeam() + ObjectiveAudio::briefing(objective.round, self.team ? b : a, goal),
                               .65f, 0, .25f);
                }
                if (!bomb && !end && tick < 120) {
                    auto brief = self.team ? "briefBlue" : "briefRed";
                    sound.play(brief, .52f, 0, .25f);
                    briefingUntil = clock + .25f + sound.clips.at(brief).size() / 88200.f;
                }
                newRound = false;
            }
            if (!end)
                sound.play("equip", .6f);
            hurt = -10;
            walking = false;
            grenadeSelected = grenadePressed = false;
            selected = nextSlot;
            nextSlot = M4A1;
            equippedAt = spawned = clock;
            hud.combat = {};
            spawnPosition = self.pos;
            opponent.clear();
            previous = USP45;
            shot = -10;
            lastKill = -20;
            award = KillAwards::None;
            if (started >= 0)
                std::cout << "Spawned " << self.name << " at " << self.pos << std::endl;
            yaw = self.yaw;
            pitch = self.pitch;
            landing = {};
            localSteps = {};
            pending.clear();
        }
        if (bomb)
            objectiveSounds();
        auto cue = announcer.update(self.team, !bomb && self.hp && clock >= briefingUntil, a, b, goal, end);
        if (cue != TeamAnnouncements::Silent) {
            std::string team = self.team ? "TDM-Blue-" : "TDM-Red-";
            if (cue == TeamAnnouncements::Cheer) {
                sound.call(team + "Cheer");
            } else {
                bool draw = cue == TeamAnnouncements::Draw, won = cue == TeamAnnouncements::Win;
                sound.clear();
                sound.music(draw ? "draw" : won ? "win" : "lose", false);
                if (bomb)
                    sound.call(bombTeam() + (won ? "FinalWin" : "FinalDefeat"));
                else
                    sound.call(team + (draw ? "Draw" : won ? "Win" : "Defeat"));
            }
        }
        if (started < 0) {
            started = clock;
            std::cout << "Joined " << hud.level.title << " as " << self.name << " on team " << self.team
                      << " playing " << families[self.character].name << " primary "
                      << self.item(M4A1).name << std::endl;
        }
        updated = clock;
        while (!pending.empty() && pending.front().seq <= self.seq)
            pending.pop_front();
        if (hasSpread)
            reticle = authoritative;
        if (!end)
            for (auto i : pending) {
                bool takeoff = hasSpread && (i.keys & Jump) && world.canJump(self);
                Movement motion = predicted.step(world, self, i);
                if (hasSpread && self.hp)
                    reticle.update(self, i.keys, motion, takeoff);
            }
        // Pending inputs predict movement, but cannot confirm shots or
        // consume the server's pending firing impulse during a long round trip.
        if (hasSpread) {
            reticle.spread.firing = authoritative.spread.firing;
            reticle.spread.fired = authoritative.spread.fired;
        }
        for (auto it = view.corpses.begin(); it != view.corpses.end();)
            if (!state.count(it->first) || state.at(it->first).hp || state.at(it->first).dead < 5)
                it = view.corpses.erase(it);
            else
                ++it;
        for (auto it = view.impacts.begin(); it != view.impacts.end();)
            if (!state.count(it->first) || state.at(it->first).hp)
                it = view.impacts.erase(it);
            else
                ++it;
        for (auto it = firedAt.begin(); it != firedAt.end();)
            it = state.count(it->first) ? std::next(it) : firedAt.erase(it);
        for (const auto &[pid, pawn] : pawns)
            if (!state.count(pid))
                view.weaponFX.forget(pid);
        landingLevel = 0;
        pawns.swap(state);
        spectate();
        return true;
    }
    float aimPitch() const {
        return std::clamp(pitch + landing.offset(clock), -1.52f, 1.52f);
    }
    void input(int keys) {
        Input i{++seq, keys, yaw, aimPitch()};
        std::ostringstream out;
        out << "I " << seq << ' ' << keys << ' ' << yaw << ' ' << i.pitch << "\n";
        stream.output += out.str();
        bool ready = !end && self.hp && self.sniper() && selected == M4A1 && !grenadeSelected &&
                     !self.draw && !self.reload && clock - shot >= self.item().interval;
        if (scope.input(i, clock, ready, self.zoomStates()))
            sound.play(scope.level ? "trg-in" : "trg-out", .55f);
        pending.push_back(i);
        if (pending.size() > 120)
            pending.pop_front();
        if (!end && self.hp) {
            bool takeoff = (keys & Jump) && world.canJump(self);
            Movement motion = predicted.step(world, self, i);
            reticle.update(self, keys, motion, takeoff);
            int foot = localSteps.tick(self, keys, motion, takeoff);
            if (foot >= 0) {
                if (motion == Movement::Climbing)
                    sound.rung(hud.level.code, 1, 0);
                else
                    sound.foot(self.pos, foot);
            }
        }
    }
    void drawObjective(Vec eye, Vec forward, Vec right, Vec up, float focal) {
        const auto &o = objective;
        float cx = hud.width * .5f;
        std::string title = "ROUND " + std::to_string(o.round);
        if (o.result) {
            static const char *results[] = {"", "RED WINS", "BLUE WINS", "TIME UP   /   BLUE WINS",
                                            "DETONATED   /   RED WINS", "DEFUSED   /   BLUE WINS"};
            title += "    " + std::string(results[o.result]);
        } else if (o.site != 2)
            title += o.site ? "    B PLANTED" : "    A PLANTED";
        else
            title += std::string(self.team ? "    DEFEND A" : "    PLANT AT A") +
                     (sites.zones[0].empty() || !sites.zones[1].empty() ? " / B" : "");
        float top = notice.visible(clock) || notice.zoneStart >= 0 ? 195 : 76;
        hud.rect(cx - 225, top, 450, 39, hud.dark, .8f);
        hud.text(cx, top + 5, 25, title, hud.yellow, .5f);
        if (o.result)
            return;
        if (!self.hp) {
            hud.text(cx, 815, 30, spectator.target ? "SPECTATING   /   " + listener().name :
                                                   "WAITING FOR NEXT ROUND", hud.white, .5f);
            return;
        }
        auto marker = [&](Vec pos, std::string name) {
            Vec d = pos - eye;
            float depth = d.dot(forward);
            if (depth <= 1)
                return;
            float x = cx + focal * d.dot(right) / depth;
            float y = 540 - focal * d.dot(up) / depth;
            if (x < 25 || x > hud.width - 25 || y < 145 || y > 980)
                return;
            hud.rect(x - 21, y - 19, 42, 38, hud.dark, .85f);
            hud.text(x, y - 16, 27, name, hud.yellow, .5f);
        };
        if (o.site == 2) {
            if (sites.zones[0].empty()) {
                if (hud.level.id == 4) { // Legacy B1 server
                    marker({2612, 1127, 145}, "A");
                    marker({-1482, 3215, 206}, "B");
                }
            } else {
                marker(sites.marker(BombSites::A), "A");
                if (!sites.zones[1].empty())
                    marker(sites.marker(BombSites::B), "B");
            }
        } else if (!pose.valid || view.plantedModel.empty() || (o.point - eye).len() >= 160)
            marker(o.point + Vec{0, 0, 18}, o.site ? "B" : "A");
        bool canUse = self.team ? o.site != 2 : o.site == 2;
        if (!canUse)
            return;
        if (o.progress) {
            hud.rect(cx - 185, 740, 370, 54, hud.dark, .88f);
            hud.text(cx, 744, 25, self.team ? "DEFUSING" : "PLANTING", hud.white, .5f);
            hud.rect(cx - 175, 780, 350 * std::min(1.f, o.progress / (self.team ? 405.f : 420.f)),
                     6, hud.yellow, 1);
        } else if ((self.team && (o.point - eye).len() < 155) ||
                   (!self.team && sites.locate(self) != BombSites::None) ||
                   (!self.team && sites.zones[0].empty() && hud.level.id == 4 &&
                    ((self.pos - Vec{2612,1127,29}).len() < 340 ||
                     (self.pos - Vec{-1482,3215,90}).len() < 330))) {
            std::string key = Controls::name(prefs.input().keys[Use]);
            hud.text(cx, 768, 24, self.team ? "AIM AT C4 AND HOLD " + key :
                     "CROUCH, AIM AT THE FLOOR AND HOLD " + key, hud.yellow, .5f);
        }
    }
    void render(float ratio, float delta, bool tab, bool paused, float fraction) {
        if (started < 0 || (bomb && !inBattle)) {
            hud.loadingScreen(ratio);
            if (bomb)
                hud.text(hud.width / 2, 850, 34, "BOMB MISSION   /   WAITING FOR BOTH TEAMS", hud.yellow, .5f);
            return;
        }
        sound.update(listener(), clock);
        self.yaw = yaw;
        self.pitch = aimPitch();
        float roll = self.hp ? landing.side * landing.offset(clock) : 0;
        float age = clock - shot;
        Pawn camera = predicted.sample(self, fraction);
        if (self.hp)
            camera.pos = camera.pos + blastShake.sample(clock, yaw, pitch);
        const int watching = spectator.target;
        if (watching) {
            camera = shown.at(watching).sample(listener(), clock - updated);
            age = firedAt.count(watching) ? clock - firedAt.at(watching) : 100;
        } else if (!self.hp) {
            deathCamera.apply(camera, clock);
            age = 100;
        }
        view.blood.update(clock);
        post.beginScene();
        float widening = prefs.fireEffect && self.hp ? fireCamera.offset(clock) : 0;
        bool mounted = watching ? camera.weapon == M4A1 && camera.sight &&
                                      (camera.cm901 ? view.hasCM : view.fullM4 && view.hasSight && camera.baseRifle())
                                : sightEquipped();
        auto hand = grenades.hand(watching ? watching : id);
        bool ready = mounted && camera.hp && !camera.draw && !camera.reload && hand.stage < 0;
        if (observedAim.update(watching, ready, camera.sight == 2, delta))
            sightSound(observedAim.aim.active);
        float ads = watching ? observedAim.aim.amount : self.hp && mounted ? precision.amount : 0;
        if (ads > 0) {
            float base = prefs.fov ? 90.f : 85.f;
            widening = ((camera.cm901 ? 57 : 38) - base) * ads;
        }
        bool sniper = self.hp && self.sniper();
        bool scoped = watching ? camera.sniper() && camera.zoom : sniper && (scope.level || scope.camera.keep(clock));
        Vec bob = self.hp && !scoped ? localSteps.sample(fraction, prefs.weaponBob) : Vec{};
        camera.pos.z += bob.x;
        if (sniper) {
            float base = prefs.fov ? 90.f : 85.f;
            float angle = scope.camera.fov(scope.level, clock, base);
            if (scope.level || angle != base)
                widening = angle - base;
        }
        if (watching && scoped)
            widening = (camera.zoom == 2 ? 7.f : 20.f) - (prefs.fov ? 90.f : 85.f);
        float kick = camera.weapon == Gurkha ? 0 : std::max(0.f, .12f - age) * .12f;
        lastCamera = camera;
        lastCamera.pitch += kick;
        view.scene(camera, ratio, kick, sceneClock.sample(tick, clock, updated), clock, widening, roll);
        AimPick pick{camera.eye(), look(camera.yaw, camera.pitch + kick), self.team};
        float elapsed = std::clamp(clock - grenades.received, 0.f, .05f);
        for (auto &[pid, p] : pawns)
            if (!p.hp && p.dead >= 5) {
                if (bomb) {
                    Pawn body = p;
                    body.dead = deathFrames.remaining(pid, clock);
                    view.fallen(body, world, delta, clock);
                } else
                    view.fallen(p, world, delta, clock);
            } else if (pid != id && pid != watching && p.hp) {
                Pawn f = shown.at(pid).sample(p, clock - updated);
                f.signalAge += std::clamp(clock - updated, 0.f, .05f);
                view.shadow(world, f.pos, 40);
                auto hand = grenades.hand(pid);
                Locomotion::StrideSpan span;
                view.actor(f, clock, firedAt.count(pid) ? clock - firedAt.at(pid) : 100, &world,
                           hand.stage, hand.available, hand.ticks * dt + elapsed, self.hp ? &pick : nullptr, &span);
                Vec distance = f.pos - listener().pos;
                if (contacts.installed && distance.dot(distance) < 9000000.f)
                    contacts.crossed(f.character >= 6, span, [&](int foot) {
                        auto [gain, pan] = Sound::spatial(listener(), f.eye(), 100, 1216);
                        if (world.onLadder(f))
                            sound.rung(hud.level.code, gain, pan);
                        else
                            sound.foot(f.pos, foot, gain, pan);
                    });
            }
        if (bomb && pose.valid && objective.site != 2 && !objective.result)
            view.planted(objective.point, pose.axis, pose.side, pose.normal, objective.display(clock - fuseTime));
        for (const auto &g : grenades.flights)
            if (g.rocket && view.hasWX)
                view.missile(g.sample(elapsed), g.vel);
            else
                view.projectile(g.sample(elapsed), g.age * dt + elapsed, g.vel.len());
        view.blastDecals.draw(view.level.receiver, clock);
        view.bulletDecals.draw(clock);
        view.blood.scene(view.level.receiver, camera, clock);
        view.weaponFX.drawExplosions(clock, &view.level.receiver);
        post.apply(&view.env, 50, prefs.fireEffect && self.hp && fireCamera.blur(clock), ads);
        Pawn gunner = watching ? camera : self;
        gunner.pos = camera.pos;
        gunner.signalAge += elapsed;
        if (!watching) {
            gunner.reload = std::max(0.f, self.reload - (clock - updated));
            gunner.draw = std::max(0.f, self.draw - (clock - updated));
        }
        if (!scoped)
            view.weapon(gunner, ratio, clock, age, hand.stage, hand.ticks * dt + elapsed, bob,
                        mounted, ads);
        hud.begin(ratio);
        if (scoped)
            hud.scope();
        int picked = pick.visible(world);
        Vec forward = pick.direction, right = look(yaw + pi * .5f), up = cross(forward, right);
        right = right * std::cos(roll) - up * std::sin(roll);
        up = cross(forward, right);
        float f = hud.width * .5f / horizontalTangent((prefs.fov ? 90 : 85) + widening, ratio);
        for (auto &[n, p] : pawns) {
            if (n == id || !p.hp || !self.hp)
                continue;
            Vec eye = camera.eye();
            if (p.team == self.team && prefs.labels && !paused && !tab && !end) {
                Vec pos = shown.at(n).sample(p, clock - updated).pos;
                Vec d = pos + Vec{0, 0, p.height() + 12} - eye;
                float z = d.dot(forward);
                if (z <= 5 || world.trace(eye, d.unit(), d.len()) < d.len() - 2)
                    continue;
                float x = hud.width * .5f + f * d.dot(right) / z, y = 540 - f * d.dot(up) / z;
                if (prefs.labels == 2)
                    hud.teammate.draw(x - 10, y - 24);
                else
                    hud.text(x, y - 28, 24,
                             p.name + (prefs.labels == 3 ? "   " + std::to_string(p.kills) + " / " +
                                                               std::to_string(p.deaths)
                                                         : ""),
                             hud.blue, .5);
            }
        }
        Vec source = attackedFrom - self.eye();
        killFeed.tick(clock);
        hud.draw(watching && !tab ? camera : self, pawns, tick, a, b, goal, end, tab,
                 watching ? 100.f : clock - hurt,
                 std::atan2(source.y, source.x) - yaw, watching ? 0.f : .2f - (clock - hit),
                 killFeed, picked ? pawns.at(picked).name : "",
                 reticle.frame(),
                 hand.stage >= 0 ? int(hand.available) : -1, announcer.showing, clock, camera.eye().z, bomb ? &objective : nullptr, ads);
        if (!paused && !watching && !tab && !end && self.hp && !typing)
            hud.weaponStrip(self, hand.stage >= 0, hand.available, clock - equippedAt);
        if (idle.remaining && !end && self.hp)
            hud.text(hud.width / 2, 265, 30,
                     "INACTIVE   /   RETURNING TO ROOM IN " + std::to_string(idle.remaining) + "s",
                     hud.yellow, .5f);
        if (!paused && !tab && !end && self.hp && !died)
            hud.killEvent(award, clock - lastKill);
        if (bomb) {
            notice.update(objective, self.hp && sites.locate(self) != BombSites::None, clock, delta);
            if (!paused && !tab) {
                if (!end)
                    drawObjective(camera.eye(), forward, right, up, f);
                hud.bombNotice(notice, clock);
            }
        }
        if (!paused && !tab && !end && !bomb)
            hud.status(self, replaceSeconds(), quickDelay, opponent, died, clock - markTime);
        if (!paused && !tab && !end && bomb)
            hud.killMark(opponent, died, clock - markTime);
        if (!paused && !tab) {
            if (radio >= 0 && clock < radioUntil && self.hp && !typing) {
                hud.rect(22, 338, 300, 208, hud.dark, .74f);
                for (int i = 0; i < 6; i++)
                    hud.text(36, 350 + i * 31, 22,
                             std::to_string(i + 1) + "   " + commands[radio * 6 + i]);
            }
            float y = typing ? 792 : 840;
            for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
                if (clock - it->time > 10 && !typing)
                    break;
                hud.text(16, y, 18, it->text, it->color, 0, typing ? 1.f : std::clamp(10.f - clock + it->time, 0.f, 1.f));
                y -= 22;
            }
            if (typing) {
                hud.rect(16, 829, std::min(hud.width - 32, 1470.f), 43, hud.dark, .8f);
                hud.text(25, 833, 25, "ROOM   >   " + typed + "|", hud.yellow);
            }
        }
    }
};
void capture(const std::string &path, int w, int h) {
    std::vector<char> rgb(w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << w << ' ' << h << "\n255\n";
    for (int i = h - 1; i >= 0; i--)
        out.write(rgb.data() + i * w * 3, w * 3);
}
// Test the real directory protocol without requiring graphics or private assets.
static void checkServer(const Master &server) {
    Connection stream(server);
    stream.output = "SA2R4 " + server.name + "\nCQ_ListRooms\n";
    bool welcomed = false, listed = false;
    auto reply = [&](const std::string &line) {
        if (!welcomed)
            return welcomed = line.rfind("W ", 0) == 0;
        int count;
        std::istringstream in(line);
        std::string tag;
        return listed = (in >> tag >> count) && tag == "SA_ListRooms" && count >= -1 && count <= 16;
    };
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (std::chrono::steady_clock::now() < limit && stream.flush() && stream.receive(2048, reply)) {
        if (listed)
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    throw std::runtime_error(stream.error.empty() ? "No valid SA2R4 directory response" : stream.error);
}

int main(int argc, char **argv) try {
    net::init();
    Network network;
    const bool smoke = argc == 2 && std::string(argv[1]) == "--smoke-test";
    Master server;
    auto &room = server.room;
    auto &name = server.name;
    std::string screen;
    if (!std::filesystem::is_directory("assets")) {
        if (char *base = SDL_GetBasePath()) {
            std::filesystem::current_path(std::filesystem::u8path(base));
            SDL_free(base);
        }
    }
    bool check = false, explicitHost = false;
    for (int i = 1; i < argc; ++i) {
        std::string flag = argv[i];
        if (flag == "--host" || flag == "--connect" || flag == "--fly") {
            if (explicitHost)
                throw std::runtime_error("Choose one server address");
            explicitHost = true;
        }
        if (flag == "--check-server")
            check = true;
    }
    if (!smoke && !explicitHost) {
        std::ifstream file("master.cfg");
        if (file)
            server.read(file);
        else if (std::filesystem::exists("master.cfg.txt"))
            throw std::runtime_error("Rename master.cfg.txt to master.cfg beside the game executable.");
    }
    if (!smoke && !check && !std::filesystem::is_regular_file("assets/menu/lobby.rgba"))
        throw std::runtime_error("Game data missing. Extract SA_Gamefiles.7z and the client into "
                                 "the same folder. The assets folder belongs beside the executable.");
    if (!smoke && !explicitHost && server.ip.empty()) {
        if (!std::filesystem::exists("sa2-server.exe") && !std::filesystem::exists("sa2-server"))
            throw std::runtime_error("Enter your server address in build/master.cfg beside the game "
                                     "executable. Copy master.example.cfg there to get started.");
        server.ip = "127.0.0.1";
    }
    if (const char *code = std::getenv("SA2_ROOM"))
        room = code;
    if (!smoke && !check)
        prefs.read();
    int width = prefs.width, height = prefs.height;
    bool maximum = false, manual = false;
    float seconds = 0, sensitivity = prefs.input().speed();
    int mapId = 1, character = -1;
    bool bombMode = false, explicitMap = false;
    std::string rotation;
    std::vector<int> playlist;
    int pistolCard = USP45, extendedCard = -1, meleeCard = Gurkha;
    bool demo = false, quick = false, cm901 = false, mp5 = false, ak47 = false, m16 = false, trg = false, magnum = false;
    for (int i = 1; !smoke && i < argc; i++) {
        std::string opt = argv[i];
        if (opt == "--check-server")
            continue;
        if (opt == "--uncapped") {
            prefs.fps = Options::uncapped;
            continue;
        }
        if (opt == "--max-graphics") {
            maximum = true;
            continue;
        }
        if (opt == "--width" || opt == "--height")
            manual = true;
        if (opt == "--bomb") {
            bombMode = true;
            continue;
        }
        if (opt == "--quick") {
            quick = true;
            continue;
        }
        if (opt == "--demo") {
            demo = true;
            continue;
        }
        if (i + 1 >= argc)
            throw std::runtime_error("Missing value: " + opt);
        std::string val = argv[++i];
        if (opt == "--rotation") {
            rotation = val;
            if (val.empty() || val.back() == ',')
                throw std::runtime_error("Use --rotation all or a comma-separated map list");
        } else if (opt == "--map") {
            explicitMap = true;
            mapId = 0;
            for (auto &m : arenas)
                if (val == m.code || val == m.slug() || val == std::to_string(m.id))
                    mapId = m.id;
            if (!mapId)
                throw std::runtime_error("Unknown map " + val);
        } else if (opt == "--secondary") {
            pistolCard = USP45;
            for (int i = 0; i < 3; ++i)
                if (val == extraPistols[i].name)
                    pistolCard = Lobby::firstPistol + i;
            if (pistolCard == USP45 && val != "USP45" && val != "Magnum")
                throw std::runtime_error("Expected --secondary USP45, Magnum, DesertEagle, Anaconda or B93R");
            magnum = val == "Magnum";
        } else if (opt == "--melee") {
            meleeCard = Gurkha;
            for (int i = Lobby::firstBlade; i < Lobby::cardCount; ++i)
                if (val == Lobby::card(i).name)
                    meleeCard = i;
            if (meleeCard == Gurkha && val != "Gurkha")
                throw std::runtime_error("Expected --melee Gurkha, CombatKnife, TigerStripe or Axe");
        } else if (opt == "--primary") {
            extendedCard = -1;
            for (int i = Lobby::firstPrimary; i < Lobby::firstBlade; ++i)
                if (val == Lobby::card(i).name)
                    extendedCard = i;
            if (extendedCard < 0 && val != "M4A1" && val != "CM901" && val != "AK47" && val != "M16" && val != "TRG21" && val != "MP5")
                throw std::runtime_error("Unknown primary weapon " + val);
            trg = val == "TRG21";
            cm901 = val == "CM901";
            mp5 = val == "MP5";
            m16 = val == "M16";
            ak47 = val == "AK47";
            if (ak47 && !std::ifstream("assets/AK47/weapon.bin"))
                throw std::runtime_error("Missing AK47 assets");
        } else if (opt == "--character") {
            for (size_t k = 0; k < families.size(); k++)
                if (val == families[k].key)
                    character = k;
            if (character < 0)
                throw std::runtime_error("Unknown character " + val);
        } else if (opt == "--fly") {
            if (val.empty() || val.size() > 62 || val.front() == '-' || val.back() == '-' ||
                val.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos)
                throw std::runtime_error("Use the Fly app name without .fly.dev");
            server.ip = server.tls = val + ".fly.dev";
        } else if (opt == "--host" || opt == "--connect")
            server.ip = val;
        else if (opt == "--port")
            server.port = val;
        else if (opt == "--room")
            room = val;
        else if (opt == "--name")
            name = val;
        else if (opt == "--width")
            width = std::stoi(val);
        else if (opt == "--height")
            height = std::stoi(val);
        else if (opt == "--capture")
            screen = val;
        else if (opt == "--seconds")
            seconds = std::stof(val);
        else if (opt == "--sensitivity")
            sensitivity = std::stof(val);
        else
            throw std::runtime_error("Unknown option " + opt);
    }
    if (!rotation.empty() && rotation != "all") {
        std::istringstream list(rotation);
        std::string item;
        while (std::getline(list, item, ',')) {
            auto it = std::find_if(arenas.begin(), arenas.end(), [&](const Arena &m) {
                return item == m.code || item == m.slug() || item == std::to_string(m.id);
            });
            if (it == arenas.end() || (bombMode && !it->hasSites()) ||
                std::find(playlist.begin(), playlist.end(), it->id) != playlist.end())
                throw std::runtime_error("Invalid or repeated rotation map " + item);
            playlist.push_back(it->id);
        }
        if (playlist.size() < 2)
            throw std::runtime_error("Map rotation requires at least two maps");
        if (!explicitMap)
            mapId = playlist.front();
    } else if (bombMode && !explicitMap)
        mapId = 4;
    if (bombMode && !arena(mapId).hasSites())
        throw std::runtime_error("No Bomb Mission sites on " + arena(mapId).title);
    if (explicitHost && server.ip.empty())
        throw std::runtime_error("Missing server address");
    server.validate();
    if (check) {
        checkServer(server);
        std::cout << "SA2R4 directory OK" << std::endl;
        std::ofstream("sa2-client.log", std::ios::app) << "SA2R4 directory OK\n";
        return 0;
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER))
        throw std::runtime_error(SDL_GetError());
    if (manual) {
        if (width < 800 || height < 500 || width > 8192 || height > 8192)
            throw std::runtime_error("Window size out of range");
        prefs.width = width;
        prefs.height = height;
        prefs.mode = 1;
    }
    if (maximum) {
        prefs.setMaxGraphics();
        SDL_DisplayMode desktop{};
        if (!manual && !SDL_GetDesktopDisplayMode(0, &desktop)) {
            width = prefs.width = desktop.w;
            height = prefs.height = desktop.h;
            prefs.mode = 0;
        }
    }
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    auto win = SDL_CreateWindow("SA2  /  Warehouse", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!win || !SDL_GL_CreateContext(win))
        throw std::runtime_error(SDL_GetError());
    SDL_SetWindowMinimumSize(win, 800, 500);
    if (!displayMode(win, prefs)) {
        prefs.mode = 1;
        prefs.width = 1280;
        prefs.height = 720;
        displayMode(win, prefs);
    }
    std::cout << "Graphics " << prefs.width << "x" << prefs.height << " mode " << prefs.mode
              << " quality " << prefs.quality << " fps "
              << (prefs.cap() ? std::to_string(prefs.cap()) : "Uncapped") << std::endl;
    SDL_GL_SetSwapInterval(0);
    glClearColor(.05, .06, .07, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    SDL_GL_SwapWindow(win);
    std::cout << "Renderer " << glGetString(GL_RENDERER) << std::endl;
    // Exercise both packaged executables in CI without access to the private game data.
    if (smoke) {
        {
            Canvas canvas;
            Post post;
            FaceProgram face;
            prefs.mode = 0;
            prefs.width = 640;
            prefs.height = 360;
            canvas.begin(win);
            glClearColor(.125f, .5f, .875f, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            post.apply(nullptr, 100);
            canvas.finish();
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Graphics self-test failed");
            capture("sa2-smoke.ppm", canvas.screenW, canvas.screenH);
        }
        SDL_Quit();
        return 0;
    }
    {
        Canvas canvas;
        Sound audio;
        audio.adjust(prefs);
        Hud labels;
        Lobby lobby(win, labels, audio, mapId, character, sensitivity, name, room, server);
        lobby.bomb = bombMode;
        lobby.rotateMaps = !rotation.empty();
        lobby.playlist = playlist;
        if ((extendedCard >= 0 || meleeCard != Gurkha) && !lobby.arsenal)
            throw std::runtime_error("Update game data for additional weapons and melee");
        if (extendedCard >= 0)
            lobby.primary = extendedCard;
        lobby.melee = meleeCard;
        if (pistolCard >= Lobby::firstPistol) {
            if (!audio.extraSidearms)
                throw std::runtime_error("Missing pistol update assets");
            lobby.secondary = pistolCard;
        }
        if (magnum) {
            if (!lobby.magnumAvailable)
                throw std::runtime_error("Missing Magnum game data");
            lobby.secondary = Lobby::magnumCard;
        }
        if (trg) {
            if (!lobby.trgAvailable)
                throw std::runtime_error("Missing TRG21 game data");
            lobby.primary = Lobby::trgCard;
        }
        if (cm901) {
            if (!lobby.cmAvailable)
                throw std::runtime_error("CM901 needs the current game data update");
            lobby.primary = Lobby::cmCard;
        }
        if (mp5) {
            if (!lobby.mp5Available)
                throw std::runtime_error("Missing MP5 game data");
            lobby.primary = Lobby::mp5Card;
        }
        if (m16) {
            if (!lobby.m16Available)
                throw std::runtime_error("Missing M16 game data");
            lobby.primary = Lobby::m16Card;
        }
        if (ak47) {
            if (!lobby.akAvailable)
                throw std::runtime_error("Update the AK47 game data before selecting this weapon");
            lobby.primary = Lobby::akCard;
        }
        std::string error;
        const bool automated = demo || seconds > 0;
        bool quit = false, idleReturn = false;
        std::unique_ptr<RoomSession> resume;
        float played = 0;
        while (!quit && (resume || quick || automated || lobby.run(error, idleReturn)))
            try {
                quick = false;
                idleReturn = false;
                error.clear();
                auto session = std::move(resume);
                auto &level = arena(mapId);
                SDL_SetWindowTitle(win, ("Sudden Attack 2   /   " + level.title).c_str());
                SDL_GL_GetDrawableSize(win, &width, &height);
                glViewport(0, 0, width, height);
                audio.music();
                audio.play("start", .45f);
                Hud ui(level);
                ui.loadingScreen(float(width) / height);
                SDL_GL_SwapWindow(win);
                auto maps = session ? std::vector<int>{} : lobby.roomRotation();
                if (!session)
                    session = std::make_unique<RoomSession>(server);
                Game g(ui, audio, *session, room, name, character, lobby.listedID,
                       lobby.primary, lobby.secondary, lobby.melee, lobby.bomb, maps);
                SDL_SetRelativeMouseMode(demo ? SDL_FALSE : SDL_TRUE);
                bool playing = true, paused = false;
                AttackButtons attacks;
                JumpButton jump;
                MatchMenu popup;
                bool quickTap = false;
                lobby.switchTo(Lobby::Room);
                bool deferCapture = false;
                auto menu = [&](bool open) {
                    if (g.typing)
                        g.chat(false);
                    if (open == paused)
                        return;
                    // Proton synthesizes button-up when restoring relative mode.
                    // Delay capture until the grenade button is actually released.
                    deferCapture = false;
                    int key = prefs.input().keys[Shoot];
                    if (!open && g.grenadePressed && key > mouseKey && key < scrollUp &&
                        prefs.input().down(Shoot))
                        deferCapture = true;
                    popup.finish(lobby);
                    popup.panel = MatchMenu::Main;
                    quickTap = false;
                    paused = open;
                    attacks = {};
                    jump = {};
                    SDL_SetRelativeMouseMode(open || demo || deferCapture ? SDL_FALSE : SDL_TRUE);
                    if (open) {
                        int w, h;
                        SDL_GetWindowSize(win, &w, &h);
                        SDL_WarpMouseInWindow(win, w / 2, h / 2);
                        lobby.viewport(false);
                    }
                };
                auto respond = [&](MatchMenu::Result result) {
                    if (result == MatchMenu::Resume)
                        menu(false);
                    if (result == MatchMenu::Leave) {
                        popup.finish(lobby);
                        playing = false;
                    }
                };
                Uint64 start = SDL_GetPerformanceCounter();
                float last = 0, accum = 0;
                while (playing) {
                    Uint64 before = SDL_GetPerformanceCounter();
                    g.clock = float(before - start) / SDL_GetPerformanceFrequency();
                    float frameTime = g.clock - last;
                    float delta = std::clamp(frameTime, 0.f, .25f);
                    bool activity = false;
                    last = g.clock;
                    SDL_Event ev;
                    while (SDL_PollEvent(&ev)) {
                        if (ev.type == SDL_KEYDOWN || ev.type == SDL_MOUSEBUTTONDOWN ||
                            ev.type == SDL_MOUSEWHEEL ||
                            (ev.type == SDL_MOUSEMOTION && (ev.motion.xrel || ev.motion.yrel)))
                            activity = true;
                        if (ev.type == SDL_QUIT) {
                            playing = false;
                            quit = true;
                        }
                        if (paused) {
                            respond(popup.event(lobby, g, ev));
                            continue;
                        }
                        auto &ctrl = prefs.input();
                        int action = Controls::event(ev);
                        auto bound = [&](Action a) { return action && action == ctrl.keys[a]; };
                        if (!paused && (g.typing ? action == SDL_SCANCODE_RETURN : bound(Chat))) {
                            if (g.typing && messageText(g.typed))
                                g.stream.output += "CQ_Chat " + g.typed + "\n";
                            g.chat(!g.typing);
                            attacks = {};
                            jump = {};
                            continue;
                        }
                        if (g.typing) {
                            if (ev.type == SDL_TEXTINPUT && messageText(g.typed + ev.text.text))
                                g.typed += ev.text.text;
                            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_BACKSPACE &&
                                !g.typed.empty())
                                g.typed.pop_back();
                            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE)
                                g.chat(false);
                            if (ev.type != SDL_WINDOWEVENT)
                                continue;
                        }
                        if (ev.type == SDL_WINDOWEVENT &&
                            ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && !demo)
                            menu(true);
                        if (action && g.radioKey(action))
                            continue;
                        if (action == SDL_SCANCODE_F11) {
                            lobby.toggle();
                            continue;
                        }
                        if (action == SDL_SCANCODE_ESCAPE ||
                            (bound(Replace) && g.replaceSeconds() >= 0)) {
                            menu(true);
                            if (bound(Replace))
                                popup.panel = MatchMenu::Weapons;
                            continue;
                        }
                        if (bound(Use) && !g.self.hp && g.quickDelay >= 0 &&
                            g.self.dead <= autoRespawnDelay - g.quickDelay)
                            quickTap = true;
                        if (bound(Shoot) && g.self.weapon != Gurkha && g.self.hp && !g.self.ammo &&
                            !g.self.reserve && !g.grenadeSelected && !attacks.waitFire) {
                            if (g.self.extended())
                                audio.extendedSound(g.self, "dry");
                            else if (g.self.sniper())
                                audio.play("trg-dry");
                            else if (g.self.weapon == M4A1 && g.self.cm901)
                                audio.play("cm901-dry");
                            else if (g.self.weapon == M4A1 && g.self.mp5)
                                audio.play("mp5-dry");
                            else if (g.self.weapon == USP45)
                                audio.play(g.self.pistol != Pistol::Standard ? std::string(g.self.item().name) + "-dry" : g.self.magnum ? "magnum-dry" : "usp-dry");
                        }
                        if (g.bomb && !g.self.hp && (bound(Shoot) || bound(Special))) {
                            g.spectate(bound(Shoot) ? 1 : -1);
                            attacks = {};
                            continue;
                        }
                        if (bound(Special) && !attacks.waitSpecial)
                            g.aimSight(true, true, 0, true);
                        attacks.press(bound(Shoot), bound(Special));
                        if (bound(Leap) && g.self.hp)
                            jump.press(g.clock);
                        if (bound(GrenadeKey) && g.self.hp && g.grenades.hand(g.id).available)
                            g.grenadeSelected = true;
                        if (bound(Primary))
                            g.choose(M4A1);
                        if (bound(SelectPistol))
                            g.choose(USP45);
                        if (bound(Melee))
                            g.choose(Gurkha);
                        if (bound(Last))
                            g.choose(g.previous);
                        if (bound(Prev) || bound(Next))
                            g.choose((g.selected + (bound(Prev) ? 2 : 1)) % 3);
                        if (bound(Turn))
                            g.yaw = std::remainder(g.yaw + pi, 2 * pi);
                        if (bound(ToggleWalk))
                            g.walking = !g.walking;
                        if (bound(Accel))
                            ctrl.acceleration ^= 1;
                        if (bound(HitInfo))
                            prefs.hitMarker ^= 1;
                        if (bound(Boost))
                            prefs.boost ^= 1;
                        if (bound(BoostUp) || bound(BoostDown))
                            prefs.amplification =
                                std::clamp(prefs.amplification + (bound(BoostUp) ? 1 : -1), 1, 10);
                        if (bound(SensUp) || bound(SensDown)) {
                            ctrl.sensitivity =
                                std::clamp(ctrl.sensitivity + (bound(SensUp) ? 1 : -1), 1, 100);
                            sensitivity = ctrl.speed();
                        }
                        if (ev.type == SDL_MOUSEMOTION && !demo) {
                            float speed = sensitivity;
                            if (g.scope.level)
                                speed /= 1.f + 3.f * g.scope.level; // SA2PlayerInput, sniper mode
                            if (g.precision.amount > 0) {
                                float base = prefs.fov ? 90.f : 85.f;
                                speed *= g.precision.world(base, g.self.cm901) / base;
                            }
                            if (ctrl.acceleration)
                                speed *=
                                    1 +
                                    std::min(1.f,
                                             float(std::hypot(ev.motion.xrel, ev.motion.yrel)) * .017f);
                            g.yaw = std::remainder(g.yaw + ev.motion.xrel * speed, 2 * pi);
                            g.pitch =
                                std::clamp(g.pitch + (ctrl.invert ? 1 : -1) * ev.motion.yrel * speed,
                                           -1.52f, 1.52f);
                        }
                    }
                    if (!g.stream.receive(8192, [&](auto line) { return g.message(line); }) ||
                        g.clock - g.updated > 15)
                        throw std::runtime_error(g.stream.error.empty()
                                                     ? "Server connection closed or timed out"
                                                     : g.stream.error);
                    if (g.nextMap && playing && !quit) {
                        session->id = g.id;
                        session->sight = g.sendSight;
                        session->awards = g.serverAwards;
                        session->impacts = g.serverImpacts;
                        session->grenades = g.grenadeEnabled;
                        mapId = g.nextMap;
                        std::cout << "Changing map to " << arena(mapId).code << std::endl;
                        played += g.started < 0 ? 0 : g.clock - g.started;
                        resume = std::move(session);
                        break;
                    }
                    if (g.bomb && g.id && !g.inBattle && g.clock >= g.rosterAt && g.captain) {
                        g.stream.output += "CQ_RoomCurrent\n";
                        g.rosterAt = g.clock + 1;
                    }
                    g.sound.flushShots(g.world, g.serverImpacts);
                    g.updateAwards();
                    auto &ctrl = prefs.input();
                    attacks.release(ctrl.down(Shoot), ctrl.down(Special));
                    g.aimSight(false, ctrl.down(Special) && !attacks.waitSpecial, delta, !paused && !g.typing);
                    if (!g.self.hp)
                        jump = {};
                    if (!paused && !g.typing) {
                        g.yaw = std::remainder(g.yaw + delta * 2.3f *
                                                           (ctrl.down(LookRight) - ctrl.down(LookLeft)),
                                               2 * pi);
                        g.pitch = std::clamp(g.pitch + delta * 2.3f *
                                                           (ctrl.down(LookUp) - ctrl.down(LookDown)),
                                             -1.52f, 1.52f);
                    }
                    float age = g.started < 0 ? 0 : g.clock - g.started;
                    int keyCount = 0;
                    const auto *held = SDL_GetKeyboardState(&keyCount);
                    activity = activity || SDL_GetMouseState(nullptr, nullptr) ||
                               std::any_of(held, held + keyCount, [](Uint8 key) { return key != 0; });
                    const bool walking = g.started >= 0 && g.inBattle && !g.end && g.self.hp;
                    auto idleAction = g.idle.step(frameTime, walking, activity || (demo && age < 2.1f));
                    if (idleAction == IdleTimer::Speak)
                        g.sound.call(Sound::voice(g.self) + "Stay");
                    if (idleAction == IdleTimer::Leave) {
                        popup.finish(lobby);
                        idleReturn = true;
                        error = "Returned to room due to inactivity";
                        std::cout << error << std::endl;
                        break;
                    }
                    if (g.started >= 0 && g.inBattle)
                        // The server retains at most six inputs and repeats held
                        // movement between packets. Avoid predicting discarded inputs.
                        accum += std::min(delta, 6 * dt);
                    while (accum >= dt) {
                        accum -= dt;
                        int keys = 0;
                        if (!paused && !g.typing) {
                            keys = ctrl.down(MoveForward) * Forward + ctrl.down(MoveBack) * Back +
                                   ctrl.down(MoveLeft) * Left + ctrl.down(MoveRight) * Right +
                                   jump.consume(g.clock, g.world.canJump(g.self)) +
                                   ctrl.down(Crouch) * Duck + (ctrl.down(Slow) || g.walking) * Walk +
                                   ctrl.down(Refill) * Reload +
                                   attacks.consume(g.selected, ctrl.down(Shoot), ctrl.down(Special), g.self.sniper());
                        }
                        if (demo && (g.self.magnum || g.self.pistol != Pistol::Standard) && g.selected != USP45)
                            g.choose(USP45);
                        if (demo && g.self.sniper())
                            keys = age < .5                 ? Forward
                                   : age > .7 && age < .9   ? Alternate
                                   : age > 1 && age < 1.6   ? Fire
                                   : age > 3 && age < 3.3   ? Alternate
                                                            : 0;
                        else if (demo)
                            keys = age < .7                 ? Forward
                                   : age > 1 && age < 1.6   ? Fire
                                   : age > 1.9 && age < 2.1 ? Reload
                                                            : 0;
                        if (!paused && !g.typing) {
                            keys |= g.grenadeSelected ? SelectG400 : (g.selected + 1) << 9;
                            if (quickTap && !g.self.hp)
                                keys |= Respawn;
                            quickTap = false;
                        }
                        if (g.grenadeSelected) {
                            if (paused || g.typing)
                                keys = SelectG400 | (g.grenadePressed ? Fire : 0);
                            else {
                                if (g.grenadePressed && ctrl.down(Shoot))
                                    keys |= Fire;
                                g.grenadePressed = keys & Fire;
                            }
                        }
                        if (deferCapture && !g.grenadePressed) {
                            deferCapture = false;
                            SDL_SetRelativeMouseMode(demo ? SDL_FALSE : SDL_TRUE);
                        }
                        if (g.bomb && !paused && !g.typing && !g.grenadeSelected && ctrl.down(Use))
                            keys |= 16384;
                        if (!g.objective.pause)
                            g.input(g.bomb && !g.self.hp ? 0 : keys);
                    }
                    if (!g.stream.flush())
                        throw std::runtime_error(g.stream.error.empty() ? "Lost connection"
                                                                        : g.stream.error);
                    SDL_GL_GetDrawableSize(win, &width, &height);
                    canvas.begin(win);
                    g.render(canvas.aspect(), delta, !paused && !g.typing && ctrl.down(Score), paused,
                             accum / dt);
                    if (!paused || popup.panel != MatchMenu::Options)
                        g.post.apply(nullptr, prefs.brightness);
                    canvas.finish();
                    if (paused)
                        respond(popup.draw(lobby, g));
                    if (seconds > 0 && played + age >= seconds) {
                        if (!screen.empty())
                            capture(screen, width, height);
                        std::cout << "Final snapshot " << g.tick << " players " << g.pawns.size()
                                  << " ammo " << g.self.ammo << " shots " << g.self.shots << " hp "
                                  << g.self.hp << std::endl;
                        playing = false;
                    }
                    SDL_GL_SwapWindow(win);
                    pace(before);
                }
                if (automated && !resume)
                    break;
            } catch (const std::exception &e) {
                if (automated)
                    throw;
                error = e.what();
                std::cerr << error << std::endl;
            }
    }
    SDL_Quit();
    return 0;
} catch (const std::exception &e) {
    std::cerr << "SA2: " << e.what() << std::endl;
    std::ofstream("sa2-client.log", std::ios::app) << "SA2: " << e.what() << '\n';
#ifdef _WIN32
    bool interactive = true;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--smoke-test" || arg == "--demo" || arg == "--seconds" || arg == "--check-server")
            interactive = false;
    }
    if (interactive)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SA2 client", e.what(), nullptr);
#endif
    return 1;
}
