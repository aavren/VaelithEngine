#include "engine/assets/Geometry.hpp"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace vaelith {
Bounds Bounds::transformed(const glm::mat4& model) const{
    const glm::vec3 worldCenter=model*glm::vec4(center(),1);
    // Taking absolute basis vectors projects the oriented half-extents back
    // onto the world axes. This also handles negative scale and shear.
    const auto extent=radius();
    const auto r=glm::abs(glm::vec3(model[0]))*extent.x+glm::abs(glm::vec3(model[1]))*extent.y+
        glm::abs(glm::vec3(model[2]))*extent.z;
    return {worldCenter-r,worldCenter+r};
}

namespace {
void face(MeshData& mesh,glm::vec3 center,glm::vec3 right,glm::vec3 up){
    const auto normal=glm::normalize(glm::cross(right,up));
    const auto first=static_cast<unsigned>(mesh.vertices.size());
    const auto x=right*0.5f,y=up*0.5f;
    mesh.vertices.insert(mesh.vertices.end(),{
        {center-x-y,normal,{0,0}},{center+x-y,normal,{1,0}},
        {center+x+y,normal,{1,1}},{center-x+y,normal,{0,1}}});
    mesh.indices.insert(mesh.indices.end(),{first,first+1,first+2,first,first+2,first+3});
}
}
MeshData makeQuad(){
    MeshData mesh;
    face(mesh,{0,0,0},{1,0,0},{0,1,0});
    return mesh;
}
MeshData makePlane(){
    MeshData mesh;
    face(mesh,{0,0,0},{1,0,0},{0,0,-1});
    return mesh;
}
MeshData makeCube(){
    MeshData mesh;
    face(mesh,{0,0,0.5f},{1,0,0},{0,1,0});
    face(mesh,{0,0,-0.5f},{-1,0,0},{0,1,0});
    face(mesh,{0.5f,0,0},{0,0,-1},{0,1,0});
    face(mesh,{-0.5f,0,0},{0,0,1},{0,1,0});
    face(mesh,{0,0.5f,0},{1,0,0},{0,0,-1});
    face(mesh,{0,-0.5f,0},{1,0,0},{0,0,1});
    return mesh;
}

MeshData makeSphere(unsigned sectors,unsigned rings){
    sectors=std::clamp(sectors,3u,256u);
    rings=std::clamp(rings,2u,256u);
    MeshData mesh;
    for(unsigned row=0;row<=rings;++row){
        const float v=static_cast<float>(row)/rings;
        const float latitude=(v-0.5f)*glm::pi<float>();
        for(unsigned col=0;col<=sectors;++col){
            const float u=static_cast<float>(col)/sectors;
            const float angle=u*glm::two_pi<float>();
            const glm::vec3 normal{std::cos(latitude)*std::sin(angle),std::sin(latitude),
                std::cos(latitude)*std::cos(angle)};
            mesh.vertices.push_back({normal*0.5f,normal,{u,v}});
            if(row==rings || col==sectors) continue;
            const auto i=row*(sectors+1)+col,j=i+sectors+1;
            // Each pole needs only one triangle per sector.
            if(row>0) mesh.indices.insert(mesh.indices.end(),{i,i+1,j+1});
            if(row+1<rings) mesh.indices.insert(mesh.indices.end(),{i,j+1,j});
        }
    }
    return mesh;
}

MeshData makeCylinder(unsigned sectors){
    sectors=std::clamp(sectors,3u,256u);
    MeshData mesh;
    mesh.vertices={{{0,0.5f,0},{0,1,0},{0.5f,0.5f}},{{0,-0.5f,0},{0,-1,0},{0.5f,0.5f}}};
    for(unsigned i=0;i<=sectors;++i){
        const float u=static_cast<float>(i)/sectors;
        const float angle=u*glm::two_pi<float>();
        const glm::vec3 normal{std::sin(angle),0,std::cos(angle)};
        const auto top=normal*0.5f+glm::vec3(0,0.5f,0),bottom=top-glm::vec3(0,1,0);
        const glm::vec2 cap{top.x+0.5f,top.z+0.5f};
        const auto j=static_cast<unsigned>(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(),{
            {top,normal,{u,1}},{bottom,normal,{u,0}},{top,{0,1,0},cap},{bottom,{0,-1,0},cap}});
        if(i==sectors) continue;
        mesh.indices.insert(mesh.indices.end(),{j+1,j+5,j+4,j+1,j+4,j,0,j+2,j+6,1,j+7,j+3});
    }
    return mesh;
}
}
