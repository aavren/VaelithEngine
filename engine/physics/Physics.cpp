#include "engine/physics/Physics.hpp"
#include "engine/terrain/Terrain.hpp"

#include <BulletCollision/CollisionShapes/btHeightfieldTerrainShape.h>
#include <algorithm>
#include <btBulletDynamicsCommon.h>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <set>

namespace vaelith {
namespace {

btVector3 bullet(glm::vec3 v) {
    return {v.x, v.y, v.z};
}
glm::vec3 vector(const btVector3& v) {
    return {v.x(), v.y(), v.z()};
}

// Extract the rigid part of a world matrix. Bullet shapes carry scale separately.
btTransform pose(const glm::mat4& world) {
    glm::vec3 x = glm::normalize(glm::vec3(world[0]));
    glm::vec3 z = glm::normalize(glm::cross(x, glm::vec3(world[1])));
    glm::vec3 y = glm::cross(z, x);
    glm::quat q = glm::quat_cast(glm::mat3(x, y, z));
    return btTransform(btQuaternion(q.x, q.y, q.z, q.w), bullet(world[3]));
}

glm::vec3 scaleOf(const glm::mat4& world) {
    return {glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])),
            glm::length(glm::vec3(world[2]))};
}

bool valid(const glm::mat4& world) {
    auto scale = scaleOf(world);
    return glm::all(glm::greaterThan(scale, glm::vec3(0.00001f))) &&
           glm::all(glm::lessThan(scale, glm::vec3(1e6f))) &&
           glm::all(glm::lessThan(glm::abs(glm::vec3(world[3])), glm::vec3(1e7f))) &&
           std::abs(glm::determinant(glm::mat3(world))) > 1e-15f;
}

struct Settings {
    BodyType type = BodyType::Static;
    float mass = 0;
    bool lock = false;
    bool collides = false;
    ColliderType shape = ColliderType::Box;
    glm::vec3 size{1};
    bool trigger = false;
    int layer = 1, mask = 65535;
    bool matches(const Settings& other) const {
        // A rigid rotation can change a matrix column's length by a few ULPs.
        // Keep the existing Bullet shape and its contacts through that rounding.
        auto tolerance = glm::max(size, other.size) * 0.00001f;
        return type == other.type && mass == other.mass && lock == other.lock && collides == other.collides &&
               shape == other.shape && glm::all(glm::lessThanEqual(glm::abs(size - other.size), tolerance)) &&
               trigger == other.trigger && layer == other.layer && mask == other.mask;
    }
};

Settings settingsOf(const Entity& entity, const glm::mat4& transform) {
    Settings settings;
    if (entity.body) {
        const auto& body = *entity.body;
        settings.type = body.type;
        settings.mass = body.type == BodyType::Dynamic ? std::max(0.001f, body.mass) : 0;
        settings.lock = body.lockRotation;
    }
    if (entity.collider) {
        const auto& collider = *entity.collider;
        settings.collides = true;
        settings.shape = collider.type;
        settings.size = glm::max(glm::abs(collider.size) * scaleOf(transform), glm::vec3(0.001f));
        settings.trigger = collider.trigger;
        settings.layer = collider.layer & 65535;
        settings.mask = collider.mask & 65535;
    }
    return settings;
}

std::unique_ptr<btCollisionShape> makeShape(const Settings& settings) {
    if (!settings.collides)
        return std::make_unique<btEmptyShape>();
    const glm::vec3 size = settings.size;
    if (settings.shape == ColliderType::Sphere)
        return std::make_unique<btSphereShape>(std::max({size.x, size.y, size.z}) * 0.5f);
    if (settings.shape == ColliderType::Capsule) {
        float diameter = std::max(size.x, size.z);
        return std::make_unique<btCapsuleShape>(diameter * 0.5f, std::max(0.0f, size.y - diameter));
    }
    return std::make_unique<btBoxShape>(bullet(size * 0.5f));
}

