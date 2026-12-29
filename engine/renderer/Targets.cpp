#include "engine/renderer/Targets.hpp"
#include <algorithm>
#include <stdexcept>

namespace vaelith::gl {
namespace {
void requireComplete(GLuint fbo,const char* label){
    const GLenum status=glCheckNamedFramebufferStatus(fbo,GL_FRAMEBUFFER);
    if(status!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error(std::string("OpenGL framebuffer incomplete: ")+label+" (status "+
            std::to_string(status)+"). Try a smaller viewport or lower shadow quality.");
}
void allocate(GLuint texture,GLenum format,int width,int height,GLint filter){
    glTextureStorage2D(texture,1,format,width,height);
    glTextureParameteri(texture,GL_TEXTURE_MIN_FILTER,filter);
    glTextureParameteri(texture,GL_TEXTURE_MAG_FILTER,filter);
    glTextureParameteri(texture,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTextureParameteri(texture,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
}
ColorBuffer::ColorBuffer(int w,int h,GLenum format):width(w),height(h){
    allocate(color.name,format,w,h,GL_LINEAR);
    glNamedFramebufferTexture(framebuffer.name,GL_COLOR_ATTACHMENT0,color.name,0);
    requireComplete(framebuffer.name,"color");
}
void ColorBuffer::bind() const{
    glBindFramebuffer(GL_FRAMEBUFFER,framebuffer.name);
    glViewport(0,0,width,height);
}
SceneBuffer::SceneBuffer(int w,int h):ColorBuffer(w,h) {
    // Each picked ID retains all 64 bits as two unsigned channels. Blending
    // affects color only, so transparent sprites remain selectable by ID.
    allocate(id.name,GL_RG32UI,w,h,GL_NEAREST);
    allocate(depth.name,GL_DEPTH_COMPONENT24,w,h,GL_NEAREST);
    glNamedFramebufferTexture(framebuffer.name,GL_COLOR_ATTACHMENT1,id.name,0);
    glNamedFramebufferTexture(framebuffer.name,GL_DEPTH_ATTACHMENT,depth.name,0);
    constexpr GLenum targets[]{GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1};
    glNamedFramebufferDrawBuffers(framebuffer.name,2,targets);
    requireComplete(framebuffer.name,"scene");
}
void SceneBuffer::clear(glm::vec3 sky) const{
    const GLfloat rgba[]{sky.r,sky.g,sky.b,1};
    constexpr GLuint zero[4]={};
    constexpr GLfloat farDepth=1;
    glClearBufferfv(GL_COLOR,0,rgba);
    glClearBufferuiv(GL_COLOR,1,zero);
    glClearBufferfv(GL_DEPTH,0,&farDepth);
}
ShadowBuffer::ShadowBuffer(int size,int cascadeCount):depth(GL_TEXTURE_2D_ARRAY),resolution(size),cascades(std::clamp(cascadeCount,1,4)){
    glTextureStorage3D(depth.name,1,GL_DEPTH_COMPONENT24,size,size,cascades);
    glTextureParameteri(depth.name,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTextureParameteri(depth.name,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTextureParameteri(depth.name,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);
    glTextureParameteri(depth.name,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
    glTextureParameteri(depth.name,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_BORDER);
    glTextureParameteri(depth.name,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_BORDER);
    constexpr GLfloat border[]{1,1,1,1};
    glTextureParameterfv(depth.name,GL_TEXTURE_BORDER_COLOR,border);
    glNamedFramebufferDrawBuffer(framebuffer.name,GL_NONE);
    glNamedFramebufferReadBuffer(framebuffer.name,GL_NONE);
    bind(0);
}
void ShadowBuffer::bind(int cascade) const{
    glBindFramebuffer(GL_FRAMEBUFFER,framebuffer.name);
    glViewport(0,0,resolution,resolution);
    glNamedFramebufferTextureLayer(framebuffer.name,GL_DEPTH_ATTACHMENT,depth.name,0,
        std::clamp(cascade,0,cascades-1));
    requireComplete(framebuffer.name,"shadow map");
    glClear(GL_DEPTH_BUFFER_BIT);
}
Frame::Frame(int width,int height):scene(width,height),output(width,height,GL_RGBA8){}
void Frame::ensureBloom(){
    for(auto& image:bloom) if(!image)
        image=std::make_unique<ColorBuffer>(std::max(1,scene.width/4),std::max(1,scene.height/4));
}
void Frame::ensureSSAO(){
    if(!ssao)
        ssao=std::make_unique<ColorBuffer>(std::max(1,scene.width/2),std::max(1,scene.height/2),GL_R16F);
}

FrameTimer::FrameTimer(){
    glCreateQueries(GL_TIME_ELAPSED,static_cast<GLsizei>(queries.size()),queries.data());
}
FrameTimer::~FrameTimer(){
    glDeleteQueries(static_cast<GLsizei>(queries.size()),queries.data());
}
void FrameTimer::begin(){
    if(pending[index]){
        GLint ready=GL_FALSE;
        glGetQueryObjectiv(queries[index],GL_QUERY_RESULT_AVAILABLE,&ready);
        if(ready==GL_FALSE) return;
        GLuint64 result=0;
        glGetQueryObjectui64v(queries[index],GL_QUERY_RESULT,&result);
        latest=static_cast<double>(result)/1e6;
        pending[index]=false;
    }
    glBeginQuery(GL_TIME_ELAPSED,queries[index]);
    running=true;
}
double FrameTimer::end(){
    if(running) {
        glEndQuery(GL_TIME_ELAPSED);
        pending[index]=true;
        index=(index+1)%queries.size();
        running=false;
    }
    return latest;
}
}

namespace vaelith {
RenderTarget::RenderTarget():impl(std::make_unique<Impl>()){resize(1,1);}
RenderTarget::~RenderTarget()=default;
void RenderTarget::resize(int w,int h){
    w=std::clamp(w,1,8192);
    h=std::clamp(h,1,8192);
    if(impl->frame && w==width() && h==height()) return;
    impl->frame=std::make_unique<gl::Frame>(w,h);
}
unsigned RenderTarget::texture() const{return impl->frame->output.color.name;}
int RenderTarget::width() const{return impl->frame->output.width;}
int RenderTarget::height() const{return impl->frame->output.height;}
Id RenderTarget::pick(int x,int y) const{
    if(x<0 || y<0 || x>=width() || y>=height()) return 0;
    GLuint words[2]={};
    glGetTextureSubImage(impl->frame->scene.id.name,0,x,height()-1-y,0,1,1,1,
        GL_RG_INTEGER,GL_UNSIGNED_INT,sizeof(words),words);
    return words[0] | (Id(words[1])<<32);
}
void RenderTarget::present(int w,int h) const{
    if(w<1 || h<1) return;
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glViewport(0,0,w,h);
    glBlitNamedFramebuffer(impl->frame->output.framebuffer.name,0,0,0,width(),height(),0,0,w,h,
        GL_COLOR_BUFFER_BIT,GL_LINEAR);
}
void RenderTarget::bindOverlay() const{
    impl->frame->output.bind();
}
}
