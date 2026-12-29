#pragma once
#include "engine/core/Core.hpp"
#include <glad/gl.h>
#include <unordered_map>
#include <chrono>
#include <memory>

namespace vaelith::gl {
class Program {
public:
    Program(const char* vertex, const char* fragment,const fs::path& folder=resourceRoot()/"shaders");
    ~Program();
    Program(const Program&)=delete;
    Program& operator=(const Program&)=delete;
    void use() const;
    void set(const std::string&,int);
    void set(const std::string&,float);
    void set(const std::string&,glm::vec2);
    void set(const std::string&,glm::vec3);
    void set(const std::string&,glm::vec4);
    void set(const std::string&,glm::uvec2);
    void set(const std::string&,const glm::mat4&);
    void setArray(const std::string&,const glm::mat4*,int);
    void setArray(const std::string&,const glm::vec4*,int);
private:
    GLint location(const std::string&);
    GLuint name=0;
    std::unordered_map<std::string,GLint> locations;
};

struct Programs {
    explicit Programs(const fs::path& folder);
    Program surface,shadow,lines,grid,sky,markers,bloom,post,ssao;
};

// A single reload transaction keeps program interfaces in sync. A broken edit
// leaves the last working shader set in place until the next successful build.
class ShaderLibrary {
public:
    explicit ShaderLibrary(fs::path folder=resourceRoot()/"shaders");
    Programs& get(){return *programs;}
    void update(bool force=false);
private:
    fs::path directory;
    std::unordered_map<std::string,fs::file_time_type> modified;
    std::unique_ptr<Programs> programs;
    std::chrono::steady_clock::time_point nextPoll{};
};
}
