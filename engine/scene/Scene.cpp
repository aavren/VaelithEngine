#include "engine/scene/Scene.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <stdexcept>

namespace vaelith {
glm::mat4 Transform::matrix() const {
    // Column vectors are multiplied on the right, so scale is applied first.
    return glm::translate(glm::mat4(1), position) * glm::mat4_cast(glm::quat(glm::radians(rotation))) *
           glm::scale(glm::mat4(1), scale);
}
bool Transform::setMatrix(const glm::mat4& m) {
    glm::mat3 basis(m);
    glm::vec3 lengths(glm::length(basis[0]), glm::length(basis[1]), glm::length(basis[2]));
    if (glm::determinant(basis) < 0)
        lengths.x = -lengths.x;
    for (int i = 0; i < 3; i++) {
        if (std::abs(lengths[i]) < 0.000001f || !std::isfinite(lengths[i]) || !std::isfinite(m[3][i]))
            return false;
        basis[i] /= lengths[i];
    }
    // A rotated child under nonuniform scale can introduce shear. TRS cannot represent that exactly.
    if (std::abs(glm::dot(basis[0], basis[1])) > 0.001f || std::abs(glm::dot(basis[1], basis[2])) > 0.001f ||
        std::abs(glm::dot(basis[2], basis[0])) > 0.001f)
        return false;
    position = m[3];
    rotation = glm::degrees(glm::eulerAngles(glm::normalize(glm::quat_cast(basis))));
    scale = lengths;
    return true;
}
Entity& Scene::create(std::string label) {
    if (!nextId || nextId >= std::numeric_limits<std::int64_t>::max())
        throw std::runtime_error("Scene ID space exhausted");
    auto [it, inserted] = entities.try_emplace(nextId);
    if (!inserted)
        throw std::runtime_error("Duplicate entity ID in scene");
    auto& e = it->second;
    e.id = nextId++;
    e.name = std::move(label);
    return e;
}
Entity* Scene::find(Id id) {
    auto it = entities.find(id);
    return it == entities.end() ? nullptr : &it->second;
}
const Entity* Scene::find(Id id) const {
    auto it = entities.find(id);
    return it == entities.end() ? nullptr : &it->second;
}
Entity* Scene::find(const std::string& label) {
    for (auto& [id, e] : entities)
        if (e.name == label)
            return &e;
    return nullptr;
}
Id Scene::cameraId() const {
    Id fallback = 0;
    for (const auto& [id, e] : entities)
        if (e.camera) {
            if (e.camera->primary)
                return id;
            if (!fallback)
                fallback = id;
        }
    return fallback;
}
namespace {
std::vector<Id> subtree(const Scene& scene, Id root) {
    if (!scene.find(root))
        return {};
    std::multimap<Id, Id> children;
    for (auto& [id, e] : scene.entities)
        children.emplace(e.parent, id);
    std::vector<Id> ids{root};
    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids.size() > scene.entities.size())
            throw std::runtime_error("Invalid cycle in scene hierarchy");
        auto [first, last] = children.equal_range(ids[i]);
        for (auto it = first; it != last; ++it)
            ids.push_back(it->second);
    }
    return ids;
}
} // namespace
void Scene::destroy(Id id) {
    for (auto child : subtree(*this, id))
        entities.erase(child);
}
Id Scene::duplicate(Id id) {
    std::map<Id, Id> copies;
    for (auto original : subtree(*this, id)) {
        auto value = entities.at(original);
        value.id = create().id;
        copies[original] = value.id;
        if (original == id)
            value.name += " (copy)";
        else
            value.parent = copies.at(value.parent);
        entities.at(value.id) = std::move(value);
    }
    return copies[id];
}
glm::mat4 Scene::world(Id id) const {
    glm::mat4 matrix(1);
    size_t visited = 0;
    while (auto* e = find(id)) {
        if (++visited > entities.size())
            throw std::runtime_error("Invalid cycle in scene hierarchy");
        matrix = e->transform.matrix() * matrix;
        id = e->parent;
    }
    return matrix;
}
bool Scene::setWorld(Id id, const glm::mat4& matrix) {
    auto* e = find(id);
    if (!e)
        return false;
    return e->transform.setMatrix(e->parent ? glm::inverse(world(e->parent)) * matrix : matrix);
}
bool Scene::reparent(Id child, Id parent, bool keepWorld) {
    auto* e = find(child);
    if (!e || (parent && !find(parent)))
        return false;
    if (e->parent == parent)
        return true;
    size_t visited = 0;
    for (auto* p = find(parent); p; p = find(p->parent))
        if (p->id == child || ++visited > entities.size())
            return false;
    if (keepWorld && !e->transform.setMatrix(glm::inverse(world(parent)) * world(child)))
        return false;
    e->parent = parent;
    return true;
}
glm::mat4 projection(const Camera& camera, float aspect) {
    aspect = std::max(0.001f, aspect);
    float near = std::max(0.001f, camera.nearClip), far = std::max(near + 0.01f, camera.farClip);
    if (camera.orthographic) {
        float h = std::max(camera.orthoHeight, 0.001f) * 0.5f;
        return glm::ortho(-h * aspect, h * aspect, -h, h, near, far);
    }
    return glm::perspective(glm::radians(std::clamp(camera.fov, 1.f, 175.f)), aspect, near, far);
}
View gameView(const Scene& scene, float aspect) {
    auto* camera = scene.find(scene.cameraId());
    if (!camera) {
        glm::vec3 eye(6, 4, 8);
        return {glm::lookAt(eye, glm::vec3(0), glm::vec3(0, 1, 0)), projection({}, aspect), eye};
    }
    auto matrix = scene.world(camera->id);
    glm::vec3 eye(matrix[3]);
    // Removing scale keeps the lens independent of parent size.
    glm::vec3 direction = -glm::vec3(matrix[2]), up(matrix[1]);
    if (glm::length(glm::cross(direction, up)) < 1e-6f) {
        direction = {0, 0, -1};
        up = {0, 1, 0};
    }
    return {glm::lookAt(eye, eye + glm::normalize(direction), up), projection(*camera->camera, aspect), eye};
}
} // namespace vaelith
