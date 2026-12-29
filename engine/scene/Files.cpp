#include "engine/scene/Files.hpp"
#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_set>

using Json = nlohmann::json;

namespace glm {
// JSON arrays keep vectors compact and independent of GLM's memory layout.
template <length_t N> void to_json(Json& out, const vec<N, float>& v) {
    out = Json::array();
    for (length_t i = 0; i < N; ++i) {
        if (!std::isfinite(v[i]))
            throw std::runtime_error("Cannot save a non-finite vector");
        out.push_back(v[i]);
    }
}
template <length_t N> void from_json(const Json& in, vec<N, float>& v) {
    if (!in.is_array() || in.size() != N)
        throw std::runtime_error("Expected a vector of length " + std::to_string(N));
    for (length_t i = 0; i < N; ++i) {
        v[i] = in.at(i).get<float>();
        if (!std::isfinite(v[i]))
            throw std::runtime_error("Invalid vector coordinate");
    }
}
} // namespace glm

namespace vaelith {
// Keep every persisted field listed next to its component. Missing fields take C++ defaults.
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Transform, position, rotation, scale)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Material, shading, color, texture, normalMap, specularMap,
                                                occlusionMap, emissiveMap, emissiveColor, tiling, shininess,
                                                metallic, roughness, emission)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(MeshRenderer, shape, model, material, castShadow, visible)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SpriteRenderer, texture, color, layer, columns, rows, frame,
                                                fps)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Tilemap, texture, width, height, columns, rows, layer, tiles)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Camera, primary, orthographic, fov, orthoHeight, nearClip,
                                                farClip)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Light, type, color, intensity, range, angle, shadows)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Rigidbody, type, mass, friction, restitution, lockRotation,
                                                velocity)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Collider, type, size, trigger, layer, mask)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CharacterController, walkSpeed, runSpeed, jumpSpeed,
                                                acceleration, airControl)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(AudioSource, clip, volume, loop, playOnStart, spatial, music)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Script, path)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(NetworkIdentity, id, owner, replicated, interpolate)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Animator, clip, blendClip, time, speed, blend, playing, loop)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ParticleEmitter, rate, lifetime, startSize, endSize, spread,
                                                velocity, gravity, startColor, endColor, texture, shape,
                                                limit)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(TerrainPatch, x, z, size, delta, blend)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Terrain, seed, chunkSize, distance, height, frequency,
                                                heightmap, texture, color, layer1Texture, layer2Texture,
                                                layer1Color, layer2Color, layerTiling, scatterModel,
                                                scatterDensity, scatterScale, castShadow, revision, patches)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(UIElement, type, text, image, action, anchor, offset, size,
                                                color, value, fontSize, pauseOnly, visible)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Graphics, sky, ambient, exposure, gamma, bloom, vignette,
                                                toneMapping, fxaa, shadowSize, shadowCascades, shadowDistance,
                                                skybox, ssao, ssaoRadius, ssaoStrength, fogColor, fogDensity,
                                                fogStart, objectCullDistance)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ProjectGraphics, shadowSize, shadowCascades, shadowDistance,
                                                bloom, exposure, gamma, vignette, ambient, ssaoRadius,
                                                ssaoStrength, fogDensity, fogStart, fogColor, fxaa, toneMapping,
                                                ssao, objectCullDistance)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ProjectAudio, master, music, effects)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ProjectPhysics, gravity, tickRate)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ProjectNetwork, port, tickRate)

