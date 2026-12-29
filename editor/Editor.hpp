#pragma once
#include "editor/commands/Document.hpp"
#include "editor/viewport/OrbitCamera.hpp"
#include "engine/platform/Window.hpp"
#include "engine/ui/Canvas.hpp"
#include "engine/game/Simulation.hpp"
#include "engine/audio/Audio.hpp"
#include "engine/terrain/Terrain.hpp"
#include "editor/code/Code.hpp"
#include "engine/scripting/Native.hpp"
#include <future>
#include <imgui.h>
#include <functional>
#include <unordered_set>

namespace vaelith::editor {
enum class Mode { Edit, Play, Pause };
enum class Tool { Select, Translate, Rotate, Scale };
enum class FileTask { None, ProjectOpen, ProjectNew, SceneOpen, SceneSaveAs, Import, Material, Script,
                      SceneCreate, Prefab, Folder, AttachScript };
struct Preferences {
    float speed=6, sensitivity=0.15f,scale=1,codeScale=1;
    float moveSnap=.5f,rotateSnap=15,scaleSnap=.1f;
    float master=1,music=.7f,effects=.8f;
    bool grid=true,markers=true,local=false,snap=false,formatOnSave=true;
    std::vector<std::string> recent;
    void load();
    void save() const;
};
struct Inspector {
    bool rename=false;
    std::string filter;
    int brush=0;
};
struct Browser {
    fs::path directory;
    fs::path selected;
    std::vector<fs::directory_entry> entries;
    std::string search;
    double nextScan=0;
    int type=0;
    bool list=false;
    void scan(const fs::path& root);
};
struct FileDialog {
    FileTask task=FileTask::None;
    Id attach=0;
    fs::path directory;
    std::string location,name,reason;
    bool open=false;
    std::vector<fs::directory_entry> entries;
    void scan(const fs::path& path);
};
struct Console {
    std::string search,input;
    std::vector<std::string> history;
    int cursor=0;
    bool show[3]={true,true,true},follow=true;
};
struct Profile {
    std::array<float,180> times{};
    int index=0;
    double cpuMs=0;
    RenderStats scene,game;
    bool sceneActive=false,gameActive=false;
};
struct AssetEditor {
    fs::path file;
    std::string source,content;
    std::optional<Material> material;
    bool open=false,conflict=false,dirty=false;
};
struct TerrainEditor {
    bool active=false;
    TerrainBrush brush=TerrainBrush::Raise;
    float radius=6, strength=0.35f;
    std::string importSource, importName="terrain_heightmap.png", exportName="terrain_export.png";
};
struct PanelFlags {
    bool hierarchy=true,inspector=true,assets=true,console=true,profiler=false,scene=true,game=true;
    bool graphics=false,settings=false,preferences=false,help=false,multiplayer=false,terrain=false;
    bool code=true, problems=true, output=true, about=false;
};
enum class Workspace { Scene, Code };
class Editor {
public:
    Editor(Window&,const Options&,Preferences);
    ~Editor();
    bool frame(float dt,int frameIndex);
    void recordCpu(double ms){profile.cpuMs=ms;}
    void smoke(int frameIndex);

private:
    // The edit document is never handed to the simulation. Stopping destroys the play copy.
    Window& window;
    Options options;
    Preferences prefs;
    Project project,draft;
    std::string projectText;
    Document doc;
    std::optional<Scene> playing;
    Id playSelection=0;
    Renderer renderer;
    RenderTarget sceneTarget,gameTarget,previewTarget;
    struct Thumbnail {std::unique_ptr<RenderTarget> image;fs::file_time_type modified{};};
    std::map<fs::path,Thumbnail> thumbnails;
    bool assetRootChanged=false;
    unsigned thumbnail(const fs::path& file);
    Canvas canvas;
    Simulation simulation;
    Scene soundScene;
    std::unique_ptr<Audio> sound;
    void previewSound(AudioSource source);
    Mode mode=Mode::Edit;
    Profile profile;
    OrbitCamera camera;
    Tool tool=Tool::Translate;
    bool wireframe=false,colliders=false,bounds=false,look=false,pan=false;
    bool previewAnimation=false,previewLoop=true;
    Id previewEntity=0;
    float previewDuration=0,previewTime=0,previewSpeed=1;
    bool capture=false,focusGame=false,focusScene=false,gameFocused=false;
    Input gameInput;
    bool shouldQuit=false,resetLayout=false,reload=false;
    std::string netAddress="127.0.0.1";
    int netPort=27200,netTickRate=30;
    bool requestDiscard=false;
    std::function<void()> pendingAction;
    std::string alert;
    bool showAlert=false;
    std::string hierarchyFilter;
    std::unordered_set<Id> collapsed;
    Inspector inspector;
    Browser browser;
    Console console;
    FileDialog files;
    AssetEditor asset;
    TerrainEditor terrainEdit;
    PanelFlags panels;
    Workspace workspace = Workspace::Scene;
    Workspace appliedWorkspace = Workspace::Scene;
    std::unordered_set<std::string> codeChrome;
    std::string smokeBaseline;
    float timeStep=0;
    std::string previousTitle;
    const char* focusPanel=nullptr;
    double messageTime=0;
    std::string notice;
    std::string editPrompt;

    Scene& scene(){return playing ? *playing : doc.scene;}
    Id& selection(){return playing ? playSelection : doc.selection;}
    bool editing() const {return mode==Mode::Edit;}
    void notify(std::string text);
    void report(std::string text);
    void attempt(const std::function<void()>& operation);
    void confirm(std::function<void()> action);
    void openProject(const fs::path&);
    void openScene(const fs::path&);
    void newScene();
    void resetScene();
    void save();
    void requestQuit();
    Code code;
    std::future<ScriptBuild> build;
    bool playAfterBuild=false;
    bool building() const { return build.valid(); }
    void buildScripts(bool playAfter);
    void finishBuild();
    void play();
    void startPlay();
    void projectManager();
    void pause();
    void stop();
    void captureGame(bool enabled);
    void updateSimulation();
    void updateAnimationPreview(float dt);
    void frameEntity(Id id);
    std::optional<std::pair<glm::vec3,glm::vec3>> localBounds(Id id);
    void gameAction(const std::string&);
    void shortcuts();
    void layout();
    void applyCodeChange(const FileChange&);
    void menuBar();
    void toolbar();
    void statusBar();
    void panelsMenu();
    void createMenu();
    void hierarchyPanel();
    void select(Id);
    void toggleSelect(Id);
    bool isSelected(Id);
    std::vector<Id> selectedIds();
    void removeSelected();
    void duplicateSelected();
    void inspectorPanel();
    void inspect(Entity&);
    void inspectMaterial(Material&,bool file=false);
    void addComponent(Entity&);
    void scenePanel();
    void gamePanel();
    void sceneToolbar();
    void gizmo(View view, ImVec2 origin,ImVec2 size,bool interactive);
    void drawAxes(View view,ImVec2 pos);
    void assetsPanel();
    void assetTile(const fs::directory_entry&,float width,bool list);
    void previewAsset(const fs::path&);
    void import(const fs::path&);
    void useAsset(const fs::path&,Id target=0,std::optional<glm::vec3> position={});
    void editAsset(const fs::path&);
    void assetDialog();
    void fileDialog();
    void dialogs();
    void choose(FileTask task);
    void submitFile();
    void projectSettings();
    void multiplayerPanel();
    void graphicsSettings();
    void terrainPanel();
    void preferences();
    void controls();
    void about();
    void consolePanel();
    static int consoleInputCallback(ImGuiInputTextCallbackData*);
    void command(std::string text);
    void profilerPanel();
};
}
