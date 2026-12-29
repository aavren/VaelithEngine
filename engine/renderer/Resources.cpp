#include "engine/renderer/Resources.hpp"
#include <stb_image.h>
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace vaelith::gl {
namespace {
fs::file_time_type modified(const fs::path& root,const std::string& name){
    std::error_code ec;
    return fs::last_write_time(assetPath(root,name),ec);
}
Bounds restBounds(const ModelData& data){
    const auto pose=data.skeleton.pose();
    constexpr auto inf=std::numeric_limits<float>::infinity();
    Bounds result{glm::vec3(inf),glm::vec3(-inf)};
    for(const auto& part:data.parts){
        std::vector<glm::mat4> palette;
        for(const auto& joint:part.joints)
            palette.push_back(pose.at(joint.node)*joint.inverseBind);
        for(const auto& vertex:part.geometry.vertices){
            const auto local=glm::vec4(vertex.position,1);
            glm::vec3 p{0};
            if(palette.empty()) p=pose.at(part.node)*local;
            else for(int i=0;i<4;++i){
                const auto weight=vertex.weights[i];
                if(weight>0) p+=glm::vec3(palette.at(vertex.joints[i])*local)*weight;
            }
            result.min=glm::min(result.min,p);
            result.max=glm::max(result.max,p);
        }
    }
    return result;
}
}
void Image::upload(int w,int h,const unsigned char* pixels){
    width=w;
    height=h;
    transparent=false;
    for(int i=3;i<4*w*h;i+=4){
        if(pixels[i]>0 && pixels[i]<255){transparent=true;break;}
    }
    // Keep the GL name stable through resizes and hot reload so an asset
    // browser can safely reference this texture during the current UI frame.
    GLint previous;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
    glBindTexture(GL_TEXTURE_2D,texture.name);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,previous);
    loaded=true;
}
void Image::decode(const unsigned char* bytes,int count){
    int w,h,n;
    if(!stbi_info_from_memory(bytes,count,&w,&h,&n)) throw std::runtime_error("Unknown or damaged image");
    if(w<1 || h<1 || w>8192 || h>8192) throw std::runtime_error("Expected image dimensions 1 to 8192");
    std::unique_ptr<unsigned char,decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes,count,&w,&h,&n,4),stbi_image_free);
    if(!pixels) throw std::runtime_error("Image decode failed");
    upload(w,h,pixels.get());
}
void Image::checker(){
    constexpr unsigned char pixels[]{255,0,220,255,36,22,44,255,36,22,44,255,255,0,220,255};
    upload(2,2,pixels);
    glTextureParameteri(texture.name,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    loaded=false;
}
Part::Part(ModelPart&& part):mesh(part.geometry),node(part.node),joints(std::move(part.joints)),
    material(std::move(part.material)),doubleSided(part.doubleSided){}

Resources::Resources(){
    constexpr unsigned char pixels[]{255,255,255,255};
    white.upload(1,1,pixels);
}
void Resources::setRoot(const fs::path& root){
    if(directory==root) return;
    directory=root;
    models.clear();
    images.clear();
}
void Resources::loadImage(Image& target,const std::string& path){
    target.modified=modified(directory,path);
    try{
        const auto file=assetPath(directory,path);
        if(file.empty()) throw std::runtime_error("Expected a relative path inside the asset folder");
        const auto bytes=readText(file);
        target.decode(reinterpret_cast<const unsigned char*>(bytes.data()),static_cast<int>(bytes.size()));
    }catch(const std::exception& e){
        error("Texture "+path+": "+e.what());
        if(!target.loaded) target.checker();
    }
}
void Resources::loadEmbedded(const EmbeddedImage& image){
    auto& target=images[image.key];
    try{
        if(image.height==0) target.decode(image.bytes.data(),static_cast<int>(image.bytes.size()));
        else target.upload(static_cast<int>(image.width),static_cast<int>(image.height),image.bytes.data());
    }catch(const std::exception& e){
        error("Embedded texture "+image.key+": "+e.what());
        if(!target.loaded) target.checker();
    }
}
const Image& Resources::image(const std::string& path){
    if(path.empty()) return white;
    auto [it,inserted]=images.try_emplace(path);
    if(inserted) loadImage(it->second,path);
    return it->second;
}
void Resources::loadModelFile(Model& target,const std::string& path){
    target.modified=modified(directory,path);
    try{
        auto data=loadModel(directory,path);
        const auto bounds=restBounds(data);
        std::vector<std::unique_ptr<Part>> parts;
        for(auto& part:data.parts) parts.push_back(std::make_unique<Part>(std::move(part)));
        for(auto& image:data.images) loadEmbedded(image);
        target.parts=std::move(parts);
        target.bounds=bounds;
        target.skeleton=std::move(data.skeleton);
        info("Loaded "+path+" ("+std::to_string(target.parts.size())+" meshes, "+
            std::to_string(target.skeleton.clips.size())+" animation clips)");
    }catch(const std::exception& e){
        error("Model "+path+": "+e.what());
    }
}
const Model& Resources::model(const std::string& path){
    auto [it,inserted]=models.try_emplace(path);
    if(inserted) loadModelFile(it->second,path);
    return it->second;
}
const Mesh& Resources::primitive(Shape shape) const{
    switch(shape){
    case Shape::Cube: return cube;
    case Shape::Sphere: return sphere;
    case Shape::Plane: return plane;
    case Shape::Cylinder: return cylinder;
    case Shape::Model: return cube;
    }
    return cube;
}
void Resources::refresh(bool force){
    auto now=std::chrono::steady_clock::now();
    if(!force && now<nextPoll) return;
    nextPoll=now+std::chrono::milliseconds(750);
    for(auto& [key,asset]:models)
        if(force || modified(directory,key)!=asset.modified) loadModelFile(asset,key);
    for(auto& [key,asset]:images)
        if(!key.starts_with("@embedded/") && (force || modified(directory,key)!=asset.modified))
            loadImage(asset,key);
}
int Resources::count() const{
    int total=0;
    for(auto& [key,asset]:images) total+=asset.loaded;
    for(auto& [key,asset]:models) total+=!asset.parts.empty();
    return total;
}
}
