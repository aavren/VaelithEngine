#include "engine/scripting/Native.hpp"
#include "engine/scripting/Context.hpp"
#include <Vaelith.hpp>
#include <algorithm>
#include <dlfcn.h>
#include <stdexcept>
#include <unistd.h>

namespace vaelith {
namespace {
struct Module {
    void* handle = nullptr;
    ~Module() {
        if (handle)
            dlclose(handle);
    }

    void open(const fs::path& path) {
        // dlopen normally shares global variables by inode. Each attachment gets its own
        // inode, unlinked as soon as the loader has mapped the file.
        auto temp = (fs::temp_directory_path() / "vaelith-XXXXXX").string();
        int fd = mkstemp(temp.data());
        if (fd < 0)
            throw std::runtime_error("Cannot create isolated script module");
        close(fd);
        std::error_code ec;
        fs::copy_file(path, temp, fs::copy_options::overwrite_existing, ec);
        if (!ec)
            handle = dlopen(temp.c_str(), RTLD_NOW | RTLD_LOCAL);
        unlink(temp.c_str());
        if (ec)
            throw std::runtime_error("Cannot load " + path.string() + ": " + ec.message());
        if (!handle)
            throw std::runtime_error(dlerror());
    }
};
} // namespace

struct NativeScript::Impl final : vaelith::Host {
    ScriptContext& game;
    Id id;
    std::string path;
    bool failed = false, capturing = false;
    Transform missing;
    vaelith::Callbacks callbacks{};
    Module module;

    Impl(ScriptContext& g, Id owner, const std::string& source) : game(g), id(owner), path(source) {
        try {
            auto file = assetPath(game.assets, path);
            if (file.empty() || file.extension() != ".cpp")
                throw std::runtime_error("Expected a project-relative .cpp file");
            module.open(modulePath(game.assets, file));
            using Bind = void (*)(vaelith::Host*, ObjectId, vaelith::Callbacks*);
            auto bind = reinterpret_cast<Bind>(dlsym(module.handle, "vaelith_bind_v1"));
            if (!bind)
                throw std::runtime_error("Include <Vaelith.hpp> in the script");
            bind(this, id, &callbacks);
        } catch (const std::exception& e) {
            fail(e.what());
        }
    }

    void fail(std::string_view reason) {
        failed = true;
        capturing = false;
        error("C++ " + path + " (entity " + std::to_string(id) + "): " + std::string(reason));
    }

