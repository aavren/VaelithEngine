#include "editor/Editor.hpp"
#include "editor/ui/Properties.hpp"
#include "engine/terrain/Terrain.hpp"
#include <algorithm>

namespace vaelith::editor {
namespace {
struct TerrainTarget {
    Id id = 0;
    Terrain* terrain = nullptr;
};
TerrainTarget pickTerrain(Scene& scene, Id selected) {
    if (auto* entity = scene.find(selected); entity && entity->terrain)
        return {entity->id, &*entity->terrain};
    for (auto& [id, entity] : scene.entities)
        if (entity.terrain)
            return {id, &*entity.terrain};
    return {};
}
const char* brushName(TerrainBrush brush) {
    switch (brush) {
    case TerrainBrush::Raise: return "Raise";
    case TerrainBrush::Lower: return "Lower";
    case TerrainBrush::Flatten: return "Flatten";
    case TerrainBrush::Smooth: return "Smooth";
    case TerrainBrush::PaintBase: return "Paint base";
    case TerrainBrush::PaintLayer1: return "Paint layer 1";
    case TerrainBrush::PaintLayer2: return "Paint layer 2";
    }
    return "Raise";
}
}
void Editor::terrainPanel() {
    if (!ImGui::Begin("Terrain", &panels.terrain)) {
        ImGui::End();
        return;
    }
    auto target = pickTerrain(scene(), selection());
    if (!target.terrain) {
        ui::caption("No terrain entity in this scene. Create one to sculpt, paint and stream chunks.");
        ImGui::BeginDisabled(!editing());
        if (ui::primary("Create terrain")) {
            auto& entity = scene().create("Terrain");
            entity.terrain.emplace();
            select(entity.id);
            doc.changed("Create terrain");
            notify("Created terrain");
        }
        ImGui::EndDisabled();
        ImGui::End();
        return;
    }
    auto& terrain = *target.terrain;
    auto root = project.root();
    auto* entity = scene().find(target.id);
    ImGui::PushFont(ui::heading);
    ImGui::TextUnformatted(entity ? entity->name.c_str() : "Terrain");
    ImGui::PopFont();
    ImGui::SameLine();
    ui::caption(("ID " + std::to_string(target.id)).c_str());
    ImGui::BeginDisabled(!editing());
    ImGui::SeparatorText("Sculpt and paint");
    ui::Properties f{root};
    const TerrainBrush brushes[] = {TerrainBrush::Raise, TerrainBrush::Lower, TerrainBrush::Flatten,
                                    TerrainBrush::Smooth, TerrainBrush::PaintBase, TerrainBrush::PaintLayer1,
                                    TerrainBrush::PaintLayer2};
    for (std::size_t i = 0; i < std::size(brushes); ++i) {
        const auto brush = brushes[i];
        if ((i % 3) != 0)
            ImGui::SameLine();
        if (ImGui::RadioButton(brushName(brush), terrainEdit.brush == brush)) {
            terrainEdit.brush = brush;
            terrainEdit.active = true;
        }
    }
    f.number("Radius", terrainEdit.radius, .1f, .5f, 128, "%.1f");
    f.number("Strength", terrainEdit.strength, .01f, .01f, 4, "%.2f");
    f.toggle("Sculpt in viewport", terrainEdit.active);
    ui::caption("Left-drag in the Scene viewport. Raise and Lower use metres per second; other brushes blend.");
    if (ImGui::Button("Clear terrain edits")) {
        clearTerrainEdits(terrain);
        doc.changed("Clear terrain edits");
        notify("Cleared terrain edits");
    }
    ImGui::SameLine();
    ImGui::Text("Modified chunks: %d   Revision: %u", int(terrain.patches.size()), terrain.revision);

    ImGui::SeparatorText("Generation and streaming");
    f.integer("Seed", terrain.seed, -1000000, 1000000);
    int chunkSize = terrain.chunkSize;
    if (f.integer("Chunk size", chunkSize, 8, 128) && chunkSize != terrain.chunkSize) {
        if (!terrain.patches.empty()) {
            clearTerrainEdits(terrain);
            warn("Clearing terrain edits after changing chunk size.");
        }
        terrain.chunkSize = chunkSize;
        ++terrain.revision;
        f.changed = true;
    }
    f.integer("Stream distance", terrain.distance, 1, 12);
    ui::caption("Distance is the chunk ring radius. Only visible chunks are streamed and uploaded on the render thread.");
    f.number("Height", terrain.height, .1f, 0, 500);
    f.number("Frequency", terrain.frequency, .001f, .001f, 4, "%.3f");
    f.toggle("Cast shadows", terrain.castShadow);
    f.path("Scatter model", terrain.scatterModel);
    f.number("Scatter density", terrain.scatterDensity, .05f, 0, 8);
    f.number("Scatter scale", terrain.scatterScale, .05f, .05f, 100);
    ui::caption("Scatter density is instances per 100 square units, placed deterministically per chunk.");

    ImGui::SeparatorText("Materials");
    f.path("Base texture", terrain.texture);
    f.color("Base tint", terrain.color);
    f.path("Layer 1 texture", terrain.layer1Texture);
    f.color("Layer 1 tint", terrain.layer1Color);
    f.path("Layer 2 texture", terrain.layer2Texture);
    f.color("Layer 2 tint", terrain.layer2Color);
    f.number("Layer tiling", terrain.layerTiling, .05f, .05f, 64);

    ImGui::SeparatorText("Heightmap");
    f.path("Heightmap", terrain.heightmap);
    if (!terrain.heightmap.empty()) {
        ui::Properties exportField{root};
        exportField.string("Export file", terrainEdit.exportName);
        if (ImGui::Button("Export heightmap")) {
            attempt([&] {
                const auto output = assetPath(root, terrainEdit.exportName);
                if (output.empty())
                    throw std::runtime_error("Export path must be inside the project asset directory.");
                std::error_code ec;
                fs::create_directories(output.parent_path(), ec);
                exportHeightmap(terrain, root, output, 128, 128);
                notify("Exported heightmap " + terrainEdit.exportName);
                info("Exported terrain heightmap to " + output.string());
            });
        }
    }
    f.string("Import source", terrainEdit.importSource);
    ui::Properties importField{root};
    importField.string("Import name", terrainEdit.importName);
    if (ImGui::Button("Import heightmap")) {
        attempt([&] {
            if (terrainEdit.importSource.empty())
                throw std::runtime_error("Enter a source image path to import.");
            importHeightmap(terrain, root, terrainEdit.importSource, terrainEdit.importName);
            doc.changed("Import terrain heightmap");
            notify("Imported heightmap " + terrainEdit.importName);
        });
    }
    ImGui::SameLine();
    const bool selectedImage = !browser.selected.empty() && fs::is_regular_file(browser.selected);
    ImGui::BeginDisabled(!selectedImage);
    if (ImGui::Button("Use selected image")) {
        auto relative = browser.selected.lexically_relative(root);
        if (!assetPath(root, relative).empty()) {
            terrain.heightmap = relative.generic_string();
            ++terrain.revision;
            doc.changed("Set terrain heightmap");
            notify("Terrain uses " + terrain.heightmap);
        } else {
            notify("Select an image inside this project's assets");
        }
    }
    ImGui::EndDisabled();
    if (f.changed && editing())
        doc.changed("Terrain settings");
    ImGui::EndDisabled();
    ImGui::End();
}
}
