#pragma once
#include "engine/renderer/GlObjects.hpp"
#include "engine/renderer/Renderer.hpp"
#include "engine/renderer/TerrainMeshes.hpp"
#include <array>

namespace vaelith::gl {
struct ColorBuffer {
    Framebuffer framebuffer;
    Texture color;
    int width=0,height=0;
    ColorBuffer(int width,int height,GLenum format=GL_RGBA16F);
    void bind() const;
};
struct SceneBuffer:ColorBuffer {
    Texture id,depth;
    SceneBuffer(int width,int height);
    void clear(glm::vec3 sky) const;
};
struct ShadowBuffer {
    Framebuffer framebuffer;
    Texture depth; // GL_TEXTURE_2D_ARRAY depth layers, one per cascade
    int resolution=0,cascades=1;
    ShadowBuffer(int size,int cascadeCount=1);
    void bind(int cascade=0) const;
};
struct Frame {
    SceneBuffer scene;
    ColorBuffer output;
    std::unique_ptr<ColorBuffer> bloom[2];
    std::unique_ptr<ColorBuffer> ssao;
    Frame(int width,int height);
    void ensureBloom();
    void ensureSSAO();
};
// GPU queries are consumed a few frames later, never using a blocking read on
// an unfinished frame. Timers belong to targets so Scene and Game stay distinct.
class FrameTimer {
public:
    FrameTimer();
    ~FrameTimer();
    FrameTimer(const FrameTimer&)=delete;
    FrameTimer& operator=(const FrameTimer&)=delete;
    void begin();
    double end();
private:
    std::array<GLuint,4> queries{};
    std::array<bool,4> pending{};
    unsigned index=0;
    bool running=false;
    double latest=0;
};
}
namespace vaelith {
struct RenderTarget::Impl {
    std::unique_ptr<gl::Frame> frame;
    gl::FrameTimer timer;
    gl::TerrainMeshes terrain;
};
}
