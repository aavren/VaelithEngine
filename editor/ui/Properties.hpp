#pragma once
#include "editor/ui/Style.hpp"
#include "engine/core/Core.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <glm/gtc/type_ptr.hpp>

namespace vaelith::editor::ui {
// Label and value share one row. Every control contributes to the same edit transaction.
struct Properties {
    const fs::path& root;
    bool changed=false;

    void row(const char* label) {
        float width=ImGui::GetContentRegionAvail().x;
        float labelWidth=std::clamp(width*.32f,58.f,114.f);
        auto p=ImGui::GetCursorScreenPos();
        elide(label,{p.x,p.y+ImGui::GetStyle().FramePadding.y},labelWidth-2,muted);
        ImGui::Dummy({labelWidth,ImGui::GetFrameHeight()});
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && ImGui::CalcTextSize(label).x>labelWidth)
            ImGui::SetTooltip("%s",label);
        ImGui::SameLine(0,4);
        ImGui::SetNextItemWidth(-1);
        ImGui::PushID(label);
    }
    void end(bool edited) {
        changed|=edited;
        ImGui::PopID();
    }
    void toggle(const char* label,bool& value){
        row(label);end(ImGui::Checkbox("##value",&value));
    }
    void number(const char* label,float& value,float step=.01f,float lo=0,float hi=0,const char* format="%.2f"){
        row(label);end(ImGui::DragFloat("##value",&value,step,lo,hi,format,ImGuiSliderFlags_AlwaysClamp));
    }
    bool integer(const char* label,int& value,int lo,int hi){
        row(label);
        bool edit=ImGui::DragInt("##value",&value,1,lo,hi,"%d",ImGuiSliderFlags_AlwaysClamp);
        end(edit);return edit;
    }
    void color(const char* label,glm::vec4& value){
        row(label);
        auto flags=ImGuiColorEditFlags_AlphaPreviewHalf|ImGuiColorEditFlags_DisplayRGB;
        if(ImGui::GetContentRegionAvail().x<190) flags|=ImGuiColorEditFlags_NoInputs;
        end(ImGui::ColorEdit4("##value",glm::value_ptr(value),flags));
    }
    void color(const char* label,glm::vec3& value){
        row(label);
        auto flags=ImGuiColorEditFlags_DisplayRGB|ImGuiColorEditFlags_NoOptions;
        if(ImGui::GetContentRegionAvail().x<150) flags|=ImGuiColorEditFlags_NoInputs;
        end(ImGui::ColorEdit3("##value",glm::value_ptr(value),flags));
    }
    void vector(const char* label,glm::vec2& value,float step=.05f,float lo=0,float hi=0){
        row(label);
        end(ImGui::DragFloat2("##value",glm::value_ptr(value),step,lo,hi,"%.2f",ImGuiSliderFlags_AlwaysClamp));
    }
    void vector(const char* label,glm::vec3& value,float step=.05f,float lo=0,float hi=0){
        row(label);
        float spacing=3;
        float width=std::max(20.f,(ImGui::GetContentRegionAvail().x-spacing*2)/3);
        ImU32 colors[]={red,green,blue};
        const char* axes[]={"X","Y","Z"};
        bool edit=false;
        for(int i=0;i<3;i++){
            if(i) ImGui::SameLine(0,spacing);
            auto input=ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            ImGui::SetNextItemWidth(width);
            edit|=ImGui::DragFloat("##value",&value[i],step,lo,hi,width<45?"%.1f":"%.2f",ImGuiSliderFlags_AlwaysClamp);
            auto* list=ImGui::GetWindowDrawList();
            list->AddRectFilled({input.x+1,input.y+4},{input.x+3,input.y+ImGui::GetFrameHeight()-4},colors[i],1);
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s %s\nCtrl-click to type",label,axes[i]);
            ImGui::PopID();
        }
        end(edit);
    }
    void string(const char* label,std::string& value){
        row(label);end(ImGui::InputText("##value",&value));
    }
    void path(const char* label,std::string& value){
        row(label);
        bool edit=ImGui::InputTextWithHint("##value","Drop asset",&value);
        if(ImGui::BeginDragDropTarget()){
            if(auto* payload=ImGui::AcceptDragDropPayload("VAELITH_FILE")){
                fs::path file=static_cast<const char*>(payload->Data);
                auto relative=file.lexically_relative(root);
                if(!assetPath(root,relative).empty()){
                    value=relative.generic_string();
                    edit=true;
                }
            }
            ImGui::EndDragDropTarget();
        }
        if(!value.empty()) hint(value.c_str());
        end(edit);
    }
    template<class T> void choice(const char* label,T& value,const char* choices) {
        int current=static_cast<int>(value);
        row(label);
        bool edit=ImGui::Combo("##value",&current,choices);
        if(edit) value=static_cast<T>(current);
        end(edit);
    }
};
}
