#pragma once
#include "engine/scene/Scene.hpp"
#include <imgui.h>
#include <string_view>

namespace vae::editor::ui {
inline constexpr ImU32 accent = IM_COL32(111,171,174,255);
inline constexpr ImU32 purple = accent;
inline constexpr ImU32 green = IM_COL32(128,179,149,255);
inline constexpr ImU32 orange = IM_COL32(205,167,119,255);
inline constexpr ImU32 red = IM_COL32(225,126,126,255);
inline constexpr ImU32 blue = IM_COL32(133,164,189,255);
inline constexpr ImU32 cyan = accent;
inline constexpr ImU32 text = IM_COL32(198,206,208,255);
inline constexpr ImU32 muted = IM_COL32(143,155,158,255);
inline constexpr ImU32 rule = IM_COL32(48,56,59,255);
inline constexpr ImU32 panel = IM_COL32(25,29,32,255);
inline constexpr ImU32 base = IM_COL32(16,18,20,255);
inline constexpr ImU32 control = IM_COL32(37,43,46,255);
inline constexpr ImU32 hover = IM_COL32(53,63,66,255);
inline constexpr ImU32 selection = IM_COL32(53,102,107,255);
inline constexpr ImU32 selectionHover = IM_COL32(66,119,123,255);
extern ImFont* heading;
extern ImFont* mono;
void applyStyle(float scale = 1.0f);
enum class Icon {
    Mark, Cursor, Move, Rotate, Scale, World, Snap, Undo, Redo, Play, Pause, Stop, Save, Folder,
    Document, Scene, Cube, Sphere, Light, Camera, Audio, Script, Sprite, Particle, Material, Terrain,
    Widget, Add, Eye, EyeOff, Grid, Frame, Settings, Filter, Search, Up, Refresh, Arrow, Expand, Wire,
    Triangle, Check, Trash, Close, Import, Edit, Hierarchy, ExpandAll, Panel, Copy, Chart, Layers
};
void draw(Icon icon,ImVec2 center,float size=16,ImU32 color=text);
void icon(Icon image,ImU32 color=muted,float size=16);
bool tool(Icon icon, const char* tooltip, bool active=false, ImU32 color=text, float side=28);
void hint(const char* label);
bool primary(const char* label, ImVec2 size={0,0});
void separator(float height=20);
void caption(const char* text);
void elide(std::string_view text,ImVec2 pos,float width,ImU32 color=ui::text);
void search(const char* id,std::string& value,float width=-1);
Icon entityIcon(const Entity& entity);
ImU32 entityTint(const Entity& entity);
std::string lower(std::string text);
bool contains(const std::string& value,const std::string& filter);
}
