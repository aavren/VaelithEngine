#include "editor/Editor.hpp"
#include "editor/ui/Properties.hpp"
#include <format>
#include <cmath>

namespace vaelith::editor {
using ui::Icon;
namespace {
bool section(const char* title,Icon icon,bool* show=nullptr){
    auto start=ImGui::GetCursorScreenPos();
    ImGui::PushFont(ui::heading);
    auto label=std::string("     ")+title;
    bool expanded=ImGui::CollapsingHeader(label.c_str(),show,ImGuiTreeNodeFlags_DefaultOpen);
    ui::draw(icon,{start.x+30,start.y+ImGui::GetFrameHeight()*.5f},15,ui::purple);
    ImGui::PopFont();
    return expanded;
}
void paintMap(Tilemap& map,int& brush,ui::Properties& fields){
    fields.path("Texture",map.texture);
    fields.integer("Layer",map.layer,-10000,10000);
    fields.integer("Atlas cols",map.columns,1,8192);
    fields.integer("Atlas rows",map.rows,1,8192);
    int w=map.width,h=map.height;
    bool resize=fields.integer("Width",w,1,1024);
    resize|=fields.integer("Height",h,1,1024);
    if(resize){
        std::vector<int> tiles(std::size_t(w)*h,-1);
        for(int y=0;y<std::min(h,map.height);++y)
            for(int x=0;x<std::min(w,map.width);++x)
                tiles[y*w+x]=map.tiles[y*map.width+x];
        map.width=w;map.height=h;
        map.tiles=std::move(tiles);
    }
    brush=std::clamp(brush,-1,map.columns*map.rows-1);
    ImGui::SetNextItemWidth(90);
    ImGui::DragInt("Brush",&brush,1,-1,map.columns*map.rows-1,"%d",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();
    if(ImGui::Button("Fill")){std::ranges::fill(map.tiles,brush);fields.changed=true;}
    ui::caption("Paint with left, erase with right");
    constexpr float side=22;
    if(ImGui::BeginChild("Cells",{0,std::min(190.f,h*side+20)},ImGuiChildFlags_Borders,ImGuiWindowFlags_HorizontalScrollbar)){
        auto p=ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("Map",{w*side,h*side},ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight);
        if(ImGui::IsItemActive()){
            auto mouse=ImGui::GetMousePos();
            int x=int((mouse.x-p.x)/side), y=int((mouse.y-p.y)/side);
            if(x>=0&&y>=0&&x<w&&y<h){
                int tile=ImGui::IsMouseDown(1)?-1:brush;
                if(map.tiles[x+w*y]!=tile){
                    map.tiles[x+w*y]=tile;
                    fields.changed=true;
                }
            }
        }
        auto* list=ImGui::GetWindowDrawList();
        auto min=list->GetClipRectMin(),max=list->GetClipRectMax();
        for(int y=std::max(0,int((min.y-p.y)/side));y<h && p.y+y*side<max.y;++y){
            for(int x=std::max(0,int((min.x-p.x)/side));x<w && p.x+x*side<max.x;++x) {
                int tile=map.tiles[x+y*w];
                ImVec2 a{p.x+x*side,p.y+y*side};
                list->AddRectFilled(a,{a.x+side-1,a.y+side-1},tile<0?ui::base:ui::selection,2);
                if(tile>=0) ui::elide(std::to_string(tile),{a.x+3,a.y+1},side-4);
            }
        }
    }
    ImGui::EndChild();
}
}
void Editor::inspectorPanel(){
    if(inspector.rename) ImGui::SetNextWindowFocus();
    if(!ImGui::Begin("Inspector",&panels.inspector)){ImGui::End();return;}
    auto* entity=scene().find(selection());
    if(!entity){
        inspector.rename=false;
        ui::icon(Icon::Scene,ui::purple,20);
        ImGui::SameLine();
        ImGui::TextUnformatted("Scene properties");
        ImGui::Separator();
        ImGui::BeginDisabled(!editing());
        auto root=project.root();
        ui::Properties fields{root};
        fields.string("Name",scene().name);
        fields.vector("Gravity",scene().gravity);
        if(fields.changed) doc.changed("Scene properties");
        ImGui::EndDisabled();
        if(ImGui::Button("Graphics settings",{-1,0})) panels.graphics=true;
        ui::caption("Select an entity to edit its components.");
        ImGui::End();return;
    }
    if(!editing()){
        ui::caption("Live values   /   Stop to edit");
        ImGui::Separator();
    }
    ImGui::PushID(std::to_string(entity->id).c_str());
    ImGui::BeginDisabled(!editing());
    auto p=ImGui::GetCursorScreenPos();
    float side=ImGui::GetFrameHeight();
    ImGui::GetWindowDrawList()->AddRectFilled(p,{p.x+side,p.y+side},ui::selection,5);
    ui::draw(ui::entityIcon(*entity),{p.x+side/2,p.y+side/2},18,ui::entityTint(*entity));
    ImGui::Dummy({side,side});
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if(inspector.rename){ImGui::SetKeyboardFocusHere();inspector.rename=false;}
    if(ImGui::InputText("##entity name",&entity->name,ImGuiInputTextFlags_AutoSelectAll))
        doc.changed("Rename entity");
    ui::hint("Entity name   F2");
    auto* parent=scene().find(entity->parent);
    ui::caption(std::format("ID {}     /     {}",entity->id,parent?"Child of "+parent->name:"Root entity").c_str());
    inspect(*entity);
    entity=scene().find(selection());
    if(!entity){ImGui::EndDisabled();ImGui::PopID();ImGui::End();return;}
    ImGui::Spacing();
    if(ui::primary("+  Add component",{-1,0})){
        inspector.filter.clear();
        ImGui::OpenPopup("Component list");
    }
    if(ImGui::BeginPopup("Component list")){
        addComponent(*entity);
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
    if(!editing() && entity->audio){
        if(ImGui::Button("Play audio")) simulation.play(entity->id);
        ImGui::SameLine();
        if(ImGui::Button("Stop audio")) simulation.stopAudio(entity->id);
    }
    ImGui::PopID();
    ImGui::End();
}
void Editor::inspectMaterial(Material& material,bool file){
    auto root=project.root();
    ui::Properties f{root};
    f.choice("Shading",material.shading,"Lit\0Unlit\0Toon\0PBR\0");
    f.color("Color",material.color);
    f.path("Diffuse",material.texture);
    if(material.shading!=Shading::Unlit){
        f.path("Normal",material.normalMap);
        f.path("Specular",material.specularMap);
        f.path("Occlusion",material.occlusionMap);
        if(material.shading==Shading::PBR){
            f.number("Metallic",material.metallic,.01f,0,1);
            f.number("Roughness",material.roughness,.01f,.04f,1);
        } else f.number("Shininess",material.shininess,.5f,1,256);
    }
    f.vector("UV tiling",material.tiling);
    f.path("Emissive map",material.emissiveMap);
    f.color("Emissive color",material.emissiveColor);
    f.number("Emission",material.emission,.02f,0,100);
    if(f.changed){
        if(file) asset.dirty=true;
        else doc.changed("Material");
    }
}
void Editor::inspect(Entity& entity){
    auto root=project.root();
    ui::Properties f{root};
    if(section("Transform",Icon::Move)){
        auto& transform=entity.transform;
        f.vector("Position",transform.position,.02f);
        f.vector("Rotation",transform.rotation,.5f);
        f.vector("Scale",transform.scale,.01f);
        f.toggle("Persistent across scenes",entity.persistent);
        if(ImGui::Button("Reset transform")) {transform={};f.changed=true;}
        if(entity.parent){
            ImGui::SameLine();
            if(ImGui::Button("Unparent")){
                if(scene().reparent(entity.id,0)) f.changed=true;
                else notify("Removing the parent would cause shear");
            }
        }
    }
    auto component=[&](const char* title,Icon icon,auto& data,auto controls){
        if(!data) return;
        ImGui::PushID(title);
        bool keep=true;
        if(section(title,icon,&keep)) controls(*data);
        if(!keep){data.reset();f.changed=true;}
        ImGui::PopID();
    };
    component("Mesh renderer",Icon::Cube,entity.mesh,[&](MeshRenderer& m){
        f.choice("Mesh",m.shape,"Cube\0Sphere\0Plane\0Cylinder\0Model\0");
        if(m.shape==Shape::Model) f.path("Model",m.model);
        f.toggle("Visible",m.visible);f.toggle("Cast shadow",m.castShadow);
    });
    if(entity.mesh && section("Material",Icon::Material)){
        inspectMaterial(entity.mesh->material);
        if(ImGui::Button("Save as material...")) {choose(FileTask::Material);files.attach=entity.id;}
    }
    component("Sprite renderer",Icon::Sprite,entity.sprite,[&](SpriteRenderer& s){
        f.path("Texture",s.texture);f.color("Tint",s.color);
        f.integer("Layer",s.layer,-10000,10000);
        f.integer("Columns",s.columns,1,8192);f.integer("Rows",s.rows,1,8192);
        f.integer("Frame",s.frame,0,s.columns*s.rows-1);
        f.number("FPS",s.fps,.1f,0,240);
    });
    component("Tilemap",Icon::Grid,entity.tilemap,[&](Tilemap& map){paintMap(map,inspector.brush,f);});
    component("Camera",Icon::Camera,entity.camera,[&](Camera& c){
        bool was=c.primary;
        f.toggle("Primary",c.primary);
        if(!was && c.primary) for(auto& e:scene().with(&Entity::camera)) e.camera->primary=e.id==entity.id;
        f.toggle("Orthographic",c.orthographic);
        if(c.orthographic) f.number("Height",c.orthoHeight,.1f,.01f,10000);
        else f.number("FOV",c.fov,.2f,1,175);
        f.number("Near",c.nearClip,.01f,.001f,c.farClip-.01f,"%.3f");
        f.number("Far",c.farClip,1,c.nearClip+.01f,100000);
        if(ImGui::Button("Align to scene view")){
            if(scene().setWorld(entity.id,glm::inverse(camera.matrices(1).view))){
                bool primary=c.primary;
                c=camera.lens;c.primary=primary;f.changed=true;
            } else notify("Cannot align through a non-uniformly scaled parent");
        }
    });
    component("Light",Icon::Light,entity.light,[&](Light& l){
        f.choice("Type",l.type,"Directional\0Point\0Spot\0");f.color("Color",l.color);
        f.number("Intensity",l.intensity,.03f,0,1000);
        if(l.type!=LightType::Directional) f.number("Range",l.range,.1f,.01f,10000);
        if(l.type==LightType::Spot) f.number("Angle",l.angle,.2f,1,89);
        if(l.type==LightType::Directional) f.toggle("Shadows",l.shadows);
    });
    component("Rigidbody",Icon::Move,entity.body,[&](Rigidbody& b){
        f.choice("Motion",b.type,"Static\0Dynamic\0Kinematic\0");
        if(b.type==BodyType::Dynamic){
            f.number("Mass",b.mass,.05f,.001f,100000);
            f.toggle("Lock rotation",b.lockRotation);f.vector("Velocity",b.velocity);
        }
        f.number("Friction",b.friction,.01f,0,10);f.number("Restitution",b.restitution,.01f,0,1);
        if(!entity.collider) ui::caption("Add a collider for physics.");
    });
    component("Collider",Icon::Wire,entity.collider,[&](Collider& c){
        f.choice("Shape",c.type,"Box\0Sphere\0Capsule\0");
        f.vector("Size",c.size,.01f,.001f,10000);f.toggle("Trigger",c.trigger);
        f.integer("Layer bits",c.layer,1,65535);f.integer("Mask",c.mask,0,65535);
    });
    component("Character controller",Icon::Move,entity.character,[&](CharacterController& c){
        f.number("Walk speed",c.walkSpeed,.1f,0,1000);f.number("Run speed",c.runSpeed,.1f,0,1000);
        f.number("Jump speed",c.jumpSpeed,.1f,0,1000);f.number("Acceleration",c.acceleration,1,0,10000);
        f.number("Air control",c.airControl,.01f,0,1);
        ui::caption("Call MoveCharacter and Jump from a C++ script. Requires a dynamic body.");
    });
    component("Audio source",Icon::Audio,entity.audio,[&](AudioSource& a){
        f.path("Clip",a.clip);f.number("Volume",a.volume,.01f,0,1);
        f.toggle("Loop",a.loop);f.toggle("Play on start",a.playOnStart);
        f.toggle("Spatial",a.spatial);f.toggle("Music",a.music);
        if(!a.clip.empty() && editing()){
            if(ImGui::Button("Preview")) attempt([&]{previewSound(a);});
            if(sound){ImGui::SameLine();if(ImGui::Button("Stop preview")) sound.reset();}
        }
    });
    if(entity.listener){
        bool keep=true;
        if(section("Audio listener",Icon::Audio,&keep)) ImGui::TextWrapped("Uses this entity's world pose.");
        if(!keep){entity.listener=false;f.changed=true;}
    }
    component("Script",Icon::Script,entity.script,[&](Script& s){
        f.path("Source",s.path);
        if(!s.path.empty() && ImGui::Button("Edit script")) attempt([&]{editAsset(assetPath(root,s.path));});
        if(ImGui::Button("New C++ script...")) {choose(FileTask::Script);files.attach=entity.id;}
        if(ImGui::Button("Attach existing...")) {choose(FileTask::AttachScript);files.attach=entity.id;}
    });
    component("Particle emitter",Icon::Particle,entity.emitter,[&](ParticleEmitter& e){
        f.choice("Shape",e.shape,"Point\0Box\0Sphere\0");
        f.number("Rate",e.rate,.1f,0,10000);f.number("Lifetime",e.lifetime,.01f,.01f,300);
        f.number("Spread",e.spread,.01f,0,200);f.vector("Velocity",e.velocity);f.vector("Gravity",e.gravity);
        f.color("Start color",e.startColor);f.color("End color",e.endColor);
        f.number("Start size",e.startSize,.01f,0,100);f.number("End size",e.endSize,.01f,0,100);
        f.path("Texture",e.texture);f.integer("Limit",e.limit,1,10000);
    });
    component("Network identity",Icon::Wire,entity.network,[&](NetworkIdentity& n){
        int id=int(std::min<std::uint32_t>(n.id,2147483647u));
        int owner=int(std::min<std::uint32_t>(n.owner,2147483647u));
        if(f.integer("Network ID",id,0,2147483647)) n.id=NetworkId(id);
        if(f.integer("Owner",owner,0,2147483647)) n.owner=NetworkId(owner);
        f.toggle("Replicated",n.replicated);
        f.toggle("Interpolate",n.interpolate);
        ui::caption("IDs and owners 0 are assigned by the server. Owner 1 is the host player.");
    });
    component("Animator",Icon::Play,entity.animator,[&](Animator& a){
        const bool hasModel=entity.mesh && entity.mesh->shape==Shape::Model && !entity.mesh->model.empty();
        const auto clips=hasModel ? renderer.animationClips(entity.mesh->model)
                                  : std::vector<std::pair<std::string,float>>{};
        auto clipLabel=[&](int index){
            if(index<0 || index>=int(clips.size())) return std::format("Clip {}",index);
            return std::format("{}  {}",clips[index].first.empty()?std::format("Clip {}",index):clips[index].first,
                               index+1);
        };
        auto clipRow=[&](const char* label,int& index,bool allowNone){
            if(clips.empty()){f.integer(label,index,0,10000);return;}
            // Clamp a stale clip index after switching model files.
            int maxIndex=int(clips.size())-1;
            int current=allowNone&&index<0?0:std::clamp(index,0,maxIndex);
            if(!allowNone && index!=current){index=current;f.changed=true;}
            std::string items;
            if(allowNone) items+="None";
            items.push_back('\0');
            for(int i=0;i<int(clips.size());++i){
                items+=clipLabel(i);
                items.push_back('\0');
            }
            int selected=allowNone?current+1:current;
            f.row(label);
            const auto choices=items.c_str();
            bool edit=ImGui::Combo("##value",&selected,choices);
            if(edit){
                index=allowNone?selected-1:selected;
                f.changed=true;
            }
            f.end(edit);
        };
        f.toggle("Playing",a.playing);f.toggle("Loop",a.loop);
        clipRow("Clip",a.clip,false);
        const float duration=clips.empty()?0.f:clips[std::clamp(a.clip,0,int(clips.size())-1)].second;
        if(previewAnimation && previewEntity==entity.id) previewDuration=duration>0?duration:0.f;
        if(duration>0 && std::isfinite(duration)) ui::caption(std::format("{:.2f} seconds",duration).c_str());
        clipRow("Blend clip",a.blendClip,true);
        f.number("Blend",a.blend,.01f,0,1);
        f.number("Speed",a.speed,.01f,-20,20);
        const bool active=previewAnimation && previewEntity==entity.id;
        if(active){
            if(previewDuration>0 && std::isfinite(previewDuration)){
                f.row("Preview time");
                ImGui::SliderFloat("##value",&previewTime,0.f,previewDuration,"%.2f s",ImGuiSliderFlags_AlwaysClamp);
                f.end(false);
            }
            f.row("Preview loop");
            ImGui::Checkbox("##value",&previewLoop);
            f.end(false);
            f.row("Preview speed");
            ImGui::DragFloat("##value",&previewSpeed,.01f,-20.f,20.f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            f.end(false);
        } else if(duration>0 && std::isfinite(duration)){
            f.row("Time");
            bool edited=ImGui::SliderFloat("##value",&a.time,0.f,duration,"%.2f s",ImGuiSliderFlags_AlwaysClamp);
            f.end(edited);
        } else f.number("Time",a.time,.01f,0,1e6f);
        if(ImGui::Button(active?"Stop preview":"Preview")){
            previewAnimation=!active;
            previewEntity=active?0:entity.id;
            previewDuration=duration>0?duration:0.f;
            if(previewAnimation){
                previewSpeed=std::isfinite(a.speed)?a.speed:1.f;
                previewLoop=a.loop;
                previewTime=a.time;
                if(previewDuration>0){
                    if(previewLoop){
                        previewTime=std::fmod(std::max(0.f,previewTime),previewDuration);
                    } else previewTime=std::clamp(previewTime,0.f,previewDuration);
                }
            }
        }
        ui::hint("Non-destructive scene preview with its own time, loop and speed");
        ImGui::SameLine();
        if(ImGui::Button("Rewind")){
            if(active) previewTime=0;
            else {a.time=0;f.changed=true;}
        }
        if(!hasModel) ui::caption("Add a Model mesh renderer to read clip names.");
        else if(clips.empty()) ui::caption("This model has no animation clips.");
        else ui::caption("Pick clips by name, scrub time or preview in the viewport.");
    });
    component("Terrain",Icon::Terrain,entity.terrain,[&](Terrain& t){
        f.integer("Seed",t.seed,-1000000,1000000);
        f.integer("Chunk size",t.chunkSize,8,128);f.integer("Distance",t.distance,1,12);
        f.number("Height",t.height,.1f,0,500);f.number("Frequency",t.frequency,.001f,.001f,1,"%.3f");
        f.path("Heightmap",t.heightmap);f.path("Texture",t.texture);f.color("Tint",t.color);
    });
    if(entity.terrain && editing()){
        if(ImGui::Button("Open terrain editor",{-1,0})) panels.terrain=true;
    }
    component("Game UI",Icon::Widget,entity.ui,[&](UIElement& w){
        f.choice("Widget",w.type,"Label\0Image\0Button\0Panel\0Progress\0");
        f.toggle("Visible",w.visible);f.toggle("Pause only",w.pauseOnly);
        f.vector("Anchor",w.anchor,.01f,0,1);f.vector("Offset",w.offset,1);f.vector("Size",w.size,1,1,10000);
        f.color("Color",w.color);
        if(w.type==Widget::Image) f.path("Image",w.image);
        if(w.type==Widget::Label || w.type==Widget::Button){
            f.string("Text",w.text);f.number("Font size",w.fontSize,.5f,6,256);
        }
        if(w.type==Widget::Button) f.string("Action",w.action);
        if(w.type==Widget::Progress) f.number("Value",w.value,.01f,0,1);
    });
    if(!entity.prefab.empty() && editing()){
        ImGui::SeparatorText("Prefab instance");
        ui::caption(entity.prefab.c_str());
        if(ImGui::Button("Update from prefab")){
            auto file=assetPath(root,entity.prefab);
            if(file.empty() || file.extension()!=".prefab") notify("Prefab source is outside this project");
            else {
                const Id target=entity.id;
                if(updatePrefabInstance(scene(),target,file)){
                    doc.changed("Update prefab instance");
                    notify("Updated prefab instance; root transform and name preserved");
                } else notify("Could not update the prefab instance");
            }
        }
    }
    if(f.changed && editing()) doc.changed("Edit component");
}
void Editor::addComponent(Entity& entity){
    if(ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ui::search("##component filter",inspector.filter,205);
    ImGui::Separator();
    bool found=false;
    auto option=[&](const char* label,auto& data){
        if(data || !ui::contains(label,inspector.filter)) return;
        found=true;
        if(ImGui::MenuItem(label)){
            data.emplace();
            doc.changed("Add component");
        }
    };
    option("Mesh renderer",entity.mesh);option("Sprite renderer",entity.sprite);option("Tilemap",entity.tilemap);
    option("Camera",entity.camera);option("Light",entity.light);option("Rigidbody",entity.body);
    option("Collider",entity.collider);option("Character controller",entity.character);
    option("Audio source",entity.audio);
    if(!entity.listener && ui::contains("Audio listener",inspector.filter)){
        found=true;
        if(ImGui::MenuItem("Audio listener")){
            entity.listener=true;
            doc.changed("Add audio listener");
        }
    }
    option("Script",entity.script);option("Particle emitter",entity.emitter);option("Animator",entity.animator);
    option("Network identity",entity.network);
    option("Terrain",entity.terrain);option("Game UI",entity.ui);
    if(!found) ui::caption("No matching components");
}
}
