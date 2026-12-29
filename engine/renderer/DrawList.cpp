#include "engine/renderer/DrawList.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace vaelith::gl {
Frustum::Frustum(const glm::mat4& vp){
    // Clip space is bounded by -w <= x,y,z <= w. Each inequality gives
    // one plane in world space after adding or subtracting a row of VP.
    const auto rows=glm::transpose(vp);
    for(int i=0;i<3;++i){
        planes[2*i]=rows[3]+rows[i];
        planes[2*i+1]=rows[3]-rows[i];
    }
}
bool Frustum::visible(const Bounds& bounds) const{
    const auto center=bounds.center(),r=bounds.radius();
    for(const auto& plane:planes){
        const auto n=glm::vec3(plane);
        const float reach=glm::dot(glm::abs(n),r);
        if(glm::dot(n,center)+plane.w+reach<0) return false;
    }
    return true;
}
void Surface::bind(Program& program,bool shadow) const{
    if(doubleSided) glDisable(GL_CULL_FACE);
    else glEnable(GL_CULL_FACE);
    glFrontFace(clockwise?GL_CW:GL_CCW);
    glBindTextureUnit(0,diffuse);
    program.set("skinBase",palette);
    if(shadow) return;
    glBindTextureUnit(1,normal);
    glBindTextureUnit(2,specular);
    glBindTextureUnit(4,occlusion);
    glBindTextureUnit(5,emissive);
    glBindTextureUnit(7,layer1);
    glBindTextureUnit(8,layer2);
    program.set("hasLayer1",int(layer1!=0));
    program.set("hasLayer2",int(layer2!=0));
    program.set("layer1Color",glm::vec3(layer1Color[0],layer1Color[1],layer1Color[2]));
    program.set("layer2Color",glm::vec3(layer2Color[0],layer2Color[1],layer2Color[2]));
    program.set("layerTiling",layerTiling);
    program.set("shading",static_cast<int>(mode));
    program.set("hasNormal",int(normal!=0));
    program.set("hasSpecular",int(specular!=0));
    program.set("hasOcclusion",int(occlusion!=0));
    program.set("hasEmissive",int(emissive!=0));
    program.set("emissiveColor",glm::vec3(emissiveColor[0],emissiveColor[1],emissiveColor[2]));
    program.set("softParticle",int(softParticle));
    program.set("sprite",int(sprite));
    program.set("properties",glm::vec4(shininess,metallic,roughness,emission));
}

void Pass::merge(std::vector<Instance>& instances){
    for(const auto& item:items){
        if(batches.empty() || item.mesh!=batches.back().mesh || item.surface!=batches.back().surface)
            batches.push_back({item.mesh,item.surface,static_cast<unsigned>(instances.size()),0});
        ++batches.back().count;
        instances.push_back(item.instance);
    }
}

DrawList::DrawList(Resources& r,TerrainMeshes& t,const Lighting& l,const View& v,
                   const RenderOptions& o,RenderStats& s):
    resources(r),terrain(t),lighting(l),view(v),options(o),stats(s),
    camera(v.projection*v.view){
    for(int i=0;i<l.cascades;++i) lightCascades.emplace_back(l.cascadeVP[i]);
}

float DrawList::depth(glm::vec3 center) const{
    return -(view.view*glm::vec4(center,1)).z;
}

