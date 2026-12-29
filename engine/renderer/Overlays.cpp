#include "engine/renderer/Overlays.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace vaelith::gl {
namespace {
glm::vec3 point(const glm::mat4& matrix,glm::vec3 p){
    return matrix*glm::vec4(p,1);
}
}
Overlays::Overlays(){
    glVertexArrayVertexBuffer(lineArray.name,0,lineBuffer.name,0,sizeof(LineVertex));
    glVertexArrayAttribFormat(lineArray.name,0,3,GL_FLOAT,GL_FALSE,offsetof(LineVertex,position));
    glVertexArrayAttribFormat(lineArray.name,1,4,GL_FLOAT,GL_FALSE,offsetof(LineVertex,color));
    for(unsigned i=0;i<2;++i){
        glVertexArrayAttribBinding(lineArray.name,i,0);
        glEnableVertexArrayAttrib(lineArray.name,i);
    }
    glVertexArrayVertexBuffer(markerArray.name,0,markerBuffer.name,0,sizeof(Marker));
    glVertexArrayAttribFormat(markerArray.name,0,3,GL_FLOAT,GL_FALSE,offsetof(Marker,position));
    glVertexArrayAttribIFormat(markerArray.name,1,1,GL_UNSIGNED_INT,offsetof(Marker,kind));
    glVertexArrayAttribIFormat(markerArray.name,2,2,GL_UNSIGNED_INT,offsetof(Marker,id));
    glVertexArrayBindingDivisor(markerArray.name,0,1);
    for(unsigned i=0;i<3;++i){
        glVertexArrayAttribBinding(markerArray.name,i,0);
        glEnableVertexArrayAttrib(markerArray.name,i);
    }
}

