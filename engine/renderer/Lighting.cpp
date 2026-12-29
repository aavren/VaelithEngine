#include "engine/renderer/Lighting.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace vaelith::gl {
namespace {
struct SplitFrustum {
    std::array<glm::mat4,4> matrices{glm::mat4(1),glm::mat4(1),glm::mat4(1),glm::mat4(1)};
    glm::vec4 splits{1,1,1,1};
    int count=0;
};

SplitFrustum cascadeMatrices(const View& view,glm::vec3 direction,int resolution,int requestedCascades,
                             float maxDistance){
    SplitFrustum out;
    const auto& p=view.projection;
    float near,far;
    if(std::abs(p[3][3])<0.5f){
        near=p[3][2]/(p[2][2]-1.0f);
        far=p[3][2]/(p[2][2]+1.0f);
    }else{
        near=(p[3][2]+1.0f)/p[2][2];
        far=(p[3][2]-1.0f)/p[2][2];
    }
    near=std::max(near,0.02f);
    far=std::max(far,near+1.0f);
    far=std::min(far,std::max(maxDistance,near+1.0f));
    const int count=std::clamp(requestedCascades,1,4);
    out.count=count;
    const auto inverse=glm::inverse(view.projection*view.view);
    auto unproject=[&](float x,float y,float z){
        auto v=inverse*glm::vec4(x,y,z,1);
        return glm::vec3(v)/v.w;
    };
    std::array<glm::vec3,4> nearCorners,farCorners;
    for(int i=0;i<4;++i){
        const float x=(i&1)?1.0f:-1.0f;
        const float y=(i&2)?1.0f:-1.0f;
        nearCorners[i]=unproject(x,y,-1.0f);
        farCorners[i]=unproject(x,y,1.0f);
    }
    float previous=near;
    for(int i=0;i<count;++i){
        float split;
        if(i==count-1) split=far;
        else{
            const float f=float(i+1)/float(count);
            const float linear=near+(far-near)*f;
            const float logarithmic=near*std::pow(far/near,f);
            split=std::lerp(linear,logarithmic,0.5f);
        }
        out.splits[i]=split;
        const float alphaNear=(previous-near)/(far-near);
        const float alphaFar=(split-near)/(far-near);
        std::array<glm::vec3,8> corners;
        for(int c=0;c<4;++c){
            const auto ray=farCorners[c]-nearCorners[c];
            corners[c]=nearCorners[c]+ray*alphaNear;
            corners[c+4]=nearCorners[c]+ray*alphaFar;
        }
        const auto up=std::abs(direction.y)>0.98f?glm::vec3(0,0,1):glm::vec3(0,1,0);
        const auto rotation=glm::lookAt(glm::vec3(0),direction,up);
        glm::vec3 low(std::numeric_limits<float>::max()),high(std::numeric_limits<float>::lowest());
        for(const auto& corner:corners){
            const auto light=glm::vec3(rotation*glm::vec4(corner,1));
            low=glm::min(low,light);
            high=glm::max(high,light);
        }
        float extent=std::max(high.x-low.x,high.y-low.y)*0.5f;
        extent=std::max(extent,1.0f)*1.04f;
        const float texel=2.0f*extent/static_cast<float>(std::max(resolution,1));
        const float centerX=std::round(((low.x+high.x)*0.5f)/texel)*texel;
        const float centerY=std::round(((low.y+high.y)*0.5f)/texel)*texel;
        const float nearPlane=std::max(0.05f,-high.z-1.0f);
        const float farPlane=std::max(nearPlane+0.1f,-low.z+1.0f);
        const auto viewLight=glm::translate(glm::mat4(1),glm::vec3(-centerX,-centerY,0))*rotation;
        out.matrices[i]=glm::ortho(-extent,extent,-extent,extent,nearPlane,farPlane)*viewLight;
        previous=split;
    }
    for(int i=count;i<4;++i) out.splits[i]=out.splits[count-1];
    return out;
}
}

Lighting::Lighting():fallbackDepth(GL_TEXTURE_2D_ARRAY){
    // A shadow sampler requires an array comparison depth texture even when the
    // lighting branch is disabled. A one-pixel stand-in avoids driver warnings.
    glTextureStorage3D(fallbackDepth.name,1,GL_DEPTH_COMPONENT24,1,1,1);
    glTextureParameteri(fallbackDepth.name,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);
    glTextureParameteri(fallbackDepth.name,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
    constexpr GLfloat farDepth=1;
    glClearTexImage(fallbackDepth.name,0,GL_DEPTH_COMPONENT,GL_FLOAT,&farDepth);
    glNamedBufferStorage(lights.name,limit*sizeof(GpuLight),nullptr,GL_DYNAMIC_STORAGE_BIT);
}
void Lighting::prepare(const Scene& scene,const View& view){
    count=0;
    shadowCaster=-1;
    cascades=0;
    cascadeSplits={1,1,1,1};
    shadow.reset();
    const auto resolution=std::clamp(scene.graphics.shadowSize,128,4096);
    std::array<GpuLight,limit> data{};
    for(const auto& [id,e]:scene.entities){
        if(!e.light || e.light->intensity<=0) continue;
        const auto& light=*e.light;
        const auto world=scene.world(id);
        const auto direction=glm::length(glm::vec3(world[2]))>1e-6f?glm::normalize(-glm::vec3(world[2])):
            glm::vec3(0,-1,0);
        const auto cone=std::cos(glm::radians(std::clamp(light.angle,1.0f,89.0f)));
        data[count]={{glm::vec3(world[3]),static_cast<float>(light.type)},
            {direction,cone},{light.color*light.intensity,std::max(0.01f,light.range)}};
        if(light.type==LightType::Directional && light.shadows && shadowCaster<0 &&
           scene.graphics.shadowSize>0){
            shadowCaster=count;
            const auto computed=cascadeMatrices(view,direction,resolution,scene.graphics.shadowCascades,
                scene.graphics.shadowDistance);
            cascades=computed.count;
            cascadeVP=computed.matrices;
            cascadeSplits=computed.splits;
            shadowVP=cascadeVP[0];
        }
        if(++count==limit) break;
    }
    if(count) glNamedBufferSubData(lights.name,0,count*sizeof(GpuLight),data.data());
    if(shadowCaster>=0){
        if(!shadow || shadow->resolution!=resolution || shadow->cascades!=cascades)
            shadow=std::make_unique<ShadowBuffer>(resolution,cascades);
    }
}
void Lighting::bind(Program& program) const{
    glBindBufferBase(GL_UNIFORM_BUFFER,0,lights.name);
    glBindTextureUnit(3,shadow?shadow->depth.name:fallbackDepth.name);
    program.set("lightCount",count);
    program.set("shadowLight",shadowCaster);
    program.set("cascadeCount",cascades);
    program.set("cascadeSplits",cascadeSplits);
    program.setArray("cascadeVP",cascadeVP.data(),4);
}
}
