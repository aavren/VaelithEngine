#pragma once

// These small owners must be destroyed before the window's OpenGL context.
// They deliberately cannot be copied. Two owners deleting the same GLuint
// could accidentally destroy a *new* object after the driver reuses the name.
#include <glad/gl.h>

namespace vaelith::gl {
struct Buffer {
    GLuint name=0;
    Buffer(){glCreateBuffers(1,&name);}
    ~Buffer(){glDeleteBuffers(1,&name);}
    Buffer(const Buffer&)=delete;
    Buffer& operator=(const Buffer&)=delete;
};
struct VertexArray {
    GLuint name=0;
    VertexArray(){glCreateVertexArrays(1,&name);}
    ~VertexArray(){glDeleteVertexArrays(1,&name);}
    VertexArray(const VertexArray&)=delete;
    VertexArray& operator=(const VertexArray&)=delete;
};
struct Texture {
    GLuint name=0;
    explicit Texture(GLenum target=GL_TEXTURE_2D){glCreateTextures(target,1,&name);}
    ~Texture(){glDeleteTextures(1,&name);}
    Texture(const Texture&)=delete;
    Texture& operator=(const Texture&)=delete;
};
struct Framebuffer {
    GLuint name=0;
    Framebuffer(){glCreateFramebuffers(1,&name);}
    ~Framebuffer(){glDeleteFramebuffers(1,&name);}
    Framebuffer(const Framebuffer&)=delete;
    Framebuffer& operator=(const Framebuffer&)=delete;
};
}