void Overlays::line(glm::vec3 a,glm::vec3 b,glm::vec4 color){
    lines.push_back({a,color});
    lines.push_back({b,color});
}
void Overlays::box(const glm::mat4& world,glm::vec4 color){
    for(int bits=0;bits<8;++bits){
        const auto corner=glm::vec3(bits&1,(bits>>1)&1,(bits>>2)&1)-0.5f;
        for(int axis=0;axis<3;++axis) if((bits&(1<<axis))==0){
            auto next=corner;
            next[axis]+=1;
            line(point(world,corner),point(world,next),color);
        }
    }
}
void Overlays::circle(const glm::mat4& world,glm::vec4 color,int axis,float radius,glm::vec3 offset){
    auto at=[&](int i){
        const float angle=glm::two_pi<float>()*i/48;
        auto p=offset;
        p[(axis+1)%3]+=std::cos(angle)*radius;
        p[(axis+2)%3]+=std::sin(angle)*radius;
        return point(world,p);
    };
    for(int i=0;i<48;++i) line(at(i),at(i+1),color);
}
void Overlays::collider(const glm::mat4& world,const Collider& shape){
    const glm::vec4 color=shape.trigger?glm::vec4(1,0.57f,0.06f,0.92f):glm::vec4(0.05f,1,0.38f,0.92f);
    if(shape.type==ColliderType::Box){
        box(glm::scale(world,shape.size),color);
        return;
    }
    auto rigid=world;
    glm::vec3 size=shape.size;
    for(int i=0;i<3;++i){
        const auto length=glm::length(glm::vec3(world[i]));
        if(length<1e-6f) return;
        rigid[i]/=length;
        size[i]*=length;
    }
    if(shape.type==ColliderType::Sphere){
        const float radius=0.5f*std::max({size.x,size.y,size.z});
        for(int i=0;i<3;++i) circle(rigid,color,i,radius);
        return;
    }
    const float r=0.5f*std::max(size.x,size.z),h=std::max(0.0f,size.y*0.5f-r);
    for(float side:{-1.0f,1.0f}){
        circle(rigid,color,1,r,{0,side*h,0});
        for(int axis:{0,2}){
            auto arc=[&](int i){
                const float a=glm::pi<float>()*i/24;
                glm::vec3 p{0,side*(h+std::sin(a)*r),0};
                p[axis]=std::cos(a)*r;
                return point(rigid,p);
            };
            for(int i=0;i<24;++i) line(arc(i),arc(i+1),color);
            line(arc(0),arc(0)-glm::vec3(rigid[1])*(2*side*h),color);
        }
    }
}
void Overlays::guides(const Entity& e,const glm::mat4& world,float aspect){
    constexpr glm::vec4 purple{0.65f,0.32f,1.0f,0.85f};
    const glm::vec3 origin=world[3];
    if(e.camera){
        float h=e.camera->orthographic?e.camera->orthoHeight*0.5f:std::tan(glm::radians(e.camera->fov*0.5f))*1.6f;
        float w=h*aspect;
        const glm::vec3 corners[]={{-w,-h,-1.6f},{w,-h,-1.6f},{w,h,-1.6f},{-w,h,-1.6f}};
        for(int i=0;i<4;++i){
            const auto corner=point(world,corners[i]);
            const glm::vec3 start=e.camera->orthographic?point(world,{corners[i].x,corners[i].y,0}):origin;
            line(start,corner,purple);
            line(corner,point(world,corners[(i+1)%4]),purple);
        }
    }
    if(e.light){
        if(e.light->type==LightType::Point){
            for(int i=0;i<3;++i) circle(glm::translate(glm::mat4(1),origin),purple,i,e.light->range);
        }else{
            line(origin,point(world,{0,0,-2}),purple);
            if(e.light->type==LightType::Spot){
                const auto radius=std::tan(glm::radians(std::clamp(e.light->angle,1.0f,85.0f)))*2;
                circle(world,purple,2,radius,{0,0,-2});
                for(float s:{-radius,radius}){
                    line(origin,point(world,{s,0,-2}),purple);
                    line(origin,point(world,{0,s,-2}),purple);
                }
            }
        }
    }
}
void Overlays::draw(Programs& p,const Scene& scene,const View& view,const RenderOptions& options,
                    const DrawList& list,glm::vec2 viewport,RenderStats& stats){
    lines.clear();
    markers.clear();
    if(options.grid) line({0,0,0},{0,1,0},{0.1f,0.92f,0.35f,0.82f});
    for(const auto& bounds:list.boxes){
        const auto world=glm::translate(glm::mat4(1),bounds.center());
        box(glm::scale(world,bounds.max-bounds.min),{0.22f,0.7f,1,0.72f});
    }
    if(options.markers || options.colliders){
        for(const auto& [id,e]:scene.entities){
            if(!e.collider && !e.camera && !e.light && !e.audio) continue;
            const auto world=scene.world(id);
            if(options.colliders && e.collider) collider(world,*e.collider);
            if(!options.markers) continue;
            if(id==options.selected) guides(e,world,viewport.x/viewport.y);
            if(e.light || e.camera || e.audio)
                markers.push_back({glm::vec3(world[3]),e.light?0u:e.camera?1u:2u,splitId(id)});
        }
    }
    if(!lines.empty()){
        glColorMaski(1,GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        glNamedBufferData(lineBuffer.name,lines.size()*sizeof(LineVertex),lines.data(),GL_STREAM_DRAW);
        glBindVertexArray(lineArray.name);
        p.lines.use();
        p.lines.set("viewProjection",view.projection*view.view);
        glDrawArrays(GL_LINES,0,static_cast<GLsizei>(lines.size()));
        ++stats.draws;
        glColorMaski(1,GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    }
    if(!markers.empty()){
        glNamedBufferData(markerBuffer.name,markers.size()*sizeof(Marker),markers.data(),GL_STREAM_DRAW);
        glBindVertexArray(markerArray.name);
        p.markers.use();
        p.markers.set("viewProjection",view.projection*view.view);
        p.markers.set("viewport",viewport);
        glDrawArraysInstanced(GL_TRIANGLES,0,6,static_cast<GLsizei>(markers.size()));
        ++stats.draws;
        stats.triangles+=markers.size()*2;
    }
}
}
