#include "engine/renderer/Mesh.hpp"
#include <cstddef>
#include <stdexcept>

namespace vaelith::gl {
Mesh::Mesh(const MeshData& source){
    if(source.vertices.empty() || source.indices.empty()) throw std::runtime_error("Cannot upload empty mesh");
    bounds.min=bounds.max=source.vertices.front().position;
    for(const auto& v:source.vertices){
        bounds.min=glm::min(bounds.min,v.position);
        bounds.max=glm::max(bounds.max,v.position);
        transparent|=v.color.a<0.999f;
    }
    indexCount=static_cast<GLsizei>(source.indices.size());
    glNamedBufferStorage(vertices.name,source.vertices.size()*sizeof(Vertex),source.vertices.data(),0);
    glNamedBufferStorage(indices.name,source.indices.size()*sizeof(unsigned),source.indices.data(),0);
    glVertexArrayVertexBuffer(array.name,0,vertices.name,0,sizeof(Vertex));
    glVertexArrayElementBuffer(array.name,indices.name);
    auto attribute=[&](GLuint slot,GLuint stream,int count,GLuint offset,bool integer=false){
        glEnableVertexArrayAttrib(array.name,slot);
        glVertexArrayAttribBinding(array.name,slot,stream);
        if(integer) glVertexArrayAttribIFormat(array.name,slot,count,GL_UNSIGNED_INT,offset);
        else glVertexArrayAttribFormat(array.name,slot,count,GL_FLOAT,GL_FALSE,offset);
    };
    attribute(0,0,3,offsetof(Vertex,position));
    attribute(1,0,3,offsetof(Vertex,normal));
    attribute(2,0,2,offsetof(Vertex,uv));
    attribute(3,0,4,offsetof(Vertex,joints),true);
    attribute(4,0,4,offsetof(Vertex,weights));
    attribute(5,0,4,offsetof(Vertex,color));
    attribute(13,0,4,offsetof(Vertex,blend));
    // mat4 consumes four consecutive attribute slots, one per column.
    for(unsigned i=0;i<4;++i)
        attribute(6+i,1,4,offsetof(Instance,world)+i*sizeof(glm::vec4));
    attribute(10,1,4,offsetof(Instance,color));
    attribute(11,1,4,offsetof(Instance,uvRect));
    attribute(12,1,2,offsetof(Instance,id),true);
    glVertexArrayBindingDivisor(array.name,1,1);
}

void Mesh::draw(GLuint instances,unsigned first,int count,RenderStats& stats) const{
    glBindVertexArray(array.name);
    glVertexArrayVertexBuffer(array.name,1,instances,0,sizeof(Instance));
    glDrawElementsInstancedBaseInstance(GL_TRIANGLES,indexCount,GL_UNSIGNED_INT,nullptr,count,first);
    stats.draws++;
    stats.triangles+=std::uint64_t(indexCount/3)*count;
}
}
