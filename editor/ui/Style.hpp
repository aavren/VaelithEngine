#pragma once
#include "engine/scene/Scene.hpp"
#include <imgui.h>
#include <string_view>

namespace vae::editor::ui {
// Matte graphite. Dark cyan is reserved for selection and interaction, not for fills everywhere.
inline constexpr ImU32 base = IM_COL32(17,19,20,255);             // #111314
inline constexpr ImU32 panel = IM_COL32(25,28,29,255);            // #191C1D
inline constexpr ImU32 control = IM_COL32(36,40,41,255);          // #242829
inline constexpr ImU32 rule = IM_COL32(44,50,51,255);             // #2C3233
inline constexpr ImU32 hover = IM_COL32(46,51,52,255);
inline constexpr ImU32 accent = IM_COL32(48,73,76,255);           // #30494C
inline constexpr ImU32 accentHover = IM_COL32(60,85,88,255);      // #3C5558
inline constexpr ImU32 mark = IM_COL32(138,164,166,255);          // readable desaturated cyan for icons and carets
inline constexpr ImU32 text = IM_COL32(191,198,199,255);          // #BFC6C7
inline constexpr ImU32 muted = IM_COL32(129,137,139,255);         // #81898B
inline constexpr ImU32 caret = IM_COL32(226,230,230,255);
inline constexpr ImU32 selection = accent;
inline constexpr ImU32 selectionHover = accentHover;
inline constexpr ImU32 purple = mark;
inline constexpr ImU32 cyan = mark;
inline constexpr ImU32 green = IM_COL32(118,154,128,255);
inline constexpr ImU32 orange = IM_COL32(184,154,112,255);
inline constexpr ImU32 red = IM_COL32(190,118,118,255);
inline constexpr ImU32 blue = IM_COL32(124,148,166,255);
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
