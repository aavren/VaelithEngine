#include "engine/renderer/Program.hpp"
#include <glm/gtc/type_ptr.hpp>
#include <stdexcept>

namespace vaelith::gl {
namespace {
constexpr const char* sources[]={"geometry.vert","surface.frag","shadow.frag","lines.vert","lines.frag",
    "screen.vert","sky.frag","grid.frag","markers.vert","markers.frag","bloom.frag","post.frag","ssao.frag"};

struct Shader {
    GLuint name;
    Shader(GLenum type,const char* file,const fs::path& folder) {
        const auto text=readText(folder/file);
        const char* source=text.c_str();
        name=glCreateShader(type);
        glShaderSource(name,1,&source,nullptr);
        glCompileShader(name);
        GLint ok;
        glGetShaderiv(name,GL_COMPILE_STATUS,&ok);
        if(!ok){
            GLint length=0;
            glGetShaderiv(name,GL_INFO_LOG_LENGTH,&length);
            std::string detail(std::max(length,1),'\0');
            glGetShaderInfoLog(name,length,nullptr,detail.data());
            glDeleteShader(name);
            throw std::runtime_error(std::string("Shader compile failed in ")+file+"\n"+detail.c_str());
        }
    }
    Shader(const Shader&)=delete;
    Shader& operator=(const Shader&)=delete;
    ~Shader(){glDeleteShader(name);}
};
}

Program::Program(const char* vertex,const char* fragment,const fs::path& folder) {
    Shader vs(GL_VERTEX_SHADER,vertex,folder),fs(GL_FRAGMENT_SHADER,fragment,folder);
    name=glCreateProgram();
    glAttachShader(name,vs.name);
    glAttachShader(name,fs.name);
    glLinkProgram(name);
    glDetachShader(name,vs.name);
    glDetachShader(name,fs.name);
    GLint ok;
    glGetProgramiv(name,GL_LINK_STATUS,&ok);
    if(!ok){
        GLint length=0;
        glGetProgramiv(name,GL_INFO_LOG_LENGTH,&length);
        std::string detail(std::max(length,1),'\0');
        glGetProgramInfoLog(name,length,nullptr,detail.data());
        glDeleteProgram(name);
        throw std::runtime_error(std::string("Shader link failed for ")+vertex+" + "+fragment+"\n"+detail.c_str());
    }
    glObjectLabel(GL_PROGRAM,name,-1,fragment);
}

Program::~Program(){glDeleteProgram(name);}
void Program::use() const {glUseProgram(name);}
GLint Program::location(const std::string& uniform) {
    auto [it,inserted]=locations.try_emplace(uniform);
    if(inserted)
        it->second=glGetUniformLocation(name,uniform.c_str());
    return it->second;
}
void Program::set(const std::string& u,int v){glProgramUniform1i(name,location(u),v);}
void Program::set(const std::string& u,float v){glProgramUniform1f(name,location(u),v);}
void Program::set(const std::string& u,glm::vec2 v){glProgramUniform2fv(name,location(u),1,glm::value_ptr(v));}
void Program::set(const std::string& u,glm::vec3 v){glProgramUniform3fv(name,location(u),1,glm::value_ptr(v));}
void Program::set(const std::string& u,glm::vec4 v){glProgramUniform4fv(name,location(u),1,glm::value_ptr(v));}
void Program::set(const std::string& u,glm::uvec2 v){glProgramUniform2uiv(name,location(u),1,glm::value_ptr(v));}
void Program::set(const std::string& u,const glm::mat4& v){
    glProgramUniformMatrix4fv(name,location(u),1,GL_FALSE,glm::value_ptr(v));
}
void Program::setArray(const std::string& u,const glm::mat4* v,int count){
    glProgramUniformMatrix4fv(name,location(u),count,GL_FALSE,glm::value_ptr(*v));
}
void Program::setArray(const std::string& u,const glm::vec4* v,int count){
    glProgramUniform4fv(name,location(u),count,glm::value_ptr(*v));
}

Programs::Programs(const fs::path& folder):
    surface("geometry.vert","surface.frag",folder),shadow("geometry.vert","shadow.frag",folder),
    lines("lines.vert","lines.frag",folder),grid("screen.vert","grid.frag",folder),
    sky("screen.vert","sky.frag",folder),markers("markers.vert","markers.frag",folder),
    bloom("screen.vert","bloom.frag",folder),post("screen.vert","post.frag",folder),
    ssao("screen.vert","ssao.frag",folder){}
ShaderLibrary::ShaderLibrary(fs::path folder):directory(std::move(folder)){update(true);}
void ShaderLibrary::update(bool force){
    auto now=std::chrono::steady_clock::now();
    if(!force && now<nextPoll) return;
    nextPoll=now+std::chrono::milliseconds(500);
    bool changed=force;
    for(const auto* file:sources) {
        std::error_code ec;
        const auto stamp=fs::last_write_time(directory/file,ec);
        auto& last=modified[file];
        changed|=last!=stamp;
        last=stamp;
    }
    if(!changed) return;
    try{
        auto next=std::make_unique<Programs>(directory);
        if(programs) info("Reloaded OpenGL shaders");
        programs=std::move(next);
    }catch(const std::exception& e){
        if(!programs) throw;
        error(std::string(e.what())+"\nKeeping the previous shader programs.");
    }
}
}
