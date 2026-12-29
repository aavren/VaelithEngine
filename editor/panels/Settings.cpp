#include "editor/Editor.hpp"
#include "editor/ui/Properties.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>
#include <cmath>

namespace vaelith::editor {
using Json=nlohmann::json;
void Preferences::save() const {
    Json values={{"speed",speed},{"sensitivity",sensitivity},{"scale",scale},{"codeScale",codeScale},{"moveSnap",moveSnap},
                 {"rotateSnap",rotateSnap},{"scaleSnap",scaleSnap},{"master",master},{"music",music},
                 {"effects",effects},{"grid",grid},{"markers",markers},{"local",local},{"snap",snap},
                 {"formatOnSave",formatOnSave},{"recent",recent}};
    writeText(preferencesDir()/"editor.json",values.dump(2)+"\n");
}
void Preferences::load(){
    try {
        auto path=preferencesDir()/"editor.json";
        if(!fs::exists(path)) return;
        auto values=Json::parse(readText(path));
        auto number=[&](const char* name,float& target,float min,float max){
            float next=values.value(name,target);
            if(std::isfinite(next)) target=std::clamp(next,min,max);
        };
        number("speed",speed,.2f,60);number("sensitivity",sensitivity,.01f,1);
        number("scale",scale,.75f,2.f);number("codeScale",codeScale,.75f,2.f);number("moveSnap",moveSnap,.001f,100);
        number("rotateSnap",rotateSnap,1,180);number("scaleSnap",scaleSnap,.001f,10);
        number("master",master,0,1);number("music",music,0,1);number("effects",effects,0,1);
        grid=values.value("grid",grid);markers=values.value("markers",markers);
        local=values.value("local",local);snap=values.value("snap",snap);
        formatOnSave=values.value("formatOnSave",formatOnSave);
        recent=values.value("recent",recent);
    } catch(const std::exception& e){warn(std::string("Ignoring invalid editor preferences. ")+e.what());}
}
namespace {
void nextWindow(float width,float height){
    auto* viewport=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(),ImGuiCond_FirstUseEver,{.5f,.5f});
    ImGui::SetNextWindowSize({std::min(width,viewport->Size.x*.9f),std::min(height,viewport->Size.y*.9f)},
                             ImGuiCond_FirstUseEver);
}
}
void Editor::projectSettings(){
    nextWindow(500,720);
    if(ImGui::Begin("Project settings",&panels.settings)){
        ImGui::BeginDisabled(!editing());
        auto root=project.root();
        ui::Properties f{root};
        f.string("Project",draft.name);
        f.path("Start scene",draft.defaultScene);
        if(!doc.file.empty() && ImGui::Button("Use current scene"))
            draft.defaultScene=doc.file.lexically_relative(project.root()).generic_string();
        f.integer("Width",draft.width,64,8192);
        f.integer("Height",draft.height,64,8192);
        f.toggle("Runtime VSync",draft.vsync);
        ui::caption("Asset directory");
        ImGui::TextWrapped("%s",root.c_str());
        ImGui::SeparatorText("Graphics defaults");
        int shadowLevels[]={0,512,1024,2048,4096};
        int shadowIndex=0;
        for(int i=0;i<5;++i) if(draft.graphics.shadowSize==shadowLevels[i]) shadowIndex=i;
        int previousShadow=shadowIndex;
        f.choice("Shadows",shadowIndex,"Off\0 512 px\0 1024 px\0 2048 px\0 4096 px\0");
        if(shadowIndex!=previousShadow) draft.graphics.shadowSize=shadowLevels[shadowIndex];
        f.integer("Cascades",draft.graphics.shadowCascades,1,4);
        f.number("Shadow distance",draft.graphics.shadowDistance,1,1,10000,"%.1f");
        f.number("Bloom",draft.graphics.bloom,.01f,0,4);
        f.number("Exposure",draft.graphics.exposure,.01f,.01f,10);
        f.number("Gamma",draft.graphics.gamma,.01f,.5f,4);
        f.number("Vignette",draft.graphics.vignette,.01f,0,1);
        f.color("Ambient",draft.graphics.ambient);
        f.toggle("FXAA",draft.graphics.fxaa);
        f.toggle("Tone mapping",draft.graphics.toneMapping);
        f.toggle("SSAO",draft.graphics.ssao);
        f.number("SSAO radius",draft.graphics.ssaoRadius,.05f,.05f,20);
        f.number("SSAO strength",draft.graphics.ssaoStrength,.05f,0,2);
        f.number("Fog density",draft.graphics.fogDensity,.005f,0,1,"%.3f");
        f.number("Fog start",draft.graphics.fogStart,1,0,10000,"%.1f");
        f.color("Fog color",draft.graphics.fogColor);
        f.number("Object cull distance",draft.graphics.objectCullDistance,1,0,100000,"%.0f");
        ui::caption("Object cull distance 0 keeps objects visible at any distance.");
        ui::caption("Applied by the standalone runtime. Scene graphics remain editable in Graphics settings.");
        ImGui::SeparatorText("Audio");
        f.number("Master",draft.audio.master,.01f,0,1);
        f.number("Music",draft.audio.music,.01f,0,1);
        f.number("Effects",draft.audio.effects,.01f,0,1);
        ImGui::SeparatorText("Physics");
        f.vector("Gravity",draft.physics.gravity,.1f);
        f.integer("Fixed tick rate",draft.physics.tickRate,10,240);
        ImGui::SeparatorText("Networking");
        f.integer("Default port",draft.network.port,1,65535);
        f.integer("Default net tick rate",draft.network.tickRate,1,240);
        ImGui::SeparatorText("Input actions");
        ui::caption("Comma-separated key names. Use IsActionDown and IsActionPressed in C++.");
        std::string removeAction;
        for(auto& [name,keys]:draft.inputActions){
            ImGui::PushID(name.c_str());
            ImGui::SetNextItemWidth(120);
            ImGui::TextUnformatted(name.c_str());
            ImGui::SameLine();
            std::string text;
            for(std::size_t i=0;i<keys.size();++i){
                if(i) text+=", ";
                text+=keys[i];
            }
            ImGui::SetNextItemWidth(-58);
            if(ImGui::InputText("##keys",&text)){
                std::vector<std::string> parsed;
                std::string current;
                for(char c:text){
                    if(c==','){
                        auto first=current.find_first_not_of(" \t");
                        if(first!=std::string::npos)
                            parsed.push_back(current.substr(first,current.find_last_not_of(" \t")-first+1));
                        current.clear();
                    } else current+=c;
                }
                auto first=current.find_first_not_of(" \t");
                if(first!=std::string::npos)
                    parsed.push_back(current.substr(first,current.find_last_not_of(" \t")-first+1));
                bool valid=parsed.size()<=8;
                for(const auto& key:parsed) valid&=keyCodeFromName(key)>=0;
                if(valid) keys=std::move(parsed);
            }
            ImGui::SameLine();
            if(ImGui::SmallButton("X")) removeAction=name;
            ImGui::PopID();
        }
        if(!removeAction.empty()) draft.inputActions.erase(removeAction);
        static std::string newAction;
        ImGui::SetNextItemWidth(190);
        ImGui::InputTextWithHint("##new action","New action name",&newAction);
        ImGui::SameLine();
        if(ImGui::Button("Add action") && !newAction.empty() && newAction.size()<=64 &&
           !draft.inputActions.contains(newAction)){
            draft.inputActions[newAction]={};
            newAction.clear();
        }
        ImGui::Separator();
        if(ui::primary("Save project")){
            attempt([this]{
                auto next=assetPath(project.root(),draft.defaultScene);
                if(next.empty() || next.extension()!=".scene")
                    throw std::runtime_error("Choose a .scene in the project assets directory.");
                loadScene(next);
                if(readText(project.file)!=projectText)
                    throw std::runtime_error("Project changed on disk. Reopen it before editing settings.");
                draft.save();
                project=draft;
                projectText=readText(project.file);
                netPort=project.network.port;
                netTickRate=project.network.tickRate;
                simulation.setFixedRate(project.physics.tickRate);
                simulation.setInputActions(project.inputActions);
                panels.settings=false;
                notify("Saved project settings");
            });
        }
        ImGui::SameLine();
        if(ImGui::Button("Revert")) draft=project;
        ImGui::EndDisabled();
    }
    ImGui::End();
}
void Editor::graphicsSettings(){
    nextWindow(400,540);
    if(ImGui::Begin("Graphics settings",&panels.graphics)){
        auto& g=scene().graphics;
        auto root=project.root();
        ui::Properties f{root};
        ImGui::BeginDisabled(!editing());
        ui::caption("Presets");
        auto preset=[&](const char* title,int shadow,int cascades,float distance,float bloom,bool ssao,bool fxaa){
            if(ImGui::Button(title)){
                g.shadowSize=shadow;g.shadowCascades=cascades;g.shadowDistance=distance;
                g.bloom=bloom;g.ssao=ssao;g.fxaa=fxaa;g.toneMapping=true;
                f.changed=true;
            }
        };
        preset("Low",0,1,50,0,false,false);ImGui::SameLine();
        preset("Balanced",1024,2,70,.12f,false,false);ImGui::SameLine();
        preset("High",2048,3,110,.22f,true,true);
        ImGui::SeparatorText("Environment");
        f.color("Sky",g.sky);f.color("Ambient",g.ambient);
        f.path("Skybox / environment",g.skybox);
        int levels[]={0,512,1024,2048,4096};
        int selected=0;
        for(int i=0;i<5;++i) if(g.shadowSize==levels[i]) selected=i;
        int previous=selected;
        f.choice("Shadows",selected,"Off\0 512 px\0 1024 px\0 2048 px\0 4096 px\0");
        if(selected!=previous) g.shadowSize=levels[selected];
        f.integer("Shadow cascades",g.shadowCascades,1,4);
        f.number("Shadow distance",g.shadowDistance,1,1,10000,"%.1f");
        ImGui::SeparatorText("Post-processing");
        f.toggle("Tone mapping",g.toneMapping);
        f.number("Exposure",g.exposure,.01f,.01f,10);
        f.number("Gamma",g.gamma,.01f,.5f,4);
        f.number("Bloom",g.bloom,.01f,0,4);
        f.number("Vignette",g.vignette,.01f,0,1);
        f.toggle("FXAA",g.fxaa);
        f.toggle("SSAO",g.ssao);
        f.number("SSAO radius",g.ssaoRadius,.05f,.05f,20);
        f.number("SSAO strength",g.ssaoStrength,.05f,0,2);
        ImGui::SeparatorText("Atmosphere");
        f.color("Fog color",g.fogColor);
        f.number("Fog density",g.fogDensity,.005f,0,1,"%.3f");
        f.number("Fog start",g.fogStart,1,0,10000,"%.1f");
        f.number("Object cull distance",g.objectCullDistance,1,0,100000,"%.0f");
        if(f.changed && editing()) doc.changed("Graphics settings");
        ImGui::EndDisabled();
        ImGui::TextWrapped("Expensive effects can be disabled individually. Save the scene to keep graphics changes.");
    }
    ImGui::End();
}
void Editor::preferences(){
    nextWindow(410,620);
    if(ImGui::Begin("Editor preferences",&panels.preferences)){
        auto root=project.root();
        ui::Properties f{root};
        ImGui::SeparatorText("Scene navigation");
        f.number("Fly speed",prefs.speed,.1f,.2f,60);
        f.number("Sensitivity",prefs.sensitivity,.01f,.01f,1);
        f.toggle("Grid",prefs.grid);
        f.toggle("Scene icons",prefs.markers);
        ImGui::SeparatorText("Snap increments");
        f.number("Move",prefs.moveSnap,.01f,.001f,100,"%.3f");
        f.number("Rotation",prefs.rotateSnap,1,1,180);
        f.number("Scale",prefs.scaleSnap,.01f,.001f,10,"%.3f");
        ImGui::SeparatorText("Monitor volume");
        f.number("Master",prefs.master,.01f,0,1);
        f.number("Music",prefs.music,.01f,0,1);
        f.number("Effects",prefs.effects,.01f,0,1);
        if(f.changed){
            simulation.volumes(prefs.master,prefs.music,prefs.effects);
            if(sound) sound->volumes(prefs.master,prefs.music,prefs.effects);
        }
        ImGui::SeparatorText("Interface");
        f.number("Editor scale",prefs.scale,.125f,.75f,2.f,"%.2f");
        f.number("Code font",prefs.codeScale,.125f,.75f,2.f,"%.2f");
        f.toggle("Format on save",prefs.formatOnSave);
        ui::caption("Ctrl++ and Ctrl+- change the editor scale. In Code they change the code font. Ctrl+0 resets. Ctrl+S formats the active C++ file when format on save is on.");
        if(ImGui::Button("Reset layout")) resetLayout=true;
        ImGui::SameLine();
        if(ImGui::Button("Clear recent projects")) prefs.recent.clear();
        ImGui::SameLine();
        if(ImGui::Button("Save now")) attempt([this]{prefs.save();notify("Saved editor preferences");});
        ImGui::TextWrapped("Preferences and panel positions also save on exit.");
    }
    ImGui::End();
}
void Editor::about(){
    nextWindow(420,280);
    if(!ImGui::Begin("About Vaelith Engine",&panels.about)){ImGui::End();return;}
    ui::icon(ui::Icon::Mark,ui::mark,36);
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushFont(ui::heading);
    ImGui::TextUnformatted("Vaelith Engine");
    ImGui::PopFont();
    ui::caption("Independent C++23 game engine");
    ImGui::EndGroup();
    ImGui::Separator();
    ImGui::TextWrapped("Build a scene, attach a C++ script and press F5. The editor and standalone player share the same simulation.");
    ImGui::TextDisabled("Linux  /  OpenGL 4.6  /  native scripts");
    ImGui::End();
}
void Editor::controls(){
    nextWindow(540,570);
    if(ImGui::Begin("Editor controls",&panels.help)){
        ImGui::PushFont(ui::heading);
        ImGui::TextUnformatted("Scene viewport");
        ImGui::PopFont();
        ImGui::TextWrapped("Hold right mouse and use WASD to fly. Q and E move down and up. Shift moves faster. Hold Alt and right mouse to orbit. Middle mouse pans. Scroll to move or zoom. Ctrl++ and Ctrl+- scale the interface. In Code they scale the code font. Ctrl+0 resets.");
        ImGui::SeparatorText("Editing");
        ImGui::TextWrapped("Click to select. Double-click or press F to frame. Q selects, W moves, E rotates and R scales. L switches local and world axes. X toggles snapping. Right-click the magnet to set increments.");
        ImGui::TextWrapped("Ctrl-click a numeric value to type it. Ctrl-click or Shift-click entities in the hierarchy or scene view to multi-select, then duplicate or delete them together. Drag an entity onto another to parent it. Drop on the scene heading to unparent. F2 renames, Ctrl+D duplicates and Delete removes a subtree.");
        ImGui::TextWrapped("Animator Preview uses a temporary playhead with its own loop and speed controls and never edits the scene or undo history.");
        ImGui::SeparatorText("Code");
        ImGui::TextWrapped("The Code workspace lists every project script, including files that are not attached to an object. Double-click or select a file to open it. Right-click to create, rename, delete, reveal or attach a script. Scene and Code keep their own layouts. Open files, unsaved edits and scroll positions stay put when you switch. Ctrl++ and Ctrl+- in Code change only the code font.");
        ImGui::TextWrapped("Ctrl+Space completes from clangd and the public API. Tab or Enter accepts, Escape dismisses, and Ctrl+Shift+Space shows the signature. F12 jumps to a definition. Problems and Build output list compiler errors.");
        ImGui::SeparatorText("Assets");
        ImGui::TextWrapped("Drop files or a model folder into the window to import. Drag assets to the viewport, hierarchy or a matching inspector field. Double-click a script or material to edit it. Right-click a hierarchy item to create and attach a script.");
        ImGui::SeparatorText("Play");
        ImGui::TextWrapped("F5 saves scripts, builds and plays a copy. Click the Game view for input. Escape releases captured input or toggles pause. F6 pauses or resumes. Shift+F5 stops and restores the edit scene.");
        ImGui::TextWrapped("Open Project > Multiplayer playtest to host or join another editor/runtime session while in Play mode.");
        ImGui::TextWrapped("Only run projects and scripts you trust.");
    }
    ImGui::End();
}
}
