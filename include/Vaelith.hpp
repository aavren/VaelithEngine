#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <string_view>

using Vec3 = glm::vec3;
using ObjectId = std::uint64_t;

// Values follow GLFW's physical key codes, also used by the editor and runtime.
enum Key : int {
    KEY_SPACE = 32,
    KEY_0 = 48,
    KEY_1,
    KEY_2,
    KEY_3,
    KEY_4,
    KEY_5,
    KEY_6,
    KEY_7,
    KEY_8,
    KEY_9,
    KEY_A = 65,
    KEY_B,
    KEY_C,
    KEY_D,
    KEY_E,
    KEY_F,
    KEY_G,
    KEY_H,
    KEY_I,
    KEY_J,
    KEY_K,
    KEY_L,
    KEY_M,
    KEY_N,
    KEY_O,
    KEY_P,
    KEY_Q,
    KEY_R,
    KEY_S,
    KEY_T,
    KEY_U,
    KEY_V,
    KEY_W,
    KEY_X,
    KEY_Y,
    KEY_Z,
    KEY_ESCAPE = 256,
    KEY_ENTER,
    KEY_TAB,
    KEY_BACKSPACE,
    KEY_INSERT,
    KEY_DELETE,
    KEY_RIGHT,
    KEY_LEFT,
    KEY_DOWN,
    KEY_UP,
    KEY_PAGE_UP,
    KEY_PAGE_DOWN,
    KEY_HOME,
    KEY_END,
    KEY_CAPS_LOCK = 280,
    KEY_F1 = 290,
    KEY_F2,
    KEY_F3,
    KEY_F4,
    KEY_F5,
    KEY_F6,
    KEY_F7,
    KEY_F8,
    KEY_F9,
    KEY_F10,
    KEY_F11,
    KEY_F12,
    KEY_LEFT_SHIFT = 340,
    KEY_LEFT_CONTROL,
    KEY_LEFT_ALT,
    KEY_LEFT_SUPER,
    KEY_RIGHT_SHIFT,
    KEY_RIGHT_CONTROL,
    KEY_RIGHT_ALT,
    KEY_RIGHT_SUPER
};

// Button indices match the editor and runtime. 0 is the left button.
enum Mouse : int {
    MOUSE_LEFT = 0,
    MOUSE_RIGHT = 1,
    MOUSE_MIDDLE = 2,
    MOUSE_BUTTON_4 = 3,
    MOUSE_BUTTON_5 = 4,
    MOUSE_BUTTON_6 = 5,
    MOUSE_BUTTON_7 = 6,
    MOUSE_BUTTON_8 = 7
};

// A view of a live scene object. Look objects up again after deletion or a scene change.
struct Object {
    ObjectId id;
    Vec3& position;
    Vec3& rotation;
    Vec3& scale;
    explicit operator bool() const;
    std::string Name() const;
    void Destroy() const;
    void SetVisible(bool visible) const;
    void SetColor(Vec3 color) const;
    void SetText(std::string_view text) const;
    std::string Text() const;
    void SetProgress(float value) const;
    void SetVelocity(Vec3 velocity) const;
    void Move(float x, float z) const;
    bool MoveCharacter(Vec3 direction, bool run = false) const;
    bool Jump(float speed = 0) const;
    void PlayAudio() const;
    void StopAudio() const;
};

