#include "engine/assets/Model.hpp"
#include <assimp/DefaultIOSystem.h>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>

namespace vaelith {
namespace {
// Restrict sidecar .bin and .mtl reads to the same project as the model.
class ProjectIO final:public Assimp::DefaultIOSystem {
public:
    explicit ProjectIO(fs::path directory):root(std::move(directory)){}
    bool Exists(const char* file) const override{
        const auto path=safePath(file);
        return !path.empty() && DefaultIOSystem::Exists(path.string().c_str());
    }
    Assimp::IOStream* Open(const char* file,const char* mode) override{
        const auto path=safePath(file);
        if(path.empty() || !mode || mode[0]!='r') return nullptr;
        return DefaultIOSystem::Open(path.string().c_str(),mode);
    }
private:
    fs::path safePath(fs::path file) const{
        if(file.is_absolute()) file=file.lexically_relative(root);
        return assetPath(root,file.lexically_normal());
    }
    fs::path root;
};
glm::vec3 convert(aiVector3D v){return {v.x,v.y,v.z};}
glm::quat convert(aiQuaternion q){
    glm::quat rotation(q.w,q.x,q.y,q.z);
    return glm::length(rotation)>0.00001f?glm::normalize(rotation):glm::quat(1,0,0,0);
}
glm::mat4 convert(const aiMatrix4x4& m){
    // Assimp names rows a..d. GLM indexes columns first.
    return {{m.a1,m.b1,m.c1,m.d1},{m.a2,m.b2,m.c2,m.d2},
        {m.a3,m.b3,m.c3,m.d3},{m.a4,m.b4,m.c4,m.d4}};
}
bool finite(glm::vec3 v){return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);}

struct Import {
    const aiScene& scene;
    fs::path path;
    ModelData output;
    std::unordered_map<std::string,unsigned> nodes;
    std::vector<std::pair<unsigned,unsigned>> parts; // node index and source mesh
    std::unordered_map<const aiTexture*,std::string> images;
    Import(const aiScene& source,fs::path file):scene(source),path(std::move(file)){}

    void appendNode(const aiNode& node,int parent=-1,int depth=0){
        if(depth>512 || nodes.size()>100000)
            throw std::runtime_error("Model node hierarchy exceeds the supported size");
        aiVector3D scale,position;
        aiQuaternion rotation;
        node.mTransformation.Decompose(scale,rotation,position);
        const auto index=static_cast<unsigned>(output.skeleton.nodes.size());
        const std::string name=node.mName.C_Str();
        nodes.try_emplace(name,index);
        output.skeleton.nodes.push_back({name,parent,{convert(position),convert(rotation),convert(scale)},
            convert(node.mTransformation)});
        for(unsigned i=0;i<node.mNumMeshes;++i)
            parts.emplace_back(index,node.mMeshes[i]);
        for(unsigned i=0;i<node.mNumChildren;++i)
            appendNode(*node.mChildren[i],static_cast<int>(index),depth+1);
    }
    void appendClip(const aiAnimation& animation){
        auto& clip=output.skeleton.clips.emplace_back();
        const double frequency=animation.mTicksPerSecond>0?animation.mTicksPerSecond:25;
        clip.name=animation.mName.C_Str();
        clip.duration=animation.mDuration/frequency;
        for(unsigned i=0;i<animation.mNumChannels;++i){
            const auto& channel=*animation.mChannels[i];
            const auto node=nodes.find(channel.mNodeName.C_Str());
            if(node==nodes.end()) continue;
            auto& track=clip.tracks.emplace_back();
            track.node=node->second;
            auto append=[&](auto& keys,const auto* source,unsigned count){
                keys.reserve(count);
                for(unsigned j=0;j<count;++j){
                    const auto& key=source[j];
                    keys.push_back({key.mTime/frequency,convert(key.mValue),
                        key.mInterpolation==aiAnimInterpolation_Step});
                }
            };
            append(track.translations,channel.mPositionKeys,channel.mNumPositionKeys);
            append(track.rotations,channel.mRotationKeys,channel.mNumRotationKeys);
            append(track.scales,channel.mScalingKeys,channel.mNumScalingKeys);
        }
    }