// The shape and height samples must outlive the rigid body. Stable addresses also
// let Bullet return our full 64-bit entity ID without narrowing it to a user index.
struct Body {
    Id id;
    Settings settings;
    glm::mat4 lastWorld{1};
    glm::vec3 lastVelocity{0};
    std::vector<float> heights;
    std::unique_ptr<btCollisionShape> shape;
    std::unique_ptr<btRigidBody> rigid;
    btDiscreteDynamicsWorld& world;

    Body(Id id, Settings settings, btDiscreteDynamicsWorld& world)
        : id(id), settings(settings), world(world) {}
    ~Body() {
        if (rigid)
            world.removeRigidBody(rigid.get());
    }

    void add(const btTransform& transform) {
        btVector3 inertia(0, 0, 0);
        if (settings.mass > 0 && settings.collides)
            shape->calculateLocalInertia(settings.mass, inertia);
        btRigidBody::btRigidBodyConstructionInfo info(settings.mass, nullptr, shape.get(), inertia);
        info.m_startWorldTransform = transform;
        rigid = std::make_unique<btRigidBody>(info);
        rigid->setUserPointer(this);
        int flags = rigid->getCollisionFlags();
        if (settings.type == BodyType::Kinematic)
            flags = (flags & ~btCollisionObject::CF_STATIC_OBJECT) | btCollisionObject::CF_KINEMATIC_OBJECT;
        if (settings.trigger)
            flags |= btCollisionObject::CF_NO_CONTACT_RESPONSE;
        rigid->setCollisionFlags(flags);
        if (settings.lock)
            rigid->setAngularFactor(0);
        world.addRigidBody(rigid.get(), settings.layer, settings.mask);
        if (settings.type == BodyType::Kinematic || settings.trigger)
            rigid->setActivationState(DISABLE_DEACTIVATION);
    }

    void sync(const Entity& entity, const glm::mat4& transform) {
        if (!rigid) {
            shape = makeShape(settings);
            add(pose(transform));
        } else if (transform != lastWorld) {
            const auto target = pose(transform);
            rigid->setWorldTransform(target);
            if (settings.type != BodyType::Kinematic)
                rigid->setInterpolationWorldTransform(target);
            rigid->activate(true);
            world.updateSingleAabb(rigid.get());
        }
        lastWorld = transform;
        if (entity.body) {
            const auto& body = *entity.body;
            rigid->setFriction(std::max(0.0f, body.friction));
            rigid->setRestitution(std::clamp(body.restitution, 0.0f, 1.0f));
            if (settings.type == BodyType::Dynamic && body.velocity != lastVelocity) {
                rigid->setLinearVelocity(bullet(body.velocity));
                rigid->activate();
                lastVelocity = body.velocity;
            }
        }
    }

    glm::mat4 matrix() const {
        glm::mat4 transform;
        rigid->getWorldTransform().getOpenGLMatrix(&transform[0][0]);
        glm::vec3 scale = scaleOf(lastWorld);
        if (glm::determinant(glm::mat3(lastWorld)) < 0)
            scale.z = -scale.z;
        for (int i = 0; i < 3; ++i)
            transform[i] *= scale[i];
        return transform;
    }
};

const Body& bodyOf(const btCollisionObject* object) {
    return *static_cast<const Body*>(object->getUserPointer());
}

using Tile = std::pair<int, int>;

// Keep collision data near the camera and around moving bodies, even when a
// body moves outside the visible terrain. Adjacent tiles share boundary samples.
struct Ground {
    Id id;
    Terrain settings;
    HeightField field;
    glm::mat4 transform;
    std::map<Tile, std::unique_ptr<Body>> tiles;

    Ground(const Entity& entity, const glm::mat4& transform, const fs::path& assets)
        : id(entity.id), settings(*entity.terrain), field(settings, assets), transform(transform) {}

