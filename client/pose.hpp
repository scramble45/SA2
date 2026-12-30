#pragma once
#include "ragdoll.hpp"
#include <map>

namespace sa {
// Shared by the lobby and in-match animations. The final matrix is the
// WeaponPoint socket. Only the preceding skeleton can influence body vertices.
struct PoseBank {
    using Matrix = std::array<float, 12>;
    using Matrices = std::vector<Matrix>;
    struct Clip {
        int count;
        float seconds;
        Matrices rows;
    };
    std::map<std::string, Clip> clips;
    std::vector<Rig::Skin> vertices;
    size_t bones = 0;
    std::vector<Vec> pivots; // Movement banks supply bind pivots. Socket pivot is zero.

    static void readBytes(std::istream &file, void *data, size_t size) {
        if (!file.read(static_cast<char *>(data), size))
            throw std::runtime_error("Truncated character pose");
    }
    void readPoses(std::istream &file, size_t count, unsigned expected) {
        uint32_t h[4];
        readBytes(file, h, sizeof h);
        // HIT1 contains the same animation matrices without the render mesh.
        if (h[0] != (count ? 0x31455350u : 0x31544948u) || h[1] != count ||
            count > 300000 || h[2] < 2 || h[2] > 257 ||
            h[3] != expected)
            throw std::runtime_error("Invalid character skeleton");
        bones = h[2];
        pivots.assign(bones, Vec{});
        vertices.resize(count);
        if (count)
            readBytes(file, vertices.data(), count * sizeof(Rig::Skin));
        for (auto &v : vertices) {
            float total = 0;
            for (int j = 0; j < 4; j++) {
                if (v.joint[j] >= bones - 1 || !(v.weight[j] >= 0) ||
                    (j > 0 && v.weight[j] > 0 && v.weight[j - 1] == 0))
                    throw std::runtime_error("Invalid character influence");
                total += v.weight[j];
            }
            if (!(std::abs(total - 1) < .001f && v.rest.len() < 10000))
                throw std::runtime_error("Invalid character binding");
        }
        clips.clear();
        size_t bytes = 0;
        for (unsigned i = 0; i < expected; i++) {
            char name[17]{};
            readBytes(file, name, 16);
            if (!name[0] || clips.count(name))
                throw std::runtime_error("Invalid character clip name");
            auto &clip = clips[name];
            readBytes(file, &clip.count, 4);
            readBytes(file, &clip.seconds, 4);
            if (clip.count < 2 || clip.count > 1600 || !(clip.seconds > 0 && clip.seconds < 90))
                throw std::runtime_error("Invalid character clip timing");
            const size_t rows = size_t(clip.count) * bones;
            bytes += rows * sizeof(Matrix);
            if (bytes > 48 * 1024 * 1024)
                throw std::runtime_error("Oversized character clip set");
            clip.rows.resize(rows);
            readBytes(file, clip.rows.data(), rows * sizeof(Matrix));
            for (const auto &matrix : clip.rows)
                for (float value : matrix)
                    if (!std::isfinite(value))
                        throw std::runtime_error("Invalid character transform");
        }
        if (file.peek() != EOF)
            throw std::runtime_error("Unexpected character pose data");
    }
    // UE3 LerpQuat takes the shorter arc. Work in the relative frame so
    // mirrored skin matrices and right-handed attachments use the same math.
    static Matrix interpolate(const Matrix &a, const Matrix &b, float t, Vec pivot = {}) {
        if (t <= 0)
            return a;
        if (t >= 1)
            return b;
        float r[3][3]; // B * transpose(A)
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                r[i][j] =
                    b[4 * i] * a[4 * j] + b[4 * i + 1] * a[4 * j + 1] + b[4 * i + 2] * a[4 * j + 2];
        Segment q;
        float trace = r[0][0] + r[1][1] + r[2][2];
        if (trace > 0) {
            q.w = .5f * std::sqrt(1 + trace);
            q.axis = Vec{r[2][1] - r[1][2], r[0][2] - r[2][0], r[1][0] - r[0][1]} * (.25f / q.w);
        } else {
            // Near a half turn, recover the largest axis component first.
            int i = r[0][0] > r[1][1] ? 0 : 1;
            if (r[2][2] > r[i][i])
                i = 2;
            int j = (i + 1) % 3, k = (i + 2) % 3;
            float v[3];
            v[i] = .5f * std::sqrt(1 + 2 * r[i][i] - trace);
            float scale = .25f / v[i];
            v[j] = (r[i][j] + r[j][i]) * scale;
            v[k] = (r[i][k] + r[k][i]) * scale;
            q.axis = {v[0], v[1], v[2]};
            q.w = (r[k][j] - r[j][k]) * scale;
        }
        q.axis = q.axis * (q.w < 0 ? -t : t);
        q.w = 1 - t + std::abs(q.w) * t;
        float inv = 1 / std::sqrt(q.axis.dot(q.axis) + q.w * q.w);
        q.axis = q.axis * inv;
        q.w *= inv;
        Matrix out{};
        for (int j = 0; j < 3; ++j) {
            Vec axis = q.rotate({a[j], a[j + 4], a[j + 8]});
            out[j] = axis.x;
            out[j + 4] = axis.y;
            out[j + 8] = axis.z;
        }
        Vec center = transform(a, pivot) * (1 - t) + transform(b, pivot) * t;
        Vec offset = center - transform(out, pivot, 0);
        out[3] = offset.x;
        out[7] = offset.y;
        out[11] = offset.z;
        return out;
    }
    void sample(const Clip &clip, float phase, Matrices &out, bool loop = false) const {
        // Movement clips have a final stride interval from the last key back
        // to the first. The lobby tracks contain an explicit end key.
        const int intervals = loop ? clip.count : clip.count - 1;
        const float frame = std::clamp(phase, 0.f, 1.f) * intervals;
        const int a = std::min(intervals - 1, int(frame));
        const int b = (a + 1) % clip.count;
        const float k = frame - a;
        out.resize(bones);
        for (size_t i = 0; i < bones; i++) {
            const auto &first = clip.rows[a * bones + i], &last = clip.rows[b * bones + i];
            out[i] = interpolate(first, last, k, pivots[i]);
        }
    }
    static Vec transform(const Matrix &m, Vec p, float w = 1) {
        return {m[0] * p.x + m[1] * p.y + m[2] * p.z + w * m[3],
                m[4] * p.x + m[5] * p.y + m[6] * p.z + w * m[7],
                m[8] * p.x + m[9] * p.y + m[10] * p.z + w * m[11]};
    }
    Vec skin(const Matrices &pose, size_t index) const {
        const auto &v = vertices[index];
        Vec p{};
        for (int j = 0; j < 4 && v.weight[j] > 0; j++)
            p = p + transform(pose[v.joint[j]], v.rest) * v.weight[j];
        return p;
    }
};
} // namespace sa
