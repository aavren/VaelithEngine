#pragma once
#include "engine/scene/Scene.hpp"
#include <imgui.h>
#include <string_view>

namespace vaelith::editor::ui {
// Obsidian. Neutral graphite, with muted purple only for selection and focus.
inline constexpr ImU32 base = IM_COL32(17,17,17,255);             // #111111
inline constexpr ImU32 panel = IM_COL32(25,25,25,255);            // #191919
inline constexpr ImU32 control = IM_COL32(36,36,36,255);          // #242424
inline constexpr ImU32 rule = IM_COL32(53,53,53,255);             // #353535
inline constexpr ImU32 hover = IM_COL32(44,44,44,255);
inline constexpr ImU32 selection = IM_COL32(48,41,54,255);        // #302936
inline constexpr ImU32 selectionHover = IM_COL32(58,50,66,255);
inline constexpr ImU32 accent = IM_COL32(81,68,95,255);           // #51445F
inline constexpr ImU32 accentHover = IM_COL32(98,83,111,255);     // #62536F
inline constexpr ImU32 mark = IM_COL32(128,112,143,255);          // #80708F focus
inline constexpr ImU32 text = IM_COL32(197,197,197,255);          // #C5C5C5
inline constexpr ImU32 muted = IM_COL32(133,133,133,255);         // #858585
inline constexpr ImU32 caret = IM_COL32(228,228,228,255);
inline constexpr ImU32 purple = mark;
inline constexpr ImU32 cyan = mark;
inline constexpr ImU32 green = IM_COL32(122,148,124,255);
inline constexpr ImU32 orange = IM_COL32(176,148,112,255);
inline constexpr ImU32 red = IM_COL32(184,116,116,255);
inline constexpr ImU32 blue = IM_COL32(126,136,154,255);
extern ImFont* heading;
extern ImFont* mono;
void applyStyle(float scale = 1.0f, float codeScale = 1.0f);
void requestScale(float scale, float codeScale);
bool applyPendingScale();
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