namespace vaelith {
struct Host {
    virtual Object lookup(ObjectId) = 0;
    virtual Object find(std::string_view) = 0;
    virtual Object create(std::string_view) = 0;
    virtual std::string name(ObjectId) = 0;
    virtual void destroy(ObjectId) = 0;
    virtual void visible(ObjectId, bool) = 0;
    virtual void color(ObjectId, Vec3) = 0;
    virtual void text(ObjectId, std::string_view) = 0;
    virtual std::string text(ObjectId) = 0;
    virtual void progress(ObjectId, float) = 0;
    virtual void velocity(ObjectId, Vec3) = 0;
    virtual void moveHorizontal(ObjectId, float, float) = 0;
    virtual bool move(ObjectId, Vec3, bool) = 0;
    virtual bool jump(ObjectId, float) = 0;
    virtual void audio(ObjectId, bool) = 0;
    virtual bool key(Key, bool) = 0;
    virtual bool action(std::string_view, bool) = 0;
    virtual glm::vec2 mouseDelta() = 0;
    virtual void capture(bool) = 0;
    virtual float delta(bool) = 0;
    virtual Object camera() = 0;
    virtual Object raycast(Vec3, Vec3, ObjectId) = 0;
    virtual void load(std::string_view) = 0;
    virtual void log(std::string_view) = 0;
    virtual bool mouse(int button, bool pressed) = 0;
    virtual ~Host() = default;
};
inline Host* host = nullptr;
inline Vec3 emptyPosition{}, emptyRotation{}, emptyScale{};
struct Callbacks {
    void (*start)();
    void (*update)();
    void (*fixed)();
    void (*destroy)();
    void (*ui)(std::string_view);
    void (*contacts[6])(Object);
};
} // namespace vaelith
inline Object self{0, vaelith::emptyPosition, vaelith::emptyRotation, vaelith::emptyScale};
inline Object::operator bool() const {
    return id && vaelith::host->lookup(id).id;
}
inline std::string Object::Name() const {
    return vaelith::host->name(id);
}
inline void Object::Destroy() const {
    vaelith::host->destroy(id);
}
inline void Object::SetVisible(bool value) const {
    vaelith::host->visible(id, value);
}
inline void Object::SetColor(Vec3 value) const {
    vaelith::host->color(id, value);
}
inline void Object::SetText(std::string_view value) const {
    vaelith::host->text(id, value);
}
inline std::string Object::Text() const {
    return vaelith::host->text(id);
}
inline void Object::SetProgress(float value) const {
    vaelith::host->progress(id, value);
}
inline void Object::SetVelocity(Vec3 value) const {
    vaelith::host->velocity(id, value);
}
inline void Object::Move(float x, float z) const {
    vaelith::host->moveHorizontal(id, x, z);
}
inline bool Object::MoveCharacter(Vec3 direction, bool run) const {
    return vaelith::host->move(id, direction, run);
}
inline bool Object::Jump(float speed) const {
    return vaelith::host->jump(id, speed);
}
inline void Object::PlayAudio() const {
    vaelith::host->audio(id, true);
}
inline void Object::StopAudio() const {
    vaelith::host->audio(id, false);
}

/// First object with this name. Empty when nothing matches.
inline Object FindObject(std::string_view name) {
    return vaelith::host->find(name);
}
inline Object GetObject(ObjectId id) {
    return vaelith::host->lookup(id);
}
inline Object CreateObject(std::string_view name) {
    return vaelith::host->create(name);
}
inline Object MainCamera() {
    return vaelith::host->camera();
}
inline Object Raycast(Vec3 start, Vec3 end, ObjectId ignore = 0) {
    return vaelith::host->raycast(start, end, ignore);
}
/// True while the physical key is held. Use KEY_W, not a character literal.
inline bool IsKeyDown(Key key) {
    return vaelith::host->key(key, false);
}
inline bool IsKeyPressed(Key key) {
    return vaelith::host->key(key, true);
}
inline bool IsMouseDown(Mouse button) {
    return vaelith::host->mouse(int(button), false);
}
inline bool IsMousePressed(Mouse button) {
    return vaelith::host->mouse(int(button), true);
}
inline bool IsActionDown(std::string_view name) {
    return vaelith::host->action(name, false);
}
inline bool IsActionPressed(std::string_view name) {
    return vaelith::host->action(name, true);
}
inline glm::vec2 GetMouseDelta() {
    return vaelith::host->mouseDelta();
}
inline void CaptureMouse(bool enabled) {
    vaelith::host->capture(enabled);
}
/// Seconds since the previous frame.
inline float DeltaTime() {
    return vaelith::host->delta(false);
}
/// Seconds in one physics step. Use this from FixedUpdate.
inline float FixedDeltaTime() {
    return vaelith::host->delta(true);
}
inline void LoadScene(std::string_view path) {
    vaelith::host->load(path);
}
inline void Log(std::string_view text) {
    vaelith::host->log(text);
}

// The compiler supplies VAELITH_MODULE when building one shared library per source.
#ifdef VAELITH_MODULE
/// Called once when play starts. Optional.
void Start() __attribute__((weak));
/// Called once per frame. Optional.
void Update() __attribute__((weak));
/// Called once per physics step. Optional.
void FixedUpdate() __attribute__((weak));
void OnDestroy() __attribute__((weak));
void OnUI(std::string_view) __attribute__((weak));
void OnCollisionEnter(Object) __attribute__((weak));
void OnCollisionStay(Object) __attribute__((weak));
void OnCollisionExit(Object) __attribute__((weak));
void OnTriggerEnter(Object) __attribute__((weak));
void OnTriggerStay(Object) __attribute__((weak));
void OnTriggerExit(Object) __attribute__((weak));

extern "C" __attribute__((visibility("default"))) void vaelith_bind_v1(vaelith::Host* host, ObjectId id,
                                                                       vaelith::Callbacks* callbacks) {
    vaelith::host = host;
    std::construct_at(&self, host->lookup(id));
    *callbacks = {
        Start,
        Update,
        FixedUpdate,
        OnDestroy,
        OnUI,
        {OnCollisionEnter, OnCollisionStay, OnCollisionExit, OnTriggerEnter, OnTriggerStay, OnTriggerExit}};
}
#endif