    bool matches(const Terrain& other, const glm::mat4& matrix) const {
        return settings.seed == other.seed && settings.height == other.height &&
               settings.frequency == other.frequency && settings.heightmap == other.heightmap &&
               settings.chunkSize == other.chunkSize && settings.revision == other.revision &&
               transform == matrix;
    }

    void add(Tile tile, int size, btDiscreteDynamicsWorld& world) {
        auto body = std::make_unique<Body>(id, Settings{}, world);
        int x0 = tile.first * size, z0 = tile.second * size;
        body->heights.reserve((size + 1) * (size + 1));
        for (int z = 0; z <= size; ++z)
            for (int x = 0; x <= size; ++x)
                body->heights.push_back(field.sample(float(x0 + x), float(z0 + z)));
        auto [low, high] = std::minmax_element(body->heights.begin(), body->heights.end());
        auto shape = std::make_unique<btHeightfieldTerrainShape>(size + 1, size + 1, body->heights.data(),
                                                                 *low, *high, 1, false);
        shape->setLocalScaling(bullet(scaleOf(transform)));
        body->shape = std::move(shape);
        auto center = transform * glm::vec4(x0 + size * 0.5f, (*low + *high) * 0.5f, z0 + size * 0.5f, 1);
        auto target = pose(transform);
        target.setOrigin(bullet(center));
        body->add(target);
        tiles.emplace(tile, std::move(body));
    }

    void sync(const Scene& scene, const std::map<Id, std::unique_ptr<Body>>& bodies,
              btDiscreteDynamicsWorld& world) {
        int size = std::clamp(settings.chunkSize, 2, 128);
        std::set<Tile> needed;
        const auto inverse = glm::inverse(transform);
        auto include = [&](glm::vec3 point, int radius) {
            glm::vec3 local = inverse * glm::vec4(point, 1);
            if (std::abs(local.x) > 1e7f || std::abs(local.z) > 1e7f)
                return;
            int x = int(std::floor(local.x / size)), z = int(std::floor(local.z / size));
            for (int dz = -radius; dz <= radius; ++dz)
                for (int dx = -radius; dx <= radius; ++dx)
                    needed.emplace(x + dx, z + dz);
        };
        Id camera = scene.cameraId();
        include(camera ? glm::vec3(scene.world(camera)[3]) : glm::vec3(transform[3]), 1);
        for (const auto& [id, body] : bodies)
            if (body->settings.type != BodyType::Static)
                include(body->lastWorld[3], 1);
        std::erase_if(tiles, [&](const auto& item) { return !needed.contains(item.first); });
        for (auto tile : needed)
            if (!tiles.contains(tile))
                add(tile, size, world);
    }
};

} // namespace

struct Physics::Impl {
    Scene& scene;
    fs::path assets;
    btDefaultCollisionConfiguration configuration;
    btCollisionDispatcher dispatcher{&configuration};
    btDbvtBroadphase broadphase;
    btSequentialImpulseConstraintSolver solver;
    btDiscreteDynamicsWorld world{&dispatcher, &broadphase, &solver, &configuration};
    std::map<Id, std::unique_ptr<Body>> bodies;
    std::map<Id, std::unique_ptr<Ground>> terrain;
    struct CharacterWish {
        glm::vec3 direction{0};
        bool run = false, active = false;
    };
    std::map<std::pair<Id, Id>, bool> contacts;
    std::map<Id, CharacterWish> characterWishes;
    std::vector<ContactEvent> lastEvents;
    std::set<Id> grounded;

    Impl(Scene& scene, const fs::path& assets) : scene(scene), assets(assets) {}

