#include "engine/ui/Canvas.hpp"
#include "engine/renderer/GlObjects.hpp"
#include "engine/renderer/Program.hpp"
#include <algorithm>
#include <stb_truetype.h>
#include <stdexcept>

namespace vaelith {
namespace {
constexpr int atlasSize = 1024, em = 40;
struct Vertex {
    glm::vec2 position, uv;
    glm::vec4 color;
};
// Decode Latin-1 and replace any unsupported UTF-8 code point once.
std::vector<int> glyphs(const std::string& text) {
    std::vector<int> indices;
    for (size_t i = 0; i < text.size() && indices.size() < 4096; ++i) {
        unsigned c = static_cast<unsigned char>(text[i]);
        if (c == 10) {
            indices.push_back(-1);
            continue;
        }
        if (c >= 128) {
            if ((c == 194 || c == 195) && i + 1 < text.size())
                c = ((c & 31) << 6) | (text[++i] & 63);
            else {
                while (i + 1 < text.size() && (text[i + 1] & 192) == 128)
                    ++i;
                c = '?';
            }
        }
        indices.push_back(int(c < 32 ? '?' : c) - 32);
    }
    return indices;
}
} // namespace
struct Canvas::Impl {
    gl::Program program{"ui.vert", "ui.frag"};
    gl::Texture font;
    gl::VertexArray layout;
    gl::Buffer buffer;
    std::array<stbtt_packedchar, 224> characters{};
    std::vector<Vertex> vertices;

    Impl() {
        auto ttf = readText(resourceRoot() / "fonts/NotoSans-Regular.ttf");
        std::vector<unsigned char> atlas(atlasSize * atlasSize);
        stbtt_pack_context pack{};
        if (!stbtt_PackBegin(&pack, atlas.data(), atlasSize, atlasSize, 0, 1, nullptr))
            throw std::runtime_error("Cannot initialize the game font atlas");
        stbtt_PackSetOversampling(&pack, 2, 2);
        int ok = stbtt_PackFontRange(&pack, reinterpret_cast<const unsigned char*>(ttf.data()), 0,
                                     STBTT_POINT_SIZE(em), 32, int(characters.size()), characters.data());
        stbtt_PackEnd(&pack);
        if (!ok)
            throw std::runtime_error("Could not pack the game font into a 1024 px atlas");
        glTextureStorage2D(font.name, 1, GL_R8, atlasSize, atlasSize);
        glTextureSubImage2D(font.name, 0, 0, 0, atlasSize, atlasSize, GL_RED, GL_UNSIGNED_BYTE, atlas.data());
        glTextureParameteri(font.name, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(font.name, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glVertexArrayVertexBuffer(layout.name, 0, buffer.name, 0, sizeof(Vertex));
        for (unsigned i = 0; i < 3; i++) {
            glEnableVertexArrayAttrib(layout.name, i);
            glVertexArrayAttribBinding(layout.name, i, 0);
            glVertexArrayAttribFormat(layout.name, i, i == 2 ? 4 : 2, GL_FLOAT, GL_FALSE,
                                      i * sizeof(glm::vec2));
        }
    }
    void quad(glm::vec2 a, glm::vec2 b, glm::vec4 color, glm::vec2 uv0 = {0, 0}, glm::vec2 uv1 = {1, 1}) {
        Vertex tl{a, uv0, color}, tr{{b.x, a.y}, {uv1.x, uv0.y}, color}, br{b, uv1, color},
            bl{{a.x, b.y}, {uv0.x, uv1.y}, color};
        vertices.insert(vertices.end(), {tl, tr, br, tl, br, bl});
    }
    void flush(int mode, unsigned texture) {
        if (vertices.empty())
            return;
        program.set("mode", mode);
        glBindTextureUnit(0, texture);
        glNamedBufferData(buffer.name, GLsizeiptr(vertices.size() * sizeof(Vertex)), vertices.data(),
                          GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(vertices.size()));
        vertices.clear();
    }
    void rect(glm::vec2 pos, glm::vec2 size, glm::vec4 color, unsigned image = 0) {
        if (size.x <= 0 || size.y <= 0)
            return;
        quad(pos, pos + size, color);
        program.set("boxSize", size);
        flush(image ? 1 : 0, image);
    }
    void label(const std::string& text, glm::vec2 pos, float size, glm::vec4 color, float centerWidth = 0) {
        float scale = size / em;
        auto indices = glyphs(text);
        if (centerWidth > 0) {
            float width = 0;
            for (int i : indices)
                if (i >= 0)
                    width += characters[i].xadvance * scale;
            pos.x += (centerWidth - width) * 0.5f;
        }
        pos.y += size * 0.85f;
        float x = 0, y = 0;
        for (int i : indices) {
            if (i < 0) {
                x = 0;
                y += 1.35f * em;
                continue;
            }
            stbtt_aligned_quad q;
            stbtt_GetPackedQuad(characters.data(), atlasSize, atlasSize, i, &x, &y, &q, 0);
            quad(pos + glm::vec2(q.x0, q.y0) * scale, pos + glm::vec2(q.x1, q.y1) * scale, color,
                 {q.s0, q.t0}, {q.s1, q.t1});
        }
        flush(2, font.name);
    }
};
Canvas::Canvas() : impl(std::make_unique<Impl>()) {}
Canvas::~Canvas() = default;
std::string Canvas::draw(RenderTarget& target, Renderer& renderer, const Scene& scene, const Input& input,
                         bool paused) {
    std::string action;
    glm::vec2 viewport(target.width(), target.height());
    float scale = std::min({viewport.x / 960, viewport.y / 540, 1.5f});
    target.bindOverlay();
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    impl->program.use();
    impl->program.set("viewport", viewport);
    glBindVertexArray(impl->layout.name);
    for (const auto& [id, e] : scene.entities) {
        if (!e.ui || !e.ui->visible || (e.ui->pauseOnly && !paused))
            continue;
        auto& ui = *e.ui;
        auto pos = viewport * ui.anchor + ui.offset * scale;
        auto size = ui.size * scale;
        auto fontSize = std::clamp(ui.fontSize, 4.f, 256.f) * scale;
        switch (ui.type) {
        case Widget::Image:
            impl->rect(pos, size, ui.color, renderer.texture(ui.image));
            break;
        case Widget::Panel:
            impl->rect(pos, size, ui.color);
            break;
        case Widget::Label:
            impl->label(ui.text, pos, fontSize, ui.color);
            break;
        case Widget::Progress:
            impl->rect(pos, size, {0.11f, 0.12f, 0.18f, 0.92f});
            size.x *= std::clamp(ui.value, 0.f, 1.f);
            impl->rect(pos, size, ui.color);
            break;
        case Widget::Button: {
            bool hover = glm::all(glm::greaterThanEqual(input.mouse, pos)) &&
                         glm::all(glm::lessThan(input.mouse, pos + size));
            auto color = hover ? glm::mix(ui.color, glm::vec4(1), 0.16f) : ui.color;
            impl->rect(pos, size, color);
            impl->label(ui.text, pos + glm::vec2(0, (size.y - fontSize) * 0.5f), fontSize, glm::vec4(1),
                        size.x);
            if (hover && input.clicked[0])
                action = ui.action;
            break;
        }
        }
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return action;
}
} // namespace vaelith
