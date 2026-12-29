#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vaelith {
using Id = std::uint64_t; // Zero means no entity. IDs survive save/load and play-mode copies.
using NetworkId = std::uint32_t; // Stable replication ID shared by all peers.
struct Transform {
    glm::vec3 position{0}, rotation{0}, scale{1}; // local XYZ Euler angles in degrees
    glm::mat4 matrix() const;
    bool setMatrix(const glm::mat4& m);
};
enum class Shape { Cube, Sphere, Plane, Cylinder, Model };
enum class Shading { Lit, Unlit, Toon, PBR };
struct Material {
    Shading shading = Shading::Lit;
    glm::vec4 color{1};
    std::string texture, normalMap, specularMap, occlusionMap, emissiveMap;
    glm::vec3 emissiveColor{1};
    glm::vec2 tiling{1};
    float shininess = 32, metallic = 0, roughness = 0.5f, emission = 0;
};
struct MeshRenderer {
    Shape shape = Shape::Cube;
    std::string model;
    Material material;
    bool castShadow = true, visible = true;
};
struct SpriteRenderer {
    std::string texture;
    glm::vec4 color{1};
    int layer = 0, columns = 1, rows = 1, frame = 0;
    float fps = 0;
};
struct Tilemap {
    std::string texture;
    int width = 1, height = 1, columns = 1, rows = 1, layer = -1;
    std::vector<int> tiles{0}; // top row first, -1 empty, 1 unit cells centered about origin
};
struct Camera {
    bool primary = true, orthographic = false;
    float fov = 55, orthoHeight = 12, nearClip = 0.05f, farClip = 500;
};
enum class LightType { Directional, Point, Spot };
struct Light {
    LightType type = LightType::Directional;
    glm::vec3 color{1};
    float intensity = 2, range = 15, angle = 30;
    bool shadows = true;
};
enum class BodyType { Static, Dynamic, Kinematic };
struct Rigidbody {
    BodyType type = BodyType::Dynamic;
    float mass = 1, friction = 0.6f, restitution = 0;
    bool lockRotation = false;
    glm::vec3 velocity{0};
};
struct CharacterController {
    float walkSpeed = 4, runSpeed = 7, jumpSpeed = 5.5f, acceleration = 30, airControl = 0.35f;
};
enum class ColliderType { Box, Sphere, Capsule };
struct Collider {
    ColliderType type = ColliderType::Box;
    glm::vec3 size{1}; // full extents, also multiplied by world scale
    bool trigger = false;
    int layer = 1, mask = 65535;
};
struct AudioSource {
    std::string clip;
    float volume = 1;
    bool loop = false, playOnStart = true, spatial = true, music = false;
};
struct Script {
    std::string path;
};
// Runtime replication metadata. ID 0 lets the server assign a stable network ID.
// Owner 0 is server-owned; owner 1 is the server host's local player.
struct NetworkIdentity {
    std::uint32_t id = 0;
    std::uint32_t owner = 0;
    bool replicated = true;
    bool interpolate = true;
};
struct Animator {
    int clip = 0, blendClip = 0;
    float time = 0, speed = 1, blend = 0;
    bool playing = true, loop = true;
};
enum class EmissionShape { Point, Box, Sphere };
struct ParticleEmitter {
    float rate = 20, lifetime = 2, startSize = 0.15f, endSize = 0.02f, spread = 0.5f;
    glm::vec3 velocity{0, 1, 0}, gravity{0, -0.5f, 0};
    glm::vec4 startColor{1, 0.5f, 0.1f, 1}, endColor{1, 0.2f, 0, 0};
    std::string texture;
    EmissionShape shape = EmissionShape::Point;
    int limit = 500;
};
struct TerrainPatch {
    int x = 0, z = 0, size = 0;
    std::vector<float> delta;        // (size + 1)^2 additive heights at unit lattice points
    std::vector<unsigned char> blend; // (size + 1)^2 RGBA, red/green paint layers 1 and 2
};
struct Terrain {
    int seed = 42, chunkSize = 24, distance = 3;
    float height = 4, frequency = 0.06f;
    std::string heightmap, texture, layer1Texture, layer2Texture;
    glm::vec3 color{0.3f, 0.5f, 0.25f};
    glm::vec3 layer1Color{0.46f, 0.38f, 0.28f}, layer2Color{0.42f, 0.45f, 0.47f};
    float layerTiling = 1;
    std::string scatterModel; // optional prop scattered deterministically over chunks
    float scatterDensity = 0, scatterScale = 0.6f;
    bool castShadow = true;
    unsigned revision = 0; // increments on every sculpt/paint edit
    std::map<std::string, TerrainPatch> patches; // only modified chunks are stored
};
enum class Widget { Label, Image, Button, Panel, Progress };
struct UIElement {
    Widget type = Widget::Label;
    std::string text, image, action;
    glm::vec2 anchor{0}, offset{20, 20}, size{200, 32};
    glm::vec4 color{1};
    float value = 1, fontSize = 20;
    bool pauseOnly = false, visible = true;
};
struct Entity {
    Id id = 0;
    std::string name;
    Id parent = 0;
    bool persistent = false; // Survives host scene changes
    std::string prefab;      // Source prefab path for an instantiated root
    Transform transform;
    std::optional<MeshRenderer> mesh;
    std::optional<SpriteRenderer> sprite;
    std::optional<Tilemap> tilemap;
    std::optional<Camera> camera;
    std::optional<Light> light;
    std::optional<Rigidbody> body;
    std::optional<Collider> collider;
    std::optional<CharacterController> character;
    std::optional<AudioSource> audio;
    bool listener = false;
    std::optional<Script> script;
    std::optional<NetworkIdentity> network;
    std::optional<Animator> animator;
    std::optional<ParticleEmitter> emitter;
    std::optional<Terrain> terrain;
    std::optional<UIElement> ui;
};
struct Graphics {
    glm::vec3 sky{0.08f, 0.11f, 0.18f}, ambient{0.16f};
    float exposure = 1, gamma = 2.2f, bloom = 0.12f, vignette = 0.15f;
    bool toneMapping = true, fxaa = false;
    int shadowSize = 1024; // 0 disables
    int shadowCascades = 3; // 1 to 4 cascaded directional shadows
    float shadowDistance = 70;
    std::string skybox; // optional equirectangular environment texture
    bool ssao = false;
    float ssaoRadius = 1.0f, ssaoStrength = 0.6f;
    glm::vec3 fogColor{0.55f, 0.65f, 0.78f};
    float fogDensity = 0, fogStart = 40;
    float objectCullDistance = 0; // 0 disables per-object distance culling
};
class Scene {
  public:
    std::string name = "Untitled";
    Graphics graphics;
    glm::vec3 gravity{0, -9.81f, 0};
    std::map<Id, Entity> entities;
    Entity& create(std::string name = "Entity");
    Entity* find(Id id);
    const Entity* find(Id id) const;
    Entity* find(const std::string& name);
    Id cameraId() const;
    void destroy(Id id); // with descendants
    Id duplicate(Id id); // deep copy with new IDs
    bool reparent(Id child, Id parent, bool keepWorld = true);
    glm::mat4 world(Id id) const;
    bool setWorld(Id id, const glm::mat4& matrix);
    template <class T> auto with(std::optional<T> Entity::* component);
    Id nextId = 1;
};
struct Particle {
    glm::vec3 position{0};
    glm::vec4 color{1};
    float size = 1;
    std::string texture;
};
struct View {
    glm::mat4 view{1}, projection{1};
    glm::vec3 eye{0};
};
View gameView(const Scene& scene, float aspect);
glm::mat4 projection(const Camera& camera, float aspect);
} // namespace vaelith
#include <ranges>
namespace vaelith {
template <class T> auto Scene::with(std::optional<T> Entity::* component) {
    return entities | std::views::values |
           std::views::filter([component](const Entity& e) { return (e.*component).has_value(); });
}
} // namespace vaelith
