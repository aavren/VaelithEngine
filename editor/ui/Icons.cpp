#include "editor/ui/Style.hpp"
#include <algorithm>
#include <cmath>

namespace vae::editor::ui {
// A 20-unit grid keeps toolbar glyphs crisp without a platform-specific icon font.
void draw(Icon image, ImVec2 center, float size, ImU32 color) {
    auto* out=ImGui::GetWindowDrawList();
    const float s=size/20, stroke=std::max(1.35f,size/12);
    auto p=[&](float x,float y){return ImVec2{center.x+(x-10)*s,center.y+(y-10)*s};};
    auto line=[&](float x,float y,float a,float b){out->AddLine(p(x,y),p(a,b),color,stroke);};
    auto box=[&](float x,float y,float w,float h){out->AddRect(p(x,y),p(x+w,y+h),color,s*1.6f,0,stroke);};
    auto solid=[&](float x,float y,float w,float h){out->AddRectFilled(p(x,y),p(x+w,y+h),color,s);};
    auto circle=[&](float x,float y,float radius){out->AddCircle(p(x,y),s*radius,color,24,stroke);};
    auto dot=[&](float x,float y,float radius=1.5f){out->AddCircleFilled(p(x,y),s*radius,color,12);};
    auto tri=[&](float x,float y,float a,float b,float u,float v){out->AddTriangleFilled(p(x,y),p(a,b),p(u,v),color);};
    switch(image) {
    case Icon::Mark:
        tri(0,2,6,2,10,19);
        tri(0,2,10,19,7,5);
        tri(8,12,15,2,20,2);
        tri(8,12,20,2,10,19);
        out->AddTriangleFilled(p(8,2),p(13,2),p(9.5f,7),IM_COL32(229,219,255,255));
        break;
    case Icon::Cursor:
        tri(3,2,17,10,7,16);
        line(10,11,15,18);
        break;
    case Icon::Move:
        line(10,2,10,18);line(2,10,18,10);
        line(7,5,10,2);line(13,5,10,2);line(7,15,10,18);line(13,15,10,18);
        line(5,7,2,10);line(5,13,2,10);line(15,7,18,10);line(15,13,18,10);
        break;
    case Icon::Rotate:
    case Icon::Refresh:
        out->PathArcTo(center,s*7,-2.8f,2.1f,24);
        out->PathStroke(color,0,stroke);
        line(3,2,3,8);line(3,8,9,8);
        if(image==Icon::Refresh) {line(7,17,12,17);line(7,17,7,12);}
        break;
    case Icon::Scale:
        box(2,10,8,8);line(8,12,18,2);line(11,2,18,2);line(18,2,18,9);
        break;
    case Icon::World:
        circle(10,10,8);line(2,10,18,10);
        out->AddEllipse(center,{s*3.5f,s*8},color,0,20,stroke);
        break;
    case Icon::Snap:
        out->PathArcTo(p(10,11),s*7,0,3.14159f,16);out->PathStroke(color,0,stroke);
        out->PathArcTo(p(10,11),s*3,0,3.14159f,16);out->PathStroke(color,0,stroke);
        line(3,11,3,3);line(17,11,17,3);line(7,11,7,3);line(13,11,13,3);
        solid(3,2,4,4);solid(13,2,4,4);
        break;
    case Icon::Undo: case Icon::Redo: {
        float a=image==Icon::Undo ? 0 : 20,b=image==Icon::Undo?1:-1;
        line(a+2*b,7,a+7*b,2);line(a+2*b,7,a+7*b,12);
        line(a+2*b,7,a+12*b,7);
        out->AddBezierCubic(p(a+12*b,7),p(a+19*b,7),p(a+19*b,17),p(a+12*b,17),color,stroke);
        line(a+12*b,17,a+8*b,17);
        break;
    }
    case Icon::Play: case Icon::Triangle: tri(5,2,18,10,5,18);break;
    case Icon::Pause:solid(4,3,4,14);solid(12,3,4,14);break;
    case Icon::Stop:solid(3,3,14,14);break;
    case Icon::Save:
        box(2,2,16,16);box(6,2,7,5);box(5,11,10,7);break;
    case Icon::Folder:
        solid(1,4,8,5);solid(1,6,18,11);
        out->AddLine(p(3,9),p(17,9),IM_COL32(27,29,39,130),stroke);break;
    case Icon::Document:
        box(4,2,12,16);line(7,7,13,7);line(7,10,13,10);line(7,13,11,13);break;
    case Icon::Scene:
        line(10,1,1,6);line(10,1,19,6);line(1,6,10,11);line(10,11,19,6);
        line(1,10,10,15);line(10,15,19,10);line(1,14,10,19);line(10,19,19,14);break;
    case Icon::Cube:
        line(10,1,2,5);line(10,1,18,5);line(2,5,10,9);line(10,9,18,5);
        line(2,5,2,14);line(18,5,18,14);line(10,9,10,18);
        line(2,14,10,18);line(18,14,10,18);break;
    case Icon::Sphere:
        circle(10,10,8);
        out->AddEllipse(center,{8*s,s*3.5f},color,.6f,20,stroke);break;
    case Icon::Light:
        circle(10,10,4);
        for(int i=0;i<8;i++){
            float a=i*.785398f,x=std::cos(a),y=std::sin(a);
            line(10+6*x,10+6*y,10+9*x,10+9*y);
        }
        break;
    case Icon::Camera:
        box(1,5,11,10);line(12,9,18,5);line(18,5,18,15);line(18,15,12,11);break;
    case Icon::Audio:
        solid(1,7,4,6);tri(2,10,10,3,10,17);
        out->PathArcTo(p(10,10),s*4,-1,1,10);out->PathStroke(color,0,stroke);
        out->PathArcTo(p(10,10),s*8,-1,1,10);out->PathStroke(color,0,stroke);break;
    case Icon::Script:
        line(6,5,1,10);line(1,10,6,15);line(14,5,19,10);line(19,10,14,15);line(12,2,8,18);break;
    case Icon::Sprite:
        box(2,3,16,14);dot(7,7);
        line(2,15,7,10);line(7,10,10,13);line(10,13,15,7);line(15,7,18,11);break;
    case Icon::Particle:
        tri(8,2,10,8,2,10);tri(2,10,10,11,8,18);tri(8,2,16,10,7,10);tri(8,18,16,10,7,10);
        dot(16,3);dot(17,16,2);break;
    case Icon::Material:
        circle(10,10,8);dot(7,7,2.5f);
        out->PathArcTo(center,s*5,.1f,1.5f,10);out->PathStroke(color,0,stroke);break;
    case Icon::Terrain:
        line(1,16,7,5);line(7,5,14,16);line(1,16,19,16);line(10,10,14,3);line(14,3,19,16);break;
    case Icon::Widget: case Icon::Panel:
        box(1,3,18,14);line(1,7,19,7);line(7,7,7,17);break;
    case Icon::Add:line(10,3,10,17);line(3,10,17,10);break;
    case Icon::Eye: case Icon::EyeOff:
        out->AddBezierCubic(p(1,10),p(6,2),p(14,2),p(19,10),color,stroke);
        out->AddBezierCubic(p(1,10),p(6,18),p(14,18),p(19,10),color,stroke);
        dot(10,10,2.5f);if(image==Icon::EyeOff)line(2,2,18,18);break;
    case Icon::Grid: case Icon::Wire:
        box(2,2,16,16);
        if(image==Icon::Wire){line(2,2,18,18);line(18,2,2,18);}
        else {line(2,8,18,8);line(2,13,18,13);line(8,2,8,18);line(13,2,13,18);}
        break;
    case Icon::Frame:
        for(float x : {2.f,18.f})for(float y : {2.f,18.f}){
            line(x,y,x+(10-x)*.6f,y);line(x,y,x,y+(10-y)*.6f);
        }
        dot(10,10,2);
        break;
    case Icon::Settings: case Icon::Filter:
        line(2,4,18,4);line(2,10,18,10);line(2,16,18,16);
        dot(7,4,2.5f);dot(13,10,2.5f);dot(6,16,2.5f);break;
    case Icon::Search:circle(8,8,6);line(12,12,18,18);break;
    case Icon::Up:line(10,2,10,18);line(10,2,3,9);line(10,2,17,9);break;
    case Icon::Arrow:line(7,4,13,10);line(13,10,7,16);break;
    case Icon::Expand:line(4,7,10,13);line(10,13,16,7);break;
    case Icon::Check:line(2,11,8,16);line(8,16,18,4);break;
    case Icon::Trash:box(4,6,12,12);line(2,5,18,5);line(7,2,13,2);line(8,9,8,15);line(12,9,12,15);break;
    case Icon::Close:line(4,4,16,16);line(16,4,4,16);break;
    case Icon::Import:line(10,2,10,13);line(5,8,10,13);line(10,13,15,8);line(2,17,18,17);break;
    case Icon::Edit:line(3,14,14,3);line(6,17,17,6);line(14,3,17,6);tri(3,13,7,17,2,18);break;
    case Icon::Hierarchy:box(2,2,6,5);line(5,7,5,15);line(5,15,11,15);box(11,12,7,6);break;
    case Icon::ExpandAll:line(5,7,10,2);line(10,2,15,7);line(5,13,10,18);line(10,18,15,13);break;
    case Icon::Copy:box(6,6,12,12);line(2,2,2,14);line(2,2,14,2);break;
    case Icon::Chart:solid(2,10,4,8);solid(8,3,4,15);solid(14,6,4,12);break;
    case Icon::Layers:box(1,5,14,13);line(5,1,19,1);line(19,1,19,14);break;
    }
}
}