    std::string embedded(const aiTexture& source){
        if(auto it=images.find(&source);it!=images.end()) return it->second;
        auto& image=output.images.emplace_back();
        image.key="@embedded/"+path.generic_string()+"#"+std::to_string(images.size());
        image.width=source.mWidth;
        image.height=source.mHeight;
        if(!source.pcData || !image.width) throw std::runtime_error("Empty embedded texture");
        if(!image.height){
            if(image.width>128*1024*1024) throw std::runtime_error("Embedded texture exceeds 128 MiB");
            const auto* bytes=reinterpret_cast<const unsigned char*>(source.pcData);
            image.bytes.assign(bytes,bytes+image.width);
        }else{
            if(image.width>8192 || image.height>8192) throw std::runtime_error("Embedded texture exceeds 8192 pixels");
            image.bytes.reserve(4ull*image.width*image.height);
            for(unsigned i=0;i<image.width*image.height;++i){
                const auto& texel=source.pcData[i];
                image.bytes.insert(image.bytes.end(),{texel.r,texel.g,texel.b,texel.a});
            }
        }
        images.emplace(&source,image.key);
        return image.key;
    }

    std::string texture(const aiMaterial& material,aiTextureType type){
        aiString reference;
        if(material.GetTexture(type,0,&reference)!=AI_SUCCESS) return {};
        if(const auto* raw=scene.GetEmbeddedTexture(reference.C_Str())) return embedded(*raw);
        std::string relative=reference.C_Str();
        std::ranges::replace(relative,'\\','/');
        return (path.parent_path()/relative).lexically_normal().generic_string();
    }