    void sync() {
        if (world.getGravity() != bullet(scene.gravity))
            world.setGravity(bullet(scene.gravity));
        std::erase_if(bodies, [&](const auto& pair) {
            auto* e = scene.find(pair.first);
            return !e || (!e->body && !e->collider);
        });
        std::erase_if(terrain, [&](const auto& pair) {
            auto* e = scene.find(pair.first);
            return !e || !e->terrain;
        });
        std::erase_if(characterWishes, [&](const auto& pair) {
            auto* e = scene.find(pair.first);
            return !e || !e->body || !e->character;
        });
        for (const auto& [id, entity] : scene.entities) {
            if (!entity.body && !entity.collider && !entity.terrain)
                continue;
            const auto matrix = scene.world(id);
            if (!valid(matrix)) {
                bodies.erase(id);
                terrain.erase(id);
                continue;
            }
            if (entity.collider || entity.body) {
                auto settings = settingsOf(entity, matrix);
                auto& body = bodies[id];
                if (!body || !body->settings.matches(settings))
                    body = std::make_unique<Body>(id, settings, world);
                body->sync(entity, matrix);
            }
            if (entity.terrain) {
                auto& ground = terrain[id];
                if (!ground || !ground->matches(*entity.terrain, matrix))
                    ground = std::make_unique<Ground>(entity, matrix, assets);
            }
        }
        for (auto& [id, ground] : terrain)
            ground->sync(scene, bodies, world);
    }

    void writeTransforms() {
        // Update parents before children so setWorld always sees the new parent pose.
        std::vector<std::pair<int, Body*>> moving;
        for (auto& [id, body] : bodies) {
            if (body->settings.type != BodyType::Dynamic)
                continue;
            int depth = 0;
            auto* entity = scene.find(id);
            for (auto* parent = scene.find(entity->parent); parent; parent = scene.find(parent->parent))
                ++depth;
            moving.emplace_back(depth, body.get());
        }
        std::ranges::sort(moving, {}, &std::pair<int, Body*>::first);
        for (auto [depth, body] : moving) {
            auto& entity = *scene.find(body->id);
            auto& rigid = *body->rigid;
            if (rigid.isActive() || entity.parent) {
                const auto localScale = entity.transform.scale;
                if (scene.setWorld(entity.id, body->matrix()) && !entity.parent &&
                    glm::all(glm::greaterThan(localScale, glm::vec3(0))))
                    entity.transform.scale = localScale;
                body->lastWorld = scene.world(entity.id);
            }
            body->lastVelocity = vector(rigid.getLinearVelocity());
            entity.body->velocity = body->lastVelocity;
        }
    }

    std::vector<Collision> detectContacts() {
        std::vector<Collision> entered;
        std::map<std::pair<Id, Id>, bool> current;
        std::vector<ContactEvent> lifecycle;
        grounded.clear();
        for (int i = 0; i < dispatcher.getNumManifolds(); ++i) {
            const auto* manifold = dispatcher.getManifoldByIndexInternal(i);
            const auto& a = bodyOf(manifold->getBody0());
            const auto& b = bodyOf(manifold->getBody1());
            if (a.id == b.id)
                continue;
            const bool trigger = a.settings.trigger || b.settings.trigger;
            for (int j = 0; j < manifold->getNumContacts(); ++j) {
                const auto& point = manifold->getContactPoint(j);
                // Resting contacts can be a few micrometres apart after the solver.
                if (point.getDistance() > (trigger ? 0.0f : 0.0001f))
                    continue;
                if (!trigger) {
                    const float normalY = point.m_normalWorldOnB.y();
                    if (normalY > 0.6f)
                        grounded.insert(a.id);
                    if (normalY < -0.6f)
                        grounded.insert(b.id);
                }
                std::pair<Id, Id> pair = std::minmax(a.id, b.id);
                if (current.emplace(pair, trigger).second) {
                    const auto phase = contacts.contains(pair) ? ContactPhase::Stay : ContactPhase::Enter;
                    lifecycle.push_back({pair.first, pair.second, trigger, phase});
                    if (phase == ContactPhase::Enter)
                        entered.push_back({pair.first, pair.second, trigger});
                }
            }
        }
        for (const auto& [pair, trigger] : contacts)
            if (!current.contains(pair))
                lifecycle.push_back({pair.first, pair.second, trigger, ContactPhase::Exit});
        contacts.swap(current);
        lastEvents = std::move(lifecycle);
        return entered;
    }

