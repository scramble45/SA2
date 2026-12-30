#pragma once
#include "sprite.hpp"
#include "fractures.hpp"
#include "blast_mesh.hpp"
#include "metal_trails.hpp"
#include <map>

namespace sa {
// The systems in WF01 have one burst at t=0. Keep recent births
// separately for each shooter so sustained fire can eject multiple casings.
class WeaponFX {
    using Key = std::array<float, 7>;
    struct Layer {
        int emitter, sheet, grid;
        float life, turn, spin, delay = 0;
        Vec offset, velocity, acceleration;
        std::array<Key, 13> keys;
        Key at(float age) const {
            float f = std::clamp(age / life, 0.f, 1.f) * 12;
            int a = std::min(11, int(f));
            Key k = keys[a];
            for (size_t i = 0; i < k.size(); ++i)
                k[i] += (f - a) * (keys[a + 1][i] - k[i]);
            return k;
        }
    };
    struct Shot {
        int slot, serial, tick;
        float start;
        bool ak47, m16, trg, mp5, cm901 = false, drawn = false;
        unsigned primary = 0;
    };
    std::map<int, std::vector<Shot>> recent;
    std::map<int, Sprite> sheets;
    static constexpr int systemIDs[] = {21550, 21551, 21557, 21558, 21566, 21567, 21568, 21569,
                                        21564, 21565, 21572, 21573, 21562, 21563, 21560,
                                        21555, 21556, 21570, 21571, 21554, 21506, 21507};
    std::array<std::array<std::vector<Layer>, 8>, std::size(systemIDs)> systems;
    Fractures fractures;
    MetalTrails trails;
    BlastMesh blastMeshes;
    struct Detail {
        BlastMesh::Detail mesh;
        unsigned fragments = 7;
        std::vector<Layer> layers;
    };
    struct Distances {
        float middle, farDistance;
        std::array<std::array<Detail, 8>, 2> levels;
    };
    std::map<std::string, Distances> distances;
    struct Blast {
        Vec pos;
        float start;
        unsigned variant;
        std::string surface;
        Vec normal, right, up;
        std::vector<Fractures::Particle> debris;
        std::vector<MetalTrails::Spark> sparks;
        const Detail *detail;
    };
    std::map<std::string, std::array<std::vector<Layer>, 8>> blasts;
    std::vector<Blast> active;
    static constexpr float boltDelay = .5354f;
    static constexpr Vec cmSockets[3] = {{53.792278f, 0, 5.75f},
                                         {6.307895f, 1.274582f, 6.25f},
                                         {10.043382f, -6.508479f, 12.749999f}};
    Vec mp5Sockets[3]{};
    Vec trgSockets[3] = {{88.578323f, 0, 7}, {9.238319f, 1.055205f, 7.25f},
                         {17.75094f, -8.300469f, 13.75f}};
    Vec sockets[6];
    // Original LOD0 offsets for installations with the earlier WF01 table.
    // AR_M16_Barrel_00 #12 and AR_M16_Upper_00 #13, #14 (L0).
    static constexpr Vec m16Sockets[3] = {{63.499992f, 0, 5.75f},
                                          {8.750841f, 1.274582f, 6.25f},
                                          {10.043382f, -6.508479f, 12.749999f}};
    Vec akSockets[3] = {{52.277901f, 0, 3.5f},
                        {10.502032f, 1.055205f, 5.999999f},
                        {10.043382f, -6.508479f, 12.749999f}};
    Program program;
    GLint tint, alpha, kind, frameBlend, sceneRect, sceneSize;
    GLuint sceneCopy = 0;
    int copyWidth = 0, copyHeight = 0;
    void readLayers(std::istream &in, std::vector<Layer> &layers, bool blast) {
        for (Layer &p : layers) {
            if (blast && (!(in >> p.delay) || !(p.delay >= 0 && p.delay < 3)))
                throw std::runtime_error("Invalid explosion delay");
            if (!(in >> p.emitter >> p.sheet >> p.grid >> p.life >> p.turn >> p.spin >> p.offset >>
                  p.velocity >> p.acceleration) ||
                !(p.life > 0 && p.life <= (blast ? 7 : 2)) ||
                (p.grid != 1 && p.grid != 4 &&
                 !(blast && (p.grid == 2 || p.grid == 6 || p.grid == 8))) ||
                p.sheet < 1 || p.sheet > 22549)
                throw std::runtime_error("Invalid weapon particle");
            for (auto &key : p.keys)
                for (float &x : key)
                    if (!(in >> x) || !(std::abs(x) <= 1.e4f))
                        throw std::runtime_error("Invalid weapon effect curve");
            auto [it, added] = sheets.try_emplace(p.sheet, "weapon-fx/" + std::to_string(p.sheet));
            if (added)
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        }
    }
    void load(std::istream &in) {
        std::string magic;
        int count;
        if (!(in >> magic >> count) || magic != "WF01" || count != 8)
            throw std::runtime_error("Invalid weapon effects header");
        for (Vec &v : sockets)
            if (!(in >> v) || !(v.len() < 100))
                throw std::runtime_error("Invalid effect socket");
        auto readSystem = [&](int type) {
            for (int k = 0; k < 8; ++k) {
                int id, variant, n;
                if (!(in >> id >> variant >> n) || systemIDs[type] != id || variant != k || n < 1 || n > 16)
                    throw std::runtime_error("Invalid firing burst");
                auto &layers = systems[type][k];
                layers.resize(n);
                readLayers(in, layers, false);
            }
        };
        for (int type = 0; type < 8; ++type)
            readSystem(type);
        if (in >> magic) {
            if (magic != "AK47")
                throw std::runtime_error("Unknown weapon socket table");
            for (auto &v : akSockets)
                if (!(in >> v) || !(v.len() < 100))
                    throw std::runtime_error("Invalid AK47 socket");
        }
        if (in >> magic) {
            if (magic != "TRG21")
                throw std::runtime_error("Unknown sniper effects table");
            for (auto &v : trgSockets)
                if (!(in >> v) || !(v.len() < 100))
                    throw std::runtime_error("Invalid TRG21 socket");
            for (int type = 8; type < 12; ++type)
                readSystem(type);
        }
        if (in >> magic) {
            if (magic != "MP5")
                throw std::runtime_error("Unknown SMG effects table");
            for (auto &v : mp5Sockets)
                if (!(in >> v) || !(v.len() < 100))
                    throw std::runtime_error("Invalid MP5 socket");
            readSystem(12);
            readSystem(13);
        }
        if (in >> magic) {
            if (magic != "PistolBig")
                throw std::runtime_error("Unknown pistol effects table");
            readSystem(14);
        }
        if (in >> magic) {
            if (magic != "Primaries")
                throw std::runtime_error("Unknown primary effects table");
            for (size_t type = 15; type < systems.size(); ++type)
                readSystem(type);
        }
        for (std::string surface : {"Stone", "Clay", "Metal", "Wood", "Water", "StagnantWater"}) {
            auto suffix = surface == "Stone" ? "" : "-" + surface;
            std::ifstream grenade("assets/weapon-fx/g400" + suffix + ".txt");
            if (!grenade)
                continue;
            if (!(grenade >> magic >> count) || magic != "G400" || count != 8)
                throw std::runtime_error("Invalid explosion table");
            for (auto &layers : blasts[surface]) {
                if (!(grenade >> count) || count < 1 || count > 128)
                    throw std::runtime_error("Invalid explosion count");
                layers.resize(count);
                readLayers(grenade, layers, true);
            }
        }
        std::ifstream lod("assets/weapon-fx/g400-lods.txt");
        if (lod) {
            int surfaces;
            if (!(lod >> magic >> surfaces >> count) || magic != "GL01" || surfaces != 6 || count != 8)
                throw std::runtime_error("Invalid G400 detail table");
            for (int i = 0; i < surfaces; ++i) {
                std::string name;
                if (!(lod >> name) || !blasts.count(name) || distances.count(name))
                    throw std::runtime_error("Invalid G400 detail surface");
                auto &d = distances[name];
                if (!(lod >> d.middle >> d.farDistance) || !(0 < d.middle && d.middle < d.farDistance && d.farDistance <= 10000))
                    throw std::runtime_error("Invalid G400 distances");
                for (auto &level : d.levels)
                    for (auto &v : level) {
                        auto &mesh = v.mesh;
                        if (!(lod >> v.fragments >> mesh.chips >> mesh.spray >> mesh.ringLife >> count) ||
                            v.fragments > 7 || mesh.chips > 6 || mesh.spray > 7 ||
                            !(mesh.ringLife >= 0 && mesh.ringLife <= 1) || count < 1 || count > 128)
                            throw std::runtime_error("Invalid G400 detail variant");
                        v.layers.resize(count);
                        readLayers(lod, v.layers, true);
                    }
            }
        }
        program.link(R"glsl(
#version 120
varying float illumination;
uniform sampler2D image, scene, smokeMask;
uniform vec3 sceneRect, sceneSize;
uniform vec3 tint;
uniform float alpha;
uniform int kind;
uniform vec3 frameBlend;
void main() {
    vec4 sampleColor = texture2D(image, gl_TexCoord[0].xy);
    if (kind == 9) {
        // M_Stone_SubUV_Mesh_01 uses the mesh UVs and particle vertex color.
        float opacity = clamp(sampleColor.a * alpha, 0.0, 1.0);
        vec3 rgb = sampleColor.rgb * pow(max(.8 * tint, vec3(0)), vec3(1.0 / 2.2));
        gl_FragColor = vec4(rgb * opacity, opacity);
        return;
    }
    if (kind == 7 || kind == 8) {
        // Water ring uses separate color and opacity textures. Spray uses its red channel.
        float mask = kind == 7 ? texture2D(scene, gl_TexCoord[0].xy).r : sampleColor.r;
        float opacity = clamp(pow(mask, 2.2) * alpha, 0.0, 1.0);
        vec3 rgb = sampleColor.rgb * pow(max(tint, vec3(0)), vec3(1.0 / 2.2));
        gl_FragColor = vec4(rgb * opacity, opacity);
        return;
    }
    if (kind == 5 || kind == 6) {
        vec3 base = pow(sampleColor.rgb, vec3(2.2));
        vec3 rgb = (kind == 5 ? base * base : base * illumination) * tint;
        gl_FragColor = vec4(pow(max(rgb, vec3(0)), vec3(1.0 / 2.2)), 1);
        return;
    }
    if (kind == 4) {
        // Env_FX_01.Distortion.M_Normal_01 uses signed XY, smoke RGB and vertex alpha.
        vec2 mask = pow(texture2D(smokeMask, gl_TexCoord[0].xy).rg, vec2(2.2));
        vec2 offset = (sampleColor.rg * 2.0 - 1.0) * mask * (15.0 * alpha);
        offset.y = -offset.y;
        vec2 pixel = clamp(gl_FragCoord.xy - sceneRect.xy + offset, vec2(.5), sceneSize.xy - .5);
        vec2 uv = pixel * vec2(sceneRect.z, sceneSize.z);
        gl_FragColor = vec4(texture2D(scene, uv).rgb, 1.0);
        return;
    }
    if (frameBlend.z > 0.0)
        sampleColor = mix(sampleColor, texture2D(image, gl_TexCoord[0].xy + frameBlend.xy), frameBlend.z);
    vec3 color = pow(max(tint, vec3(0)), vec3(1.0 / 2.2));
    if (kind == 3) sampleColor.r = 1.0 - sampleColor.r;
    if (kind == 1 || kind == 3) {
        float opacity = clamp(alpha * sampleColor.r, 0.0, 1.0);
        gl_FragColor = vec4(color * opacity, opacity);
    } else if (kind == 2) {
        float opacity = clamp(alpha * sampleColor.a, 0.0, 1.0);
        gl_FragColor = vec4(color * sampleColor.rgb * opacity, opacity);
    } else {
        vec3 fire = pow(sampleColor.rgb, vec3(2.2)) * tint * alpha;
        gl_FragColor = vec4(pow(max(fire, vec3(0)), vec3(1.0 / 2.2)), 0);
    }
}
)glsl",
                     R"glsl(
#version 120
varying float illumination;
void main() {
    vec3 normal = normalize(gl_NormalMatrix * gl_Normal);
    illumination = .4 + .6 * max(0., dot(normal, vec3(.0, .8, .6)));
    gl_Position = ftransform();
    gl_TexCoord[0] = gl_MultiTexCoord0;
}
)glsl");
        auto loc = [&](const char *key) { return program.GetUniformLocation(program.program, key); };
        program.UseProgram(program.program);
        program.Uniform1i(loc("image"), 0);
        program.Uniform1i(loc("scene"), 1);
        program.Uniform1i(loc("smokeMask"), 2);
        sceneRect = loc("sceneRect");
        sceneSize = loc("sceneSize");
        frameBlend = loc("frameBlend");
        tint = loc("tint");
        alpha = loc("alpha");
        kind = loc("kind");
        program.UseProgram(0);
    }