void DrawList::surface(Id id,const Mesh& mesh,const glm::mat4& world,const Material& m,bool castShadow,
                       bool twoSided,int skin,const Terrain* terrainLayers){
    if(m.color.a<=0.001f) return;
    auto bounds=mesh.bounds.transformed(world);
    if(skin>=0){
        // Weighted skinning produces a convex combination of joint positions.
        // Their union is a conservative box even when a limb bends out of rest.
        bounds=mesh.bounds.transformed(world*palette.at(skin));
        for(std::size_t i=skin+1;i<palette.size();++i){
            const auto part=mesh.bounds.transformed(world*palette[i]);
            bounds.min=glm::min(bounds.min,part.min);
            bounds.max=glm::max(bounds.max,part.max);
        }
    }
    if(cullDistance>0 && glm::length(bounds.center()-view.eye)-glm::length(bounds.radius())>cullDistance){
        ++stats.culled;
        return;
    }
    const bool visible=camera.visible(bounds);
    bool inShadow=false;
    if(lighting.shadow && castShadow)
        for(const auto& cascade:lightCascades)
            if(cascade.visible(bounds)){inShadow=true;break;}
    const bool caster=lighting.shadow && castShadow && inShadow;
    if(!visible) stats.culled++;
    if(!caster && !visible) return;
    const auto& base=resources.image(m.texture);
    const bool transparent=m.color.a<0.999f || mesh.transparent || base.transparent;
    Surface s;
    s.diffuse=base.texture.name;
    s.mode=m.shading;
    s.shininess=m.shininess;
    s.metallic=m.metallic;
    s.roughness=m.roughness;
    s.emission=m.emission;
    s.emissiveColor={m.emissiveColor.r,m.emissiveColor.g,m.emissiveColor.b};
    s.palette=skin;
    if(terrainLayers){
        if(!terrainLayers->layer1Texture.empty()){
            s.layer1=resources.image(terrainLayers->layer1Texture).texture.name;
            s.layer1Color={terrainLayers->layer1Color.r,terrainLayers->layer1Color.g,terrainLayers->layer1Color.b};
        }
        if(!terrainLayers->layer2Texture.empty()){
            s.layer2=resources.image(terrainLayers->layer2Texture).texture.name;
            s.layer2Color={terrainLayers->layer2Color.r,terrainLayers->layer2Color.g,terrainLayers->layer2Color.b};
        }
        s.layerTiling=terrainLayers->layerTiling;
    }
    s.doubleSided=twoSided;
    s.clockwise=glm::determinant(glm::mat3(world))<0;
    Item item{&mesh,s,{world,m.color,{0,0,m.tiling.x,m.tiling.y},splitId(id)},depth(bounds.center())};
    if(caster && !transparent) shadows.items.push_back(item);
    if(!visible) return;
    if(options.bounds) boxes.push_back(bounds);
    if(!m.normalMap.empty()) item.surface.normal=resources.image(m.normalMap).texture.name;
    if(!m.specularMap.empty()) item.surface.specular=resources.image(m.specularMap).texture.name;
    if(!m.occlusionMap.empty()) item.surface.occlusion=resources.image(m.occlusionMap).texture.name;
    if(!m.emissiveMap.empty()) item.surface.emissive=resources.image(m.emissiveMap).texture.name;
    (transparent?alpha:opaque).items.push_back(item);
}

void DrawList::imported(const Entity& entity,const glm::mat4& world){
    const auto& renderer=*entity.mesh;
    const auto& model=resources.model(renderer.model);
    if(model.parts.empty()){
        Material missing;
        missing.color={1,0,0.65f,1};
        missing.shading=Shading::Unlit;
        surface(entity.id,resources.primitive(Shape::Cube),world,missing,false);
        return;
    }
    const auto pose=model.skeleton.pose(entity.animator?&*entity.animator:nullptr);
    for(const auto& part:model.parts){
        auto m=renderer.material;
        const auto& imported=part->material;
        m.color*=imported.color;
        if(m.texture.empty()) m.texture=imported.texture;
        if(m.normalMap.empty()) m.normalMap=imported.normalMap;
        if(m.specularMap.empty()) m.specularMap=imported.specularMap;
        if(m.occlusionMap.empty()) m.occlusionMap=imported.occlusionMap;
        if(m.emissiveMap.empty()) m.emissiveMap=imported.emissiveMap;
        if(m.emission<=0) m.emission=imported.emission;
        if(m.metallic==0) m.metallic=imported.metallic;
        if(m.roughness==0.5f) m.roughness=imported.roughness;
        if(m.shininess==32 && imported.shininess>0) m.shininess=imported.shininess;
        int skin=-1;
        auto transform=world;
        if(part->joints.empty()) transform*=pose.at(part->node);
        else{
            skin=static_cast<int>(palette.size());
            for(auto& joint:part->joints)
                palette.push_back(pose.at(joint.node)*joint.inverseBind);
        }
        surface(entity.id,part->mesh,transform,m,renderer.castShadow,part->doubleSided,skin);
    }
}