    Object lookup(ObjectId target) override {
        auto* entity = game.scene.find(target);
        auto& transform = entity ? entity->transform : missing;
        return {entity ? target : 0, transform.position, transform.rotation, transform.scale};
    }
    Object find(std::string_view name) override {
        auto* entity = game.scene.find(std::string(name));
        return lookup(entity ? entity->id : 0);
    }
    Object create(std::string_view name) override { return lookup(game.scene.create(std::string(name)).id); }
    std::string name(ObjectId target) override {
        auto* entity = game.scene.find(target);
        return entity ? entity->name : "";
    }
    void destroy(ObjectId target) override {
        if (game.scene.find(target))
            game.destroy.insert(target);
    }
    void visible(ObjectId target, bool value) override {
        auto* entity = game.scene.find(target);
        if (entity && entity->mesh)
            entity->mesh->visible = value;
        if (entity && entity->ui)
            entity->ui->visible = value;
    }
    void color(ObjectId target, Vec3 value) override {
        if (auto* entity = game.scene.find(target)) {
            if (entity->mesh)
                entity->mesh->material.color = {value, 1};
            if (entity->sprite)
                entity->sprite->color = {value, 1};
            if (entity->light)
                entity->light->color = value;
            if (entity->ui)
                entity->ui->color = {value, 1};
        }
    }
    void text(ObjectId target, std::string_view value) override {
        if (auto* entity = game.scene.find(target); entity && entity->ui)
            entity->ui->text = value;
    }
    std::string text(ObjectId target) override {
        auto* entity = game.scene.find(target);
        return entity && entity->ui ? entity->ui->text : "";
    }
    void progress(ObjectId target, float value) override {
        if (auto* entity = game.scene.find(target); entity && entity->ui)
            entity->ui->value = std::clamp(value, 0.f, 1.f);
    }
    void velocity(ObjectId target, Vec3 value) override {
        if (auto* entity = game.scene.find(target); entity && entity->body)
            entity->body->velocity = value;
    }
    void moveHorizontal(ObjectId target, float x, float z) override {
        auto* entity = game.scene.find(target);
        if (entity && entity->body && entity->body->type == BodyType::Dynamic) {
            entity->body->velocity.x = x;
            entity->body->velocity.z = z;
        }
    }
    bool move(ObjectId target, Vec3 direction, bool run) override {
        return game.physics.characterMove(target, direction, run);
    }
    bool jump(ObjectId target, float speed) override {
        if (speed == 0)
            return game.physics.characterJump(target);
        auto* entity = game.scene.find(target);
        if (!entity || !entity->body || entity->body->type != BodyType::Dynamic ||
            !game.physics.grounded(target) || entity->body->velocity.y > .1f || speed <= 0)
            return false;
        entity->body->velocity.y = speed;
        return true;
    }
    void audio(ObjectId target, bool play) override {
        if (play)
            game.audio.play(target);
        else
            game.audio.stop(target);
    }
    bool key(Key value, bool edge) override {
        auto& keys = edge ? game.input.pressed : game.input.keys;
        return size_t(value) < keys.size() && keys[value];
    }
    bool action(std::string_view name, bool edge) override {
        static const auto defaults = defaultInputActions();
        auto active = [&](const auto& actions) -> std::optional<bool> {
            auto it = actions.find(std::string(name));
            if (it == actions.end())
                return {};
            return std::ranges::any_of(it->second, [&](const std::string& binding) {
                int code = keyCodeFromName(binding);
                return code >= 0 && key(static_cast<Key>(code), edge);
            });
        };
        if (game.inputActions)
            if (auto result = active(*game.inputActions))
                return *result;
        return active(defaults).value_or(false);
    }
    glm::vec2 mouseDelta() override { return game.input.delta; }
    void capture(bool value) override { capturing = value; }
    float delta(bool fixed) override { return fixed ? game.fixedDt : game.frameDt; }
    Object camera() override { return lookup(game.scene.cameraId()); }
    Object raycast(Vec3 start, Vec3 end, ObjectId ignore) override {
        auto hit = game.physics.raycast(start, end, ignore, 65535, false);
        return lookup(hit ? hit->id : 0);
    }
    void load(std::string_view requested) override {
        auto file = assetPath(game.assets, requested);
        if (!file.empty() && file.extension() == ".scene" && fs::is_regular_file(file))
            game.sceneRequest = requested;
    }
    void log(std::string_view value) override { info(path + ": " + std::string(value)); }
    bool mouse(int button, bool edge) override {
        auto& buttons = edge ? game.input.clicked : game.input.buttons;
        return button >= 0 && size_t(button) < buttons.size() && buttons[button];
    }
};

NativeScript::NativeScript(ScriptContext& game, Id id, const std::string& path)
    : impl(std::make_unique<Impl>(game, id, path)) {}
NativeScript::~NativeScript() = default;
bool NativeScript::capturesMouse() const {
    return impl->capturing;
}

void NativeScript::call(const char* function, Id other, const std::string* action) {
    if (impl->failed)
        return;
    auto& callbacks = impl->callbacks;
    std::string_view name(function);
    try {
        if (other) {
            constexpr std::string_view events[] = {"OnCollisionEnter", "OnCollisionStay", "OnCollisionExit",
                                                   "OnTriggerEnter",   "OnTriggerStay",   "OnTriggerExit"};
            for (size_t i = 0; i < std::size(events); ++i)
                if (events[i] == name && callbacks.contacts[i])
                    callbacks.contacts[i](impl->lookup(other));
        } else if (action) {
            if (callbacks.ui)
                callbacks.ui(*action);
        } else {
            auto callback = name == "OnStart"         ? callbacks.start
                            : name == "OnUpdate"      ? callbacks.update
                            : name == "OnFixedUpdate" ? callbacks.fixed
                                                      : callbacks.destroy;
            if (callback)
                callback();
        }
    } catch (const std::exception& e) {
        impl->fail(e.what());
    } catch (...) {
        impl->fail("Unknown exception");
    }
}
} // namespace vaelith
