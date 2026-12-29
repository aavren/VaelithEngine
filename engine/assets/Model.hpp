#pragma once
#include "engine/core/Core.hpp"
#include "engine/animation/Skeleton.hpp"
#include "engine/assets/Geometry.hpp"

namespace vaelith {
struct Joint {
    unsigned node;
    glm::mat4 inverseBind;
};
struct ModelPart {
    MeshData geometry;
    unsigned node;
    std::vector<Joint> joints;
    Material material;
    bool doubleSided=false;
};
struct EmbeddedImage {
    std::string key;
    // Height zero means encoded PNG/JPEG bytes. Otherwise this is raw RGBA.
    unsigned width,height;
    std::vector<unsigned char> bytes;
};
struct ModelData {
    std::vector<ModelPart> parts;
    Skeleton skeleton;
    std::vector<EmbeddedImage> images;
};
// Paths are relative to the project asset directory. Loading is CPU-only.
ModelData loadModel(const fs::path& assets,const std::string& path);
}
