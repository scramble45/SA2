#pragma once
#include "render.hpp"
#include <cstdint>
namespace sa {
inline void readBytes(std::istream &in, void *data, size_t n) {
    if (!in.read((char *)data, n))
        throw std::runtime_error("Truncated game data, rebuild assets");
}
inline GLuint texture(int w, int h, GLenum fmt, const void *data) {
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
    using Gen = void(APIENTRY *)(GLenum);
    static auto generate = (Gen)SDL_GL_GetProcAddress("glGenerateMipmap");
    if (generate)
        generate(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    generate ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return id;
}
struct Vertex {
    Vec pos, norm;
    float u, v;
};
static_assert(sizeof(Vertex) == 32);
// WH02 world-space vertex with both diffuse and lightmap texture coordinates.
struct LevelVertex {
    Vec position, normal;
    float uv[4];
    static uint32_t checksum(const std::vector<LevelVertex> &data) {
        // Adler-32 over the original packed section, including normals and UVs.
        uint32_t a = 1, b = 0;
        auto bytes = reinterpret_cast<const unsigned char *>(data.data());
        for (size_t i = 0; i < data.size() * sizeof(LevelVertex); ++i) {
            a = (a + bytes[i]) % 65521;
            b = (b + a) % 65521;
        }
        return (b << 16) | a;
    }
};
static_assert(sizeof(LevelVertex) == 40);
struct Sprite {
    int w, h;
    GLuint tex;
    explicit Sprite(std::string name) {
        std::ifstream in("assets/" + name + ".rgba", std::ios::binary);
        readBytes(in, &w, 4);
        readBytes(in, &h, 4);
        if (w < 1 || w > 4096 || h < 1 || h > 4096)
            throw std::runtime_error("Invalid sprite " + name);
        std::vector<unsigned char> pixels(w * h * 4);
        readBytes(in, pixels.data(), pixels.size());
        tex = texture(w, h, GL_RGBA, pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    Sprite(const Sprite &) = delete;
    ~Sprite() { glDeleteTextures(1, &tex); }
    void draw(float x, float y, float alpha = 1) const { fit(x, y, w, h, alpha); }
    void fit(float x, float y, float w, float h, float alpha = 1, int tint = 0xffffff) const {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex);
        glColor4f(((tint >> 16) & 255) / 255.f, ((tint >> 8) & 255) / 255.f, (tint & 255) / 255.f,
                  alpha);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0);
        glVertex2f(x, y);
        glTexCoord2f(1, 0);
        glVertex2f(x + w, y);
        glTexCoord2f(1, 1);
        glVertex2f(x + w, y + h);
        glTexCoord2f(0, 1);
        glVertex2f(x, y + h);
        glEnd();
        glDisable(GL_TEXTURE_2D);
    }
};
} // namespace sa
