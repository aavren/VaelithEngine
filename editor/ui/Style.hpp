#pragma once
#include "engine/scene/Scene.hpp"
#include <imgui.h>
#include <string_view>

namespace vae::editor::ui {
inline constexpr ImU32 purple = IM_COL32(178,150,255,255);
inline constexpr ImU32 green = IM_COL32(114,216,169,255);
inline constexpr ImU32 orange = IM_COL32(242,189,111,255);
inline constexpr ImU32 red = IM_COL32(252,128,141,255);
inline constexpr ImU32 blue = IM_COL32(120,186,255,255);
inline constexpr ImU32 cyan = IM_COL32(104,211,214,255);
inline constexpr ImU32 text = IM_COL32(225,226,235,255);
inline constexpr ImU32 muted = IM_COL32(151,154,172,255);
inline constexpr ImU32 rule = IM_COL32(57,58,71,255);
inline constexpr ImU32 panel = IM_COL32(32,33,42,255);
inline constexpr ImU32 base = IM_COL32(24,25,32,255);
inline constexpr ImU32 selection = IM_COL32(73,57,116,255);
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
