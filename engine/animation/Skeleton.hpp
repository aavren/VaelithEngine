#pragma once
#include "engine/scene/Scene.hpp"
#include <glm/gtc/quaternion.hpp>

namespace vaelith {
// A clip only stores animated channels. Missing keys retain the rest pose.
struct LocalPose {
    glm::vec3 translation{0};
    glm::quat rotation{1,0,0,0};
    glm::vec3 scale{1};
};
struct SkeletonNode {
    std::string name;
    int parent=-1;
    LocalPose rest;
    glm::mat4 local{1};
};
template<typename T> struct Key {
    double seconds;
    T value;
    bool step=false;
};
struct Track {
    unsigned node;
    std::vector<Key<glm::vec3>> translations,scales;
    std::vector<Key<glm::quat>> rotations;
};
struct Clip {
    std::string name;
    double duration=0;
    std::vector<Track> tracks;
};
class Skeleton {
public:
    // A parent is always inserted before any of its children.
    std::vector<SkeletonNode> nodes;
    std::vector<Clip> clips;
    std::vector<glm::mat4> pose(const Animator* animator=nullptr) const;
};
}
