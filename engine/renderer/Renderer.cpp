#include "engine/renderer/Renderer.hpp"
#include "engine/renderer/Overlays.hpp"
#include <algorithm>

namespace vaelith {
namespace {
void startFrame(){
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB); // post.frag owns gamma correction
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
}
void finishFrame(){
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glBindVertexArray(0);
    glUseProgram(0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER,1,0);
    glBindBufferBase(GL_UNIFORM_BUFFER,0,0);
    for(GLuint unit=0;unit<9;++unit) glBindTextureUnit(unit,0);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glColorMaski(1,GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glDepthFunc(GL_LESS);
}
void pickWrites(bool enabled){
    glColorMaski(1,enabled,enabled,enabled,enabled);
}
}

struct Renderer::Impl {
    gl::ShaderLibrary shaders;
    gl::Resources resources;
    gl::Lighting lighting;
    gl::DrawBuffers buffers;
    gl::Overlays overlays;
    gl::VertexArray fullscreen;
    RenderStats stats;

    void screen(gl::Program& program){
        glBindVertexArray(fullscreen.name);
        program.use();
        glDrawArrays(GL_TRIANGLES,0,3);
        ++stats.draws;
        ++stats.triangles;
    }
    void shadowPass(const gl::DrawList& list){
        if(!lighting.shadow || lighting.cascades<=0) return;
        auto& program=shaders.get().shadow;
        program.use();
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.4f,1.8f);
        for(int i=0;i<lighting.cascades;++i){
            lighting.shadow->bind(i);
            program.set("viewProjection",lighting.cascadeVP[i]);
            buffers.draw(list.shadows,program,stats,true);
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    void scenePass(const gl::Frame& frame,const gl::DrawList& list,const Scene& scene,const View& view,
                   const RenderOptions& options){
        auto& programs=shaders.get();
        const auto vp=view.projection*view.view;
        const auto& g=scene.graphics;
        frame.scene.bind();
        frame.scene.clear(g.sky);
        const auto& skybox=resources.image(g.skybox);
        if(g.toneMapping){
            glDisable(GL_DEPTH_TEST);
            pickWrites(false);
            glBindTextureUnit(0,skybox.texture.name);
            programs.sky.set("sky",g.sky);
            programs.sky.set("inverseViewProjection",glm::inverse(vp));
            programs.sky.set("eye",view.eye);
            programs.sky.set("hasSkybox",int(!g.skybox.empty()));
            screen(programs.sky);
            pickWrites(true);
            glEnable(GL_DEPTH_TEST);
        }
        auto& surface=programs.surface;
        lighting.bind(surface);
        surface.set("viewProjection",vp);
        surface.set("eye",view.eye);
        surface.set("ambient",g.ambient);
        surface.set("skyColor",g.sky);
        const auto forward=-glm::vec3(view.view[0][2],view.view[1][2],view.view[2][2]);
        surface.set("cameraForward",glm::length(forward)>1e-5f?glm::normalize(forward):glm::vec3(0,0,-1));
        surface.set("fogColor",g.fogColor);
        surface.set("fogDensity",g.fogDensity);
        surface.set("fogStart",g.fogStart);
        glBindTextureUnit(6,skybox.texture.name);
        surface.set("hasEnvironment",int(!g.skybox.empty()));
        if(options.wireframe) glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
        buffers.draw(list.opaque,surface,stats);

        // Only opaque objects write depth. The integer ID attachment ignores
        // blending, so the closest drawn transparent surface remains pickable.
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        if(options.grid){
            pickWrites(false);
            glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
            programs.grid.set("viewProjection",vp);
            programs.grid.set("inverseVP",glm::inverse(vp));
            programs.grid.set("eye",view.eye);
            const bool flat=view.projection[3][3]>0.5f && std::abs(view.view[2][2])>0.95f;
            programs.grid.set("xyPlane",int(flat));
            screen(programs.grid);
            pickWrites(true);
            if(options.wireframe) glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
        }
        buffers.draw(list.alpha,surface,stats);
        buffers.draw(list.sprites,surface,stats);
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        pickWrites(false);
        buffers.draw(list.particles,surface,stats);
        pickWrites(true);
        overlays.draw(programs,scene,view,options,list,glm::vec2(frame.scene.width,frame.scene.height),stats);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
    }
    void bloomPass(gl::Frame& frame){
        frame.ensureBloom();
        auto& program=shaders.get().bloom;
        frame.bloom[0]->bind();
        glBindTextureUnit(0,frame.scene.color.name);
        program.set("extract",1);
        screen(program);
        program.set("extract",0);
        for(int i=0;i<2;++i){
            frame.bloom[1-i]->bind();
            glBindTextureUnit(0,frame.bloom[i]->color.name);
            program.set("direction",i==0?glm::vec2(1,0):glm::vec2(0,1));
            screen(program);
        }
    }
    void ssaoPass(gl::Frame& frame,const Graphics& g,const View& view){
        frame.ensureSSAO();
        auto& program=shaders.get().ssao;
        frame.ssao->bind();
        glBindTextureUnit(0,frame.scene.depth.name);
        program.set("inverseProjection",glm::inverse(view.projection));
        program.set("texel",glm::vec2(1.0f/frame.ssao->width,1.0f/frame.ssao->height));
        program.set("radius",g.ssaoRadius);
        program.set("strength",g.ssaoStrength);
        screen(program);
    }
    void postPass(gl::Frame& frame,const Graphics& g,const View& view,Id selected){
        if(g.bloom>0) bloomPass(frame);
        if(g.ssao) ssaoPass(frame,g,view);
        frame.output.bind();
        auto& post=shaders.get().post;
        glBindTextureUnit(0,frame.scene.color.name);
        glBindTextureUnit(1,g.bloom>0?frame.bloom[0]->color.name:0);
        glBindTextureUnit(2,frame.scene.id.name);
        glBindTextureUnit(3,g.ssao&&frame.ssao?frame.ssao->color.name:frame.scene.color.name);
        post.set("selected",gl::splitId(selected));
        post.set("toneMapping",int(g.toneMapping));
        post.set("fxaa",int(g.fxaa));
        post.set("ssaoEnabled",int(g.ssao&&frame.ssao));
        post.set("ssaoStrength",g.ssaoStrength);
        post.set("gamma",g.gamma);
        post.set("exposure",g.exposure);
        post.set("bloom",g.bloom);
        post.set("vignette",std::clamp(g.vignette,0.0f,1.0f));
        screen(post);
    }
};

Renderer::Renderer():impl(std::make_unique<Impl>()){}
Renderer::~Renderer()=default;
void Renderer::setAssets(const fs::path& root){impl->resources.setRoot(root);}
void Renderer::reload(){
    impl->shaders.update(true);
    impl->resources.refresh(true);
}
unsigned Renderer::texture(const std::string& relative){
    return impl->resources.image(relative).texture.name;
}
std::pair<glm::vec3,glm::vec3> Renderer::modelBounds(const std::string& relative){
    const auto& bounds=impl->resources.model(relative).bounds;
    return {bounds.min,bounds.max};
}
std::vector<std::pair<std::string,float>> Renderer::animationClips(const std::string& relative){
    std::vector<std::pair<std::string,float>> result;
    for(const auto& clip:impl->resources.model(relative).skeleton.clips)
        result.emplace_back(clip.name,static_cast<float>(clip.duration));
    return result;
}
RenderStats Renderer::render(RenderTarget& target,const Scene& scene,const View& view,const RenderOptions& options){
    auto& backend=*impl;
    auto& destination=*target.impl;
    backend.stats={};
    backend.shaders.update();
    backend.resources.refresh();
    backend.lighting.prepare(scene,view);
    gl::DrawList list(backend.resources,destination.terrain,backend.lighting,view,options,backend.stats);
    list.gather(scene);
    backend.stats.assets=backend.resources.count();

    startFrame();
    backend.buffers.upload(list);
    destination.timer.begin();
    backend.shadowPass(list);
    backend.scenePass(*destination.frame,list,scene,view,options);
    backend.postPass(*destination.frame,scene.graphics,view,options.selected);
    backend.stats.gpuMs=destination.timer.end();
    finishFrame();
    return backend.stats;
}
}
