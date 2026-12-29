#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <algorithm>

namespace vaelith::editor {
void Editor::projectManager(){
    auto* viewport=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,ui::base);
    ImGui::Begin("Projects",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|
                ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleColor();
    const float width=std::min(680.f,ImGui::GetContentRegionAvail().x);
    const float x=(viewport->Size.x-width)*.5f;
    ImGui::SetCursorPos({x,std::max(16.f,viewport->Size.y*.14f)});
    ImGui::BeginChild("Projects list",{width,0});
    ui::icon(ui::Icon::Mark,ui::accent,28);
    ImGui::PushFont(ui::heading);
    ImGui::TextUnformatted("Vaelith");
    ImGui::PopFont();
    ImGui::Spacing();
    if(ui::primary("New project",{132,32})) choose(FileTask::ProjectNew);
    ImGui::SameLine();
    if(ImGui::Button("Open project",{132,32})) choose(FileTask::ProjectOpen);
    ImGui::Spacing();
    fs::path open;
    std::string remove;
    if(!prefs.recent.empty()){
        ImGui::SeparatorText("Recent projects");
        for(const auto& path:prefs.recent){
            ImGui::PushID(path.c_str());
            auto name=fs::path(path).stem().string();
            if(ImGui::Selectable(name.c_str(),false,0,{0,26})) open=path;
            if(ImGui::BeginPopupContextItem()){
                if(ImGui::MenuItem("Remove from recent")) remove=path;
                ImGui::EndPopup();
            }
            ui::caption(path.c_str());
            ImGui::PopID();
        }
    }
    ImGui::SeparatorText("Examples");
    const std::pair<const char*,const char*> examples[]={
        {"GameplayDemo","Character controller, collectibles and scene changes"},
        {"Sandbox","Terrain, first-person and third-person movement"},
        {"TwoD","Platforming, sprites and tilemaps"},
        {"Showcase","Materials, lighting and skeletal animation"},
        {"Multiplayer","Authoritative server and client playtest"}
    };
    for(auto [name,description]:examples){
        auto path=resourceRoot()/"examples"/name/(std::string(name)+".vaelith");
        std::error_code ec;
        if(!fs::is_regular_file(path,ec)) continue;
        if(ImGui::Selectable(name,false,0,{0,32})) open=path;
        ImGui::SameLine(160);
        ui::caption(description);
    }
    ImGui::EndChild();
    ImGui::End();
    if(!remove.empty()) std::erase(prefs.recent,remove);
    if(!open.empty()) attempt([&]{openProject(open);});
}
}