    void applyCharacterControllers(float dt) {
        for (auto& entity : scene.with(&Entity::character)) {
            auto bodyIt = bodies.find(entity.id);
            if (bodyIt == bodies.end() || !entity.body || entity.body->type != BodyType::Dynamic ||
                !bodyIt->second->rigid)
                continue;
            auto& rigid = *bodyIt->second->rigid;
            const auto& controller = *entity.character;
            auto wishIt = characterWishes.find(entity.id);
            glm::vec3 target{0};
            if (wishIt != characterWishes.end() && wishIt->second.active) {
                auto direction = wishIt->second.direction;
                if (glm::length(direction) > 1)
                    direction = glm::normalize(direction);
                const float speed = std::max(0.0f, wishIt->second.run ? controller.runSpeed : controller.walkSpeed);
                target = {direction.x * speed, 0, direction.z * speed};
            }
            if (wishIt != characterWishes.end())
                wishIt->second.active = false;
            auto velocity = vector(rigid.getLinearVelocity());
            const bool supported = grounded.contains(entity.id);
            const float control = supported ? 1.0f : std::clamp(controller.airControl, 0.0f, 1.0f);
            const float maxDelta = std::max(0.0f, controller.acceleration) * control * std::max(0.0f, dt);
            const glm::vec3 current{velocity.x, 0, velocity.z};
            const glm::vec3 delta = target - current;
            const float distance = glm::length(delta);
            const glm::vec3 next = distance <= maxDelta || distance < 1e-6f
                                       ? target
                                       : current + delta / distance * maxDelta;
            velocity.x = next.x;
            velocity.z = next.z;
            if (velocity.x != rigid.getLinearVelocity().x() || velocity.z != rigid.getLinearVelocity().z() ||
                target != current) {
                rigid.setLinearVelocity(bullet(velocity));
                rigid.activate(true);
                bodyIt->second->lastVelocity = velocity;
                entity.body->velocity = velocity;
            }
        }
    }
};

Physics::Physics(Scene& scene, const fs::path& assets) : impl(std::make_unique<Impl>(scene, assets)) {}
Physics::~Physics() = default;
void Physics::sync() {
    impl->sync();
}

std::vector<Collision> Physics::step(float dt) {
    sync();
    impl->applyCharacterControllers(dt);
    // The game loop owns the accumulator. Do exactly one Bullet step here.
    impl->world.stepSimulation(dt, 0);
    impl->writeTransforms();
    return impl->detectContacts();
}

bool Physics::force(Id id, glm::vec3 value, bool impulse) {
    auto it = impl->bodies.find(id);
    if (it == impl->bodies.end() || it->second->settings.type != BodyType::Dynamic)
        return false;
    auto& rigid = *it->second->rigid;
    rigid.activate();
    if (impulse)
        rigid.applyCentralImpulse(bullet(value));
    else
        rigid.applyCentralForce(bullet(value));
    return true;
}

bool Physics::grounded(Id id) const {
    return impl->grounded.contains(id);
}

bool Physics::characterMove(Id id, glm::vec3 direction, bool run) {
    auto* entity = impl->scene.find(id);
    if (!entity || !entity->character || !entity->body ||
        entity->body->type != BodyType::Dynamic ||
        !impl->bodies.contains(id))
        return false;
    if (!std::isfinite(direction.x) || !std::isfinite(direction.z))
        return false;
    impl->characterWishes[id] = {{direction.x, 0, direction.z}, run, true};
    return true;
}

