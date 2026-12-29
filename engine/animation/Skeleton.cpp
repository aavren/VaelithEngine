#include "engine/animation/Skeleton.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace vaelith {
namespace {
glm::vec3 interpolate(glm::vec3 a,glm::vec3 b,float t){return glm::mix(a,b,t);}
glm::quat interpolate(glm::quat a,glm::quat b,float t){return glm::normalize(glm::slerp(a,b,t));}

template<typename T>
T sample(const std::vector<Key<T>>& keys,double seconds,T fallback){
    if(keys.empty()) return fallback;
    if(seconds<=keys.front().seconds) return keys.front().value;
    if(seconds>=keys.back().seconds) return keys.back().value;
    auto next=std::upper_bound(keys.begin(),keys.end(),seconds,
        [](double time,const Key<T>& k){return time<k.seconds;});
    if(next==keys.begin() || next==keys.end()) return fallback;
    auto prev=next-1;
    const auto interval=next->seconds-prev->seconds;
    if(prev->step || interval<=0) return prev->value;
    return interpolate(prev->value,next->value,static_cast<float>((seconds-prev->seconds)/interval));
}

void sampleClip(const Clip& clip,const Animator& a,const std::vector<SkeletonNode>& nodes,
                std::vector<LocalPose>& local,std::vector<bool>& animated){
    double t=std::isfinite(a.time)?a.time:0;
    if(clip.duration>0){
        if(a.loop){
            t=std::fmod(t,clip.duration);
            if(t<0) t+=clip.duration;
        }else t=std::clamp(t,0.0,clip.duration);
    }
    for(const auto& track:clip.tracks){
        const auto i=track.node;
        auto& p=local.at(i);
        const auto& base=nodes[i].rest;
        p.translation=sample(track.translations,t,base.translation);
        p.rotation=sample(track.rotations,t,base.rotation);
        p.scale=sample(track.scales,t,base.scale);
        animated[i]=true;
    }
}

glm::mat4 compose(const LocalPose& pose){
    const glm::mat4 transform=glm::translate(glm::mat4(1),pose.translation)*glm::mat4_cast(pose.rotation);
    return glm::scale(transform,pose.scale);
}
}

std::vector<glm::mat4> Skeleton::pose(const Animator* animator) const{
    std::vector<glm::mat4> world(nodes.size());
    std::vector<LocalPose> local;
    std::vector<bool> animated(nodes.size());
    if(animator && !clips.empty()){
        local.reserve(nodes.size());
        for(const auto& node:nodes) local.push_back(node.rest);
        auto second=local;
        auto clipIndex=[&](int i){return std::clamp(i,0,static_cast<int>(clips.size())-1);};
        sampleClip(clips[clipIndex(animator->clip)],*animator,nodes,local,animated);
        const float blend=std::clamp(animator->blend,0.0f,1.0f);
        if(blend>0 && animator->blendClip>=0 && animator->clip!=animator->blendClip){
            sampleClip(clips[clipIndex(animator->blendClip)],*animator,nodes,second,animated);
            // Blending local rotations before hierarchy evaluation preserves
            // bone lengths. Averaging the final matrices could shrink a limb.
            for(std::size_t i=0;i<local.size();++i){
                auto& a=local[i];
                const auto& b=second[i];
                a.translation=interpolate(a.translation,b.translation,blend);
                a.rotation=interpolate(a.rotation,b.rotation,blend);
                a.scale=interpolate(a.scale,b.scale,blend);
            }
        }
    }
    for(std::size_t i=0;i<nodes.size();++i){
        const auto& node=nodes[i];
        const auto matrix=animated[i]?compose(local[i]):node.local;
        world[i]=node.parent<0?matrix:world.at(node.parent)*matrix;
    }
    return world;
}
}