void DrawList::scatterModel(Id id,const std::string& path,const glm::mat4& world,bool castShadow){
    const auto& model=resources.model(path);
    if(model.parts.empty()) return;
    const auto pose=model.skeleton.pose();
    for(const auto& part:model.parts){
        auto transform=world;
        int skin=-1;
        if(part->joints.empty()) transform*=pose.at(part->node);
        else{
            skin=static_cast<int>(palette.size());
            for(auto& joint:part->joints)
                palette.push_back(pose.at(joint.node)*joint.inverseBind);
        }
        surface(id,part->mesh,transform,part->material,castShadow,part->doubleSided,skin);
    }
}

void DrawList::sprite(Id id,const glm::mat4& world,const Image& image,glm::vec4 color,
                      int layer,int frame,int columns,int rows){
    if(color.a<=0.001f) return;
    const auto bounds=resources.quad.bounds.transformed(world);
    if(!camera.visible(bounds)){
        ++stats.culled;
        return;
    }
    if(options.bounds) boxes.push_back(bounds);
    columns=std::clamp(columns,1,8192);
    rows=std::clamp(rows,1,8192);
    frame=std::max(frame,0)%(columns*rows);
    const glm::vec2 cell=1.0f/glm::vec2(columns,rows);
    const auto origin=glm::vec2(frame%columns,frame/columns)*cell;
    const auto inset=glm::min(cell,1.0f/glm::vec2(image.width,image.height))*0.5f;
    const glm::vec4 uv(origin+inset,cell-2.0f*inset);
    Surface s;
    s.mode=Shading::Unlit;
    s.diffuse=image.texture.name;
    s.doubleSided=s.sprite=true;
    sprites.items.push_back({&resources.quad,s,{world,color,uv,splitId(id)},depth(bounds.center()),layer});
}

void DrawList::emitSprites(const Entity& entity,const glm::mat4& world){
    if(entity.sprite){
        const auto& s=*entity.sprite;
        sprite(entity.id,world,resources.image(s.texture),s.color,s.layer,s.frame,s.columns,s.rows);
    }
    if(!entity.tilemap) return;
    const auto& map=*entity.tilemap;
    if(map.width<=0 || map.height<=0) return;
    const auto& image=resources.image(map.texture);
    const auto cells=std::min(map.tiles.size(),std::size_t(map.width)*map.height);
    for(std::size_t i=0;i<cells;++i){
        if(map.tiles[i]<0) continue;
        const float x=static_cast<float>(i%map.width)-(map.width-1)*0.5f;
        const float y=(map.height-1)*0.5f-static_cast<float>(i/map.width);
        sprite(entity.id,glm::translate(world,{x,y,0}),image,glm::vec4(1),map.layer,
            map.tiles[i],map.columns,map.rows);
    }
}

