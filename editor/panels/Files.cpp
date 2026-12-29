#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <cstdlib>
#include <utility>
#include <stdexcept>

namespace vae::editor {
namespace {
const char* title(FileTask task){
    switch(task){
    case FileTask::ProjectOpen:return "Open project";
    case FileTask::ProjectNew:return "Create project";
    case FileTask::SceneOpen:return "Open scene";
    case FileTask::SceneSaveAs:return "Save scene as";
    case FileTask::SceneCreate:return "Create scene";
    case FileTask::Import:return "Import asset";
    case FileTask::Script:return "Create C++ script";
    case FileTask::LuaScript:return "Create Lua script";
    case FileTask::AttachScript:return "Attach script";
    case FileTask::Material:return "Create material";
    case FileTask::Prefab:return "Save prefab";
    case FileTask::Folder:return "New folder";
    default:return "";
    }
}
fs::path extension(FileTask task){
    switch(task){
    case FileTask::ProjectOpen:return ".vaelith";
    case FileTask::SceneOpen:case FileTask::SceneSaveAs:case FileTask::SceneCreate:return ".scene";
    case FileTask::Script:return ".cpp";
    case FileTask::LuaScript:return ".lua";
    case FileTask::Material:return ".mat";
    case FileTask::Prefab:return ".prefab";
    default:return {};
    }
}
bool restricted(FileTask task){
    return task!=FileTask::ProjectNew && task!=FileTask::ProjectOpen && task!=FileTask::Import;
}
void center(){
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
}
constexpr auto nativeTemplate=R"(#include <Vaelith.hpp>

void Update() {
    self.rotation.y += 45 * DeltaTime();
}
)";
constexpr auto scriptTemplate=R"(-- This script runs once per entity. Its stable ID is available as self.
function OnStart()
    log("Started " .. name(self))
end

function OnUpdate(dt)
    local x, y, z = rotation(self)
    set_rotation(self, x, y + 45 * dt, z)
end
)";
}
void FileDialog::scan(const fs::path& path){
    std::error_code ec;
    auto next=fs::absolute(path,ec).lexically_normal();
    if(ec || !fs::is_directory(next,ec)){reason="Choose an existing folder.";return;}
    std::vector<fs::directory_entry> contents;
    for(fs::directory_iterator it(next,ec),end;!ec && it!=end;it.increment(ec)){
        auto file=it->path();
        if(file.filename().string().starts_with(".") || it->is_symlink(ec)) continue;
        if(!it->is_directory(ec)){
            if(task==FileTask::ProjectNew || task==FileTask::Folder) continue;
            if(task==FileTask::AttachScript && file.extension()!=".cpp" && file.extension()!=".lua") continue;
            if(!extension(task).empty() && file.extension()!=extension(task)) continue;
        }
        contents.push_back(*it);
    }
    if(ec){reason=ec.message();return;}
    std::ranges::sort(contents,[](const auto& a,const auto& b){
        std::error_code ignored;
        bool left=a.is_directory(ignored),right=b.is_directory(ignored);
        return left!=right?left:a.path().filename()<b.path().filename();
    });
    directory=next;location=next.string();entries=std::move(contents);
    reason.clear();
}
void Editor::choose(FileTask task){
    files={};files.task=task;files.open=true;
    fs::path base=browser.directory;
    if(task==FileTask::ProjectNew || task==FileTask::ProjectOpen)
        base=project.file.empty()?fs::current_path():project.file.parent_path().parent_path();
    if(task==FileTask::ProjectNew || (task==FileTask::ProjectOpen && project.file.empty()))
        base=getenv("HOME")?fs::path(getenv("HOME")):fs::current_path();
    if(task==FileTask::Import) base=project.file.parent_path();
    if(task==FileTask::SceneOpen) base=project.root();
    if(task==FileTask::SceneSaveAs){
        files.name=doc.file.empty()?doc.scene.name+".scene":doc.file.stem().string()+" copy.scene";
        base=doc.file.empty()?project.root():doc.file.parent_path();
    }
    if(task==FileTask::SceneCreate) files.name="New scene.scene";
    if(task==FileTask::ProjectNew) files.name="My game";
    if(task==FileTask::Material) files.name="New material.mat";
    if(task==FileTask::Folder) files.name="New folder";
    if(task==FileTask::Script) files.name="Spin.cpp";
    if(task==FileTask::LuaScript) files.name="spin.lua";
    if(task==FileTask::Prefab && doc.scene.find(doc.selection)) files.name=doc.scene.find(doc.selection)->name+".prefab";
    files.scan(base);
}
void Editor::submitFile(){
    auto name=fs::path(files.name);
    auto task=files.task;
    if(name.empty() || name=="." || name==".." || name.has_parent_path() || name.is_absolute())
        throw std::runtime_error("Enter a name without directory separators.");
    auto suffix=extension(task);
    if(!suffix.empty() && name.extension()!=suffix) name+=suffix.string();
    auto file=files.directory/name;
    if(restricted(task)){
        file=assetPath(project.root(),file.lexically_relative(project.root()));
        if(file.empty()) throw std::runtime_error("Choose a destination inside this project's assets folder.");
    }
    if(task==FileTask::ProjectOpen) {openProject(file);return;}
    if(task==FileTask::ProjectNew) {openProject(Project::create(file,files.name).file);return;}
    if(task==FileTask::SceneOpen) {openScene(file);return;}
    if(task==FileTask::Import){import(file);return;}
    if(task==FileTask::AttachScript){
        auto* entity=doc.scene.find(files.attach);
        if(!entity || !fs::is_regular_file(file) || (file.extension()!=".lua" && file.extension()!=".cpp"))
            throw std::runtime_error("Choose a C++ or Lua script.");
        entity->script=Script{file.lexically_relative(project.root()).generic_string()};
        doc.changed("Attach script");
        editAsset(file);
        return;
    }
    if(fs::exists(file) || fs::is_symlink(file))
        throw std::runtime_error("That name is already in use. Choose another to keep the existing file.");
    auto* entity=doc.scene.find(files.attach);
    if(task==FileTask::SceneSaveAs) doc.save(file);
    if(task==FileTask::SceneCreate){
        auto created=starterScene();
        created.name=file.stem().string();
        saveScene(created,file);
    }
    if(task==FileTask::Material) saveMaterial(entity && entity->mesh ? entity->mesh->material:Material{},file);
    if(task==FileTask::Prefab) savePrefab(doc.scene,doc.selection,file);
    if(task==FileTask::Folder) fs::create_directory(file);
    if(task==FileTask::Script || task==FileTask::LuaScript){
        writeText(file,task==FileTask::Script?nativeTemplate:scriptTemplate);
        if(entity){
            entity->script=Script{file.lexically_relative(project.root()).generic_string()};
            doc.changed("Assign script");
        }
    }
    if(task==FileTask::Script) {
        try { writeCompilationDatabase(project.root()); }
        catch(const std::exception& e){warn(e.what());}
        editAsset(file);
    }
    browser.directory=file.parent_path();
    browser.selected=file;
    browser.nextScan=0;
    notify("Saved "+file.filename().string());
}
void Editor::fileDialog(){
    if(files.task==FileTask::None) return;
    if(std::exchange(files.open,false)) ImGui::OpenPopup("Choose file");
    center();
    auto extent=ImGui::GetMainViewport()->Size;
    ImGui::SetNextWindowSize({std::min(630.f,extent.x*.94f),std::min(530.f,extent.y*.92f)},ImGuiCond_Appearing);
    if(!ImGui::BeginPopupModal("Choose file",nullptr,ImGuiWindowFlags_NoSavedSettings)) return;
    auto task=files.task;
    ImGui::PushFont(ui::heading);
    ImGui::TextUnformatted(title(task));
    ImGui::PopFont();
    if(task==FileTask::ProjectNew) ui::caption("Choose a parent folder. A new project folder will be created inside it.");
    if(task==FileTask::Import) ui::caption("Import a file or select a folder with its model dependencies.");
    bool inside=restricted(task);
    auto navigate=[&](fs::path destination){
        std::error_code ec;
        auto next=fs::absolute(destination,ec).lexically_normal();
        if(ec || (inside && assetPath(project.root(),next.lexically_relative(project.root())).empty())){
            files.reason="Stay inside this project's assets directory.";
            return;
        }
        files.scan(next);
    };
    ImGui::BeginDisabled(inside && files.directory==project.root());
    if(ui::tool(ui::Icon::Up,"Parent folder")) navigate(files.directory.parent_path());
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(!project.file.empty()){
        if(ui::tool(ui::Icon::Folder,"Project assets")) navigate(project.root());
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(-1);
    bool submit=false;
    if(ImGui::InputText("##directory",&files.location,ImGuiInputTextFlags_EnterReturnsTrue)){
        fs::path next=files.location;
        std::error_code ec;
        if(fs::is_regular_file(next,ec)) {
            navigate(next.parent_path());
            files.name=next.filename().string();
        } else navigate(next);
    }
    fs::path enter;
    float footer=ImGui::GetFrameHeightWithSpacing()*2+ImGui::GetTextLineHeight()*2+8;
    if(ImGui::BeginChild("Directory",{0,-footer},ImGuiChildFlags_Borders)){
        for(const auto& item:files.entries){
            std::error_code ec;
            bool folder=item.is_directory(ec);
            auto name=item.path().filename().string();
            ui::icon(folder?ui::Icon::Folder:ui::Icon::Document,folder?ui::orange:ui::muted);
            ImGui::SameLine();
            ImGui::PushID(name.c_str());
            if(ImGui::Selectable(name.c_str(),name==files.name,
                 ImGuiSelectableFlags_AllowDoubleClick|ImGuiSelectableFlags_NoAutoClosePopups)){
                if(!folder || task==FileTask::Import) files.name=name;
                if(ImGui::IsMouseDoubleClicked(0)) {
                    if(folder) enter=item.path();
                    else if(task==FileTask::AttachScript || task==FileTask::SceneOpen || task==FileTask::ProjectOpen || task==FileTask::Import)
                        submit=true;
                }
            }
            ImGui::PopID();
        }
        if(files.entries.empty()) ui::caption("No matching files");
    }
    ImGui::EndChild();
    if(!enter.empty()){
        navigate(enter);
        if(task==FileTask::Import || task==FileTask::AttachScript || task==FileTask::SceneOpen || task==FileTask::ProjectOpen)
            files.name.clear();
    }
    if(ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    submit|=ImGui::InputTextWithHint("##filename","File name",&files.name,
                    ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_AutoSelectAll);
    bool cancel=ImGui::Button("Cancel",{85,0}) || ImGui::IsKeyPressed(ImGuiKey_Escape,false);
    ImGui::SameLine();
    submit|=ui::primary(title(task),{160,0});
    if(submit && !cancel){
        try {
            submitFile();
            cancel=true;
        } catch(const std::exception& e){files.reason=e.what();error(e.what());}
    }
    if(cancel){files.task=FileTask::None;ImGui::CloseCurrentPopup();}
    if(!files.reason.empty()){
        ImGui::PushStyleColor(ImGuiCol_Text,ui::orange);
        ImGui::TextWrapped("%s",files.reason.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::EndPopup();
}
void Editor::dialogs(){
    if(std::exchange(requestDiscard,false)) ImGui::OpenPopup("Unsaved changes");
    center();
    std::function<void()> resume;
    if(ImGui::BeginPopupModal("Unsaved changes",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::TextUnformatted("Keep your current scene changes?");
        ImGui::TextDisabled("%s",doc.scene.name.c_str());
        if(ImGui::Button("Cancel",{94,0}) || ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
            pendingAction={};ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(ImGui::Button("Discard",{94,0})){
            resume=std::move(pendingAction);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(ui::primary(doc.file.empty()?"Save as...":"Save and continue",{155,0})){
            save();
            if(!doc.dirty()) resume=std::move(pendingAction);
            else pendingAction={};
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if(resume) attempt(resume);
    fileDialog();
    assetDialog();
    if(std::exchange(showAlert,false)) ImGui::OpenPopup("Vaelith notice");
    center();
    if(ImGui::BeginPopupModal("Vaelith notice",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::PushTextWrapPos(450);
        ImGui::TextUnformatted(alert.c_str());
        ImGui::PopTextWrapPos();
        if(ImGui::Button("Close",{100,0}) || ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
            alert.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
}
