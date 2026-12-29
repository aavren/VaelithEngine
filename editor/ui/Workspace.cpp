#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <imgui_internal.h>
#include <algorithm>
#include <format>
#include <string_view>

namespace vaelith::editor {
using ui::Icon;
namespace {
constexpr ImGuiWindowFlags strip=ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoSavedSettings|
    ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoNavFocus;
void defaultLayout(ImGuiID id,ImVec2 size){
    ImGui::DockBuilderRemoveNode(id);
    ImGui::DockBuilderAddNode(id,ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(id,size);
    ImGuiID main=id,right,left,bottom;
    auto inspector=std::clamp(size.x*.215f,264.f,376.f);
    auto hierarchy=std::clamp(size.x*.16f,184.f,272.f);
    ImGui::DockBuilderSplitNode(main,ImGuiDir_Right,std::min(inspector/size.x,.34f),&right,&main);
    ImGui::DockBuilderSplitNode(main,ImGuiDir_Down,std::clamp(210.f/size.y,.215f,.32f),&bottom,&main);
    ImGui::DockBuilderSplitNode(main,ImGuiDir_Left,std::min(hierarchy/std::max(size.x-inspector,1.f),.35f),&left,&main);
    ImGui::DockBuilderDockWindow("Hierarchy",left);
    ImGui::DockBuilderDockWindow("Scene",main);
    ImGui::DockBuilderDockWindow("Game",main);
    ImGui::DockBuilderDockWindow("Code",main);
    ImGui::DockBuilderDockWindow("Inspector",right);
    ImGui::DockBuilderDockWindow("Assets",bottom);
    ImGui::DockBuilderDockWindow("Console",bottom);
    ImGui::DockBuilderDockWindow("Problems",bottom);
    ImGui::DockBuilderDockWindow("Build output",bottom);
    ImGui::DockBuilderDockWindow("Profiler",bottom);
    ImGui::DockBuilderFinish(id);
}
void codeLayout(ImGuiID id,ImVec2 size){
    ImGui::DockBuilderRemoveNode(id);
    ImGui::DockBuilderAddNode(id,ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(id,size);
    ImGuiID main=id,bottom;
    ImGui::DockBuilderSplitNode(main,ImGuiDir_Down,std::clamp(168.f/size.y,.18f,.28f),&bottom,&main);
    ImGui::DockBuilderDockWindow("Code",main);
    ImGui::DockBuilderDockWindow("Scene",main);
    ImGui::DockBuilderDockWindow("Game",main);
    ImGui::DockBuilderDockWindow("Problems",bottom);
    ImGui::DockBuilderDockWindow("Build output",bottom);
    ImGui::DockBuilderDockWindow("Console",bottom);
    ImGui::DockBuilderFinish(id);
}
}
void Editor::layout(){
    menuBar();
    toolbar();
    statusBar();
    auto* viewport=ImGui::GetMainViewport();
    ImGuiID id=ImGui::GetID("VaelithWorkspace");
    bool rebuild=resetLayout || workspace!=appliedWorkspace || !ImGui::DockBuilderGetNode(id);
    if(rebuild && viewport->WorkSize.x>0 && viewport->WorkSize.y>0){
        if(workspace==Workspace::Code) codeLayout(id,viewport->WorkSize);
        else defaultLayout(id,viewport->WorkSize);
        if(resetLayout) {
            panels={};
            panels.code=panels.problems=panels.output=true;
            codeChrome.clear();
            if(editing()) focusScene=true;else focusGame=true;
        }
        if(workspace!=appliedWorkspace){
            focusPanel=workspace==Workspace::Code?"Code":"Scene";
            if(workspace==Workspace::Scene) codeChrome.clear();
        }
        appliedWorkspace=workspace;
        resetLayout=false;
    } else if(ImGui::GetFrameCount()==1){
        // Add the new tabs to existing layouts without moving the user's panels.
        auto dockBeside=[](const char* name,const char* sibling){
            if(ImGui::FindWindowSettingsByID(ImHashStr(name))) return;
            auto* previous=ImGui::FindWindowSettingsByID(ImHashStr(sibling));
            if(previous && previous->DockId && ImGui::DockBuilderGetNode(previous->DockId))
                ImGui::DockBuilderDockWindow(name,previous->DockId);
        };
        dockBeside("Code","Scene");
        dockBeside("Problems","Assets");
        dockBeside("Build output","Problems");
    }
    ImGui::DockSpaceOverViewport(id,viewport);
}
void Editor::panelsMenu(){
    auto panel=[this](const char* label,bool& shown){
        if(ImGui::MenuItem(label,nullptr,shown)){
            shown=!shown;
            if(shown) focusPanel=label;
        }
    };
    panel("Scene",panels.scene);
    panel("Game",panels.game);
    panel("Code",panels.code);
    panel("Hierarchy",panels.hierarchy);
    panel("Inspector",panels.inspector);
    panel("Assets",panels.assets);
    panel("Console",panels.console);
    panel("Problems",panels.problems);
    panel("Build output",panels.output);
    panel("Profiler",panels.profiler);
    panel("Terrain",panels.terrain);
    ImGui::Separator();
    if(ImGui::MenuItem("Reset layout")) resetLayout=true;
}
void Editor::menuBar(){
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{7,4});
    if(ImGui::BeginMainMenuBar()){
        ui::icon(Icon::Mark,ui::accent,18);
        ImGui::PushFont(ui::heading);
        ImGui::TextUnformatted("Vaelith");
        ImGui::PopFont();
        ImGui::Dummy({8,0});
        if(ImGui::BeginMenu("File")){
            ImGui::BeginDisabled(!editing());
            if(ImGui::MenuItem("Project manager")){
                confirm([this]{
                    if(building() || code.dirty() || asset.dirty)
                        throw std::runtime_error("Finish the build and save open files before switching projects.");
                    code.reset({});
                    asset={};
                    project={};
                    doc={};
                    browser={};
                    thumbnails.clear();
                    sound.reset();
                    previewAnimation=false;
                    panels={};
                    focusPanel=nullptr;
                });
            }
            if(ImGui::MenuItem("New project...","Ctrl+Shift+N")) confirm([this]{choose(FileTask::ProjectNew);});
            if(ImGui::MenuItem("Open project...","Ctrl+Shift+O")) confirm([this]{choose(FileTask::ProjectOpen);});
            if(ImGui::BeginMenu("Recent projects",!prefs.recent.empty())){
                for(const auto& path:prefs.recent){
                    if(ImGui::MenuItem(path.c_str())){
                        confirm([this,path]{openProject(path);});
                        break;
                    }
                }
                ImGui::EndMenu();
            }
            if(ImGui::BeginMenu("Examples")){
                for(auto name:{"Showcase","Sandbox","TwoD","GameplayDemo","Multiplayer"}){
                    fs::path file=resourceRoot()/"examples"/name/(std::string(name)+".vaelith");
                    if(fs::is_regular_file(file) && ImGui::MenuItem(name))
                        confirm([this,file]{openProject(file);});
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if(ImGui::MenuItem("New scene","Ctrl+N")) confirm([this]{newScene();});
            if(ImGui::MenuItem("Open scene...","Ctrl+O")) confirm([this]{choose(FileTask::SceneOpen);});
            if(ImGui::MenuItem("Save scene","Ctrl+S")) save();
            if(ImGui::MenuItem("Save scene as...","Ctrl+Shift+S")) choose(FileTask::SceneSaveAs);
            ImGui::Separator();
            if(ImGui::MenuItem("Import assets...","Ctrl+I")) choose(FileTask::Import);
            ImGui::EndDisabled();
            if(ImGui::MenuItem("Reload assets and shaders","Ctrl+R")) reload=true;
            ImGui::Separator();
            if(ImGui::MenuItem("Quit","Ctrl+Q")) requestQuit();
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Edit")){
            ImGui::BeginDisabled(!editing());
            if(ImGui::MenuItem("Undo","Ctrl+Z",false,doc.canUndo())) doc.undo();
            if(ImGui::MenuItem("Redo","Ctrl+Y",false,doc.canRedo())) doc.redo();
            ImGui::Separator();
            if(ImGui::MenuItem("Rename","F2",false,selection()!=0)) {inspector.rename=true;panels.inspector=true;}
            if(ImGui::MenuItem("Duplicate","Ctrl+D",false,selection()!=0)) duplicateSelected();
            if(ImGui::MenuItem("Delete","Delete",false,selection()!=0)) removeSelected();
            if(ImGui::MenuItem("Save as prefab...",nullptr,false,selection()!=0)) choose(FileTask::Prefab);
            ImGui::EndDisabled();
            ImGui::Separator();
            if(ImGui::MenuItem("Preferences...","Ctrl+,")) panels.preferences=true;
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Create",editing())){createMenu();ImGui::EndMenu();}
        if(ImGui::BeginMenu("View")){
            if(ImGui::MenuItem("Frame selection","F",false,selection()!=0)) frameEntity(selection());
            if(ImGui::MenuItem("Match game camera","Home")) camera.reset(scene());
            ImGui::MenuItem("Orthographic","O",&camera.lens.orthographic);
            ImGui::MenuItem("Wireframe","Z",&wireframe);
            ImGui::MenuItem("Grid and axes","G",&prefs.grid);
            ImGui::MenuItem("Scene icons",nullptr,&prefs.markers);
            ImGui::MenuItem("Bounds",nullptr,&bounds);
            ImGui::MenuItem("Physics colliders",nullptr,&colliders);
            ImGui::Separator();
            if(ImGui::MenuItem("Select","Q",tool==Tool::Select)) tool=Tool::Select;
            if(ImGui::MenuItem("Move","W",tool==Tool::Translate)) tool=Tool::Translate;
            if(ImGui::MenuItem("Rotate","E",tool==Tool::Rotate)) tool=Tool::Rotate;
            if(ImGui::MenuItem("Scale","R",tool==Tool::Scale)) tool=Tool::Scale;
            ImGui::MenuItem("Local axes","L",&prefs.local);
            ImGui::MenuItem("Snap transforms","X",&prefs.snap);
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Project")){
            if(ImGui::MenuItem("Project settings...",nullptr,false,editing())) {draft=project;panels.settings=true;}
            if(ImGui::MenuItem("Graphics settings...")) panels.graphics=true;
            ImGui::Separator();
            if(ImGui::MenuItem("Build scripts",nullptr,false,editing() && !building()))
                attempt([this]{buildScripts(false);});
            if(ImGui::MenuItem("Play","F5",false,editing() && !building())) attempt([this]{play();});
            if(ImGui::MenuItem(mode==Mode::Pause?"Resume":"Pause","F6",false,!editing())) pause();
            if(ImGui::MenuItem("Stop","Shift+F5",false,!editing())) stop();
            ImGui::Separator();
            if(ImGui::MenuItem("Multiplayer playtest...")) panels.multiplayer=true;
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Window")) {panelsMenu();ImGui::EndMenu();}
        if(ImGui::BeginMenu("Help")){
            if(ImGui::MenuItem("Editor controls","F1")) panels.help=true;
            if(ImGui::MenuItem("About Vaelith Engine")) panels.about=true;
            ImGui::EndMenu();
        }
        float width=ImGui::GetWindowWidth();
        if(width-ImGui::GetCursorPosX()>230) {
            float nameWidth=std::min(250.f,ImGui::CalcTextSize(project.name.c_str()).x);
            ImGui::SetCursorPosX(width-nameWidth-44);
            ui::icon(Icon::Folder,ui::muted,15);
            ui::caption(project.name.c_str());
        }
        ImGui::EndMainMenuBar();
    }
    ImGui::PopStyleVar();
}
void Editor::toolbar(){
    float h=std::max(25.f,ImGui::GetFrameHeight());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{8,4});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{3,3});
    if(ImGui::BeginViewportSideBar("##editor tools",nullptr,ImGuiDir_Up,h+8,strip)){
        auto same=[](){ImGui::SameLine();};
        auto divider=[&](){same();ui::separator();same();};
        auto workspaceButton=[&](const char* label,Workspace mode,const char* focus){
            bool active=workspace==mode;
            if(active){
                ImGui::PushStyleColor(ImGuiCol_Button,ui::selection);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ui::selectionHover);
                ImGui::PushStyleColor(ImGuiCol_Text,ui::text);
            }
            if(ImGui::Button(label,{62,h})){
                workspace=mode;
                panels.code=true;
                focusPanel=focus;
                if(mode==Workspace::Scene) panels.scene=true;
            }
            if(active) ImGui::PopStyleColor(3);
            same();
        };
        workspaceButton("Scene",Workspace::Scene,"Scene");
        workspaceButton("Code",Workspace::Code,"Code");
        float width=ImGui::GetWindowWidth();
        const float playWidth=ImGui::CalcTextSize("Play").x+h+12;
        const float buildWidth=ImGui::CalcTextSize("Build").x+18;
        const float center=(width-(playWidth+2*h+buildWidth+9))*.5f;
        ImGui::BeginDisabled(!editing());
        if(center>8*h+60){
            ImGui::BeginDisabled(!doc.canUndo());
            if(ui::tool(Icon::Undo,"Undo   Ctrl+Z",false,ui::text,h)) doc.undo();
            ImGui::EndDisabled();
            same();
            ImGui::BeginDisabled(!doc.canRedo());
            if(ui::tool(Icon::Redo,"Redo   Ctrl+Y",false,ui::text,h)) doc.redo();
            ImGui::EndDisabled();
            divider();
        }
        auto button=[&](Tool action,Icon icon,const char* label){
            if(ui::tool(icon,label,tool==action,ui::text,h)) tool=action;
        };
        if(center>4*h+24){
            button(Tool::Select,Icon::Cursor,"Select   Q");same();
            button(Tool::Translate,Icon::Move,"Move   W");same();
            button(Tool::Rotate,Icon::Rotate,"Rotate   E");same();
            button(Tool::Scale,Icon::Scale,"Scale   R");
        }
        if(center>8*h+115){
            divider();
            if(ImGui::Button(prefs.local?"Local":"World",{62,h})) prefs.local=!prefs.local;
            ui::hint("Switch local and world axes   L");
            same();
            if(ui::tool(Icon::Snap,"Snap   X    |    Right-click for increments",prefs.snap,ui::text,h))
                prefs.snap=!prefs.snap;
            if(ImGui::BeginPopupContextItem("Snap increments")){
                ImGui::TextUnformatted("Snap increments");
                ImGui::SetNextItemWidth(110);ImGui::DragFloat("Move",&prefs.moveSnap,.05f,.001f,100.f);
                ImGui::SetNextItemWidth(110);ImGui::DragFloat("Degrees",&prefs.rotateSnap,1,1,180);
                ImGui::SetNextItemWidth(110);ImGui::DragFloat("Scale",&prefs.scaleSnap,.01f,.001f,10.f);
                ImGui::EndPopup();
            }
        }
        ImGui::EndDisabled();
        if(center>4*h+24) ImGui::SameLine(center);
        else ImGui::SetCursorPosX(std::max(8.f,center));
        ImGui::BeginDisabled(!editing() || building());
        if(ui::primary("    Play",{playWidth,h})) attempt([this]{play();});
        auto location=ImGui::GetItemRectMin();
        ui::draw(Icon::Play,{location.x+14,location.y+h*.5f},13,editing() && !building()?ui::text:ui::muted);
        ui::hint("Build and play a copy of the scene   F5");
        ImGui::EndDisabled();
        same();
        ImGui::BeginDisabled(editing());
        if(ui::tool(mode==Mode::Pause?Icon::Play:Icon::Pause,
                    mode==Mode::Pause?"Resume   F6":"Pause   F6",mode==Mode::Pause,ui::text,h)) pause();
        same();
        if(ui::tool(Icon::Stop,"Stop and restore the edit scene   Shift+F5",false,ui::red,h)) stop();
        ImGui::EndDisabled();
        same();
        ImGui::BeginDisabled(!editing() || building());
        if(ImGui::Button("Build",{buildWidth,h})) attempt([this]{buildScripts(false);});
        ui::hint("Build C++ scripts");
        ImGui::EndDisabled();
        if(center>2*h+90){
            auto label=scene().name+(doc.dirty()?" *":"");
            float labelWidth=std::clamp(ImGui::CalcTextSize(label.c_str()).x,20.f,std::min(260.f,center-2*h-68));
            ImGui::SameLine(width-(h*2+labelWidth+51));
            auto p=ImGui::GetCursorScreenPos();
            ui::draw(Icon::Scene,{p.x+9,p.y+h*.5f},17,ui::muted);
            ui::elide(label,{p.x+24,p.y+(h-ImGui::GetTextLineHeight())*.5f},labelWidth);
            ImGui::Dummy({labelWidth+30,h});
            same();
            ImGui::BeginDisabled(!editing());
            if(ui::tool(Icon::Save,"Save scene   Ctrl+S",false,ui::muted,h)) save();
            ImGui::EndDisabled();
            same();
            if(ui::tool(Icon::Settings,"Graphics settings",panels.graphics,ui::muted,h))
                panels.graphics=!panels.graphics;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
}
void Editor::statusBar(){
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{12,4});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,ui::base);
    if(ImGui::BeginViewportSideBar("##editor status",nullptr,ImGuiDir_Down,ImGui::GetTextLineHeight()+8,strip)){
        auto p=ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled({p.x+4,p.y+ImGui::GetTextLineHeight()*.5f},3.5f,
            building()?ui::accent:editing()?ui::muted:mode==Mode::Pause?ui::orange:ui::green);
        ImGui::SetCursorPosX(26);
        ImGui::TextUnformatted(building()?"Building":editing()?"Edit mode":mode==Mode::Pause?"Paused":"Playing");
        ImGui::SameLine(120);
        float width=ImGui::GetWindowWidth();
        auto detail=std::format("{} entities     |     {:.0f} FPS     {:.2f} ms",scene().entities.size(),
            ImGui::GetIO().Framerate,1000.f/std::max(1.f,ImGui::GetIO().Framerate));
        float start=width-ImGui::CalcTextSize(detail.c_str()).x-15;
        if(start>145){
            const char* message=building()?"Compiling C++ scripts":capture?"Esc releases mouse":!editing()?"F6 pause or resume     Shift+F5 stop":
                look?"W A S D fly     Q E vertical     Shift accelerate":
                ImGui::GetTime()-messageTime<3 ? notice.c_str() :
                "RMB fly     MMB pan     F frame selection";
            ui::elide(message,ImGui::GetCursorScreenPos(),start-140,ui::muted);
            ImGui::SetCursorPosX(start);
            ui::caption(detail.c_str());
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
void Editor::shortcuts(){
    auto& io=ImGui::GetIO();
    auto pressed=[](ImGuiKey key){return ImGui::IsKeyPressed(key,false);};
    bool gameplayKeys=!editing() && (capture || gameFocused);
    if(!gameplayKeys && io.KeyCtrl && !io.KeyAlt){
        bool codeHot=false;
        if(auto* nav=ImGui::GetCurrentContext()->NavWindow)
            for(auto* window=nav;window;window=window->ParentWindow)
                if(std::string_view(window->Name)=="Code") {codeHot=true;break;}
        auto step=[&](float& value,float delta){
            value=std::clamp(std::round((value+delta)*8.f)/8.f,.75f,2.f);
            ui::requestScale(prefs.scale,prefs.codeScale);
        };
        bool plus=ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiKey_Equal) ||
                  ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiMod_Shift|ImGuiKey_Equal) ||
                  ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiKey_KeypadAdd);
        bool minus=ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiKey_Minus) ||
                   ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiKey_KeypadSubtract);
        bool reset=ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiKey_0) ||
                   ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiKey_Keypad0);
        if(plus) step(codeHot?prefs.codeScale:prefs.scale,.125f);
        if(minus) step(codeHot?prefs.codeScale:prefs.scale,-.125f);
        if(reset) step(codeHot?prefs.codeScale:prefs.scale,codeHot?1.f-prefs.codeScale:1.f-prefs.scale);
    }
    if(ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)) return;
    if(pressed(ImGuiKey_F5)){
        if(io.KeyShift){if(building()) playAfterBuild=false;else if(!editing()) stop();}
        else if(editing() && !building()) attempt([this]{play();});
        else if(mode==Mode::Pause) pause();
    }
    if(io.WantTextInput) return;
    if(pressed(ImGuiKey_F1)) panels.help=!panels.help;
    if(!editing()){
        if(pressed(ImGuiKey_F6)) pause();
        if(pressed(ImGuiKey_Escape)){
            if(capture) captureGame(false);
            else pause();
        }
        return;
    }
    if(look || pan || ImGui::IsAnyItemActive()) return;
    if(io.KeyCtrl){
        if(pressed(ImGuiKey_N)){
            if(io.KeyShift) confirm([this]{choose(FileTask::ProjectNew);});
            else confirm([this]{newScene();});
        }
        if(pressed(ImGuiKey_O)){
            auto task=io.KeyShift?FileTask::ProjectOpen:FileTask::SceneOpen;
            confirm([this,task]{choose(task);});
        }
        if(pressed(ImGuiKey_S)){
            if(io.KeyShift) choose(FileTask::SceneSaveAs);
            else save();
        }
        if(pressed(ImGuiKey_I)) choose(FileTask::Import);
        if(pressed(ImGuiKey_R)) reload=true;
        if(pressed(ImGuiKey_Z)){if(io.KeyShift) doc.redo();else doc.undo();}
        if(pressed(ImGuiKey_Y)) doc.redo();
        if(pressed(ImGuiKey_D)) duplicateSelected();
        if(pressed(ImGuiKey_Q)) requestQuit();
        if(pressed(ImGuiKey_Comma)) panels.preferences=true;
    } else {
        if(pressed(ImGuiKey_Q)) tool=Tool::Select;
        if(pressed(ImGuiKey_W)) tool=Tool::Translate;
        if(pressed(ImGuiKey_E)) tool=Tool::Rotate;
        if(pressed(ImGuiKey_R)) tool=Tool::Scale;
        if(pressed(ImGuiKey_F)) frameEntity(selection());
        if(pressed(ImGuiKey_Home)) camera.reset(scene());
        if(pressed(ImGuiKey_G)) prefs.grid=!prefs.grid;
        if(pressed(ImGuiKey_Z)) wireframe=!wireframe;
        if(pressed(ImGuiKey_O)) camera.lens.orthographic=!camera.lens.orthographic;
        if(pressed(ImGuiKey_L)) prefs.local=!prefs.local;
        if(pressed(ImGuiKey_X)) prefs.snap=!prefs.snap;
        if(pressed(ImGuiKey_Delete)) removeSelected();
        if(pressed(ImGuiKey_F2) && selection()) {inspector.rename=true;panels.inspector=true;}
        if(pressed(ImGuiKey_Escape)) select(0);
    }
}
}
