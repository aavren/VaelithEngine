#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <GLFW/glfw3.h>
#include <ImGuizmo.h>
#include <algorithm>
#include <cmath>
#include <utility>
#include <stdexcept>

namespace vaelith::editor {
Editor::Editor(Window& appWindow,const Options& args,Preferences settings)
    :window(appWindow),options(args),prefs(std::move(settings)){
    if(options.smoke && options.project.empty())
        options.project=resourceRoot()/"examples/Showcase/Showcase.vaelith";
    if(options.project.empty()) return;
    openProject(options.project);
    if(!options.codeFile.empty()) {
        editAsset(project.root()/options.codeFile);
        workspace = Workspace::Code;
    }
    if(options.play && !options.smoke) play();
}
Editor::~Editor(){
    simulation.stop();
    window.captureMouse(false);
    if(!options.hidden && !options.frames){
        try { prefs.save(); }
        catch(const std::exception& e){ warn(e.what()); }
    }
}
void Editor::notify(std::string text){
    notice=std::move(text);
    messageTime=ImGui::GetTime();
}
void Editor::report(std::string text){
    error(text);
    alert=std::move(text);
    showAlert=true;
}
void Editor::attempt(const std::function<void()>& operation){
    try { operation(); }
    catch(const std::exception& e){ report(e.what()); }
}
void Editor::confirm(std::function<void()> action){
    if(doc.dirty()){
        pendingAction=std::move(action);
        requestDiscard=true;
    } else attempt(action);
}
void Editor::requestQuit(){
    if(!editing()) stop();
    if(code.dirty()) {panels.code=true;focusPanel="Code";report("Save or close modified scripts before quitting.");return;}
    if(asset.dirty) {
        report("Save or close the asset editor before quitting.");
        return;
    }
    confirm([this]{ shouldQuit=true; });
}
void Editor::openProject(const fs::path& file){
    if(building()) throw std::runtime_error("Wait for the current build to finish.");
    if(code.dirty() || asset.dirty) throw std::runtime_error("Save or close modified files before changing projects.");
    Project next=Project::open(file);
    auto text=readText(next.file);
    auto initial=loadScene(next.start());
    doc.open(std::move(initial),next.start());
    sound.reset();
    project=std::move(next);
    code.reset(project.root());
    try { writeCompilationDatabase(project.root()); }
    catch(const std::exception& e){warn(e.what());}
    asset={};
    projectText=std::move(text);
    netPort=project.network.port;
    netTickRate=project.network.tickRate;
    simulation.setFixedRate(project.physics.tickRate);
    simulation.setInputActions(project.inputActions);
    browser={};
    draft=project;
    browser.directory=project.root();
    assetRootChanged=true;
    const auto path=project.file.string();
    std::erase(prefs.recent,path);
    prefs.recent.insert(prefs.recent.begin(),path);
    if(prefs.recent.size()>8) prefs.recent.resize(8);
    resetScene();
    info("Opened project "+project.name);
}
void Editor::openScene(const fs::path& path){
    auto safe=assetPath(project.root(),path.lexically_relative(project.root()));
    if(safe.empty() || safe.extension()!=".scene")
        throw std::runtime_error("Choose a .scene in this project's assets folder.");
    doc.open(loadScene(safe),safe);
    resetScene();
    info("Opened scene "+doc.scene.name);
}
void Editor::newScene(){
    doc.open(starterScene());
    resetScene();
}
void Editor::resetScene(){
    previewAnimation=false;
    previewEntity=0;
    previewTime=0;
    previewSpeed=1;
    previewLoop=true;
    collapsed.clear();
    hierarchyFilter.clear();
    camera.reset(scene());
    panels.scene=true;
    focusScene=true;
    inspector={};
    notify("Opened "+doc.scene.name);
}
void Editor::save(){
    if(!editing()) return;
    if(doc.file.empty()) {choose(FileTask::SceneSaveAs);return;}
    attempt([this]{
        if(doc.changedExternally()){
            choose(FileTask::SceneSaveAs);
            files.reason="The original changed on disk. Save under a new name to preserve both files.";
            return;
        }
        doc.save(doc.file);
        notify("Saved "+doc.file.filename().string());
    });
}
void Editor::play(){
    buildScripts(true);
}
void Editor::buildScripts(bool playAfter){
    if(!editing() || building()) return;
    code.saveAll();
    const auto root=project.root();
    playAfterBuild=playAfter;
    if(options.smoke){
        auto result=buildNative(root);
        if(!result.success) throw std::runtime_error(result.output);
        if(playAfter) startPlay();
        return;
    }
    build=std::async(std::launch::async,[root]{
        try { writeCompilationDatabase(root); }
        catch(const std::exception& e){warn(e.what());}
        return buildNative(root);
    });
}
void Editor::finishBuild(){
    if(!building() || build.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
    auto result=build.get();
    code.buildOutput(result.output);
    if(!result.success){
        panels.problems=true;
        focusPanel="Problems";
        error(result.output);
        notify("Build failed");
        return;
    }
    if(!result.output.empty()) warn(result.output);
    auto summary="Built "+std::to_string(result.compiled)+" scripts, reused "+std::to_string(result.cached);
    info(summary);
    notify(summary);
    if(playAfterBuild && !code.dirty()) startPlay();
    else if(playAfterBuild) notify("Scripts changed during build. Press F5 to rebuild.");
}
void Editor::startPlay(){
    if(!editing()) return;
    doc.commit();
    previewAnimation=false;
    previewEntity=0;
    previewTime=0;
    previewSpeed=1;
    previewLoop=true;
    sound.reset();
    playing=doc.scene;
    playSelection=doc.selection;
    try {
        simulation.setFixedRate(project.physics.tickRate);
        simulation.setInputActions(project.inputActions);
        simulation.start(*playing,project.root(),true);
        simulation.volumes(prefs.master,prefs.music,prefs.effects);
        mode=Mode::Play;
        focusGame=true;
        focusScene=false;
        panels.game=true;
        gameFocused=true;
        look=pan=false;
        window.captureMouse(false);
        info("Play started. Editing is suspended until Stop.");
    } catch(...) {
        simulation.stop();
        playing.reset();
        throw;
    }
}
void Editor::pause(){
    if(editing()) return;
    mode=mode==Mode::Play?Mode::Pause:Mode::Play;
    simulation.pause(mode==Mode::Pause);
    if(mode==Mode::Pause) captureGame(false);
    notify(mode==Mode::Pause?"Game paused":"Game resumed");
}
void Editor::stop(){
    if(editing()) return;
    captureGame(false);
    previewAnimation=false;
    previewEntity=0;
    previewTime=0;
    previewSpeed=1;
    previewLoop=true;
    simulation.stop();
    playing.reset();
    mode=Mode::Edit;
    focusGame=gameFocused=false;
    panels.scene=true;
    focusScene=true;
    gameInput={};
    notify("Edit scene restored");
    info("Stopped. The edit scene is unchanged.");
}
void Editor::captureGame(bool enabled){
    if(enabled==capture) return;
    window.captureMouse(enabled);
    capture=enabled;
    auto& io=ImGui::GetIO();
    if(enabled) io.ConfigFlags|=ImGuiConfigFlags_NoMouse;
    else io.ConfigFlags&=~ImGuiConfigFlags_NoMouse;
}
void Editor::gameAction(const std::string& action){
    if(editing() || action.empty()) return;
    if(action=="pause" && mode==Mode::Play) pause();
    else if(action=="resume" && mode==Mode::Pause) pause();
    else if(action=="restart"){stop();play();}
    else if(action=="quit" || action=="stop") stop();
    else simulation.event(action);
}
std::optional<std::pair<glm::vec3,glm::vec3>> Editor::localBounds(Id id){
    auto* entity=scene().find(id);
    if(!entity || !entity->mesh || entity->mesh->shape!=Shape::Model || entity->mesh->model.empty())
        return {};
    auto [low,high]=renderer.modelBounds(entity->mesh->model);
    if(!std::isfinite(low.x) || !std::isfinite(low.y) || !std::isfinite(low.z) ||
       !std::isfinite(high.x) || !std::isfinite(high.y) || !std::isfinite(high.z) ||
       glm::any(glm::greaterThan(low,high)))
        return {};
    return std::pair{low,high};
}
void Editor::frameEntity(Id id){
    camera.frame(scene(),id,localBounds(id));
}
void Editor::updateAnimationPreview(float dt){
    if(!editing() || !previewAnimation){
        if(!editing()) previewAnimation=false;
        return;
    }
    auto* entity=doc.scene.find(previewEntity);
    if(!entity || !entity->animator || doc.selection!=previewEntity){
        previewAnimation=false;
        return;
    }
    // Preview owns a temporary playhead and never mutates the document or undo history.
    const float speed=std::isfinite(previewSpeed)?previewSpeed:1.f;
    previewTime+=std::clamp(dt,0.f,.1f)*speed;
    if(previewDuration>0){
        if(previewLoop){
            previewTime=std::fmod(previewTime,previewDuration);
            if(previewTime<0) previewTime+=previewDuration;
        } else previewTime=std::clamp(previewTime,0.f,previewDuration);
    }
}
void Editor::updateSimulation(){
    if(editing()) return;
    if(capture && (!glfwGetWindowAttrib(window.handle(),GLFW_FOCUSED) ||
                   !simulation.wantsMouseCapture() || !profile.gameActive))
        captureGame(false);
    if(mode==Mode::Play) {
        if(capture) {
            auto size=gameInput.viewport;
            gameInput=window.input();
            gameInput.viewport=size;
        }
        simulation.update(std::clamp(timeStep,0.f,.1f),gameInput);
        gameInput={};
    }
    if(auto next=simulation.takeSceneRequest();!next.empty()){
        auto path=assetPath(project.root(),next);
        if(path.empty() || path.extension()!=".scene")
            throw std::runtime_error("Invalid scene request. Use a project-relative .scene path.");
        Scene destination=loadScene(path);
        carryPersistent(*playing,destination);
        simulation.stop();
        playing=std::move(destination);
        playSelection=0;
        simulation.start(*playing,project.root(),true);
        simulation.volumes(prefs.master,prefs.music,prefs.effects);
        if(mode==Mode::Pause) simulation.pause(true);
    }
}
bool Editor::frame(float dt,int frameIndex){
    timeStep=dt;
    profile.times[profile.index]=dt*1000.f;
    profile.index=(profile.index+1)%int(profile.times.size());
    if(!window.running()){
        glfwSetWindowShouldClose(window.handle(),GLFW_FALSE);
        requestQuit();
    }
    if(project.file.empty()){
        projectManager();
        dialogs();
        return shouldQuit;
    }
    attempt([this]{finishBuild();});
    if(std::exchange(reload,false)) attempt([this]{thumbnails.clear();renderer.reload();});
    for(const auto& item:window.takeDrops()){
        if(editing()) attempt([&]{import(item);});
        else warn("Stop the game before importing files.");
    }
    try { updateSimulation(); }
    catch(const std::exception& e){stop();report(e.what());}
    updateAnimationPreview(dt);
    profile.sceneActive=profile.gameActive=false;
    shortcuts();
    layout();
    if(project.file.empty()) return shouldQuit;
    if(std::exchange(assetRootChanged,false)){thumbnails.clear();renderer.setAssets(project.root());}
    // Open the requested tab before drawing its contents, even if it was closed.
    if(focusPanel && workspace==Workspace::Code) codeChrome.insert(focusPanel);
    if(focusPanel){ImGui::SetWindowFocus(focusPanel);focusPanel=nullptr;}
    if(panels.scene) scenePanel();
    if(panels.game) gamePanel();
    if(!profile.sceneActive && (look || pan)){
        look=pan=false;
        if(!capture) window.captureMouse(false);
    }
    bool sceneChrome=workspace!=Workspace::Code;
    if(panels.hierarchy && (sceneChrome || codeChrome.contains("Hierarchy"))) hierarchyPanel();
    if(panels.inspector && (sceneChrome || codeChrome.contains("Inspector"))) inspectorPanel();
    if(panels.assets && (sceneChrome || codeChrome.contains("Assets"))) assetsPanel();
    if(panels.problems) code.problems(panels.problems);
    if(panels.output) code.output(panels.output);
    code.formatOnSave(prefs.formatOnSave);
    if(panels.code) code.panel(panels.code);
    if(auto change=code.takeChange(); change.kind!=FileChange::Kind::None)
        attempt([this,change]{applyCodeChange(change);});
    if(panels.console) consolePanel();
    if(panels.profiler) profilerPanel();
    if(panels.settings) projectSettings();
    if(panels.multiplayer) multiplayerPanel();
    if(panels.graphics) graphicsSettings();
    if(panels.terrain) terrainPanel();
    if(panels.preferences) preferences();
    if(panels.help) controls();
    if(panels.about) about();
    dialogs();
    if(editing() && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(0) && !ImGuizmo::IsUsing())
        doc.commit();
    if(!ImGui::IsAnyItemActive())
        ui::requestScale(prefs.scale,prefs.codeScale);
    if(frameIndex==1 && editing() && !options.codeFile.empty()) ImGui::SetWindowFocus("Code");
    if(frameIndex==2 && !options.smoke && !options.hidden){
        if(auto missing=developmentRequirements(); !missing.empty()) notify(missing);
    }
    std::string modeTag=editing()?"EDIT":mode==Mode::Pause?"PAUSED":"PLAY";
    std::string title="["+modeTag+"] "+(doc.dirty()?"*":"")+doc.scene.name+"   /   "+project.name+"    |    Vaelith Editor";
    if(previousTitle!=title){
        glfwSetWindowTitle(window.handle(),title.c_str());
        previousTitle=std::move(title);
    }
    return shouldQuit;
}
void Editor::applyCodeChange(const FileChange& change){
    auto relative=[&](const fs::path& file){
        return file.lexically_relative(project.root()).generic_string();
    };
    if(change.kind==FileChange::Kind::Attach){
        if(!editing()) throw std::runtime_error("Stop the game before attaching a script.");
        auto* entity=doc.scene.find(selection());
        if(!entity) throw std::runtime_error("Select an object before attaching a script.");
        auto path=relative(change.from);
        if(path.empty() || path.starts_with(".."))
            throw std::runtime_error("Choose a C++ script inside this project.");
        if(change.from.extension()==".lua")
            throw std::runtime_error("Lua scripting is no longer supported. Rewrite "+change.from.filename().string()+
                                     " as C++ and include <Vaelith.hpp>. The file was left unchanged.");
        if(change.from.extension()!=".cpp" && change.from.extension()!=".cc" && change.from.extension()!=".cxx")
            throw std::runtime_error("Choose a C++ script inside this project.");
        entity->script=Script{path};
        doc.changed("Attach script");
        notify("Attached "+change.from.filename().string());
        return;
    }
    auto from=relative(change.from);
    if(from.empty() || from.starts_with("..")) return;
    auto to=change.kind==FileChange::Kind::Renamed?relative(change.to):std::string{};
    bool changed=false;
    for(auto& entry:doc.scene.entities){
        auto& entity=entry.second;
        if(!entity.script) continue;
        auto& path=entity.script->path;
        auto prefix=from+"/";
        if(path!=from && !path.starts_with(prefix)) continue;
        if(change.kind==FileChange::Kind::Removed) entity.script.reset();
        else path=path==from?to:to+"/"+path.substr(prefix.size());
        changed=true;
    }
    if(changed) doc.changed(change.kind==FileChange::Kind::Renamed?"Rename script":"Remove script");
}
void Editor::smoke(int frameIndex){
    auto check=[](bool pass,const char* message){if(!pass)throw std::runtime_error(message);};
    if(frameIndex==2){
        check(profile.sceneActive && sceneTarget.width()>0,"Scene viewport did not become visible");
        bool foundScript=false;
        for(const auto& file:code.sources())
            if(file.filename()=="orbit.cpp") foundScript=true;
        check(foundScript,"Code explorer missed the attached script");
        smokeBaseline=serialize(doc.scene);
        auto& item=doc.scene.create("Smoke edit");
        item.mesh.emplace();
        item.transform.position={1,2,3};
        doc.selection=item.id;
        doc.changed("Create entity");
        doc.commit();
        doc.undo();
        check(serialize(doc.scene)==smokeBaseline,"Undo did not restore the scene");
        doc.redo();
        check(doc.scene.find("Smoke edit")!=nullptr,"Redo did not restore the new entity");
        doc.undo();
        check(!doc.dirty(),"Undo did not restore the saved revision");
        auto& multiA=doc.scene.create("Multi A");
        auto multiAId=multiA.id;
        auto multiBId=doc.scene.create("Multi B").id;
        doc.selection=multiAId;
        doc.multiSelection={multiBId};
        doc.changed("Create multi-selection entities");
        doc.commit();
        auto beforeMulti=doc.scene.entities.size();
        duplicateSelected();
        check(doc.scene.entities.size()==beforeMulti+2 && doc.multiSelection.size()==1,
              "Multi-selection duplicate did not copy every selected root");
        doc.commit();
        doc.undo();
        doc.undo();
        check(serialize(doc.scene)==smokeBaseline && !doc.dirty(),
              "Undo did not restore multi-selection edits");
        auto& parent=doc.scene.create("Smoke parent");
        auto parentId=parent.id;
        auto& child=doc.scene.create("Smoke child");
        auto childId=child.id;
        doc.changed("Create drag-drop fixture");
        doc.commit();
        check(doc.scene.reparent(childId,parentId),"Reparent failed");
        doc.changed("Change parent");
        doc.commit();
        check(doc.scene.find(childId)->parent==parentId,"Drag-drop parenting not stored");
        doc.undo();
        check(doc.scene.find(childId)->parent==0,"Undo did not restore drag-drop parenting");
        doc.undo();
        check(serialize(doc.scene)==smokeBaseline && !doc.dirty(),
              "Undo did not restore drag-drop fixture");
        play();
        playing->create("Play-only entity");
    } else if(frameIndex==6){
        check(profile.gameActive && gameTarget.width()>0,"Game viewport did not become visible");
        pause();
        check(mode==Mode::Pause,"Pause failed");
        glfwSetWindowSize(window.handle(),1000,680);
    } else if(frameIndex==8){
        pause();
        check(mode==Mode::Play,"Resume failed");
    } else if(frameIndex==11){
        stop();
        check(serialize(doc.scene)==smokeBaseline,"Stop did not restore the edit scene");
        glfwSetWindowSize(window.handle(),options.width?options.width:1560,options.height?options.height:940);
    } else if(frameIndex==16){
        check(profile.sceneActive && sceneTarget.width()>0,"Scene lost after resizing");
        check(alert.empty(),"Unexpected editor error during smoke test");
        info("Editor smoke passed. Viewports, edit, undo, redo, play, pause, resize and restore.");
    }
}
}
