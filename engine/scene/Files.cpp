#include "engine/scene/Files.hpp"
#include <limits>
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

namespace vae {
// Keep every persisted field listed next to its component. Missing fields take C++ defaults.
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Transform, position, rotation, scale)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Material, shading, color, texture, normalMap, specularMap,
                                                tiling, shininess, metallic, roughness, emission)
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
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(AudioSource, clip, volume, loop, playOnStart, spatial, music)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Script, path)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Animator, clip, blendClip, time, speed, blend, playing, loop)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ParticleEmitter, rate, lifetime, startSize, endSize, spread,
                                                velocity, gravity, startColor, endColor, texture, shape,
                                                limit)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Terrain, seed, chunkSize, distance, height, frequency,
                                                heightmap, texture, color)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(UIElement, type, text, image, action, anchor, offset, size,
                                                color, value, fontSize, pauseOnly, visible)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Graphics, sky, ambient, exposure, gamma, bloom, vignette,
                                                toneMapping, fxaa, shadowSize)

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
    if (e.emitter)
        checkEnum(e.emitter->shape, EmissionShape::Sphere);
    if (e.ui)
        checkEnum(e.ui->type, Widget::Progress);
    if (e.tilemap) {
        auto& m = *e.tilemap;
        require(m.width > 0 && m.height > 0 && m.width <= 1024 && m.height <= 1024 &&
                    m.tiles.size() == size_t(m.width) * m.height,
                "Invalid tilemap dimensions or cell count");
    }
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
    visit("audio", e.audio);
    visit("script", e.script);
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
Id instantiate(Scene& scene, const fs::path& file) {
    Scene prefab = loadScene(file);
    Id root = 0;
    for (auto& [id, e] : prefab.entities)
        if (!e.parent) {
            require(!root, "A prefab must have exactly one root");
            root = id;
        }
    require(root != 0, "Empty prefab");
    std::map<Id, Id> ids{{0, 0}};
    for (auto& [id, e] : prefab.entities)
        ids[id] = scene.create().id;
    for (auto& [id, e] : prefab.entities) {
        e.id = ids.at(id);
        e.parent = ids.at(e.parent);
        scene.entities.at(e.id) = std::move(e);
    }
    return ids.at(root);
}
void Project::save() const {
    validateProject(*this);
    Json doc = {{"format", "vaelith.project"},  {"version", version}, {"name", name},     {"assets", assets},
                {"defaultScene", defaultScene}, {"width", width},     {"height", height}, {"vsync", vsync}};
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
Scene starterScene() {
    Scene scene;
    scene.name = "Main";
    auto& cube = scene.create("Cube");
    cube.mesh.emplace().material.color = {0.45f, 0.22f, 0.95f, 1};
    cube.transform.position.y = 0.5f;
    cube.collider.emplace();
    auto& ground = scene.create("Ground");
    ground.mesh.emplace().material.color = {0.25f, 0.28f, 0.38f, 1};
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
} // namespace vae