    std::vector<Shot> &historyFor(const Pawn &p, float now) {
        if (recent.size() >= 2 * maxPlayers && !recent.count(p.id))
            recent.clear();
        auto &history = recent[p.id];
        history.erase(std::remove_if(history.begin(), history.end(),
                                     [&](const Shot &s) {
                                         return now - s.start >= lifetime(p) || s.slot != p.weapon || s.primary != p.primary ||
                                                s.cm901 != p.cm901 || s.ak47 != p.ak47 || s.mp5 != p.mp5 || s.m16 != p.m16 || s.trg != p.trg || now < s.start;
                                     }),
                      history.end());
        return history;
    }

    bool copyBackground(Vec center, float radius) {
        GLint viewport[4];
        GLfloat projection[16];
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetFloatv(GL_PROJECTION_MATRIX, projection);
        float w = center.z * projection[11] + projection[15];
        if (w <= 0 || !sheets.count(2860))
            return false;
        int origin[2], extent[2];
        for (int i = 0; i < 2; ++i) {
            float scale = .5f * viewport[i + 2] / w;
            float axis = projection[i * 5];
            float pixel = .5f * viewport[i + 2] + scale * (axis * (i ? center.y : center.x) +
                          projection[8 + i] * center.z + projection[12 + i]);
            float pad = std::abs(scale * axis) * radius + 32;
            float limit = float(viewport[i + 2]);
            int lo = int(std::clamp(pixel - pad, 0.f, limit));
            int hi = int(std::ceil(std::clamp(pixel + pad, 0.f, limit)));
            if (hi <= lo)
                return false;
            origin[i] = viewport[i] + lo;
            extent[i] = hi - lo;
        }
        program.ActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, sheets.at(2860).tex);
        program.ActiveTexture(GL_TEXTURE1);
        if (!sceneCopy)
            glGenTextures(1, &sceneCopy);
        glBindTexture(GL_TEXTURE_2D, sceneCopy);
        if (copyWidth < extent[0] || copyHeight < extent[1]) {
            copyWidth = std::max(copyWidth, ((extent[0] + 127) / 128) * 128);
            copyHeight = std::max(copyHeight, ((extent[1] + 127) / 128) * 128);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, copyWidth, copyHeight, 0, GL_RGBA, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, origin[0], origin[1], extent[0], extent[1]);
        program.Uniform3f(sceneRect, origin[0], origin[1], 1.f / copyWidth);
        program.Uniform3f(sceneSize, extent[0], extent[1], 1.f / copyHeight);
        program.ActiveTexture(GL_TEXTURE0);
        return true;
    }

    void billboard(const Layer &layer, Vec center, float age, float scale, int mode) {
        if (center.z >= 0)
            return;
        auto k = layer.at(age);
        if (k[5] <= 0)
            return;
        if (layer.sheet == 2786) {
            if (prefs.effect >= 2 || !copyBackground(center, .5f * scale * std::hypot(k[0], k[1])))
                return;
            mode = 4;
        }
        const auto &image = sheets.at(layer.sheet);
        glBindTexture(GL_TEXTURE_2D, image.tex);
        program.Uniform3f(tint, k[2], k[3], k[4]);
        program.Uniform1f(alpha, k[5]);
        program.Uniform1i(kind, mode);
        float angle = layer.turn + layer.spin * age;
        float c = std::cos(angle), s = std::sin(angle);
        int rows = layer.sheet == 2915 ? 1 : layer.grid >= 6 ? 4 : layer.grid;
        int cell = std::clamp(int(k[6]), 0, layer.grid * rows - 1);
        int next = std::min(cell + 1, layer.grid * rows - 1);
        program.Uniform3f(frameBlend, float(next % layer.grid - cell % layer.grid) / layer.grid,
                          float(next / layer.grid - cell / layer.grid) / rows,
                          layer.grid >= 6 ? k[6] - cell : 0.f);
        glBegin(GL_QUADS);
        auto corner = [&](float u, float v) {
            float a = (u - .5f) * k[0] * scale, b = (.5f - v) * k[1] * scale;
            glTexCoord2f((cell % layer.grid + .005f + .99f * u) / layer.grid,
                         (cell / layer.grid + .005f + .99f * v) / rows);
            glVertex3f(center.x + c * a - s * b, center.y + s * a + c * b, center.z);
        };
        corner(0, 0);
        corner(0, 1);
        corner(1, 1);
        corner(1, 0);
        glEnd();
    }

  public:
    int blastLevel(const std::string &surface, float distance) const {
        auto it = distances.find(surface);
        if (it == distances.end())
            return 0;
        return int(distance >= it->second.middle) + int(distance >= it->second.farDistance);
    }
    void explode(Vec pos, float now, unsigned seed, std::string surface = "Stone",
                 Vec normal = {0, 0, 1}, float distance = 0) {
        if (surface == "StagWater")
            surface = "StagnantWater";
        if (!blasts.count(surface))
            surface = "Stone";
        if (!blasts.count(surface))
            return;
        if (active.size() >= 32)
            active.erase(active.begin());
        // UE rotator with local X along the impact normal and zero roll.
        Vec right =
            std::hypot(normal.x, normal.y) > .0001f ? Vec{-normal.y, normal.x, 0}.unit() : Vec{0, 1, 0};
        Vec up = cross(normal, right);
        // Lock the emitter set at spawn so camera movement cannot restart an active burst.
        int tier = blastLevel(surface, distance);
        const Detail *detail = tier ? &distances.at(surface).levels[tier - 1][seed % 8] : nullptr;
        active.push_back({pos, now, seed % 8, surface, normal, right, up, {}, {}, detail});
        if (!detail || detail->fragments) {
            auto &debris = active.back().debris;
            debris = fractures.spawn(surface, seed % 8, pos, normal, right, up);
            if (detail && debris.size() > detail->fragments)
                debris.resize(detail->fragments);
        }
        if (surface == "Metal" && prefs.effect < 2) {
            const auto &sources = trails.variants[seed % 8];
            auto &sparks = active.back().sparks;
            auto rotate = [&](Vec v) { return normal * v.x + right * v.y + up * v.z; };
            for (const auto &layer : detail ? detail->layers : blasts.at(surface)[seed % 8]) {
                if (layer.emitter != 21189 || sparks.size() >= sources.size())
                    continue;
                const auto &source = sources[sparks.size()];
                auto &spark = sparks.emplace_back();
                spark.body.life = layer.life;
                spark.body.pos = pos + rotate(source.offset);
                spark.body.velocity = rotate(layer.velocity);
                spark.body.acceleration = layer.acceleration;
                spark.body.hits = source.hits;
                spark.body.damping = source.damping;
                spark.size = source.size;
                spark.duration = source.duration;
                spark.path.push_back({spark.body.pos, 0});
            }
        }
    }
    void drawExplosions(float now, const Receiver *level = nullptr) {
        active.erase(
            std::remove_if(active.begin(), active.end(),
                           [now](const Blast &b) { return now < b.start || now - b.start >= 8; }),
            active.end());
        if (active.empty())
            return;
        GLfloat m[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, m);
        glPushAttrib(GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT |
                     GL_COLOR_BUFFER_BIT);
        glDisable(GL_LIGHTING);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
        program.UseProgram(program.program);
        for (auto &blast : active)
            fractures.draw(blast.debris, blast.surface, now - blast.start, level, program, kind, tint);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (const auto &blast : active)
            blastMeshes.draw(blast.surface, blast.variant, now - blast.start, blast.pos, blast.normal,
                             blast.right, blast.up, program, kind, tint, alpha,
                             blast.detail ? blast.detail->mesh : BlastMesh::Detail{});
        for (auto &blast : active) {
            for (auto &spark : blast.sparks)
                spark.advance(now - blast.start, trails.spacing, level);
            trails.draw(blast.sparks, now - blast.start, now, m);
        }
        program.UseProgram(program.program);
        glPushMatrix();
        glLoadIdentity();
        for (const auto &blast : active) {
            size_t sparkIndex = 0;
            const auto &layers = blast.detail ? blast.detail->layers : blasts.at(blast.surface)[blast.variant];
            for (const auto &layer : layers) {
                size_t source = layer.emitter == 21189 ? sparkIndex++ : 0;
                float age = now - blast.start - layer.delay;
                if (age < 0 || age >= layer.life || (prefs.effect >= 2 && layer.delay > .6f))
                    continue;
                Vec q = layer.offset + layer.velocity * age + layer.acceleration * (.5f * age * age);
                Vec v = blast.pos + blast.normal * q.x + blast.right * q.y + blast.up * q.z;
                if (layer.emitter == 21189 && !blast.sparks.empty()) {
                    if (source >= blast.sparks.size())
                        continue;
                    const auto &spark = blast.sparks[source];
                    if (!spark.alive)
                        continue;
                    v = spark.head(age);
                }
                Vec center{m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12],
                           m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13],
                           m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14]};
                int sheet = layer.sheet;
                int mode = 0;
                switch (sheet) {
                case 2888:
                case 2896:
                case 2908:
                case 2915:
                    mode = 2;
                    break;
                case 2789:
                case 2792:
                case 2861:
                case 2864:
                case 2916:
                case 2920:
                case 2929:
                    mode = 1;
                    break;
                case 2925: // Spray uses a white background mask.
                    mode = 3;
                    break;
                }
                billboard(layer, center, age, 1, mode);
            }
        }
        program.UseProgram(0);
        glPopMatrix();
        glPopAttrib();
    }
    void forget(int id) { recent.erase(id); }
    // Record at snapshot receipt, even if several snapshots drain before a draw.
    // Keep the newest flash immediate. Use server time to separate older shots
    // delivered in the same frame and weapon cadence for missing serials.
    void record(const Pawn &p, float start, int tick, int count) {
        if (!installed() || p.weapon == Gurkha || !p.hp || p.draw || count <= 0)
            return;
        auto &history = historyFor(p, start);
        if (!history.empty() && history.back().serial == p.shots)
            return;
        if (!history.empty() && (history.back().serial > p.shots || tick < history.back().tick))
            history.clear();
        count = std::min(count, 12);
        if (!history.empty())
            count = std::min(count, p.shots - history.back().serial);
        float spacing = p.item().interval;
        if (!history.empty() && tick >= 0 && history.back().tick >= 0) {
            float gap = (float(tick) - history.back().tick) * dt;
            float shift =
                history.back().start - (start - (count == 1 ? gap : std::max(gap, count * spacing)));
            if (shift > 0)
                for (auto &shot : history)
                    if (!shot.drawn)
                        shot.start -= shift;
        }
        for (int i = count - 1; i >= 0; --i) {
            if (i * spacing >= lifetime(p))
                continue;
            if (history.size() >= 12)
                history.erase(history.begin());
            history.push_back({p.weapon, p.shots - i, tick, start - i * spacing, p.ak47, p.m16,
                               p.trg, p.mp5, p.cm901, false, p.primary});
        }
    }
    ~WeaponFX() { glDeleteTextures(1, &sceneCopy); }
    WeaponFX() {
        std::ifstream input("assets/weapon-fx/bursts.txt");
        if (input)
            load(input);
    }
    // Original L0 muzzle, casing and light sockets in receiver space.
    // Delays are the fire clip's ShellEject notification on the weapon clock.
    struct PrimarySockets {
        Vec muzzle, casing, light;
        float delay;
    };
    static constexpr PrimarySockets primarySockets[] = {
        {{61, 0, 4}, {10.502f, 1.0552f, 6}, {10.0434f, -6.5085f, 12.75f}, 0},
        {{87.25f, 0, 4}, {12.2237f, .5946f, 5.4448f}, {14.0943f, -9.0343f, 18.5f}, 0},
        {{36.7052f, 0, 4.5f}, {-16.7183f, 2.1082f, 5}, {8.3425f, -7.6231f, 11}, 0},
        {{40, 0, 9.5f}, {-20.251f, 0, 2.25f}, {9.5063f, -7.2795f, 17.75f}, .356657f},
        {{53.5f, 0, 8.25f}, {7.3819f, 4.0452f, 9}, {14.46f, -10.6577f, 13}, 0},
        {{72.2513f, 0, 6.25f}, {13.0261f, .7577f, 6.75f}, {13.9647f, -8.7854f, 14.75f}, .446642f},
        {{21.5036f, 0, 3.75f}, {-19.8417f, 0, -5}, {11.0922f, -10.1463f, 15.75f}, 0},
        {{80.2718f, 0, 6.5f}, {7.0213f, .3067f, 8}, {3.4691f, -12.3911f, 16.5f}, 0},
        {{78.75f, 0, 6}, {7.7355f, 2.0561f, 6.25f}, {11.25f, -8.9059f, 13.5f}, .52038f},
        {{63.4778f, 0, 8}, {9.1813f, 1.1353f, 5.25f}, {11.2601f, -9.1463f, 10.75f}, 0},
        {{18.0156f, 0, 5.75f}, {}, {18.0156f, 0, 5.75f}, 0}};
    static_assert(std::size(primarySockets) == std::size(primaries));
    static float ejectDelay(const Pawn &p) {
        if (p.weapon != M4A1)
            return 0;
        return p.primary ? primarySockets[p.primary - 1].delay : p.trg ? boltDelay : 0;
    }
    static float lifetime(const Pawn &p) {
        // The local shotgun casing and the launcher backblast both last up to two seconds.
        bool extended = p.pump() || (p.weapon == M4A1 && p.actionType() == FireAction::Launcher);
        return (extended ? 2 : 1) + ejectDelay(p);
    }
    int effectType(const Pawn &p, bool first, bool shell) const {
        if (p.weapon == USP45 && !shell)
            return pistolFlash(p, first);
        if (p.weapon == M4A1 && p.primary && !systems[15][0].empty()) {
            if (p.pump())
                return 15 + 2 * shell + !first;
            // M249 uses the standard AR flash for other players and AR casings in both views.
            if (p.primary == 5 && first && !shell)
                return 19;
            if (p.actionType() == FireAction::Launcher)
                return 20 + !first;
        }
        if (p.movementGroup() == 4)
            return (shell ? 6 : 12) + !first;
        if (p.sniper() && sniperEffects())
            return 8 + 2 * shell + !first;
        return (shell ? 4 : 0) + 2 * p.weapon + !first;
    }
    int pistolFlash(const Pawn &p, bool first) const {
        // Attachment templates differ from the local B93R archetype.
        bool big = p.magnum || p.pistol == Pistol::DesertEagle || p.pistol == Pistol::Anaconda ||
                   (!first && p.pistol == Pistol::B93R);
        return big && !systems[14][0].empty() ? 14 : 2 + !first;
    }
    bool sniperEffects() const { return !systems[8][0].empty(); }
    bool installed() const { return !sheets.empty(); }
    // L0 muzzle, shell and light sockets from Pistol_Deagle, Anaconda and M93R.
    static constexpr Vec pistolSockets[3][3] = {
        {{19.467051f, .128010f, 4.498396f}, {2.148114f, 1.573256f, 4.768735f}, {1.974002f, -6.72631f, 9.249994f}},
        {{24.987488f, 0, 6.5f}, {}, {3.007255f, -4.248797f, 13}},
        {{18.566616f, 0, 5.25f}, {-.869858f, 1.235864f, 5.25f}, {0, -4.756424f, 8.5f}}};
    Vec socket(int slot, bool shell, bool ak47 = false, bool m16 = false, bool trg = false,
               bool magnum = false, bool mp5 = false, Pistol pistol = Pistol::Standard, bool cm901 = false,
               unsigned primary = 0) const {
        if (slot == M4A1 && primary) {
            const auto &part = primarySockets[primary - 1];
            return shell ? part.casing : part.muzzle;
        }
        if (slot == USP45 && pistol != Pistol::Standard)
            return pistolSockets[unsigned(pistol) - 1][shell];
        // Pistol_Magnum L0, exports 4 and 5. No shell ejection during firing.
        if (slot == USP45 && magnum)
            return {33.008484f, 0, 7.75f};
        if (cm901 && slot == M4A1)
            return cmSockets[shell];
        if (trg && slot == M4A1)
            return trgSockets[shell];
        if (mp5 && slot == M4A1)
            return mp5Sockets[shell];
        if (m16 && slot == M4A1)
            return m16Sockets[shell];
        return ak47 && slot == M4A1 ? akSockets[shell] : sockets[slot * 2 + shell];
    }
    // The supplied MuzzleFlashLightArchetypes share the same TimeShift.
    bool illuminate(const Pawn &p, float age) const {
        if (!installed() || p.weapon == Gurkha || !prefs.flash || prefs.lighting > 1 ||
            prefs.effect > 1 || age < 0 || age >= .1f || p.draw > 0)
            return false;
        auto v = p.weapon == M4A1 && p.primary ? primarySockets[p.primary - 1].light
               : p.weapon == USP45 && p.pistol != Pistol::Standard ? pistolSockets[unsigned(p.pistol) - 1][2]
               : p.weapon == USP45 && p.magnum ? Vec{2.44299f, -6.042855f, 13.5f} : p.cm901 && p.weapon == M4A1 ? cmSockets[2] : p.sniper() ? trgSockets[2] : p.mp5 && p.weapon == M4A1 ? mp5Sockets[2] : p.m16 && p.weapon == M4A1 ? m16Sockets[2] : p.ak47 && p.weapon == M4A1 ? akSockets[2] : sockets[4 + p.weapon];
        float k = age / .1f, radius = 200 - 20 * k;
        float brightness = .5f + .5f * k;
        GLfloat color[] = {brightness, brightness, brightness * (1 - k * 33 / 255), 1};
        GLfloat center[] = {v.x, v.y, v.z, 1};
        glEnable(GL_LIGHT1);
        glLightfv(GL_LIGHT1, GL_POSITION, center);
        glLightfv(GL_LIGHT1, GL_DIFFUSE, color);
        glLightf(GL_LIGHT1, GL_QUADRATIC_ATTENUATION, 4 / (radius * radius));
        return true;
    }
    // Called in weapon coordinates. Billboards use the current camera's
    // projection, including the independent first-person view and left hand.
    void draw(const Pawn &p, float now, float shotAge, bool first, float aim = 0) {
        if (!installed() || !p.hp || p.weapon == Gurkha || shotAge < 0 || shotAge >= lifetime(p) ||
            (!prefs.flash && !prefs.shell))
            return;
        // Standalone previews have no network snapshots.
        auto &history = historyFor(p, now);
        if (!p.draw && (history.empty() || history.back().serial != p.shots))
            record(p, now - shotAge, -1, 1);
        if (history.empty())
            return;
        GLfloat m[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, m);
        const Vec x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]}, z{m[8], m[9], m[10]},
            origin{m[12], m[13], m[14]};
        const float scale = x.len();
        glPushAttrib(GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT |
                     GL_COLOR_BUFFER_BIT);
        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glPushMatrix();
        glLoadIdentity();
        program.UseProgram(program.program);
        for (auto &shot : history) {
            shot.drawn = true;
            for (bool shell : {false, true}) {
                if (shell ? (!prefs.shell || (p.weapon == USP45 && (p.magnum || p.pistol == Pistol::Anaconda))) : !prefs.flash)
                    continue;
                if (shell && shot.slot == M4A1 && p.actionType() == FireAction::Launcher)
                    continue;
                float age = now - shot.start - (shell ? ejectDelay(p) : 0);
                if (age < 0)
                    continue;
                int type = effectType(p, first, shell);
                for (auto &layer : systems[type][unsigned(shot.serial) % 8]) {
                    bool smoke = layer.sheet == 2860 || layer.sheet == 2907;
                    if (age >= layer.life || (smoke && prefs.effect >= 2) ||
                        (prefs.effect == 3 && !shell && layer.sheet != 2823 && layer.sheet != 2890))
                        continue;
                    Vec local = socket(shot.slot, shell, shot.ak47, shot.m16, shot.trg, p.magnum, shot.mp5,
                                       p.pistol, shot.cm901, shot.primary) + layer.offset +
                                layer.velocity * age + layer.acceleration * (.5f * age * age);
                    Vec center = origin + x * local.x + y * local.y + z * local.z;
                    // Compensate for the narrower sight projection so the
                    // first-person flash doesn't fill the reflex window.
                    float size = scale;
                    if (first && shot.cm901 && !shell && shot.slot == M4A1)
                        size *= 1 - .69f * aim;
                    billboard(layer, center, age, size, shell ? 2 : smoke ? 1 : 0);
                }
            }
        }
        program.UseProgram(0);
        glPopMatrix();
        glPopAttrib();
    }
};
} // namespace sa
