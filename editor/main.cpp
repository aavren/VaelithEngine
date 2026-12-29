#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <ImGuizmo.h>
#include <algorithm>
#include <chrono>
#include <iostream>

namespace vaelith::editor {
namespace {
class Interface {
    std::string ini;
public:
    Interface(Window& window,bool transient,float scale) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        auto& io=ImGui::GetIO();
        io.ConfigFlags|=ImGuiConfigFlags_DockingEnable|ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigWindowsMoveFromTitleBarOnly=true;
        io.ConfigDockingTransparentPayload=true;
        io.IniFilename=nullptr;
        if(!transient){
            std::error_code ec;
            fs::create_directories(preferencesDir(),ec);
            if(!ec) {
                ini=(preferencesDir()/"layout.ini").string();
                io.IniFilename=ini.c_str();
            } else warn("Editor layout won't persist. "+ec.message());
        }
        ui::applyStyle(scale);
        if(!ImGui_ImplGlfw_InitForOpenGL(window.handle(),true))
            throw std::runtime_error("Unable to initialize the editor GLFW backend");
        if(!ImGui_ImplOpenGL3_Init("#version 460 core"))
            throw std::runtime_error("Unable to initialize the editor OpenGL backend");
    }
    ~Interface(){
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }
    void begin(){
        if(ui::applyPendingScale())
            ImGui_ImplOpenGL3_DestroyFontsTexture();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();
    }
    void present(glm::ivec2 size){
        ImGui::Render();
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glViewport(0,0,size.x,size.y);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_FRAMEBUFFER_SRGB);
        glClearColor(0.067f,0.067f,0.067f,1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
};
}
int run(Options options) {
    if(options.smoke)
        options.frames=std::max(options.frames,18);
    bool transient=options.hidden || options.frames>0;
    Preferences prefs;
    if(!transient) prefs.load();
    Window window("Vaelith Editor",options.width?options.width:1560,options.height?options.height:940,
                  options.hidden,!options.noVsync);
    Interface gui(window,transient,prefs.scale);
    Editor editor(window,options,std::move(prefs));
    using Clock=std::chrono::steady_clock;
    auto started=Clock::now();
    for(int frame=0;;++frame){
        float dt=window.poll();
        auto begin=Clock::now();
        gui.begin();
        if(options.smoke) editor.smoke(frame);
        bool quit=editor.frame(dt,frame);
        gui.present(window.size());
        editor.recordCpu(std::chrono::duration<double,std::milli>(Clock::now()-begin).count());
        bool last=quit || (options.frames>0 && frame+1>=options.frames);
        if(last && !options.screenshot.empty())
            window.screenshot(options.screenshot);
        window.swap();
        if(last) {
            double elapsed=std::chrono::duration<double>(Clock::now()-started).count();
            info("Editor rendered "+std::to_string(frame+1)+" frames in "+std::to_string(elapsed)+" seconds");
            break;
        }
    }
    return 0;
}
}
int main(int argc,char** argv){
    try{
        return vaelith::editor::run(vaelith::parseOptions(argc,argv));
    } catch(const std::exception& e) {
        std::cerr<<"Vaelith Editor could not continue. "<<e.what()<<'\n';
        return 1;
    }
}
