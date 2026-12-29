#include "editor/ui/Style.hpp"
#include "engine/core/Core.hpp"
#include <backends/imgui_impl_opengl3.h>
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <cmath>

namespace vaelith::editor::ui {
ImFont* heading = nullptr;
ImFont* mono = nullptr;
namespace {
ImFont* font(const fs::path& file, float size, ImFont* fallback) {
    if (!fs::is_regular_file(file))
        return fallback;
    ImFontConfig cfg;
    cfg.OversampleH=2;
    cfg.OversampleV=2;
    ImFont* result = ImGui::GetIO().Fonts->AddFontFromFileTTF(file.c_str(), size, &cfg);
    return result ? result : fallback;
}
}
float appliedScale = 1, appliedCodeScale = 1;
bool scalePending = false;
float pendingScale = 1, pendingCodeScale = 1;
void requestScale(float scale, float codeScale) {
    pendingScale = std::clamp(scale, 0.75f, 2.f);
    pendingCodeScale = std::clamp(codeScale, 0.75f, 2.f);
    scalePending = true;
}
bool applyPendingScale() {
    if (!scalePending)
        return false;
    scalePending = false;
    if (pendingScale == appliedScale && pendingCodeScale == appliedCodeScale)
        return false;
    applyStyle(pendingScale, pendingCodeScale);
    if (ImGui::GetIO().BackendRendererUserData)
        ImGui_ImplOpenGL3_DestroyFontsTexture();
    return true;
}
void applyStyle(float scale, float codeScale) {
    scale = std::clamp(scale, 0.75f, 2.f);
    codeScale = std::clamp(codeScale, 0.75f, 2.f);
    appliedScale = scale;
    appliedCodeScale = codeScale;
    auto& io=ImGui::GetIO();
    io.Fonts->Clear();
    auto regular=font(resourceRoot()/"fonts/NotoSans-Regular.ttf",16*scale,nullptr);
    if (!regular)
        regular=font("/usr/share/fonts/noto/NotoSans-Regular.ttf",16*scale,nullptr);
    if (!regular)
        regular=io.Fonts->AddFontDefault();
    io.FontDefault=regular;
    heading=font("/usr/share/fonts/noto/NotoSans-Bold.ttf",16*scale,regular);
    mono=font("/usr/share/fonts/noto/NotoSansMono-Regular.ttf",15*scale*codeScale,regular);
    auto& s=ImGui::GetStyle();
    s=ImGuiStyle();
    ImGui::StyleColorsDark();
    s.WindowPadding={8,7};
    s.FramePadding={6,3};
    s.ItemSpacing={6,4};
    s.ItemInnerSpacing={4,3};
    s.IndentSpacing=17;
    s.CellPadding={5,3};
    s.WindowRounding=0;
    s.FrameRounding=0;
    s.PopupRounding=0;
    s.ChildRounding=0;
    s.GrabRounding=0;
    s.TabRounding=0;
    s.TabBarBorderSize=1;
    s.TabBarOverlineSize=2;
    s.WindowBorderSize=1;
    s.PopupBorderSize=1;
    s.FrameBorderSize=0;
    s.ScrollbarSize=10;
    s.ScrollbarRounding=2;
    s.DockingSeparatorSize=3;
    s.WindowMenuButtonPosition=ImGuiDir_None;
    s.SeparatorTextPadding={4,3};
    s.SeparatorTextBorderSize=1;
    s.HoverDelayNormal=0.35f;
    s.ScaleAllSizes(scale);
    auto color=[&](ImGuiCol index, ImU32 value){s.Colors[index]=ImGui::ColorConvertU32ToFloat4(value);};
    color(ImGuiCol_Text,text);
    color(ImGuiCol_TextDisabled,muted);
    color(ImGuiCol_WindowBg,panel);
    color(ImGuiCol_ChildBg,IM_COL32(0,0,0,0));
    color(ImGuiCol_TitleBg,base);
    color(ImGuiCol_TitleBgCollapsed,base);
    color(ImGuiCol_TitleBgActive,control);
    color(ImGuiCol_Border,rule);
    color(ImGuiCol_BorderShadow,0);
    color(ImGuiCol_FrameBg,control);
    color(ImGuiCol_FrameBgHovered,hover);
    color(ImGuiCol_FrameBgActive,IM_COL32(52,58,60,255));
    color(ImGuiCol_CheckMark,mark);
    color(ImGuiCol_SliderGrab,mark);
    color(ImGuiCol_SliderGrabActive,text);
    color(ImGuiCol_PopupBg,control);
    color(ImGuiCol_MenuBarBg,base);
    color(ImGuiCol_Button,control);
    color(ImGuiCol_ButtonHovered,hover);
    color(ImGuiCol_ButtonActive,selection);
    color(ImGuiCol_Header,control);
    color(ImGuiCol_HeaderHovered,hover);
    color(ImGuiCol_HeaderActive,IM_COL32(52,58,60,255));
    color(ImGuiCol_Separator,rule);
    color(ImGuiCol_SeparatorHovered,mark);
    color(ImGuiCol_SeparatorActive,mark);
    color(ImGuiCol_Tab,base);
    color(ImGuiCol_TabDimmed,base);
    color(ImGuiCol_TabHovered,hover);
    color(ImGuiCol_TabSelected,panel);
    color(ImGuiCol_TabDimmedSelected,panel);
    color(ImGuiCol_TabSelectedOverline,mark);
    color(ImGuiCol_TabDimmedSelectedOverline,IM_COL32(90,112,114,255));
    color(ImGuiCol_DockingEmptyBg,base);
    color(ImGuiCol_DockingPreview,IM_COL32(81,68,95,110));
    color(ImGuiCol_DragDropTarget,mark);
    color(ImGuiCol_TextSelectedBg,selection);
    color(ImGuiCol_ResizeGrip,0);
    color(ImGuiCol_ResizeGripHovered,mark);
    color(ImGuiCol_ResizeGripActive,mark);
    color(ImGuiCol_NavCursor,mark);
    color(ImGuiCol_ScrollbarBg,IM_COL32(0,0,0,0));
    color(ImGuiCol_ScrollbarGrab,IM_COL32(66,76,80,255));
    color(ImGuiCol_ScrollbarGrabHovered,IM_COL32(89,101,104,255));
    color(ImGuiCol_ScrollbarGrabActive,muted);
    color(ImGuiCol_PlotLines,mark);
    color(ImGuiCol_PlotHistogram,mark);
}
void icon(Icon image, ImU32 color,float size) {
    auto pos=ImGui::GetCursorScreenPos();
    float h=std::max(size,ImGui::GetTextLineHeight());
    ImGui::Dummy({size,h});
    draw(image,{pos.x+size/2,pos.y+h/2},size,color);
}
void hint(const char* label) {
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal|ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s",label);
}
bool tool(Icon image, const char* tooltip,bool active,ImU32 color,float side) {
    auto p=ImGui::GetCursorScreenPos();
    bool pressed=ImGui::InvisibleButton(tooltip,{side,side});
    bool hovered=ImGui::IsItemHovered();
    bool disabled=ImGui::GetStyle().Alpha<0.9f;
    if(active || hovered || ImGui::IsItemActive())
        ImGui::GetWindowDrawList()->AddRectFilled(p,{p.x+side,p.y+side},
            active ? selection : (ImGui::IsItemActive() ? rule : hover),2);
    draw(image,{p.x+side/2,p.y+side/2},std::min(side*0.62f,19.0f),
        disabled?IM_COL32(96,104,106,255):color);
    hint(tooltip);
    return pressed;
}
bool primary(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Text,text);
    ImGui::PushStyleColor(ImGuiCol_Button,selection);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,selectionHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,IM_COL32(40,62,64,255));
    bool pressed=ImGui::Button(label,size);
    ImGui::PopStyleColor(4);
    return pressed;
}
void separator(float height) {
    auto p=ImGui::GetCursorScreenPos();
    float pad=(ImGui::GetFrameHeight()-height)*.5f;
    ImGui::GetWindowDrawList()->AddLine({p.x+2,p.y+pad},{p.x+2,p.y+pad+height},rule);
    ImGui::Dummy({5,height});
}
void caption(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Text,muted);
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
}
void elide(std::string_view value,ImVec2 pos,float width,ImU32 color) {
    if(width<=0 || value.empty())
        return;
    auto* list=ImGui::GetWindowDrawList();
    const char* start=value.data();
    const char* end=start+value.size();
    if(ImGui::CalcTextSize(start,end).x <= width) {
        list->AddText(pos,color,start,end);
        return;
    }
    const char* remaining=nullptr;
    auto size=ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(),std::max(0.f,width-ImGui::CalcTextSize("...").x),0,start,end,&remaining);
    if(remaining>start) list->AddText(pos,color,start,remaining);
    if(width>ImGui::CalcTextSize("...").x)
        list->AddText({pos.x+size.x,pos.y},color,"...");
}
void search(const char* id,std::string& value,float width) {
    auto p=ImGui::GetCursorScreenPos();
    ImGui::SetNextItemWidth(width);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{25,4});
    ImGui::InputTextWithHint(id,"Search",&value,ImGuiInputTextFlags_EscapeClearsAll);
    ImGui::PopStyleVar();
    draw(Icon::Search,{p.x+13,p.y+ImGui::GetFrameHeight()/2},14,muted);
}
std::string lower(std::string input) {
    std::ranges::transform(input,input.begin(),[](unsigned char value){return static_cast<char>(std::tolower(value));});
    return input;
}
bool contains(const std::string& value,const std::string& filter) {
    return filter.empty() || lower(value).find(lower(filter))!=std::string::npos;
}
Icon entityIcon(const Entity& e) {
    if(e.camera) return Icon::Camera;
    if(e.light) return Icon::Light;
    if(e.ui) return Icon::Widget;
    if(e.terrain) return Icon::Terrain;
    if(e.mesh) return e.mesh->shape==Shape::Sphere ? Icon::Sphere : Icon::Cube;
    if(e.tilemap) return Icon::Grid;
    if(e.sprite) return Icon::Sprite;
    if(e.emitter) return Icon::Particle;
    if(e.audio) return Icon::Audio;
    if(e.script) return Icon::Script;
    return Icon::Hierarchy;
}
ImU32 entityTint(const Entity& e) {
    if(e.light) return orange;
    if(e.camera || e.audio) return blue;
    if(e.sprite || e.terrain || e.tilemap) return green;
    if(e.emitter || e.script || e.ui) return mark;
    return e.mesh ? text : muted;
}
}