namespace {
constexpr int version = 1;
void require(bool condition, const std::string& reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
Json parse(const std::string& text, const std::string& kind) {
    auto doc = Json::parse(text, [](int depth, Json::parse_event_t, const Json& value) {
        require(depth <= 64, "JSON nesting too deep");
        if (value.is_number_float())
            require(std::isfinite(value.get<float>()), "Number outside float range");
        return true;
    });
    require(doc.at("format") == kind && doc.at("version") == version,
            "Unsupported " + kind + " version or wrong file type");
    return doc;
}

template <class T> void checkEnum(T value, T last) {
    require(static_cast<int>(value) >= 0 && value <= last, "Component has an unknown type");
}
void checkMaterial(const Material& m) {
    checkEnum(m.shading, Shading::PBR);
    auto finite=[](float v){return std::isfinite(v);};
    auto finite3=[&](const glm::vec3& v){return finite(v.x)&&finite(v.y)&&finite(v.z);};
    auto finite4=[&](const glm::vec4& v){return finite(v.x)&&finite(v.y)&&finite(v.z)&&finite(v.w);};
    require(finite4(m.color) && finite3(m.emissiveColor) && finite4(glm::vec4(m.tiling,0,0)),
            "Invalid material color or tiling");
    require(finite(m.shininess) && finite(m.metallic) && finite(m.roughness) && finite(m.emission) &&
                m.metallic >= 0 && m.metallic <= 1 && m.roughness >= 0 && m.roughness <= 1 &&
                m.emission >= 0 && m.emission <= 1000 && m.shininess >= 0,
            "Invalid material surface properties");
}
void checkGraphics(const Graphics& g) {
    auto finite=[](float v){return std::isfinite(v);};
    require(finite(g.exposure) && g.exposure > 0 && g.exposure <= 64 &&
                finite(g.gamma) && g.gamma >= 0.1f && g.gamma <= 8 &&
                finite(g.bloom) && g.bloom >= 0 && g.bloom <= 4 &&
                finite(g.vignette) && g.vignette >= 0 && g.vignette <= 1 &&
                finite(g.shadowDistance) && g.shadowDistance >= 1 && g.shadowDistance <= 10000 &&
                finite(g.ssaoRadius) && g.ssaoRadius >= 0.05f && g.ssaoRadius <= 100 &&
                finite(g.ssaoStrength) && g.ssaoStrength >= 0 && g.ssaoStrength <= 2 &&
                finite(g.fogDensity) && g.fogDensity >= 0 && g.fogDensity <= 2 &&
                finite(g.fogStart) && g.fogStart >= 0 && g.fogStart <= 100000 &&
                finite(g.sky.x) && finite(g.sky.y) && finite(g.sky.z) &&
                finite(g.ambient.x) && finite(g.ambient.y) && finite(g.ambient.z) &&
                finite(g.fogColor.x) && finite(g.fogColor.y) && finite(g.fogColor.z) &&
                finite(g.objectCullDistance) && g.objectCullDistance >= 0 &&
                g.objectCullDistance <= 100000 &&
                g.shadowCascades >= 1 && g.shadowCascades <= 4,
            "Invalid scene graphics settings");
}
void checkTerrain(const Terrain& t) {
    auto finite = [](float v) { return std::isfinite(v); };
    require(t.chunkSize >= 2 && t.chunkSize <= 128 && t.distance >= 1 && t.distance <= 12,
            "Invalid terrain chunk size or streaming distance");
    require(finite(t.height) && t.height >= 0 && t.height <= 500 && finite(t.frequency) &&
                t.frequency > 0 && t.frequency <= 4,
            "Invalid terrain height or frequency");
    require(finite(t.layerTiling) && t.layerTiling >= 0.05f && t.layerTiling <= 64 &&
                finite(t.scatterDensity) && t.scatterDensity >= 0 && t.scatterDensity <= 8 &&
                finite(t.scatterScale) && t.scatterScale > 0 && t.scatterScale <= 100 &&
                finite(t.color.x) && finite(t.color.y) && finite(t.color.z) &&
                finite(t.layer1Color.x) && finite(t.layer1Color.y) && finite(t.layer1Color.z) &&
                finite(t.layer2Color.x) && finite(t.layer2Color.y) && finite(t.layer2Color.z),
            "Invalid terrain appearance settings");
    require(t.patches.size() <= 4096, "Too many modified terrain chunks");
    for (const auto& [key, patch] : t.patches) {
        const size_t expected = size_t(patch.size + 1) * size_t(patch.size + 1);
        require(patch.size == t.chunkSize && patch.size >= 2 && patch.size <= 128 &&
                    patch.delta.size() == expected && patch.blend.size() == expected * 4,
                "Invalid terrain chunk patch for " + key);
        for (float value : patch.delta)
            require(finite(value) && std::abs(value) <= 100000, "Invalid terrain height edit");
    }
}
void checkEntity(const Entity& e) {
    require(e.id && e.id < std::numeric_limits<std::int64_t>::max(), "Invalid entity ID");
    if (e.mesh) {
        checkEnum(e.mesh->shape, Shape::Model);
        checkMaterial(e.mesh->material);
    }
    if (e.light)
        checkEnum(e.light->type, LightType::Spot);
    if (e.body)
        checkEnum(e.body->type, BodyType::Kinematic);
    if (e.collider)
        checkEnum(e.collider->type, ColliderType::Capsule);
    if (e.character) {
        const auto& c = *e.character;
        auto valid = [](float v) { return std::isfinite(v) && v >= 0 && v <= 10000; };
        require(valid(c.walkSpeed) && valid(c.runSpeed) && valid(c.jumpSpeed) && valid(c.acceleration) &&
                    std::isfinite(c.airControl) && c.airControl >= 0 && c.airControl <= 1,
                "Invalid character controller values");
    }
    if (e.emitter)
        checkEnum(e.emitter->shape, EmissionShape::Sphere);
    if (e.terrain)
        checkTerrain(*e.terrain);
    if (e.ui)
        checkEnum(e.ui->type, Widget::Progress);
    if (e.tilemap) {
        auto& m = *e.tilemap;
        require(m.width > 0 && m.height > 0 && m.width <= 1024 && m.height <= 1024 &&
                    m.tiles.size() == size_t(m.width) * m.height,
                "Invalid tilemap dimensions or cell count");
    }
    if (e.network)
        require(e.network->id <= 0xFFFFFFFEu && e.network->owner <= 0xFFFFFFFEu,
                "Reserved network identity");
    require(e.prefab.size() <= 4096 && e.prefab.find('\0') == std::string::npos,
            "Invalid prefab source path");
    auto checkGrid = [](int x, int y) {
        require(x > 0 && y > 0 && x <= 8192 && y <= 8192, "Invalid sprite atlas grid");
    };
    if (e.sprite)
        checkGrid(e.sprite->columns, e.sprite->rows);
    if (e.tilemap)
        checkGrid(e.tilemap->columns, e.tilemap->rows);
}
void validate(const Scene& scene) {
    require(scene.entities.size() <= 100000, "Scene is too large");
    require(scene.graphics.shadowSize >= 0 && scene.graphics.shadowSize <= 4096,
            "Shadow size must be 0 to 4096");
    checkGraphics(scene.graphics);
    for (auto& [id, e] : scene.entities) {
        require(e.id == id, "Mismatched scene ID");
        checkEntity(e);
        int depth = 0;
        for (auto* p = &e; p->parent;) {
            p = scene.find(p->parent);
            require(p != nullptr, "Missing parent of " + e.name);
            require(p != &e && ++depth <= 128, "Cycle or more than 128 ancestors for " + e.name);
        }
    }
}
// The same list is used in both directions. An absent component occupies no space on disk.
template <class E, class Function> void components(E& e, Function visit) {
    visit("mesh", e.mesh);
    visit("sprite", e.sprite);
    visit("tilemap", e.tilemap);
    visit("camera", e.camera);
    visit("light", e.light);
    visit("body", e.body);
    visit("collider", e.collider);
    visit("character", e.character);
    visit("audio", e.audio);
    visit("script", e.script);
    visit("network", e.network);
    visit("animator", e.animator);
    visit("emitter", e.emitter);
    visit("terrain", e.terrain);
    visit("ui", e.ui);
}
Json encode(const Scene& scene) {
    validate(scene);
    Json entities = Json::array();
    for (const auto& [id, e] : scene.entities) {
        Json record = {{"id", id}, {"name", e.name}, {"parent", e.parent}, {"transform", e.transform}};
        if (e.listener)
            record["listener"] = true;
        if (e.persistent)
            record["persistent"] = true;
        if (!e.prefab.empty())
            record["prefab"] = e.prefab;
        components(e, [&](const char* key, const auto& component) {
            if (component)
                record[key] = *component;
        });
        entities.push_back(std::move(record));
    }
    return {{"format", "vaelith.scene"},      {"version", version},         {"name", scene.name},
            {"nextId", scene.nextId},         {"graphics", scene.graphics}, {"gravity", scene.gravity},
            {"entities", std::move(entities)}};
}
Id readId(const Json& j) {
    require(j.is_number_unsigned(), "An entity ID must be an unsigned integer");
    return j.get<Id>();
}
void validateProject(const Project& p) {
    require(!p.name.empty(), "Project name cannot be empty");
    require(!assetPath(p.file.parent_path(), p.assets).empty() &&
                fs::path(p.assets).lexically_normal() != ".",
            "Expected an asset directory inside the project");
    require(!assetPath(p.root(), p.defaultScene).empty(), "Default scene must be inside the asset directory");
    require(p.width >= 64 && p.height >= 64 && p.width <= 8192 && p.height <= 8192,
            "Invalid window size (64 to 8192)");
    require(p.graphics.shadowSize >= 0 && p.graphics.shadowSize <= 4096 &&
                p.graphics.shadowCascades >= 1 && p.graphics.shadowCascades <= 4 &&
                std::isfinite(p.graphics.shadowDistance) && p.graphics.shadowDistance >= 1 &&
                p.graphics.shadowDistance <= 10000 &&
                std::isfinite(p.graphics.bloom) && p.graphics.bloom >= 0 && p.graphics.bloom <= 4 &&
                std::isfinite(p.graphics.exposure) && p.graphics.exposure > 0 &&
                p.graphics.exposure <= 64 &&
                std::isfinite(p.graphics.gamma) && p.graphics.gamma >= 0.1f && p.graphics.gamma <= 8 &&
                std::isfinite(p.graphics.vignette) && p.graphics.vignette >= 0 && p.graphics.vignette <= 1 &&
                std::isfinite(p.graphics.ambient.x) && std::isfinite(p.graphics.ambient.y) &&
                std::isfinite(p.graphics.ambient.z) &&
                std::isfinite(p.graphics.ssaoRadius) && p.graphics.ssaoRadius >= 0.05f &&
                p.graphics.ssaoRadius <= 100 &&
                std::isfinite(p.graphics.ssaoStrength) && p.graphics.ssaoStrength >= 0 &&
                p.graphics.ssaoStrength <= 2 &&
                std::isfinite(p.graphics.fogDensity) && p.graphics.fogDensity >= 0 &&
                p.graphics.fogDensity <= 2 &&
                std::isfinite(p.graphics.fogStart) && p.graphics.fogStart >= 0 &&
                p.graphics.fogStart <= 100000 &&
                std::isfinite(p.graphics.fogColor.x) && std::isfinite(p.graphics.fogColor.y) &&
                std::isfinite(p.graphics.fogColor.z) &&
                std::isfinite(p.graphics.objectCullDistance) && p.graphics.objectCullDistance >= 0 &&
                p.graphics.objectCullDistance <= 100000,
            "Invalid project graphics settings");
    auto validVolume = [](float value) { return std::isfinite(value) && value >= 0 && value <= 1; };
    require(validVolume(p.audio.master) && validVolume(p.audio.music) && validVolume(p.audio.effects),
            "Invalid project audio volumes");
    const auto finiteAll = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    require(finiteAll(p.physics.gravity) && glm::length(p.physics.gravity) <= 1000 &&
                p.physics.tickRate >= 10 && p.physics.tickRate <= 240,
            "Invalid project physics settings");
    require(p.network.port >= 1 && p.network.port <= 65535 && p.network.tickRate >= 1 &&
                p.network.tickRate <= 240,
            "Invalid project network settings");
    for (const auto& [action, keys] : p.inputActions) {
        require(!action.empty() && action.size() <= 64 && keys.size() <= 8,
                "Invalid input action name or too many keys");
        for (const auto& key : keys)
            require(keyCodeFromName(key) >= 0, "Unknown input action key: " + key);
    }
}
} // namespace
std::string serialize(const Scene& scene) {
    return encode(scene).dump();
}
Scene deserialize(const std::string& text) {
    auto doc = parse(text, "vaelith.scene");
    Scene scene;
    scene.name = doc.value("name", scene.name);
    scene.graphics = doc.value("graphics", scene.graphics);
    scene.gravity = doc.value("gravity", scene.gravity);
    if (doc.contains("nextId"))
        scene.nextId = readId(doc.at("nextId"));
    require(doc.at("entities").is_array(), "Scene entities must be an array");
    for (auto& record : doc.at("entities")) {
        Entity e;
        e.id = readId(record.at("id"));
        e.name = record.at("name").get<std::string>();
        if (record.contains("parent"))
            e.parent = readId(record.at("parent"));
        e.transform = record.value("transform", Transform{});
        e.listener = record.value("listener", false);
        e.persistent = record.value("persistent", false);
        e.prefab = record.value("prefab", std::string{});
        components(e, [&]<class T>(const char* key, std::optional<T>& component) {
            if (record.contains(key))
                component = record.at(key).get<T>();
        });
        scene.nextId = std::max(scene.nextId, e.id + 1);
        require(scene.entities.emplace(e.id, std::move(e)).second, "Duplicate entity ID");
    }
    require(scene.nextId > 0 && scene.nextId <= std::numeric_limits<std::int64_t>::max(), "Invalid next ID");
    validate(scene);
    return scene;
}
void saveScene(const Scene& scene, const fs::path& file) {
    writeText(file, encode(scene).dump(2) + "\n");
}
Scene loadScene(const fs::path& file) {
    try {
        return deserialize(readText(file));
    } catch (const std::exception& e) {
        throw std::runtime_error(file.string() + ": " + e.what());
    }
}
void carryPersistent(Scene& from, Scene& to) {
    // Carry every persistent entity and its descendants into the next scene.
    std::set<Id> keep;
    for (const auto& [id, entity] : from.entities) {
        if (!entity.persistent)
            continue;
        for (const auto& [otherId, other] : from.entities) {
            for (const Entity* p = &other; p; p = from.find(p->parent))
                if (p->id == id) {
                    keep.insert(otherId);
                    break;
                }
        }
    }
    if (keep.empty())
        return;
    std::set<Id> used;
    for (const auto& [id, entity] : to.entities)
        used.insert(id);
    used.insert(keep.begin(), keep.end());
    for (const auto& [id, entity] : to.entities)
        to.nextId = std::max(to.nextId, id + 1);
    std::map<Id, Id> remap{{0, 0}};
    for (Id id : keep) {
        if (!to.entities.contains(id)) {
            remap[id] = id;
            to.nextId = std::max(to.nextId, id + 1);
            continue;
        }
        while (used.contains(to.nextId))
            ++to.nextId;
        remap[id] = to.nextId++;
        used.insert(remap[id]);
    }
    std::vector<Entity> copies;
    copies.reserve(keep.size());
    for (Id id : keep) {
        const auto& source = from.entities.at(id);
        Entity copy = source;
        copy.id = remap.at(id);
        if (source.parent && remap.contains(source.parent)) {
            copy.parent = remap.at(source.parent);
        } else if (source.parent) {
            copy.parent = 0;
            if (Transform world; world.setMatrix(from.world(id)))
                copy.transform = world;
        } else {
            copy.parent = 0;
        }
        copies.push_back(std::move(copy));
    }
    for (auto& copy : copies)
        to.entities.emplace(copy.id, std::move(copy));
}
void saveMaterial(const Material& m, const fs::path& file) {
    checkMaterial(m);
    writeText(file,
              Json{{"format", "vaelith.material"}, {"version", version}, {"material", m}}.dump(2) + "\n");
}
Material loadMaterial(const fs::path& file) {
    auto m = parse(readText(file), "vaelith.material").at("material").get<Material>();
    checkMaterial(m);
    return m;
}
void savePrefab(const Scene& scene, Id id, const fs::path& file) {
    require(scene.find(id) != nullptr, "Select a prefab root");
    Scene prefab;
    prefab.name = scene.find(id)->name;
    prefab.nextId = scene.nextId;
    for (auto& [key, e] : scene.entities) {
        for (auto* p = &e; p; p = scene.find(p->parent))
            if (p->id == id) {
                prefab.entities.emplace(key, e);
                break;
            }
    }
    prefab.find(id)->parent = 0;
    saveScene(prefab, file);
}
namespace {
Id prefabRoot(const Scene& prefab) {
    Id root = 0;
    for (const auto& [id, e] : prefab.entities)
        if (!e.parent) {
            require(!root, "A prefab must have exactly one root");
            root = id;
        }
    require(root != 0, "Empty prefab");
    return root;
}
std::string prefabSource(const fs::path& file, const fs::path& assetsRoot) {
    if (!assetsRoot.empty()) {
        std::error_code ec;
        auto base = fs::weakly_canonical(assetsRoot, ec);
        auto target = fs::weakly_canonical(file, ec);
        if (!ec) {
            auto relative = target.lexically_relative(base);
            if (!relative.empty() && *relative.begin() != "..")
                return relative.generic_string();
        }
    }
    return file.lexically_normal().generic_string();
}
}
Id instantiate(Scene& scene, const fs::path& file, const PrefabOverrides& overrides,
               const fs::path& assetsRoot) {
    Scene prefab = loadScene(file);
    Id root = prefabRoot(prefab);
    std::map<Id, Id> ids{{0, 0}};
    for (auto& [id, e] : prefab.entities)
        ids[id] = scene.create().id;
    for (auto& [id, e] : prefab.entities) {
        e.id = ids.at(id);
        e.parent = ids.at(e.parent);
        scene.entities.at(e.id) = std::move(e);
    }
    auto& instance = *scene.find(ids.at(root));
    instance.prefab = prefabSource(file, assetsRoot);
    if (overrides.name)
        instance.name = *overrides.name;
    if (overrides.transform)
        instance.transform = *overrides.transform;
    return ids.at(root);
}
bool updatePrefabInstance(Scene& scene, Id rootId, const fs::path& file) {
    auto* existing = scene.find(rootId);
    if (!existing)
        return false;
    Scene prefab = loadScene(file);
    Id sourceRoot = prefabRoot(prefab);
    Entity snapshot = *existing;
    // Keep the instance identity and its explicit root overrides while refreshing children.
    const Id parent = snapshot.parent;
    if (parent && !scene.find(parent))
        return false;
    scene.destroy(rootId);
    std::map<Id, Id> ids{{0, 0}};
    for (auto& [id, e] : prefab.entities) {
        if (id == sourceRoot)
            ids[id] = rootId;
        else
            ids[id] = scene.create().id;
    }
    scene.nextId = std::max(scene.nextId, rootId + 1);
    for (auto& [id, e] : prefab.entities) {
        e.id = ids.at(id);
        e.parent = ids.at(e.parent);
        if (e.id == rootId) {
            e.name = snapshot.name;
            e.transform = snapshot.transform;
            e.parent = parent;
            e.persistent = snapshot.persistent;
            e.prefab = snapshot.prefab;
        }
        scene.entities.insert_or_assign(e.id, std::move(e));
    }
    return true;
}
void Project::save() const {
    validateProject(*this);
    Json doc = {{"format", "vaelith.project"},  {"version", version}, {"name", name},     {"assets", assets},
                {"defaultScene", defaultScene}, {"width", width},     {"height", height}, {"vsync", vsync},
                {"graphics", graphics},          {"audio", audio},     {"physics", physics},
                {"network", network},            {"inputActions", inputActions}};
    writeText(file, doc.dump(2) + "\n");
}
Project Project::open(const fs::path& path) {
    auto doc = parse(readText(path), "vaelith.project");
    Project p;
    p.file = fs::absolute(path).lexically_normal();
    doc.at("name").get_to(p.name);
    doc.at("assets").get_to(p.assets);
    doc.at("defaultScene").get_to(p.defaultScene);
    p.width = doc.value("width", p.width);
    p.height = doc.value("height", p.height);
    p.vsync = doc.value("vsync", p.vsync);
    p.graphics = doc.value("graphics", p.graphics);
    p.audio = doc.value("audio", p.audio);
    p.physics = doc.value("physics", p.physics);
    p.network = doc.value("network", p.network);
    if (doc.contains("inputActions"))
        p.inputActions = doc.at("inputActions").get<std::map<std::string, std::vector<std::string>>>();
    validateProject(p);
    return p;
}
Project Project::create(const fs::path& directory, const std::string& label) {
    require(!directory.empty() &&
                (!fs::exists(directory) || (fs::is_directory(directory) && fs::is_empty(directory))),
            "Choose a new or empty project folder");
    require(!label.empty() && label != "." && label != ".." &&
                label.find_first_of("/\\") == std::string::npos,
            "Choose a project name without path separators");
    Project p;
    p.file = fs::absolute(directory) / (label + ".vaelith");
    p.name = label;
    validateProject(p);
    fs::create_directories(p.root());
    saveScene(starterScene(), p.start());
    p.save();
    return p;
}
std::vector<fs::path> listCodeFiles(const fs::path& assets) {
    std::vector<fs::path> files;
    std::error_code ec;
    if (assets.empty() || !fs::is_directory(assets, ec))
        return files;
    auto root = fs::weakly_canonical(assets, ec);
    if (ec)
        return files;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        if (it->is_symlink(ec)) {
            it.disable_recursion_pending();
            continue;
        }
        auto name = it->path().filename().string();
        if (it->is_directory(ec)) {
            if (excludedCodeDirectory(name))
                it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec) || !isProjectCodeFile(it->path()))
            continue;
        files.push_back(it->path());
        if (files.size() >= 4000)
            break;
    }
    auto parent = root.parent_path();
    for (fs::directory_iterator it(parent, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_symlink(ec) || !it->is_regular_file(ec))
            continue;
        if (it->path().extension() == ".vaelith")
            files.push_back(it->path());
    }
    std::ranges::sort(files);
    return files;
}
Scene starterScene() {
    Scene scene;
    scene.name = "Main";
    auto& cube = scene.create("Cube");
    cube.mesh.emplace().material.color = {0.55f, 0.62f, 0.63f, 1};
    cube.transform.position.y = 0.5f;
    cube.collider.emplace();
    auto& ground = scene.create("Ground");
    ground.mesh.emplace().material.color = {0.20f, 0.22f, 0.23f, 1};
    ground.transform.position.y = -0.1f;
    ground.transform.scale = {12, 0.2f, 12};
    ground.collider.emplace();
    ground.body.emplace().type = BodyType::Static;
    auto& sun = scene.create("Sun");
    sun.light.emplace();
    sun.transform.rotation = {-55, -35, 0};
    auto& camera = scene.create("Camera");
    camera.camera.emplace();
    camera.transform.position = {4, 3, 6};
    camera.transform.rotation = {-19, 34, 0};
    return scene;
}
} // namespace vaelith