    void applyMaterial(ModelPart& part,const aiMaterial& material){
        auto& out=part.material;
        aiColor4D color(1,1,1,1);
        if(material.Get(AI_MATKEY_BASE_COLOR,color)!=AI_SUCCESS)
            material.Get(AI_MATKEY_COLOR_DIFFUSE,color);
        material.Get(AI_MATKEY_OPACITY,color.a);
        out.color={color.r,color.g,color.b,color.a};
        out.texture=texture(material,aiTextureType_BASE_COLOR);
        if(out.texture.empty()) out.texture=texture(material,aiTextureType_DIFFUSE);
        out.normalMap=texture(material,aiTextureType_NORMALS);
        out.specularMap=texture(material,aiTextureType_SPECULAR);
        out.occlusionMap=texture(material,aiTextureType_AMBIENT_OCCLUSION);
        if(out.occlusionMap.empty()) out.occlusionMap=texture(material,aiTextureType_LIGHTMAP);
        out.emissiveMap=texture(material,aiTextureType_EMISSIVE);
        aiColor4D emissive(0,0,0,1);
        if(material.Get(AI_MATKEY_COLOR_EMISSIVE,emissive)==AI_SUCCESS){
            out.emissiveColor={emissive.r,emissive.g,emissive.b};
            out.emission=std::max({emissive.r,emissive.g,emissive.b})>0.001f?1.0f:0.0f;
        }
        material.Get(AI_MATKEY_METALLIC_FACTOR,out.metallic);
        material.Get(AI_MATKEY_ROUGHNESS_FACTOR,out.roughness);
        material.Get(AI_MATKEY_SHININESS,out.shininess);
        int twoSided=0;
        material.Get(AI_MATKEY_TWOSIDED,twoSided);
        part.doubleSided=twoSided!=0;
    }
    void appendMesh(unsigned nodeIndex,const aiMesh& mesh){
        if(!(mesh.mPrimitiveTypes&aiPrimitiveType_TRIANGLE)) return;
        if(!mesh.HasPositions() || !mesh.HasNormals() || mesh.mNumVertices>4000000)
            throw std::runtime_error("Expected triangle geometry with positions, normals and at most 4M vertices");
        auto& part=output.parts.emplace_back();
        part.node=nodeIndex;
        if(mesh.mMaterialIndex<scene.mNumMaterials)
            applyMaterial(part,*scene.mMaterials[mesh.mMaterialIndex]);
        auto& vertices=part.geometry.vertices;
        vertices.resize(mesh.mNumVertices);
        for(unsigned i=0;i<mesh.mNumVertices;++i){
            auto& v=vertices[i];
            v.position=convert(mesh.mVertices[i]);
            v.normal=convert(mesh.mNormals[i]);
            if(!finite(v.position)) throw std::runtime_error("Non-finite mesh vertex");
            if(!finite(v.normal) || glm::length(v.normal)<1e-5f) v.normal={0,1,0};
            if(mesh.HasTextureCoords(0)) v.uv=convert(mesh.mTextureCoords[0][i]);
            if(mesh.HasVertexColors(0)){
                const auto& c=mesh.mColors[0][i];
                v.color={c.r,c.g,c.b,c.a};
            }
        }
        auto& indices=part.geometry.indices;
        indices.reserve(3ull*mesh.mNumFaces);
        for(unsigned i=0;i<mesh.mNumFaces;++i){
            const auto& face=mesh.mFaces[i];
            if(face.mNumIndices!=3) continue;
            for(unsigned j=0;j<3;++j){
                if(face.mIndices[j]>=vertices.size()) throw std::runtime_error("Mesh index out of bounds");
                indices.push_back(face.mIndices[j]);
            }
        }
        if(indices.empty()) throw std::runtime_error("Mesh contains no valid triangles");
        if(!mesh.HasBones()) return;
        if(mesh.mNumBones>4096) throw std::runtime_error("Skinned part exceeds the 4096 joint limit");
        // Palette zero is the natural mesh transform for vertices without weights.
        part.joints.push_back({nodeIndex,glm::mat4(1)});
        for(unsigned i=0;i<mesh.mNumBones;++i){
            const auto& bone=*mesh.mBones[i];
            const auto found=nodes.find(bone.mName.C_Str());
            if(found==nodes.end()) throw std::runtime_error(std::string("Unknown joint ")+bone.mName.C_Str());
            part.joints.push_back({found->second,convert(bone.mOffsetMatrix)});
            for(unsigned j=0;j<bone.mNumWeights;++j){
                const auto& weight=bone.mWeights[j];
                if(weight.mWeight<=0 || !std::isfinite(weight.mWeight)) continue;
                auto& v=vertices.at(weight.mVertexId);
                for(int slot=0;slot<4;++slot) if(v.weights[slot]==0){
                    v.joints[slot]=i+1;
                    v.weights[slot]=weight.mWeight;
                    break;
                }
            }
        }
        for(auto& v:vertices){
            const float total=glm::dot(v.weights,glm::vec4(1));
            if(total>0) v.weights/=total;
            else v.weights.x=1;
        }
    }
};
}
ModelData loadModel(const fs::path& assets,const std::string& path){
    const auto root=fs::absolute(assets);
    const auto full=assetPath(root,path);
    if(full.empty()) throw std::runtime_error("Model path must be inside the asset directory");
    Assimp::Importer importer;
    importer.SetIOHandler(new ProjectIO(root)); // ownership transferred to Assimp
    const auto flags=aiProcess_Triangulate|aiProcess_GenSmoothNormals|aiProcess_JoinIdenticalVertices|
        aiProcess_SortByPType|aiProcess_LimitBoneWeights|aiProcess_ValidateDataStructure;
    const auto* scene=importer.ReadFile(full.string(),flags);
    if(!scene || !scene->mRootNode) throw std::runtime_error(importer.GetErrorString());
    Import data(*scene,path);
    data.appendNode(*scene->mRootNode);
    for(const auto& [node,mesh]:data.parts) data.appendMesh(node,*scene->mMeshes[mesh]);
    for(unsigned i=0;i<scene->mNumAnimations;++i) data.appendClip(*scene->mAnimations[i]);
    if(data.output.parts.empty()) throw std::runtime_error("No triangle meshes found");
    return std::move(data.output);
}
}
