#pragma once
#include "engine/assets/Model.hpp"
#include "engine/renderer/Mesh.hpp"
#include <unordered_map>
#include <chrono>

namespace vaelith::gl {
struct Image {
    Texture texture;
    bool transparent=false,loaded=false;
    int width=1,height=1;
    fs::file_time_type modified{};
    void upload(int w,int h,const unsigned char* pixels);
    void decode(const unsigned char* bytes,int count);
    void checker();
};

struct Part {
    Mesh mesh;
    unsigned node;
    std::vector<Joint> joints;
    Material material;
    bool doubleSided;
    explicit Part(ModelPart&& part);
};
struct Model {
    Skeleton skeleton;
    Bounds bounds{glm::vec3(-0.5f),glm::vec3(0.5f)};
    std::vector<std::unique_ptr<Part>> parts;
    fs::file_time_type modified{};
};

class Resources {
public:
    Resources();
    void setRoot(const fs::path& directory);
    const fs::path& root() const{return directory;}
    const Image& image(const std::string& path);
    const Model& model(const std::string& path);
    const Mesh& primitive(Shape shape) const;
    void refresh(bool force=false);
    int count() const;

    Mesh quad{makeQuad()};
private:
    fs::path directory;
    Image white;
    Mesh cube{makeCube()},sphere{makeSphere()},plane{makePlane()},cylinder{makeCylinder()};
    std::unordered_map<std::string,Image> images;
    std::unordered_map<std::string,Model> models;
    std::chrono::steady_clock::time_point nextPoll{};
    void loadImage(Image& image,const std::string& path);
    void loadEmbedded(const EmbeddedImage& image);
    void loadModelFile(Model& model,const std::string& path);
};
}