bool Physics::characterJump(Id id) {
    auto* entity = impl->scene.find(id);
    if (!entity || !entity->character || !entity->body || entity->body->type != BodyType::Dynamic)
        return false;
    auto it = impl->bodies.find(id);
    if (it == impl->bodies.end() || !it->second->rigid)
        return false;
    auto& rigid = *it->second->rigid;
    auto velocity = vector(rigid.getLinearVelocity());
    if (!impl->grounded.contains(id) || velocity.y > 0.1f)
        return false;
    velocity.y = std::max(0.0f, entity->character->jumpSpeed);
    rigid.setLinearVelocity(bullet(velocity));
    rigid.activate(true);
    it->second->lastVelocity = velocity;
    entity->body->velocity = velocity;
    return true;
}

const std::vector<ContactEvent>& Physics::events() const {
    return impl->lastEvents;
}

std::vector<Collision> Physics::contacts() const {
    std::vector<Collision> result;
    result.reserve(impl->contacts.size());
    for (const auto& [pair, trigger] : impl->contacts)
        result.push_back({pair.first, pair.second, trigger});
    return result;
}

std::optional<Hit> Physics::raycast(glm::vec3 start, glm::vec3 end, Id ignore, int mask,
                                    bool triggers) const {
    if (start == end)
        return std::nullopt;
    struct Ray : btCollisionWorld::ClosestRayResultCallback {
        Id ignore;
        bool triggers;

        Ray(glm::vec3 start, glm::vec3 end, Id ignore, int mask, bool triggers)
            : ClosestRayResultCallback(bullet(start), bullet(end)), ignore(ignore), triggers(triggers) {
            m_collisionFilterGroup = 65535;
            m_collisionFilterMask = mask & 65535;
        }

        bool needsCollision(btBroadphaseProxy* proxy) const override {
            if (!ClosestRayResultCallback::needsCollision(proxy))
                return false;
            const auto& body = bodyOf(static_cast<const btCollisionObject*>(proxy->m_clientObject));
            return body.id != ignore && (triggers || !body.settings.trigger);
        }
    } ray(start, end, ignore, mask, triggers);
    impl->world.rayTest(bullet(start), bullet(end), ray);
    if (!ray.hasHit())
        return std::nullopt;
    return Hit{bodyOf(ray.m_collisionObject).id, vector(ray.m_hitPointWorld), vector(ray.m_hitNormalWorld)};
}

std::optional<Hit> Physics::sphereCast(float radius, glm::vec3 start, glm::vec3 end, Id ignore, int mask,
                                       bool triggers) const {
    if (!std::isfinite(radius) || radius <= 0 || start == end)
        return std::nullopt;
    struct Sweep : btCollisionWorld::ClosestConvexResultCallback {
        Id ignore;
        bool triggers;

        Sweep(glm::vec3 start, glm::vec3 end, Id ignore, int mask, bool triggers)
            : ClosestConvexResultCallback(bullet(start), bullet(end)), ignore(ignore), triggers(triggers) {
            m_collisionFilterGroup = 65535;
            m_collisionFilterMask = mask & 65535;
        }

        bool needsCollision(btBroadphaseProxy* proxy) const override {
            if (!ClosestConvexResultCallback::needsCollision(proxy))
                return false;
            const auto& body = bodyOf(static_cast<const btCollisionObject*>(proxy->m_clientObject));
            return body.id != ignore && (triggers || !body.settings.trigger);
        }
    } sweep(start, end, ignore, mask, triggers);
    btSphereShape shape(radius);
    btTransform from, to;
    from.setIdentity();
    from.setOrigin(bullet(start));
    to.setIdentity();
    to.setOrigin(bullet(end));
    impl->world.convexSweepTest(&shape, from, to, sweep);
    if (!sweep.hasHit())
        return std::nullopt;
    return Hit{bodyOf(sweep.m_hitCollisionObject).id, vector(sweep.m_hitPointWorld),
               vector(sweep.m_hitNormalWorld)};
}

} // namespace vaelith
