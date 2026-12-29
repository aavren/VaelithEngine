#include "editor/Editor.hpp"
#include "editor/ui/Style.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <format>
#include <sstream>
#if defined(__linux__)
#include <unistd.h>
#endif

namespace vaelith::editor {
namespace {
int commonPrefixLength(const std::vector<std::string>& values){
    if(values.empty()) return 0;
    std::size_t length=values.front().size();
    for(const auto& value:values){
        std::size_t i=0;
        while(i<length && i<value.size() && values.front()[i]==value[i]) ++i;
        length=i;
    }
    return int(length);
}
std::optional<double> residentMB(){
#if defined(__linux__)
    std::ifstream input("/proc/self/statm");
    std::uint64_t total=0,resident=0;
    auto page=sysconf(_SC_PAGESIZE);
    if((input>>total>>resident) && page>0) return double(resident)*double(page)/1048576.0;
#endif
    return {};
}
}
int Editor::consoleInputCallback(ImGuiInputTextCallbackData* data){
    auto& self=*static_cast<Editor*>(data->UserData);
    if(data->EventFlag==ImGuiInputTextFlags_CallbackHistory){
        int end=int(self.console.history.size());
        self.console.cursor=std::clamp(self.console.cursor+(data->EventKey==ImGuiKey_UpArrow?-1:1),0,end);
        data->DeleteChars(0,data->BufTextLen);
        if(self.console.cursor<end) data->InsertChars(0,self.console.history[self.console.cursor].c_str());
        data->CursorPos=data->BufTextLen;
        data->SelectionStart=data->SelectionEnd=data->CursorPos;
        return 0;
    }
    if(data->EventFlag!=ImGuiInputTextFlags_CallbackCompletion) return 0;
    std::string text(data->Buf,std::size_t(data->BufTextLen));
    int cursor=std::clamp(data->CursorPos,0,data->BufTextLen);
    int start=cursor;
    while(start>0 && !std::isspace(static_cast<unsigned char>(text[std::size_t(start-1)]))) --start;
    int before=start;
    while(before>0 && std::isspace(static_cast<unsigned char>(text[std::size_t(before-1)]))) --before;
    std::string prefix=text.substr(std::size_t(start),std::size_t(cursor-start));
    std::vector<std::string> matches;
    if(before==0){
        for(const char* name:{"help","clear","stats","net","host","connect","disconnect","reload",
                              "select","frame","grid","wire","play","pause","stop","save"})
            if(std::string_view(name).starts_with(prefix)) matches.emplace_back(name);
    } else {
        std::istringstream tokens(text.substr(0,std::size_t(before)));
        std::string command;
        tokens>>command;
        if(command=="select"){
            for(const auto& [id,entity]:self.scene().entities)
                if(ui::contains(entity.name,prefix)) matches.push_back(entity.name);
        } else if(command=="connect"){
            if(std::string_view("127.0.0.1").starts_with(prefix)) matches.emplace_back("127.0.0.1");
        } else if(command=="host" || command=="frame"){
            if(std::to_string(self.netPort).starts_with(prefix)) matches.push_back(std::to_string(self.netPort));
        }
    }
    if(matches.empty()) return 0;
    std::ranges::sort(matches);
    matches.erase(std::unique(matches.begin(),matches.end()),matches.end());
    std::string replacement;
    if(matches.size()==1){
        replacement=matches.front();
        if(before==0) replacement.push_back(' ');
    } else {
        int length=commonPrefixLength(matches);
        replacement=matches.front().substr(0,std::size_t(length));
        if(replacement.size()<=prefix.size()) return 0;
    }
    data->DeleteChars(start,cursor-start);
    data->InsertChars(start,replacement.c_str());
    data->CursorPos=start+int(replacement.size());
    data->SelectionStart=data->SelectionEnd=data->CursorPos;
    return 0;
}
void Editor::command(std::string text){
    if(text.empty()) return;
    if(console.history.empty() || text!=console.history.back()) console.history.push_back(text);
    if(console.history.size()>100) console.history.erase(console.history.begin());
    console.cursor=int(console.history.size());
    info("> "+text);
    std::istringstream input(text);
    std::string action;
    input>>action;
    if(action=="help") info("help | clear | stats | net | host [port] | connect ADDRESS[:PORT] | disconnect | reload | select NAME | frame | grid | wire | play | pause | stop | save");
    else if(action=="net"){
        if(editing()){ info("Start Play mode before networking."); return; }
        const auto stats=simulation.network().stats();
        info(std::format("Network {} / {} | local player {} | peers {} | replicas {} | ping {:.1f} ms | sent {} recv {} rejected {}",
            net::toString(stats.role),net::toString(stats.status),stats.localId,stats.peers,stats.replicated,
            stats.pingMs,stats.packetsSent,stats.packetsReceived,stats.rejected));
        if(!stats.message.empty()) info(stats.message);
    }
    else if(action=="host"){
        if(editing()){ warn("Start Play mode before hosting."); return; }
        int port=netPort;
        if(!(input>>port)) port=netPort;
        attempt([this,port]{
            if(port<1 || port>65535) throw std::runtime_error("Expected a port from 1 to 65535");
            simulation.network().host(std::uint16_t(port),netTickRate);
            notify(simulation.network().stats().message);
            info(simulation.network().stats().message);
        });
    }
    else if(action=="connect"){
        if(editing()){ warn("Start Play mode before joining."); return; }
        std::string target;
        input>>target;
        if(target.empty()){ warn("Usage: connect ADDRESS[:PORT]"); return; }
        int port=netPort;
        auto colon=target.rfind(':');
        if(colon!=std::string::npos){
            std::string portText=target.substr(colon+1);
            target=target.substr(0,colon);
            port=0;
            auto [end,ec]=std::from_chars(portText.data(),portText.data()+portText.size(),port);
            if(ec!=std::errc{} || end!=portText.data()+portText.size() || port<1 || port>65535){
                warn("Invalid port in "+target); return;
            }
        }
        attempt([this,target,port]{
            simulation.network().connect(target,std::uint16_t(port),netTickRate);
            notify(simulation.network().stats().message);
            info(simulation.network().stats().message);
        });
    }
    else if(action=="disconnect"){
        simulation.network().disconnect();
        notify("Disconnected");
        info("Disconnected");
    }
    else if(action=="clear") clearLog();
    else if(action=="reload") reload=true;
    else if(action=="stats"){
        info(std::format("{} entities, {:.1f} FPS, {:.2f} ms CPU",scene().entities.size(),ImGui::GetIO().Framerate,profile.cpuMs));
    } else if(action=="select"){
        std::string name;
        std::getline(input>>std::ws,name);
        if(auto* entity=scene().find(name)) select(entity->id);
        else warn("No entity named "+name);
    } else if(action=="frame") frameEntity(selection());
    else if(action=="grid") prefs.grid=!prefs.grid;
    else if(action=="wire") wireframe=!wireframe;
    else if(action=="play") attempt([this]{play();});
    else if(action=="pause") pause();
    else if(action=="stop") stop();
    else if(action=="save") save();
    else warn("Unknown command. Type help for a list.");
}
void Editor::consolePanel(){
    if(!ImGui::Begin("Console",&panels.console)){ImGui::End();return;}
    ImU32 colors[]={ui::blue,ui::orange,ui::red};
    const char* labels[]={"Info","Warning","Error"};
    if(ImGui::Button("Clear")) clearLog();
    for(int i=0;i<3;i++){
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_CheckMark,colors[i]);
        ImGui::Checkbox(labels[i],&console.show[i]);
        ImGui::PopStyleColor();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Follow",&console.follow);
    if(ImGui::GetContentRegionAvail().x>520) ImGui::SameLine();
    ui::search("##console search",console.search);
    if(ImGui::BeginChild("Messages",{0,-ImGui::GetFrameHeightWithSpacing()},ImGuiChildFlags_Borders)){
        for(const auto& item:messages()){
            int i=static_cast<int>(item.level);
            if(!console.show[i] || !ui::contains(item.text,console.search)) continue;
            ImGui::PushStyleColor(ImGuiCol_Text,colors[i]);
            ImGui::TextUnformatted(labels[i]);
            ImGui::PopStyleColor();
            ImGui::SameLine(80);
            ImGui::PushTextWrapPos();
            ImGui::TextUnformatted(item.text.c_str());
            ImGui::PopTextWrapPos();
            if(ImGui::IsItemClicked(1)) ImGui::SetClipboardText(item.text.c_str());
        }
        if(console.follow) ImGui::SetScrollHereY(1);
    }
    ImGui::EndChild();
    ImGui::SetNextItemWidth(-1);
    if(ImGui::InputTextWithHint("##command","Enter command   /   help   /   Tab complete",&console.input,
          ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_CallbackHistory|
          ImGuiInputTextFlags_CallbackCompletion,consoleInputCallback,this)){
        command(std::move(console.input));
        console.input.clear();
        console.cursor=int(console.history.size());
        ImGui::SetKeyboardFocusHere(-1);
    }
    ImGui::End();
}
void Editor::multiplayerPanel(){
    if(!ImGui::Begin("Multiplayer playtest",&panels.multiplayer)){ImGui::End();return;}
    if(editing()){
        ui::caption("Press F5 to enter Play mode. Host or join from this panel or the console.");
        ui::caption("Two editor instances can host and join the same port to playtest together.");
        ImGui::End();
        return;
    }
    auto& network=simulation.network();
    const auto stats=network.stats();
    ImGui::SeparatorText("Session");
    ImGui::Text("Role: %s    Status: %s    Local player: %u",net::toString(stats.role),
                net::toString(stats.status),stats.localId);
    ImGui::Text("Peers: %u    Replicas: %u    Tick rate: %u Hz    Ping: %.1f ms",stats.peers,
                stats.replicated,stats.tickRate,stats.pingMs);
    ImGui::Text("Packets sent %llu / received %llu / rejected %llu",
                static_cast<unsigned long long>(stats.packetsSent),
                static_cast<unsigned long long>(stats.packetsReceived),
                static_cast<unsigned long long>(stats.rejected));
    if(!stats.address.empty()) ui::caption(stats.address.c_str());
    if(!stats.message.empty()) ImGui::TextWrapped("%s",stats.message.c_str());
    ImGui::SeparatorText("Host or join");
    ImGui::SetNextItemWidth(150);
    ImGui::InputInt("Port",&netPort);
    netPort=std::clamp(netPort,1,65535);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110);
    ImGui::InputInt("Tick rate",&netTickRate);
    netTickRate=std::clamp(netTickRate,1,240);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##net address","Server address for Join (for example 127.0.0.1)",&netAddress);
    if(ImGui::Button("Host")) attempt([this]{
        simulation.network().host(std::uint16_t(netPort),netTickRate);
        notify(simulation.network().stats().message);
    });
    ImGui::SameLine();
    if(ImGui::Button("Join")) attempt([this]{
        if(netAddress.empty()) throw std::runtime_error("Enter a server address");
        simulation.network().connect(netAddress,std::uint16_t(netPort),netTickRate);
        notify(simulation.network().stats().message);
    });
    ImGui::SameLine();
    if(ImGui::Button("Disconnect")) simulation.network().disconnect();
    ImGui::SeparatorText("Replication");
    ImGui::BeginDisabled(!network.isServer());
    if(ImGui::Button("Replicate selected entity")){
        if(selection()) attempt([this]{
            if(!simulation.network().replicate(selection()))
                throw std::runtime_error("Could not replicate the selected entity");
            notify("Replicating selected entity");
        });
        else notify("Select an entity in the Play hierarchy first");
    }
    const Id local=network.localEntity();
    if(local) ImGui::Text("Local avatar entity: %llu (network %u)",
                          static_cast<unsigned long long>(local),network.networkIdFor(local));
    ImGui::EndDisabled();
    ui::hint("Clients send input; the host simulates gameplay and sends authoritative snapshots.");
    ImGui::End();
}
void Editor::profilerPanel(){
    if(!ImGui::Begin("Profiler",&panels.profiler)){ImGui::End();return;}
    auto& times=profile.times;
    float peak=*std::ranges::max_element(times);
    auto framerate=ImGui::GetIO().Framerate;
    auto label=std::format("{:.1f} FPS   /   {:.2f} ms average   /   {:.2f} ms CPU submission",
                           framerate,1000.f/std::max(framerate,1.f),profile.cpuMs);
    ImGui::PushStyleColor(ImGuiCol_PlotLines,ui::purple);
    ImGui::PlotLines("##frame time",times.data(),int(times.size()),profile.index,label.c_str(),
                     0,std::max(16.7f,peak*1.1f),{-1,60});
    ImGui::PopStyleColor();
    ui::hint("Last 180 frame times including swap and event polling. CPU submission excludes both.");
    auto row=[](const char* title,const std::string& value){
        ImGui::TableNextColumn();ui::caption(title);
        ImGui::TableNextColumn();ImGui::TextUnformatted(value.c_str());
    };
    float width=ImGui::GetContentRegionAvail().x;
    if(ImGui::BeginTable("Measurements",width>780?6:width>500?4:2,ImGuiTableFlags_RowBg)){
        auto view=[&](const char* title,const RenderStats& stats){
            row(title,stats.gpuMs>0 ? std::format("{:.2f} ms GPU",stats.gpuMs):"GPU pending");
            row("Draw calls",std::to_string(stats.draws));row("Triangles",std::to_string(stats.triangles));
            row("Culled",std::to_string(stats.culled));row("Cached assets",std::to_string(stats.assets));
        };
        if(profile.sceneActive) view("Scene",profile.scene);
        if(profile.gameActive) view("Game",profile.game);
        row("Entities",std::to_string(scene().entities.size()));
        if(auto memory=residentMB()) row("Resident memory",std::format("{:.1f} MiB",*memory));
        if(!editing()){
            auto stats=simulation.stats();
            row("Physics",std::format("{:.3f} ms",stats.physicsMs));
            row("Scripts",std::format("{:.3f} ms",stats.scriptMs));
            row("Network",std::format("{:.3f} ms",stats.networkMs));
            row("Audio",std::format("{:.3f} ms",stats.audioMs));
            row("Particles",std::format("{}  /  {:.3f} ms",simulation.particles().size(),stats.particlesMs));
        }
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Scene statistics");
    int meshes=0,sprites=0,tilemaps=0,cameras=0,lights=0,bodies=0,colliders=0,scripts=0,animators=0;
    int emitters=0,terrains=0,uiWidgets=0,networks=0;
    for(const auto& [id,e]:scene().entities){
        meshes+=e.mesh.has_value();sprites+=e.sprite.has_value();tilemaps+=e.tilemap.has_value();
        cameras+=e.camera.has_value();lights+=e.light.has_value();bodies+=e.body.has_value();
        colliders+=e.collider.has_value();scripts+=e.script.has_value();animators+=e.animator.has_value();
        emitters+=e.emitter.has_value();terrains+=e.terrain.has_value();uiWidgets+=e.ui.has_value();
        networks+=e.network.has_value();
    }
    if(ImGui::BeginTable("SceneStats",width>780?6:width>500?4:2,ImGuiTableFlags_RowBg)){
        row("Entities",std::to_string(scene().entities.size()));
        row("Selected",std::to_string(selectedIds().size()));
        row("Meshes",std::to_string(meshes));
        row("Sprites / tilemaps",std::format("{} / {}",sprites,tilemaps));
        row("Cameras / lights",std::format("{} / {}",cameras,lights));
        row("Rigidbodies / colliders",std::format("{} / {}",bodies,colliders));
        row("Scripts",std::to_string(scripts));
        row("Animators",std::to_string(animators));
        row("Emitters / UI",std::format("{} / {}",emitters,uiWidgets));
        row("Terrain",std::to_string(terrains));
        row("Network identities",std::to_string(networks));
        row("Total components",std::to_string(meshes+sprites+tilemaps+cameras+lights+bodies+colliders+
            scripts+animators+emitters+terrains+uiWidgets+networks));
        if(!editing()){
            const auto net=simulation.network().stats();
            row("Net role / status",std::format("{} / {}",net::toString(net.role),net::toString(net.status)));
            row("Net peers / replicas",std::format("{} / {}",net.peers,net.replicated));
            row("Net ping",std::format("{:.1f} ms",net.pingMs));
            row("Net packets",std::format("{} sent / {} recv",net.packetsSent,net.packetsReceived));
            row("Net bytes",std::format("{} / {}",net.bytesSent,net.bytesReceived));
            row("Net rejected",std::to_string(net.rejected));
        }
        ImGui::EndTable();
    }
    ImGui::End();
}
}
