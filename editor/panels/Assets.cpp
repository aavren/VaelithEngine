#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <glad/gl.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <fstream>
#include <format>
#include <random>
#include <stdexcept>
#include <utility>
#include <misc/cpp/imgui_stdlib.h>

namespace vaelith::editor {
using ui::Icon;
namespace {
enum class Kind {Other,Model,Image,Audio,Script,Material,Scene,Prefab,Shader,Data,Folder};
Kind kind(const fs::path& file){
    auto ext=ui::lower(file.extension().string());
    if(ext==".obj"||ext==".gltf"||ext==".glb") return Kind::Model;
    if(ext==".jpg"||ext==".jpeg"||ext==".png") return Kind::Image;
    if(ext==".wav"||ext==".ogg"||ext==".flac"||ext==".aiff"||ext==".mp3") return Kind::Audio;
    if(ext==".lua" || ext==".cpp" || ext==".hpp" || ext==".h") return Kind::Script;
    if(ext==".mat"||ext==".material") return Kind::Material;
    if(ext==".scene") return Kind::Scene;
    if(ext==".prefab") return Kind::Prefab;
    if(ext==".vert"||ext==".frag"||ext==".glsl") return Kind::Shader;
    if(ext==".mtl"||ext==".bin") return Kind::Data;
    return Kind::Other;
}
struct Badge{Icon icon;ImU32 color;const char* description;};
Badge badge(Kind category){
    switch(category){
    case Kind::Folder:return {Icon::Folder,ui::orange,"Folder"};
    case Kind::Model:return {Icon::Cube,ui::purple,"3D model"};
    case Kind::Image:return {Icon::Sprite,ui::green,"Image"};
    case Kind::Audio:return {Icon::Audio,ui::cyan,"Audio"};
    case Kind::Script:return {Icon::Script,ui::blue,"Script"};
    case Kind::Material:return {Icon::Material,ui::purple,"Material"};
    case Kind::Scene:return {Icon::Scene,ui::purple,"Scene"};
    case Kind::Prefab:return {Icon::Layers,ui::blue,"Prefab"};
    case Kind::Shader:return {Icon::Script,ui::orange,"Shader"};
    case Kind::Data:return {Icon::Document,ui::muted,"Model data"};
    default:return {Icon::Document,ui::muted,"File"};
    }
}
bool canAssign(Kind category){
    return category==Kind::Image || category==Kind::Audio || category==Kind::Script || category==Kind::Material;
}
void drawPreview(Renderer& renderer,RenderTarget& target,MeshRenderer mesh,glm::vec3 center,float radius){
    Scene preview;
    preview.graphics.sky={.018f,.019f,.029f};
    preview.graphics.ambient={.26f,.26f,.32f};
    preview.graphics.shadowSize=0;
    preview.graphics.bloom=0;
    preview.graphics.fxaa=true;
    auto& object=preview.create();
    object.mesh=std::move(mesh);
    auto& key=preview.create();
    key.light.emplace().intensity=1.8f;
    key.transform.rotation={-48,-35,0};
    auto eye=center+glm::normalize(glm::vec3(.9f,.65f,1.9f))*radius*3.1f;
    auto projection=glm::perspective(glm::radians(41.f),1.f,radius*.01f,radius*10.f);
    renderer.render(target,preview,{glm::lookAt(eye,center,{0,1,0}),projection,eye});
}
void drawImage(unsigned texture,ImVec2 center,float size,bool flipped){
    GLint w=0,h=0;
    glGetTextureLevelParameteriv(texture,0,GL_TEXTURE_WIDTH,&w);
    glGetTextureLevelParameteriv(texture,0,GL_TEXTURE_HEIGHT,&h);
    if(w<1 || h<1) return;
    float scale=.5f*size/std::max(w,h);
    ImVec2 min{center.x-w*scale,center.y-h*scale},max{center.x+w*scale,center.y+h*scale};
    ImGui::GetWindowDrawList()->AddImageRounded(texture,min,max,
        flipped?ImVec2(0,1):ImVec2(0,0),flipped?ImVec2(1,0):ImVec2(1,1),IM_COL32_WHITE,4);
}
void copyFolder(const fs::path& source,const fs::path& destination){
    std::vector<fs::path> paths;
    std::uintmax_t bytes=0;
    for(const auto& item:fs::recursive_directory_iterator(source)){
        if(item.is_symlink() || !item.is_regular_file() || kind(item.path())==Kind::Other) continue;
        auto file=item.path().lexically_relative(source);
        if(std::ranges::any_of(file,[](const auto& part){return part.string().starts_with(".");})) continue;
        bytes+=item.file_size();
        if(paths.size()>=2048 || bytes>1024ull*1024*1024)
            throw std::runtime_error("Import fewer than 2048 files and up to 1 GiB per folder.");
        paths.push_back(file);
    }
    if(paths.empty()) throw std::runtime_error("No supported assets found in that folder.");
    // Stage only files created by this import. Existing destinations are never merged or replaced.
    auto temp=destination.parent_path()/(".import-"+std::to_string(std::random_device{}()));
    if(!fs::create_directory(temp)) throw std::runtime_error("Cannot create import folder.");
    try {
        for(auto& path:paths) {
            fs::create_directories((temp/path).parent_path());
            fs::copy_file(source/path,temp/path);
        }
        if(fs::exists(destination)) throw std::runtime_error("Destination is already in use.");
        fs::rename(temp,destination);
    } catch(...) {
        std::error_code ignored;
        fs::remove_all(temp,ignored);
        throw;
    }
}
}
void Browser::scan(const fs::path& root){
    nextScan=ImGui::GetTime()+1;
    auto safe=assetPath(root,directory.lexically_relative(root));
    std::error_code ec;
    if(safe.empty() || !fs::is_directory(directory,ec)) directory=root;
    entries.clear();
    for(fs::directory_iterator it(directory,ec),end;!ec && it!=end;it.increment(ec)){
        if(it->path().filename()=="compile_commands.json" || it->path().filename().string().starts_with(".") || it->is_symlink(ec)) continue;
        if(!it->is_directory(ec) && !it->is_regular_file(ec)) continue;
        entries.push_back(*it);
    }
    if(ec) warn("Cannot list project assets. "+ec.message());
    std::ranges::sort(entries,[](const auto& a,const auto& b){
        std::error_code ignored;
        bool left=a.is_directory(ignored),right=b.is_directory(ignored);
        return left!=right?left:ui::lower(a.path().filename().string())<ui::lower(b.path().filename().string());
    });
}
void Editor::import(const fs::path& source){
    if(source.filename().empty() || fs::is_symlink(source) || source.filename().string().starts_with("."))
        throw std::runtime_error("Choose a regular file or a folder without a leading dot.");
    auto file=assetPath(project.root(),(browser.directory/source.filename()).lexically_relative(project.root()));
    if(file.empty() || fs::exists(file) || fs::is_symlink(file))
        throw std::runtime_error("Destination already exists or is invalid. No files replaced.");
    if(fs::is_directory(source)){
        auto relative=fs::weakly_canonical(file).lexically_relative(fs::canonical(source));
        if(relative.empty() || *relative.begin()!="..")
            throw std::runtime_error("Choose a folder outside the destination.");
        copyFolder(source,file);
    } else {
        if(!fs::is_regular_file(source) || kind(source)==Kind::Other)
            throw std::runtime_error("Choose a supported model, texture, sound, scene, script or shader.");
        fs::copy_file(source,file);
    }
    browser.nextScan=0;
    browser.selected=file;
    info("Imported "+file.string());
    notify("Imported "+file.filename().string());
}
void Editor::previewSound(AudioSource source){
    sound.reset();
    soundScene={};
    source.spatial=false;
    source.playOnStart=true;
    source.loop=false;
    soundScene.create().audio=std::move(source);
    sound=std::make_unique<Audio>(soundScene,project.root());
    sound->volumes(prefs.master,prefs.music,prefs.effects);
    sound->sync();
}
void Editor::useAsset(const fs::path& file,Id target,std::optional<glm::vec3> position){
    if(!editing()) return;
    auto relative=file.lexically_relative(project.root());
    auto safe=assetPath(project.root(),relative);
    if(safe.empty() || !fs::is_regular_file(safe))
        throw std::runtime_error("Asset is outside this project or no longer exists.");
    auto path=relative.generic_string();
    auto category=kind(file);
    if(category==Kind::Scene) {confirm([this,file]{openScene(file);});return;}
    if(category==Kind::Prefab){
        Id root=instantiate(doc.scene,file,{},project.root());
        if(position) doc.scene.find(root)->transform.position=*position;
        select(root);
    } else {
        if(category!=Kind::Model && !canAssign(category))
            throw std::runtime_error("This file is for a model or shader and cannot be placed directly.");
        auto* entity=doc.scene.find(target);
        auto material=category==Kind::Material?loadMaterial(safe):Material{};
        if(!entity || category==Kind::Model){
            entity=&doc.scene.create(file.stem().string());
            if(position) entity->transform.position=*position;
        }
        if(category==Kind::Model){
            auto& mesh=entity->mesh.emplace();
            mesh.shape=Shape::Model;
            mesh.model=path;
        }
        if(category==Kind::Image){
            if(entity->mesh) entity->mesh->material.texture=path;
            else if(entity->ui) entity->ui->image=path;
            else if(entity->tilemap) entity->tilemap->texture=path;
            else if(entity->emitter) entity->emitter->texture=path;
            else {
                if(!entity->sprite) entity->sprite.emplace();
                entity->sprite->texture=path;
            }
        }
        if(category==Kind::Material){
            if(!entity->mesh) entity->mesh.emplace().shape=Shape::Sphere;
            entity->mesh->material=material;
        }
        if(category==Kind::Audio){
            if(!entity->audio) entity->audio.emplace();
            entity->audio->clip=path;
        }
        if(category==Kind::Script && file.extension()==".lua")
            throw std::runtime_error("Lua scripting is no longer supported. Rewrite "+file.filename().string()+
                                     " as C++ and include <Vaelith.hpp>. The file was left unchanged.");
        if(category==Kind::Script && (file.extension()==".cpp" || file.extension()==".cc" || file.extension()==".cxx"))
            entity->script=Script{path};
        select(entity->id);
    }
    doc.changed("Add asset");
}
unsigned Editor::thumbnail(const fs::path& file){
    auto category=kind(file);
    auto path=file.lexically_relative(project.root()).generic_string();
    if(category==Kind::Image) return renderer.texture(path);
    if(category!=Kind::Material && category!=Kind::Model) return 0;
    if(thumbnails.size()>=24 && !thumbnails.contains(file)) return 0;
    auto& thumbnail=thumbnails[file];
    std::error_code ec;
    auto modified=fs::last_write_time(file,ec);
    if(ec) return 0;
    if(modified!=thumbnail.modified){
        thumbnail.modified=modified;
        try {
            MeshRenderer mesh;
            glm::vec3 center{0};
            float radius=.5f;
            if(category==Kind::Material) {
                mesh.shape=Shape::Sphere;
                mesh.material=loadMaterial(file);
            } else {
                mesh.shape=Shape::Model;
                mesh.model=path;
                radius=1;
            }
            if(!thumbnail.image) thumbnail.image=std::make_unique<RenderTarget>();
            thumbnail.image->resize(176,176);
            drawPreview(renderer,*thumbnail.image,mesh,center,radius);
        } catch(const std::exception& e){warn(e.what());thumbnail.image.reset();}
    }
    return thumbnail.image?thumbnail.image->texture():0;
}
void Editor::previewAsset(const fs::path& file){
    auto category=kind(file);
    ImGui::BeginTooltip();
    ImGui::PushFont(ui::heading);
    ImGui::TextUnformatted(file.filename().c_str());
    ImGui::PopFont();
    std::error_code ec;
    auto bytes=fs::file_size(file,ec);
    if(!ec) ImGui::TextDisabled("%s   /   %.1f KiB",badge(category).description,double(bytes)/1024);
    if(auto texture=thumbnail(file)){
        auto p=ImGui::GetCursorScreenPos();
        drawImage(texture,{p.x+92,p.y+92},184,category!=Kind::Image);
        ImGui::Dummy({184,184});
    } else if(category==Kind::Script || category==Kind::Shader || category==Kind::Scene){
        std::ifstream input(file);
        ImGui::PushFont(ui::mono);
        char line[97];
        for(int i=0;i<8 && input.getline(line,sizeof(line));++i) ImGui::TextUnformatted(line);
        ImGui::PopFont();
    }
    if(category==Kind::Script || category==Kind::Material) ui::caption("Double-click to edit");
    else if(category==Kind::Audio) ui::caption("Double-click to preview audio");
    else if(category==Kind::Scene) ui::caption("Double-click to open");
    else if(category==Kind::Model || category==Kind::Image || category==Kind::Prefab) ui::caption("Drag into the scene");
    ImGui::EndTooltip();
}
void Editor::assetTile(const fs::directory_entry& entry,float width,bool list){
    auto file=entry.path();
    auto name=file.filename().string();
    std::error_code ec;
    bool folder=entry.is_directory(ec);
    auto type=folder?Kind::Folder:kind(file);
    auto mark=badge(type);
    float h=list?ImGui::GetFrameHeight():102;
    auto p=ImGui::GetCursorScreenPos();
    ImGui::PushID(name.c_str());
    bool clicked=ImGui::InvisibleButton("asset",{width,h});
    bool hovered=ImGui::IsItemHovered();
    bool selected=file==browser.selected;
    bool open=hovered && ImGui::IsMouseDoubleClicked(0);
    if(clicked || (hovered && ImGui::IsMouseClicked(1))) browser.selected=file;
    if(!folder && editing() && ImGui::BeginDragDropSource()){
        std::string source=file.string();
        ImGui::SetDragDropPayload("VAELITH_FILE",source.c_str(),source.size()+1);
        ui::icon(mark.icon,mark.color);
        ImGui::SameLine();
        ImGui::TextUnformatted(name.c_str());
        ImGui::EndDragDropSource();
    }
    if(ImGui::BeginPopupContextItem("Asset actions")){
        if(folder) open=ImGui::MenuItem("Open folder");
        else {
            ImGui::BeginDisabled(!editing());
            if(type==Kind::Material || type==Kind::Script) open=ImGui::MenuItem("Edit");
            if(type==Kind::Scene) open=ImGui::MenuItem("Open scene");
            if(type==Kind::Audio) open=ImGui::MenuItem("Preview audio");
            if(canAssign(type) && selection() && ImGui::MenuItem("Assign to selected"))
                attempt([&]{useAsset(file,selection());});
            if((canAssign(type)||type==Kind::Prefab || type==Kind::Model) && ImGui::MenuItem("Add to scene"))
                attempt([&]{useAsset(file);});
            ImGui::EndDisabled();
        }
        if(ImGui::MenuItem("Copy relative path"))
            ImGui::SetClipboardText(file.lexically_relative(project.root()).c_str());
        ImGui::EndPopup();
    }
    if(ImGui::IsItemVisible()){
        auto* out=ImGui::GetWindowDrawList();
        if(selected || hovered)
            out->AddRectFilled(p,{p.x+width,p.y+h},selected?ui::selection:ui::rule,5);
        if(list){
            ui::draw(mark.icon,{p.x+15,p.y+h*.5f},16,mark.color);
            ui::elide(name,{p.x+32,p.y+(h-ImGui::GetTextLineHeight())*.5f},width-36);
        } else {
            auto mid=ImVec2(p.x+width*.5f,p.y+40);
            out->AddRectFilled({p.x+5,p.y+4},{p.x+width-5,p.y+75},ui::base,5);
            auto texture=folder?0:thumbnail(file);
            if(texture) drawImage(texture,mid,std::min(width-12,70.f),type!=Kind::Image);
            else ui::draw(mark.icon,mid,32,mark.color);
            float offset=std::max(3.f,(width-ImGui::CalcTextSize(name.c_str()).x)*.5f);
            ui::elide(name,{p.x+offset,p.y+78},width-6);
        }
        if(!folder && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) previewAsset(file);
    }
    if(open){
        if(folder){browser.directory=file;browser.nextScan=0;browser.search.clear();}
        else if(editing()) attempt([&]{
            if(type==Kind::Material || type==Kind::Script) editAsset(file);
            else if(type==Kind::Audio){
                AudioSource source;source.clip=file.lexically_relative(project.root()).generic_string();
                previewSound(source);
            } else if(type!=Kind::Other && type!=Kind::Data && type!=Kind::Shader) useAsset(file);
        });
    }
    ImGui::PopID();
}
void Editor::assetsPanel(){
    if(!ImGui::Begin("Assets",&panels.assets)){ImGui::End();return;}
    if(browser.nextScan<=ImGui::GetTime()) browser.scan(project.root());
    auto available=ImGui::GetContentRegionAvail().x;
    ImGui::BeginDisabled(!editing());
    if(ui::primary("+  New")) ImGui::OpenPopup("Asset types");
    if(ImGui::BeginPopup("Asset types")){
        if(ImGui::MenuItem("Folder...")) choose(FileTask::Folder);
        if(ImGui::MenuItem("Material...")) choose(FileTask::Material);
        if(ImGui::MenuItem("C++ script...")) choose(FileTask::Script);
        if(ImGui::MenuItem("Scene...")) choose(FileTask::SceneCreate);
        if(ImGui::MenuItem("Prefab from selected...",nullptr,false,selection()!=0)) choose(FileTask::Prefab);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if(ImGui::Button("Import")) choose(FileTask::Import);
    ui::hint("Import a file or a folder   Ctrl+I");
    ImGui::EndDisabled();
    if(sound){ImGui::SameLine();if(ImGui::Button("Stop preview")) sound.reset();}
    ImGui::SameLine();
    ImGui::BeginDisabled(browser.directory==project.root());
    if(ui::tool(Icon::Up,"Parent folder")) {browser.directory=browser.directory.parent_path();browser.nextScan=0;}
    ImGui::EndDisabled();
    if(available>580){
        ImGui::SameLine();
        ui::icon(Icon::Folder,ui::orange,17);
        ImGui::SameLine();
        auto path=browser.directory.lexically_relative(project.root());
        auto crumb=path=="."?std::string("Assets"):"Assets / "+path.generic_string();
        auto p=ImGui::GetCursorScreenPos();
        auto width=std::max(40.f,available-ImGui::GetCursorPosX()-348);
        ui::elide(crumb,{p.x,p.y+4},width);
        if(ImGui::InvisibleButton("Assets root",{width,ImGui::GetFrameHeight()})){
            browser.directory=project.root();browser.nextScan=0;
        }
        ui::hint("Return to assets root");
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(108);
    ImGui::Combo("##asset type",&browser.type,"All types\0Models\0Images\0Audio\0Scripts\0Materials\0Scenes\0Prefabs\0Shaders\0Data\0");
    ImGui::SameLine();
    if(ui::tool(browser.list?Icon::Grid:Icon::Panel,browser.list?"Grid view":"List view"))
        browser.list=!browser.list;
    ImGui::SameLine();
    if(ui::tool(Icon::Refresh,"Reload assets   Ctrl+R")) {reload=true;browser.nextScan=0;}
    if(available>580) ImGui::SameLine();
    ui::search("##asset filter",browser.search);
    if(ImGui::BeginChild("Asset grid")){
        float spacing=5;
        float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
        int columns=browser.list?1:std::max(1,int((width+spacing)/100));
        float tile=std::floor((width-(columns-1)*spacing)/columns);
        int shown=0;
        for(const auto& item:browser.entries){
            std::error_code ec;
            if(!ui::contains(item.path().filename().string(),browser.search)) continue;
            if(browser.type!=0 && !item.is_directory(ec) && int(kind(item.path()))!=browser.type) continue;
            if(shown++%columns!=0) ImGui::SameLine(0,spacing);
            assetTile(item,tile,browser.list);
        }
        if(!shown) ui::caption(browser.entries.empty()?"Drop assets here or click Import":"No assets match your filter");
    }
    ImGui::EndChild();
    ImGui::End();
}
}

namespace vaelith::editor {
void Editor::editAsset(const fs::path& file){
    auto safe=assetPath(project.root(),file.lexically_relative(project.root()));
    auto category=kind(file);
    if(safe.empty() || (category!=Kind::Script && category!=Kind::Material))
        throw std::runtime_error("Choose a project script or material.");
    if(category==Kind::Script && safe.extension()==".lua")
        throw std::runtime_error("Lua scripting is no longer supported. Rewrite "+safe.filename().string()+
                                 " as C++ and include <Vaelith.hpp>. The file was left unchanged.");
    if(category==Kind::Script){
        code.open(safe);
        panels.code=true;
        focusPanel="Code";
        focusScene=false;
        return;
    }
    AssetEditor next;
    next.file=safe;
    next.source=readText(safe);
    if(category==Kind::Material) next.material=loadMaterial(safe);
    else next.content=next.source;
    next.open=true;
    asset=std::move(next);
}
void Editor::assetDialog(){
    if(asset.file.empty()) return;
    if(std::exchange(asset.open,false)) ImGui::OpenPopup("Asset editor");
    auto* viewport=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
    ImGui::SetNextWindowSize({std::min(730.f,viewport->Size.x*.9f),std::min(600.f,viewport->Size.y*.9f)},ImGuiCond_Appearing);
    if(!ImGui::BeginPopupModal("Asset editor",nullptr,ImGuiWindowFlags_NoSavedSettings)) return;
    ImGui::PushFont(ui::heading);
    ImGui::Text("%s%s",asset.file.filename().c_str(),asset.dirty?" *":"");
    ImGui::PopFont();
    if(asset.material){
        if(ImGui::BeginChild("Material properties",{0,-85},ImGuiChildFlags_Borders)){
            MeshRenderer mesh;
            mesh.shape=Shape::Sphere;
            mesh.material=*asset.material;
            previewTarget.resize(160,160);
            drawPreview(renderer,previewTarget,mesh,{0,0,0},.5f);
            ImGui::Image(previewTarget.texture(),{140,140},{0,1},{1,0});
            inspectMaterial(*asset.material,true);
        }
        ImGui::EndChild();
    } else {
        ImGui::PushFont(ui::mono);
        if(ImGui::InputTextMultiline("##Text",&asset.content,{-1,-85},ImGuiInputTextFlags_AllowTabInput))
            asset.dirty=asset.content!=asset.source;
        ImGui::PopFont();
    }
    bool write=ui::primary("Save   Ctrl+S",{140,0}) || (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S,false));
    ImGui::SameLine();
    bool close=ImGui::Button(asset.dirty?"Discard changes":"Close",{146,0}) ||
        (!asset.dirty && ImGui::IsKeyPressed(ImGuiKey_Escape,false));
    if(write){
        try {
            if(asset.source!=readText(asset.file)){
                asset.conflict=true;
                throw std::runtime_error("The asset changed on disk. Copy your edits before reloading.");
            }
            if(asset.material) saveMaterial(*asset.material,asset.file);
            else writeText(asset.file,asset.content);
            asset.source=readText(asset.file);
            asset.dirty=false;
            asset.conflict=false;
            notify("Saved "+asset.file.filename().string());
            reload=true;
        }catch(const std::exception& e){asset.conflict=true;editPrompt=e.what();error(e.what());}
    }
    if(asset.conflict) ImGui::TextWrapped("%s",editPrompt.c_str());
    else if(asset.material) ui::caption("Assign this file again to update material copies in the scene.");
    else ui::caption("Saved scripts load the next time you press Play.");
    if(close){
        asset={};editPrompt.clear();ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
}
