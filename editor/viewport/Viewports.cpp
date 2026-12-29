#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <ImGuizmo.h>
#include <GLFW/glfw3.h>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>

namespace vaelith::editor {
using ui::Icon;
namespace {
constexpr ImGuiWindowFlags viewportFlags=ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse;
// ImGui uses logical desktop coordinates. Read pixels in the framebuffer's coordinate system.
void fitTarget(RenderTarget& target,ImVec2 size){
    auto scale=ImGui::GetIO().DisplayFramebufferScale;
    int w=std::max(1,int(std::round(size.x*scale.x)));
    int h=std::max(1,int(std::round(size.y*scale.y)));
    // Docking can jitter the logical size by a pixel. Recreating the framebuffer then flashes the viewport.
    if(target.width()>1 && std::abs(w-target.width())<=1 && std::abs(h-target.height())<=1)
        return;
    target.resize(w,h);
}
Input viewportInput(Window& window,const RenderTarget& target,ImVec2 origin,ImVec2 size){
    Input input=window.input();
    input.viewport={target.width(),target.height()};
    auto mouse=ImGui::GetMousePos();
    if(ImGui::IsMousePosValid(&mouse))
        input.mouse=glm::vec2(mouse.x-origin.x,mouse.y-origin.y)*input.viewport/glm::vec2(size.x,size.y);
    else input.mouse={-1,-1};
    return input;
}
}
void Editor::sceneToolbar(){
    float h=std::max(26.f,ImGui::GetFrameHeight());
    float width=ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{3,5});
    ImGui::SetCursorPos({ImGui::GetCursorPosX()+6,ImGui::GetCursorPosY()+4});
    auto& ortho=camera.lens.orthographic;
    if(ImGui::Button(ortho?"Orthographic":"Perspective",{108,h}))
        ortho=!ortho;
    ui::hint("Switch projection   O");
    ImGui::SameLine();
    if(ui::tool(Icon::Grid,"Grid and axes   G",prefs.grid,ui::muted,h)) prefs.grid=!prefs.grid;
    if(width>255){
        ImGui::SameLine();
        if(ui::tool(Icon::Wire,"Wireframe   Z",wireframe,ui::muted,h)) wireframe=!wireframe;
        ImGui::SameLine();
        if(ui::tool(Icon::Camera,"Camera, light and audio icons",prefs.markers,ui::muted,h))
            prefs.markers=!prefs.markers;
    }
    if(width>330){
        ImGui::SameLine();
        if(ui::tool(Icon::Cube,"Bounding boxes",bounds,ui::muted,h)) bounds=!bounds;
        ImGui::SameLine();
        if(ui::tool(Icon::Sphere,"Physics colliders",colliders,ui::muted,h)) colliders=!colliders;
    }
    if(width>385){
        ImGui::SameLine(width-h*2-12);
        ImGui::BeginDisabled(!selection());
        if(ui::tool(Icon::Frame,"Frame selected object   F",false,ui::text,h)) frameEntity(selection());
        ImGui::EndDisabled();
        ImGui::SameLine();
        if(ui::tool(Icon::Settings,"Editor camera",false,ui::muted,h)) ImGui::OpenPopup("Flight camera");
        if(ImGui::BeginPopup("Flight camera")){
            ImGui::TextUnformatted("Scene camera");
            ImGui::SliderFloat("Speed",&prefs.speed,.2f,60.f,"%.1f");
            ImGui::SliderFloat("Sensitivity",&prefs.sensitivity,.01f,1.f,"%.2f");
            if(ortho) ImGui::DragFloat("Height",&camera.lens.orthoHeight,.1f,.1f,2000.f);
            else ImGui::SliderFloat("Field of view",&camera.lens.fov,15.f,120.f,"%.0f");
            if(ImGui::MenuItem("Match game camera","Home")) camera.reset(scene());
            if(ImGui::MenuItem("Front view")){camera.yaw=-90;camera.pitch=0;camera.eye={0,0,10};ortho=true;}
            if(ImGui::MenuItem("Top view")){camera.yaw=-90;camera.pitch=-89.9f;camera.eye={0,10,0};ortho=true;}
            ImGui::EndPopup();
        }
    }
    ImGui::PopStyleVar();
}
void Editor::drawAxes(View view, ImVec2 pos){
    auto* out=ImGui::GetWindowDrawList();
    out->AddCircleFilled(pos,39,IM_COL32(17,17,17,160),32);
    ImU32 colors[]={ui::red,ui::green,ui::blue};
    const char* labels[]={"X","Y","Z"};
    std::array<int,3> order{0,1,2};
    std::ranges::sort(order,[&](int a,int b){return view.view[a].z<view.view[b].z;});
    for(int i:order){
        auto axis=view.view[i];
        ImVec2 point{pos.x+axis.x*26,pos.y-axis.y*26};
        out->AddLine(pos,point,colors[i],1.7f);
        out->AddCircleFilled(point,8,colors[i],18);
        auto glyph=ImGui::CalcTextSize(labels[i]);
        out->AddText({point.x-glyph.x/2,point.y-glyph.y/2},ui::base,labels[i]);
    }
}
void Editor::gizmo(View view, ImVec2 origin, ImVec2 size,bool interactive){
    ImGuizmo::SetOrthographic(camera.lens.orthographic);
    ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
    ImGuizmo::SetRect(origin.x,origin.y,size.x,size.y);
    ImGuizmo::SetGizmoSizeClipSpace(.13f);
    ImGuizmo::Enable(interactive);
    auto operation=tool==Tool::Translate ? ImGuizmo::TRANSLATE :
        tool==Tool::Rotate ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
    auto axes=prefs.local || tool==Tool::Scale?ImGuizmo::LOCAL:ImGuizmo::WORLD;
    glm::vec3 increment(tool==Tool::Translate?prefs.moveSnap:tool==Tool::Rotate?prefs.rotateSnap:prefs.scaleSnap);
    auto original=scene().world(selection());
    auto world=original;
    bool snap=prefs.snap || ImGui::GetIO().KeyCtrl;
    if(ImGuizmo::Manipulate(glm::value_ptr(view.view),glm::value_ptr(view.projection),operation,axes,
         glm::value_ptr(world),nullptr,snap ? glm::value_ptr(increment) : nullptr) && interactive){
        auto ids=selectedIds();
        // Selected descendants follow their selected ancestor; only move root selections.
        std::vector<Id> roots;
        for(Id id:ids){
            const auto* entity=scene().find(id);
            if(!entity) continue;
            bool nested=false;
            for(auto* parent=scene().find(entity->parent);parent;parent=scene().find(parent->parent))
                if(std::ranges::find(ids,parent->id)!=ids.end()){nested=true;break;}
            if(!nested) roots.push_back(id);
        }
        bool applied=true;
        if(roots.size()<=1 || std::abs(glm::determinant(original))<1e-12f){
            applied=scene().setWorld(selection(),world);
        } else {
            // Apply the same world-space delta to every selected root.
            const auto delta=world*glm::inverse(original);
            for(Id id:roots){
                if(!scene().setWorld(id,delta*scene().world(id))){
                    applied=false;
                    break;
                }
            }
        }
        // Gizmos work in world space. Convert back through the parent's inverse before committing.
        if(applied) doc.changed(roots.size()>1?"Transform selection":"Transform");
        else notify("Transform would introduce shear. Use uniform parent scale.");
    }
}
void Editor::scenePanel(){
    if(focusScene){ImGui::SetNextWindowFocus();focusScene=false;}
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
    bool visible=ImGui::Begin("Scene",&panels.scene,viewportFlags);
    ImGui::PopStyleVar();
    if(!visible){ImGui::End();return;}
    sceneToolbar();
    auto origin=ImGui::GetCursorScreenPos();
    auto size=ImGui::GetContentRegionAvail();
    if(size.x<8 || size.y<8){ImGui::End();return;}
    ImVec2 corner{origin.x+size.x,origin.y+size.y};
    fitTarget(sceneTarget,size);
    auto input=viewportInput(window,sceneTarget,origin,size);
    bool hovered=ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(origin,corner) && !capture;
    if(hovered && !ImGuizmo::IsUsing()){
        if(ImGui::IsMouseClicked(1)) look=true;
        if(ImGui::IsMouseClicked(2)) pan=true;
    }
    if(!input.buttons[1]) look=false;
    if(!input.buttons[2]) pan=false;
    if(!capture) window.captureMouse(look || pan);
    if(look || pan || hovered)
        camera.navigate(input,timeStep,prefs.speed,prefs.sensitivity,look,pan);
    auto view=camera.matrices(float(sceneTarget.width())/sceneTarget.height());
    Entity* terrainEntity=nullptr;
    if(auto* selected=scene().find(selection());selected && selected->terrain) terrainEntity=selected;
    else for(auto& [id,candidate]:scene().entities) if(candidate.terrain){terrainEntity=&candidate;break;}
    const bool terrainSculpt=editing() && terrainEdit.active && terrainEntity && terrainEntity->terrain;
    bool terrainCursor=false;
    ImVec2 terrainCursorPos{},terrainCursorRadius{};
    if(terrainSculpt && hovered && !look && !pan && input.mouse.x>=0 && input.mouse.y>=0){
        const auto inverse=glm::inverse(view.projection*view.view);
        auto unproject=[&](float z){
            auto v=inverse*glm::vec4(2.f*input.mouse.x/input.viewport.x-1.f,
                1.f-2.f*input.mouse.y/input.viewport.y,z,1.f);
            return glm::vec3(v)/v.w;
        };
        const auto nearPoint=unproject(-1), farPoint=unproject(1);
        const auto worldOrigin=nearPoint;
        const auto worldDirection=glm::normalize(farPoint-nearPoint);
        const auto world=scene().world(terrainEntity->id);
        const auto local=glm::inverse(world);
        const auto localOrigin=glm::vec3(local*glm::vec4(worldOrigin,1));
        const auto localDirection=glm::normalize(glm::mat3(local)*worldDirection);
        HeightField field(*terrainEntity->terrain,project.root());
        glm::vec3 localHit{};
        if(raycastTerrain(field,localOrigin,localDirection,500.f,localHit)){
            const auto hitWorld=glm::vec3(world*glm::vec4(localHit,1));
            auto toScreen=[&](glm::vec3 p){
                auto v=view.projection*view.view*glm::vec4(p,1);
                return ImVec2(origin.x+(v.x/v.w*.5f+.5f)*size.x,origin.y+(1.f-(v.y/v.w*.5f+.5f))*size.y);
            };
            terrainCursor=true;
            terrainCursorPos=toScreen(hitWorld);
            const auto right=glm::normalize(glm::cross(camera.forward(),glm::vec3(0,1,0)));
            const auto edge=toScreen(hitWorld+right*terrainEdit.radius);
            terrainCursorRadius=ImVec2(std::max(4.f,std::abs(edge.x-terrainCursorPos.x)),
                                       std::max(4.f,std::abs(edge.y-terrainCursorPos.y)));
            if(input.buttons[0]){
                const float dt=std::clamp(timeStep,0.f,.05f);
                float amount=terrainEdit.strength*dt*4.f;
                if(terrainEdit.brush!=TerrainBrush::Raise && terrainEdit.brush!=TerrainBrush::Lower)
                    amount=std::min(1.f,amount);
                const auto before=terrainEntity->terrain->revision;
                sculptTerrain(*terrainEntity->terrain,project.root(),localHit,terrainEdit.radius,amount,
                              terrainEdit.brush);
                if(terrainEntity->terrain->revision!=before) doc.changed("Sculpt terrain");
            }
        }
    }
    RenderOptions settings;
    settings.grid=prefs.grid;
    settings.wireframe=wireframe;
    settings.bounds=bounds;
    settings.colliders=colliders;
    settings.markers=prefs.markers;
    settings.selected=selection();
    if(playing) settings.particles=simulation.particles();
    // Drive the preview playhead only for the render call, then restore the authored time.
    Entity* previewed=nullptr;
    float savedTime=0;
    if(editing() && previewAnimation && previewEntity){
        if(auto* entity=scene().find(previewEntity);entity && entity->animator){
            previewed=entity;
            savedTime=entity->animator->time;
            entity->animator->time=previewTime;
        }
    }
    profile.scene=renderer.render(sceneTarget,scene(),view,settings);
    if(previewed) previewed->animator->time=savedTime;
    profile.sceneActive=true;
    ImGui::Image(sceneTarget.texture(),size,{0,1},{1,0});
    if(editing() && ImGui::BeginDragDropTarget()){
        if(auto* payload=ImGui::AcceptDragDropPayload("VAELITH_FILE")){
            auto pos=camera.placement(input.mouse,input.viewport);
            auto hit=sceneTarget.pick(int(input.mouse.x),int(input.mouse.y));
            attempt([&]{useAsset(static_cast<const char*>(payload->Data),hit,pos);});
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::PushClipRect(origin,corner,true);
    if(terrainCursor){
        auto* draw=ImGui::GetWindowDrawList();
        draw->AddEllipse(terrainCursorPos,terrainCursorRadius,ui::orange,0,48,2.0f);
        draw->AddCircleFilled(terrainCursorPos,3,ui::orange,12);
    }
    bool transform=editing() && tool!=Tool::Select && scene().find(selection()) && !look && !pan && !terrainSculpt;
    if(transform) gizmo(view,origin,size,hovered || ImGuizmo::IsUsing());
    if(hovered && ImGui::IsMouseClicked(0) && !look && !pan && !terrainSculpt &&
       (!transform || (!ImGuizmo::IsOver() && !ImGuizmo::IsUsing()))){
        auto picked=sceneTarget.pick(int(input.mouse.x),int(input.mouse.y));
        if(editing() && (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift)) toggleSelect(picked);
        else select(picked);
        if(ImGui::IsMouseDoubleClicked(0)) frameEntity(selection());
    }
    if(size.x>220 && size.y>130) drawAxes(view,{corner.x-52,origin.y+52});
    ImGui::PopClipRect();
    ImGui::End();
}
void Editor::gamePanel(){
    if(focusGame){ImGui::SetNextWindowFocus();focusGame=false;}
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
    bool visible=ImGui::Begin("Game",&panels.game,viewportFlags);
    ImGui::PopStyleVar();
    if(!visible){ImGui::End();return;}
    auto size=ImGui::GetContentRegionAvail();
    if(size.x<8 || size.y<8){ImGui::End();return;}
    // Fit the project aspect ratio so UI anchors match the exported player.
    auto region=size;
    float aspect=float(project.width)/std::max(1,project.height);
    if(size.x>size.y*aspect) size.x=std::round(size.y*aspect);
    else size.y=std::round(size.x/aspect);
    auto origin=ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(origin,{origin.x+region.x,origin.y+region.y},ui::base);
    origin.x+=std::floor((region.x-size.x)*.5f);
    origin.y+=std::floor((region.y-size.y)*.5f);
    ImGui::SetCursorScreenPos(origin);
    fitTarget(gameTarget,size);
    auto input=viewportInput(window,gameTarget,origin,size);
    bool hovered=ImGui::IsWindowHovered() &&
        ImGui::IsMouseHoveringRect(origin,{origin.x+size.x,origin.y+size.y});
    gameFocused=ImGui::IsWindowFocused() || capture || (hovered && ImGui::IsMouseClicked(0));
    if(!editing() && gameFocused && !ImGui::GetIO().WantTextInput) {
        if(!hovered && !capture){
            input.clicked.fill(false);
            input.buttons.fill(false);
            input.delta={0,0};
            input.wheel=0;
        }
        gameInput=input;
        if(hovered && input.clicked[0] && mode==Mode::Play && simulation.wantsMouseCapture())
            captureGame(true);
    } else {
        gameInput={};
        gameInput.viewport=input.viewport;
        gameInput.mouse={-1,-1};
    }
    RenderOptions settings;
    if(playing) settings.particles=simulation.particles();
    profile.game=renderer.render(gameTarget,scene(),gameView(scene(),aspect),settings);
    profile.gameActive=true;
    auto action=canvas.draw(gameTarget,renderer,scene(),gameInput,mode==Mode::Pause);
    ImGui::Image(gameTarget.texture(),size,{0,1},{1,0});
    if(!editing()){
        auto* out=ImGui::GetWindowDrawList();
        const bool pausedMode=mode==Mode::Pause;
        ImU32 border=pausedMode?ui::orange:ui::green;
        ImVec2 min{origin.x,origin.y},max{origin.x+size.x,origin.y+size.y};
        out->AddRect(min,max,border,0,0,3);
        const char* badge=pausedMode?"PAUSED":"PLAYING";
        auto textSize=ImGui::CalcTextSize(badge);
        ImVec2 badgeMin{origin.x+10,origin.y+10};
        ImVec2 badgeMax{badgeMin.x+textSize.x+16,badgeMin.y+textSize.y+8};
        out->AddRectFilled(badgeMin,badgeMax,pausedMode?IM_COL32(92,68,40,220):IM_COL32(36,72,58,220),4);
        out->AddText({badgeMin.x+8,badgeMin.y+4},ui::text,badge);
    }
    if(!action.empty()) attempt([&]{gameAction(action);});
    ImGui::End();
}
}
