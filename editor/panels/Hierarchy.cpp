#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <algorithm>
#include <format>
#include <unordered_map>

namespace vaelith::editor {
using ui::Icon;
void Editor::select(Id id){
    if(!scene().find(id)) id=0;
    selection()=id;
    if(editing()) doc.multiSelection.clear();
    inspector.rename=false;
    for(auto* entity=scene().find(id);entity && entity->parent;entity=scene().find(entity->parent))
        collapsed.erase(entity->parent);
}
void Editor::toggleSelect(Id id){
    if(!editing()){select(id);return;}
    if(!id){select(0);return;}
    if(!scene().find(id)) return;
    auto& extra=doc.multiSelection;
    if(id==doc.selection){
        if(extra.empty()){select(0);return;}
        doc.selection=extra.back();
        extra.pop_back();
    } else if(auto it=std::ranges::find(extra,id);it!=extra.end()){
        extra.erase(it);
    } else {
        if(doc.selection) extra.push_back(doc.selection);
        doc.selection=id;
        collapsed.clear(); // keep ancestor paths visible only when selecting normally
        for(auto* entity=scene().find(id);entity && entity->parent;entity=scene().find(entity->parent))
            collapsed.erase(entity->parent);
    }
    inspector.rename=false;
}
bool Editor::isSelected(Id id){
    if(!id) return false;
    if(id==selection()) return true;
    return editing() && std::ranges::find(doc.multiSelection,id)!=doc.multiSelection.end();
}
std::vector<Id> Editor::selectedIds(){
    std::vector<Id> ids;
    if(editing()){
        if(selection()) ids.push_back(selection());
        for(Id id:doc.multiSelection)
            if(id!=selection() && scene().find(id)) ids.push_back(id);
    } else if(selection()) ids.push_back(selection());
    return ids;
}
void Editor::duplicateSelected(){
    if(!editing()) return;
    const auto ids=selectedIds();
    if(ids.empty()) return;
    // Skip descendants whose ancestor is also selected; duplicating the ancestor copies them.
    std::vector<Id> roots;
    for(Id id:ids){
        const auto* entity=doc.scene.find(id);
        if(!entity) continue;
        bool nested=false;
        for(auto* parent=doc.scene.find(entity->parent);parent;parent=doc.scene.find(parent->parent))
            if(std::ranges::find(ids,parent->id)!=ids.end()){nested=true;break;}
        if(!nested) roots.push_back(id);
    }
    std::vector<Id> copies;
    for(Id id:roots){
        if(auto copy=doc.scene.duplicate(id)) copies.push_back(copy);
    }
    if(copies.empty()) return;
    select(copies.back());
    doc.multiSelection.assign(copies.begin(),copies.end()-1);
    doc.changed(copies.size()>1?"Duplicate entities":"Duplicate entity");
}
void Editor::removeSelected(){
    if(!editing()) return;
    const auto ids=selectedIds();
    if(ids.empty()) return;
    int removed=0;
    for(Id id:ids){
        if(!doc.scene.find(id)) continue;
        doc.scene.destroy(id);
        ++removed;
    }
    if(!removed) return;
    select(0);
    doc.changed(removed>1?"Delete entities":"Delete entity");
}
void Editor::createMenu(){
    auto create=[this](const char* name, auto customize){
        if(!ImGui::MenuItem(name)) return;
        auto& entity=doc.scene.create(name);
        customize(entity);
        select(entity.id);
        panels.inspector=true;
        doc.changed("Create entity");
    };
    create("Empty entity",[](Entity&){});
    if(ImGui::BeginMenu("3D objects")){
        auto primitive=[&](const char* label,Shape shape){
            create(label,[shape](Entity& entity){
                entity.mesh.emplace().shape=shape;
                if(shape!=Shape::Plane) entity.transform.position.y=.5f;
            });
        };
        primitive("Cube",Shape::Cube);
        primitive("Sphere",Shape::Sphere);
        primitive("Cylinder",Shape::Cylinder);
        primitive("Plane",Shape::Plane);
        create("Terrain",[](Entity& e){e.terrain.emplace();});
        ImGui::EndMenu();
    }
    if(ImGui::BeginMenu("2D objects")){
        create("Sprite",[](Entity& e){e.sprite.emplace();});
        create("Tilemap",[](Entity& e){
            auto& map=e.tilemap.emplace();map.width=8;map.height=8;map.tiles.resize(64,0);
        });
        ImGui::EndMenu();
    }
    if(ImGui::BeginMenu("Lights")){
        auto light=[&](const char* label,LightType type) {
            create(label,[type](Entity& e){
                e.light.emplace().type=type;
                e.transform.position.y=4;
                e.transform.rotation={-55,-30,0};
            });
        };
        light("Directional light",LightType::Directional);
        light("Point light",LightType::Point);
        light("Spotlight",LightType::Spot);
        ImGui::EndMenu();
    }
    create("Camera",[this](Entity& e){
        e.camera=camera.lens;
        e.camera->primary=scene().cameraId()==e.id;
        e.transform.setMatrix(glm::inverse(camera.matrices(1).view));
    });
    create("Particle emitter",[](Entity& e){e.emitter.emplace();});
    create("Audio source",[](Entity& e){e.audio.emplace();});
    if(ImGui::BeginMenu("Game UI")){
        auto widget=[&](const char* name,Widget type){
            create(name,[type,name](Entity& e){
                auto& item=e.ui.emplace();
                item.type=type;
                if(type==Widget::Button || type==Widget::Label) item.text=name;
                if(type==Widget::Button) item.color={.24f,.38f,.40f,1};
                if(type==Widget::Panel) item.color={.09f,.10f,.11f,.88f};
                if(type==Widget::Progress) item.color={.3f,.8f,.55f,1};
            });
        };
        widget("Label",Widget::Label);widget("Image",Widget::Image);widget("Button",Widget::Button);
        widget("Panel",Widget::Panel);widget("Progress bar",Widget::Progress);
        ImGui::EndMenu();
    }
}
void Editor::hierarchyPanel(){
    if(!ImGui::Begin("Hierarchy",&panels.hierarchy)){ImGui::End();return;}
    float h=ImGui::GetFrameHeight();
    ui::search("##filter hierarchy",hierarchyFilter,std::max(40.f,ImGui::GetContentRegionAvail().x-h-7));
    ImGui::SameLine();
    ImGui::BeginDisabled(!editing());
    if(ui::tool(Icon::Add,"Create entity",false,ui::purple,h)) ImGui::OpenPopup("Create");
    if(ImGui::BeginPopup("Create")){createMenu();ImGui::EndPopup();}
    ImGui::EndDisabled();
    // Mutate after drawing rows. A drop can create or delete an entire subtree.
    std::function<void()> pending;
    auto drop=[&](Id target){
        if(!editing() || !ImGui::BeginDragDropTarget()) return;
        if(auto* payload=ImGui::AcceptDragDropPayload("VAELITH_ID")){
            auto child=*static_cast<const Id*>(payload->Data);
            pending=[this,child,target]{
                if(doc.scene.reparent(child,target)){
                    doc.changed("Change parent");
                    select(child);
                } else notify("Parent would cause a cycle or a sheared transform");
            };
        }
        if(auto* payload=ImGui::AcceptDragDropPayload("VAELITH_FILE")){
            fs::path file=static_cast<const char*>(payload->Data);
            pending=[this,file,target]{useAsset(file,target);};
        }
        ImGui::EndDragDropTarget();
    };
    ImGui::Separator();
    auto root=ImGui::GetCursorScreenPos();
    float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    if(ImGui::InvisibleButton("Scene root",{width,h})) select(0);
    drop(0);
    ui::hint("Drop an entity here to unparent it");
    ui::draw(Icon::Scene,{root.x+10,root.y+h/2},17,ui::purple);
    ImGui::PushFont(ui::heading);
    ui::elide(scene().name,{root.x+27,root.y+(h-ImGui::GetTextLineHeight())*.5f},width-63);
    ImGui::PopFont();
    auto count=std::to_string(scene().entities.size());
    auto numberSize=ImGui::CalcTextSize(count.c_str());
    ImGui::GetWindowDrawList()->AddText({root.x+width-numberSize.x-3,root.y+(h-numberSize.y)*.5f},
                                       ui::muted,count.c_str());
    auto& entities=scene().entities;
    auto matchesFilter=[&](const Entity& e){
        if(hierarchyFilter.empty() || ui::contains(e.name,hierarchyFilter) ||
           ui::contains(std::to_string(e.id),hierarchyFilter)) return true;
        const char* components[]={"mesh","sprite","tilemap","camera","light","rigidbody","collider",
                                  "character","audio","listener","script","network","animator","emitter",
                                  "terrain","ui","prefab","persistent"};
        bool present[]={e.mesh.has_value(),e.sprite.has_value(),e.tilemap.has_value(),e.camera.has_value(),
                        e.light.has_value(),e.body.has_value(),e.collider.has_value(),e.character.has_value(),
                        e.audio.has_value(),e.listener,e.script.has_value(),e.network.has_value(),
                        e.animator.has_value(),e.emitter.has_value(),e.terrain.has_value(),e.ui.has_value(),
                        !e.prefab.empty(),e.persistent};
        for(std::size_t i=0;i<std::size(components);++i)
            if(present[i] && ui::contains(components[i],hierarchyFilter)) return true;
        return false;
    };
    std::unordered_map<Id,std::vector<Id>> children;
    for(const auto& [id,e]:entities)
        children[e.parent].push_back(id);
    struct Row{Id id;int depth;};
    std::vector<Row> rows;
    auto append=[&](Id parent,int depth){
        auto it=children.find(parent);
        if(it!=children.end())
            for(auto id=it->second.rbegin();id!=it->second.rend();++id)
                rows.push_back({*id,depth});
    };
    append(0,0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,1});
    auto* out=ImGui::GetWindowDrawList();
    int matches=0;
    while(!rows.empty()){
        auto [id,depth]=rows.back();
        rows.pop_back();
        auto& entity=entities.at(id);
        bool hasChildren=children.contains(id);
        bool opened=!collapsed.contains(id);
        if(opened || !hierarchyFilter.empty()) append(id,depth+1);
        if(!matchesFilter(entity)) continue;
        ++matches;
        ImGui::PushID(std::to_string(id).c_str());
        auto pos=ImGui::GetCursorScreenPos();
        float start=pos.x+std::min(depth*16.f,width*.45f);
        float center=pos.y+h/2;
        bool clicked=ImGui::InvisibleButton("row",{width,h});
        bool hover=ImGui::IsItemHovered();
        bool eye=entity.mesh && ImGui::GetMousePos().x>pos.x+width-24;
        if(clicked) {
            if(hasChildren && ImGui::GetMousePos().x<start+17){
                if(opened) collapsed.insert(id);else collapsed.erase(id);
            } else if(eye && editing()){
                entity.mesh->visible=!entity.mesh->visible;
                doc.changed("Toggle visibility");
            } else if(editing() && (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift)) toggleSelect(id);
            else select(id);
        }
        if(hover && ImGui::IsMouseDoubleClicked(0)) {select(id);frameEntity(id);}
        if(hover && ImGui::IsMouseClicked(1)) select(id);
        if(editing() && ImGui::BeginDragDropSource()){
            ImGui::SetDragDropPayload("VAELITH_ID",&id,sizeof(id));
            ImGui::TextUnformatted(entity.name.c_str());
            ImGui::EndDragDropSource();
        }
        drop(id);
        if(ImGui::BeginPopupContextItem("Entity actions")){
            if(ImGui::MenuItem("Frame","F")) frameEntity(id);
            ImGui::BeginDisabled(!editing());
            if(ImGui::MenuItem("Rename","F2")){inspector.rename=true;panels.inspector=true;}
            if(ImGui::MenuItem("Duplicate","Ctrl+D")) pending=[this]{duplicateSelected();};
            if(ImGui::MenuItem("Create child")) pending=[this,id]{
                auto& child=doc.scene.create("Child");child.parent=id;select(child.id);doc.changed("Create child");};
            if(ImGui::MenuItem("Unparent",nullptr,false,entity.parent!=0)) pending=[this,id]{
                if(doc.scene.reparent(id,0)) doc.changed("Unparent");
                else notify("Cannot remove parent without shear");
            };
            if(ImGui::BeginMenu("Add component")){
                inspector.filter.clear();
                addComponent(entity);
                ImGui::EndMenu();
            }
            if(ImGui::MenuItem("Create and attach C++ script...")) {choose(FileTask::Script);files.attach=id;}
            if(ImGui::MenuItem("Attach existing script...")) {choose(FileTask::AttachScript);files.attach=id;}
            if(entity.script && !entity.script->path.empty() && ImGui::MenuItem("Open script"))
                attempt([&]{editAsset(assetPath(project.root(),entity.script->path));});
            if(ImGui::MenuItem("Save as prefab...")) choose(FileTask::Prefab);
            ImGui::Separator();
            if(ImGui::MenuItem("Delete subtree","Delete")) pending=[this]{removeSelected();};
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        bool active=isSelected(id);
        if(active || hover)
            out->AddRectFilled(pos,{pos.x+width,pos.y+h},active?ui::selection:ui::rule,4);
        if(active) out->AddRectFilled(pos,{pos.x+3,pos.y+h},ui::purple,2);
        if(depth>0) out->AddLine({start-8,pos.y},{start-8,pos.y+h},ui::rule,1);
        if(hasChildren)
            ui::draw(opened?Icon::Expand:Icon::Arrow,{start+9,center},12,ui::muted);
        ui::draw(ui::entityIcon(entity),{start+27,center},16,ui::entityTint(entity));
        bool showEye=entity.mesh && (hover || !entity.mesh->visible);
        ui::elide(entity.name,{start+42,center-ImGui::GetTextLineHeight()*.5f},
            width-(start-pos.x)-42-(showEye?24:4),entity.mesh && !entity.mesh->visible ? ui::muted : ui::text);
        if(showEye) ui::draw(entity.mesh->visible?Icon::Eye:Icon::EyeOff,{pos.x+width-12,center},16,ui::muted);
        if(hover && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("%s",eye?"Toggle mesh visibility":entity.name.c_str());
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    if(matches==0)
        ui::caption(hierarchyFilter.empty()?"Use + to add an entity":"No matching entities");
    else if(!hierarchyFilter.empty() || selectedIds().size()>1){
        auto summary=std::format("{} match{}   /   {} selected",matches,matches==1?"":"es",selectedIds().size());
        ui::caption(summary.c_str());
    }
    if(ImGui::GetContentRegionAvail().y>2){
        if(ImGui::InvisibleButton("empty",{width,ImGui::GetContentRegionAvail().y})) select(0);
        drop(0);
        if(editing() && ImGui::BeginPopupContextItem("Create from empty")){createMenu();ImGui::EndPopup();}
    }
    if(pending) attempt(pending);
    ImGui::End();
}
}
