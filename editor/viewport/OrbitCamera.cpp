#include "editor/viewport/OrbitCamera.hpp"
#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace vaelith::editor {
glm::vec3 OrbitCamera::forward() const {
    float y=glm::radians(yaw),p=glm::radians(pitch);
    return {std::cos(p)*std::cos(y),std::sin(p),std::cos(p)*std::sin(y)};
}
View OrbitCamera::matrices(float aspect) const {
    return {glm::lookAt(eye,eye+forward(),{0,1,0}),projection(lens,aspect),eye};
}
void OrbitCamera::reset(const Scene& scene) {
    *this={};
    if(const auto* entity=scene.find(scene.cameraId());entity && entity->camera) {
        const auto view=gameView(scene,1);
        eye=view.eye;
        auto direction=glm::normalize(-glm::vec3(glm::inverse(view.view)[2]));
        yaw=glm::degrees(std::atan2(direction.z,direction.x));
        pitch=glm::clamp(glm::degrees(std::asin(glm::clamp(direction.y,-1.f,1.f))),-89.9f,89.9f);
        lens=*entity->camera;
        focusDistance=glm::clamp(glm::length(eye),2.f,50.f);
    }
}
void OrbitCamera::frame(const Scene& scene,Id id,std::optional<std::pair<glm::vec3,glm::vec3>> localBounds) {
    if(!scene.find(id)) return;
    auto world=scene.world(id);
    glm::vec3 center=world[3];
    float radius=0.5f;
    if(localBounds && glm::all(glm::lessThanEqual(localBounds->first,localBounds->second))) {
        // Transform all eight corners so the focus point is the visual center of the mesh.
        glm::vec3 low(std::numeric_limits<float>::max()),high(std::numeric_limits<float>::lowest());
        for(int bits=0;bits<8;++bits) {
            glm::vec3 corner{bits&1?localBounds->second.x:localBounds->first.x,
                             bits&2?localBounds->second.y:localBounds->first.y,
                             bits&4?localBounds->second.z:localBounds->first.z};
            auto p=glm::vec3(world*glm::vec4(corner,1));
            low=glm::min(low,p);
            high=glm::max(high,p);
        }
        center=(low+high)*.5f;
        radius=std::max(.05f,glm::length(high-low)*.5f);
    } else {
        for(int i=0;i<3;i++)
            radius=std::max(radius,glm::length(glm::vec3(world[i]))*.8f);
    }
    const float fov=glm::radians(std::clamp(lens.fov,5.f,170.f));
    focusDistance=std::max(1.f,radius/std::sin(fov*.5f)*1.15f);
    eye=center-forward()*focusDistance;
    if(lens.orthographic) lens.orthoHeight=radius*2.2f;
}
void OrbitCamera::navigate(const Input& input,float dt,float speed,float sensitivity,bool look,bool pan) {
    auto front=forward();
    auto right=glm::normalize(glm::cross(front,glm::vec3(0,1,0)));
    auto up=glm::cross(right,front);
    auto delta=input.delta;
    if(look) {
        auto focus=eye+front*focusDistance;
        yaw+=delta.x*sensitivity;
        pitch=glm::clamp(pitch-delta.y*sensitivity,-89.9f,89.9f);
        if(input.keys[GLFW_KEY_LEFT_ALT]) {
            eye=focus-forward()*focusDistance;
        } else {
            auto axis=[&](int a,int b){return float(input.keys[a])-float(input.keys[b]);};
            auto motion=front*axis(GLFW_KEY_W,GLFW_KEY_S)+right*axis(GLFW_KEY_D,GLFW_KEY_A);
            motion.y+=axis(GLFW_KEY_E,GLFW_KEY_Q);
            eye+=motion/std::max(1.f,glm::length(motion))*std::min(dt,.1f)*speed*
                 (input.keys[GLFW_KEY_LEFT_SHIFT]?3.f:1.f);
        }
    }
    if(pan) {
        float height=lens.orthographic?lens.orthoHeight:2*focusDistance*std::tan(glm::radians(lens.fov/2));
        eye+=(-delta.x*right+delta.y*up)*height/std::max(1.f,input.viewport.y);
    }
    if(input.wheel!=0) {
        if(lens.orthographic) lens.orthoHeight=glm::clamp(lens.orthoHeight*std::pow(.85f,input.wheel),.1f,2000.f);
        else eye+=front*input.wheel*speed*.18f;
    }
}
// Unproject a viewport pixel onto the world ground (or XY in the 2D front view).
glm::vec3 OrbitCamera::placement(glm::vec2 mouse,glm::vec2 size) const {
    auto view=matrices(size.x/size.y);
    auto inv=glm::inverse(view.projection*view.view);
    auto project=[&](float z){
        auto v=inv*glm::vec4(2*mouse.x/size.x-1,1-2*mouse.y/size.y,z,1);
        return glm::vec3(v)/v.w;
    };
    auto start=project(-1),dir=glm::normalize(project(1)-start);
    int axis=std::abs(dir.y)<.05f?2:1;
    if(std::abs(dir[axis])<.001f) return start+dir*5.f;
    float distance=-start[axis]/dir[axis];
    return start+dir*(distance>0 && distance<500.f?distance:5.f);
}
}