void DrawList::emitParticles(){
    const auto cameraBasis=glm::mat4(glm::transpose(glm::mat3(view.view)));
    for(const auto& p:options.particles){
        if(p.size<=0 || p.color.a<0.001f) continue;
        const auto pos=glm::translate(glm::mat4(1),p.position);
        const auto world=glm::scale(pos*cameraBasis,glm::vec3(p.size));
        if(!camera.visible(resources.quad.bounds.transformed(world))){
            ++stats.culled;
            continue;
        }
        Surface s;
        s.mode=Shading::Unlit;
        s.diffuse=resources.image(p.texture).texture.name;
        s.softParticle=p.texture.empty();
        s.doubleSided=true;
        particles.items.push_back({&resources.quad,s,{world,p.color},depth(p.position)});
    }
}
void DrawList::gather(const Scene& scene){
    terrain.retire(scene);
    cullDistance=std::max(0.0f,scene.graphics.objectCullDistance);
    for(const auto& [id,e]:scene.entities){
        if(!e.mesh && !e.sprite && !e.tilemap && !e.terrain) continue;
        const auto world=scene.world(id);
        if(e.mesh && e.mesh->visible){
            const auto& m=*e.mesh;
            if(m.shape==Shape::Model) imported(e,world);
            else surface(id,resources.primitive(m.shape),world,m.material,m.castShadow,m.shape==Shape::Plane);
        }
        if(e.terrain && std::abs(glm::determinant(world))>1e-8f){
            Material ground;
            ground.texture=e.terrain->texture;
            ground.color={e.terrain->color,1};
            ground.occlusionMap.clear();
            const auto eye=glm::vec3(glm::inverse(world)*glm::vec4(view.eye,1));
            for(const auto& renderChunk:terrain.update(id,*e.terrain,resources.root(),eye)){
                surface(id,*renderChunk.mesh,world,ground,e.terrain->castShadow,true,-1,&*e.terrain);
                if(e.terrain->scatterModel.empty() || renderChunk.chunk->scatter.empty()) continue;
                for(const auto& point:renderChunk.chunk->scatter){
                    const auto local=glm::translate(glm::mat4(1),point.position)*
                        glm::rotate(glm::mat4(1),point.yaw,glm::vec3(0,1,0))*
                        glm::scale(glm::mat4(1),glm::vec3(point.scale));
                    scatterModel(id,e.terrain->scatterModel,world*local,e.terrain->castShadow);
                }
            }
        }
        if(e.sprite || e.tilemap) emitSprites(e,world);
    }
    emitParticles();
    auto byState=[](const Item& a,const Item& b){
        if(a.mesh!=b.mesh) return std::less<const Mesh*>{}(a.mesh,b.mesh);
        return a.surface<b.surface;
    };
    auto backToFront=[](const Item& a,const Item& b){
        if(a.layer!=b.layer) return a.layer<b.layer;
        return a.depth>b.depth;
    };
    std::sort(opaque.items.begin(),opaque.items.end(),byState);
    std::sort(shadows.items.begin(),shadows.items.end(),byState);
    std::stable_sort(alpha.items.begin(),alpha.items.end(),backToFront);
    std::stable_sort(sprites.items.begin(),sprites.items.end(),backToFront);
    std::stable_sort(particles.items.begin(),particles.items.end(),backToFront);
    instances.reserve(opaque.items.size()+shadows.items.size()+alpha.items.size()+sprites.items.size()+
        particles.items.size());
    for(Pass* pass:{&shadows,&opaque,&alpha,&sprites,&particles}) pass->merge(instances);
}
void DrawBuffers::upload(const DrawList& list){
    if(!list.instances.empty())
        glNamedBufferData(instances.name,list.instances.size()*sizeof(Instance),list.instances.data(),GL_STREAM_DRAW);
    if(!list.palette.empty())
        glNamedBufferData(palette.name,list.palette.size()*sizeof(glm::mat4),list.palette.data(),GL_STREAM_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER,1,list.palette.empty()?0:palette.name);
}
void DrawBuffers::draw(const Pass& pass,Program& program,RenderStats& stats,bool shadow) const{
    program.use();
    for(const auto& batch:pass.batches){
        batch.surface.bind(program,shadow);
        batch.mesh->draw(instances.name,batch.first,batch.count,stats);
    }
    glFrontFace(GL_CCW);
    glDisable(GL_CULL_FACE);
}
}
