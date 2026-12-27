#include "engine/scripting/Bindings.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

namespace vae::lua {
namespace {

Game& game(lua_State* state) {
    return instance(state).game;
}

Id id(lua_State* state, int argument = 1) {
    return static_cast<Id>(luaL_checkinteger(state, argument));
}

Entity& entity(lua_State* state) {
    auto* result = game(state).scene.find(id(state));
    if (!result)
        luaL_argerror(state, 1, "unknown entity");
    return *result;
}

float number(lua_State* state, int argument) {
    float value = float(luaL_checknumber(state, argument));
    if (!std::isfinite(value))
        luaL_argerror(state, argument, "expected a finite number");
    return value;
}

glm::vec3 vector(lua_State* state, int first) {
    return {number(state, first), number(state, first + 1), number(state, first + 2)};
}

int push(lua_State* state, glm::vec3 value) {
    lua_pushnumber(state, value.x);
    lua_pushnumber(state, value.y);
    lua_pushnumber(state, value.z);
    return 3;
}

int result(lua_State* state, bool value) {
    lua_pushboolean(state, value);
    return 1;
}

// Do not let C++ exceptions escape through the Lua C stack.
template <lua_CFunction function> int guard(lua_State* state) {
    try {
        return function(state);
    } catch (const std::exception& e) {
        lua_pushstring(state, e.what());
    } catch (...) {
        lua_pushliteral(state, "native function failed");
    }
    return lua_error(state);
}

int logMessage(lua_State* state) {
    const char* text = luaL_checkstring(state, 1);
    info("Lua " + instance(state).path + ": " + text);
    return 0;
}

int deltaTime(lua_State* state) {
    lua_pushnumber(state, game(state).dt);
    return 1;
}

int create(lua_State* state) {
    const char* name = luaL_checkstring(state, 1);
    const char* path = luaL_optstring(state, 2, "");
    if (game(state).stopping)
        return luaL_error(state, "cannot create entities while stopping");
    auto& scene = game(state).scene;
    if (scene.entities.size() >= 65536)
        return luaL_error(state, "scene entity limit reached");
    auto& created = scene.create(name);
    if (*path)
        created.script = Script{path};
    lua_pushinteger(state, lua_Integer(created.id));
    return 1;
}

int destroy(lua_State* state) {
    game(state).destroy.insert(entity(state).id);
    return 0;
}

int find(lua_State* state) {
    auto* object = game(state).scene.find(luaL_checkstring(state, 1));
    lua_pushinteger(state, object ? lua_Integer(object->id) : 0);
    return 1;
}

int exists(lua_State* state) {
    return result(state, game(state).scene.find(id(state)) != nullptr);
}

int name(lua_State* state) {
    const auto& text = entity(state).name;
    lua_pushlstring(state, text.data(), text.size());
    return 1;
}

int has(lua_State* state) {
    const auto& object = entity(state);
    std::string_view component = luaL_checkstring(state, 2);
    if (component == "transform")
        return result(state, true);
    if (component == "mesh")
        return result(state, object.mesh.has_value());
    if (component == "sprite")
        return result(state, object.sprite.has_value());
    if (component == "tilemap")
        return result(state, object.tilemap.has_value());
    if (component == "camera")
        return result(state, object.camera.has_value());
    if (component == "light")
        return result(state, object.light.has_value());
    if (component == "body")
        return result(state, object.body.has_value());
    if (component == "collider")
        return result(state, object.collider.has_value());
    if (component == "character")
        return result(state, object.character.has_value());
    if (component == "persistent")
        return result(state, object.persistent);
    if (component == "audio")
        return result(state, object.audio.has_value());
    if (component == "listener")
        return result(state, object.listener);
    if (component == "script")
        return result(state, object.script.has_value());
    if (component == "network")
        return result(state, object.network.has_value());
    if (component == "animator")
        return result(state, object.animator.has_value());
    if (component == "emitter")
        return result(state, object.emitter.has_value());
    if (component == "terrain")
        return result(state, object.terrain.has_value());
    if (component == "ui")
        return result(state, object.ui.has_value());
    return luaL_argerror(state, 2, "unknown component");
}

template <glm::vec3 Transform::* member> int localTransform(lua_State* state) {
    return push(state, entity(state).transform.*member);
}

template <glm::vec3 Transform::* member> int setTransform(lua_State* state) {
    entity(state).transform.*member = vector(state, 2);
    return 0;
}

int translate(lua_State* state) {
    entity(state).transform.position += vector(state, 2);
    return 0;
}

int worldPosition(lua_State* state) {
    return push(state, game(state).scene.world(entity(state).id)[3]);
}

int forward(lua_State* state) {
    glm::vec3 axis = -glm::vec3(game(state).scene.world(entity(state).id)[2]);
    return push(state, glm::length(axis) > 0 ? glm::normalize(axis) : glm::vec3(0));
}

int visible(lua_State* state) {
    auto& object = entity(state);
    const bool show = lua_toboolean(state, 2);
    if (object.mesh)
        object.mesh->visible = show;
    if (object.ui)
        object.ui->visible = show;
    return result(state, object.mesh || object.ui);
}

int color(lua_State* state) {
    auto& object = entity(state);
    glm::vec4 value(vector(state, 2), lua_isnoneornil(state, 5) ? 1 : number(state, 5));
    if (object.mesh)
        object.mesh->material.color = value;
    if (object.sprite)
        object.sprite->color = value;
    if (object.light)
        object.light->color = value;
    if (object.ui)
        object.ui->color = value;
    return result(state, object.mesh || object.sprite || object.light || object.ui);
}

int text(lua_State* state) {
    auto& object = entity(state);
    const char* message = luaL_checkstring(state, 2);
    if (object.ui)
        object.ui->text = message;
    return result(state, object.ui.has_value());
}

int getText(lua_State* state) {
    auto& object = entity(state);
    lua_pushstring(state, object.ui ? object.ui->text.c_str() : "");
    return 1;
}

int getProgress(lua_State* state) {
    auto& object = entity(state);
    lua_pushnumber(state, object.ui ? object.ui->value : 0.0);
    return 1;
}

int progress(lua_State* state) {
    auto& object = entity(state);
    float value = std::clamp(number(state, 2), 0.0f, 1.0f);
    if (!object.ui || object.ui->type != Widget::Progress)
        return result(state, false);
    object.ui->value = value;
    return result(state, true);
}

int playAnimation(lua_State* state) {
    auto& object = entity(state);
    const auto clip = luaL_checkinteger(state, 2);
    if (clip < 0 || clip > std::numeric_limits<int>::max())
        return luaL_argerror(state, 2, "invalid clip index");
    if (!object.animator)
        return result(state, false);
    object.animator->clip = int(clip);
    object.animator->time = 0;
    object.animator->playing = true;
    return result(state, true);
}

int velocity(lua_State* state) {
    auto& object = entity(state);
    if (!object.body)
        return luaL_argerror(state, 1, "expected a Rigidbody");
    return push(state, object.body->velocity);
}

int setVelocity(lua_State* state) {
    auto& object = entity(state);
    auto value = vector(state, 2);
    if (!object.body || object.body->type != BodyType::Dynamic)
        return result(state, false);
    object.body->velocity = value;
    return result(state, true);
}

template <bool impulse> int force(lua_State* state) {
    auto target = entity(state).id;
    auto value = vector(state, 2);
    auto& physics = game(state).physics;
    physics.sync();
    return result(state, physics.force(target, value, impulse));
}

int grounded(lua_State* state) {
    return result(state, game(state).physics.grounded(entity(state).id));
}

int move(lua_State* state) {
    auto& object = entity(state);
    const float x = number(state, 2), z = number(state, 3);
    if (!object.body || object.body->type != BodyType::Dynamic)
        return result(state, false);
    object.body->velocity.x = x;
    object.body->velocity.z = z;
    return result(state, true);
}

int jump(lua_State* state) {
    auto& object = entity(state);
    float speed = number(state, 2);
    if (!object.body || object.body->type != BodyType::Dynamic || !game(state).physics.grounded(object.id) ||
        object.body->velocity.y > 0.1f || speed <= 0)
        return result(state, false);
    object.body->velocity.y = speed;
    return result(state, true);
}

int characterMove(lua_State* state) {
    auto target = entity(state).id;
    const float x = number(state, 2), z = number(state, 3);
    const bool run = lua_toboolean(state, 4);
    auto& physics = game(state).physics;
    physics.sync();
    return result(state, physics.characterMove(target, {x, 0, z}, run));
}

int characterJump(lua_State* state) {
    auto target = entity(state).id;
    auto& physics = game(state).physics;
    physics.sync();
    return result(state, physics.characterJump(target));
}

int gravity(lua_State* state) {
    return push(state, game(state).scene.gravity);
}

int setGravity(lua_State* state) {
    auto value = vector(state, 1);
    game(state).scene.gravity = value;
    return 0;
}

int spherecast(lua_State* state) {
    const float radius = number(state, 1);
    auto start = vector(state, 2), end = vector(state, 5);
    Id ignore = Id(luaL_optinteger(state, 8, 0));
    int mask = int(luaL_optinteger(state, 9, 65535) & 65535);
    bool triggers = lua_toboolean(state, 10);
    auto& physics = game(state).physics;
    physics.sync();
    auto hit = physics.sphereCast(radius, start, end, ignore, mask, triggers);
    if (!hit) {
        lua_pushinteger(state, 0);
        return 1;
    }
    lua_pushinteger(state, lua_Integer(hit->id));
    push(state, hit->point);
    push(state, hit->normal);
    return 7;
}

int contacts(lua_State* state) {
    auto& physics = game(state).physics;
    physics.sync();
    const auto list = physics.contacts();
    lua_createtable(state, int(list.size()), 0);
    int index = 0;
    for (const auto& contact : list) {
        lua_createtable(state, 0, 3);
        lua_pushinteger(state, lua_Integer(contact.first));
        lua_setfield(state, -2, "first");
        lua_pushinteger(state, lua_Integer(contact.second));
        lua_setfield(state, -2, "second");
        lua_pushboolean(state, contact.trigger);
        lua_setfield(state, -2, "trigger");
        lua_rawseti(state, -2, ++index);
    }
    return 1;
}

int contactEvents(lua_State* state) {
    const auto& list = game(state).physics.events();
    lua_createtable(state, int(list.size()), 0);
    int index = 0;
    for (const auto& event : list) {
        lua_createtable(state, 0, 4);
        lua_pushinteger(state, lua_Integer(event.first));
        lua_setfield(state, -2, "first");
        lua_pushinteger(state, lua_Integer(event.second));
        lua_setfield(state, -2, "second");
        lua_pushboolean(state, event.trigger);
        lua_setfield(state, -2, "trigger");
        const char* phase = event.phase == ContactPhase::Enter ? "enter"
                            : event.phase == ContactPhase::Stay ? "stay"
                                                               : "exit";
        lua_pushstring(state, phase);
        lua_setfield(state, -2, "phase");
        lua_rawseti(state, -2, ++index);
    }
    return 1;
}

int raycast(lua_State* state) {
    auto start = vector(state, 1), end = vector(state, 4);
    Id ignore = Id(luaL_optinteger(state, 7, 0));
    int mask = int(luaL_optinteger(state, 8, 65535) & 65535);
    bool triggers = lua_toboolean(state, 9);
    auto& physics = game(state).physics;
    physics.sync();
    auto hit = physics.raycast(start, end, ignore, mask, triggers);
    if (!hit) {
        lua_pushinteger(state, 0);
        return 1;
    }
    lua_pushinteger(state, lua_Integer(hit->id));
    push(state, hit->point);
    push(state, hit->normal);
    return 7;
}

int keyCode(lua_State* state) {
    std::string_view name = luaL_checkstring(state, 1);
    const int code = keyCodeFromName(name);
    if (code < 0)
        return luaL_argerror(state, 1, "unknown key");
    return code;
}

int key(lua_State* state) {
    return result(state, game(state).input.keys[keyCode(state)]);
}

int pressed(lua_State* state) {
    return result(state, game(state).input.pressed[keyCode(state)]);
}

template <bool edge> int actionState(lua_State* state) {
    const std::string name = luaL_checkstring(state, 1);
    const auto defaults = defaultInputActions();
    const auto* actions = game(state).inputActions;
    const std::vector<std::string>* keys = nullptr;
    if (actions) {
        if (auto it = actions->find(name); it != actions->end())
            keys = &it->second;
    }
    if (!keys) {
        if (auto it = defaults.find(name); it != defaults.end())
            keys = &it->second;
    }
    if (!keys)
        return result(state, false);
    const auto& input = game(state).input;
    for (const auto& key : *keys) {
        const int code = keyCodeFromName(key);
        if (code >= 0 && (edge ? input.pressed[code] : input.keys[code]))
            return result(state, true);
    }
    return result(state, false);
}

template <bool pressed> int mouseButton(lua_State* state) {
    const auto button = luaL_checkinteger(state, 1);
    auto& input = game(state).input;
    if (button < 0 || button >= lua_Integer(input.buttons.size()))
        return luaL_argerror(state, 1, "expected a button index from 0 to 7");
    return result(state, pressed ? input.clicked[button] : input.buttons[button]);
}

int mouse(lua_State* state) {
    const auto pos = game(state).input.mouse;
    lua_pushnumber(state, pos.x);
    lua_pushnumber(state, pos.y);
    return 2;
}

int mouseDelta(lua_State* state) {
    const auto delta = game(state).input.delta;
    lua_pushnumber(state, delta.x);
    lua_pushnumber(state, delta.y);
    return 2;
}

int wheel(lua_State* state) {
    lua_pushnumber(state, game(state).input.wheel);
    return 1;
}

int captureMouse(lua_State* state) {
    instance(state).capture = lua_toboolean(state, 1);
    return 0;
}

int playAudio(lua_State* state) {
    auto& object = entity(state);
    if (object.audio)
        game(state).audio.play(object.id);
    return result(state, object.audio.has_value());
}

int stopAudio(lua_State* state) {
    game(state).audio.stop(entity(state).id);
    return 0;
}

int volume(lua_State* state) {
    auto& object = entity(state);
    auto value = std::clamp(number(state, 2), 0.0f, 1.0f);
    if (object.audio)
        object.audio->volume = value;
    return result(state, object.audio.has_value());
}

int loadScene(lua_State* state) {
    const char* path = luaL_checkstring(state, 1);
    auto file = assetPath(game(state).assets, path);
    if (file.empty() || file.extension() != ".scene" || !fs::is_regular_file(file))
        return result(state, false);
    game(state).sceneRequest = path;
    return result(state, true);
}

net::Network* network(lua_State* state) {
    auto* value = game(state).network;
    if (!value)
        luaL_error(state, "networking is unavailable");
    return value;
}

int networkRole(lua_State* state) {
    lua_pushstring(state, net::toString(network(state)->role()));
    return 1;
}

int networkStatus(lua_State* state) {
    lua_pushstring(state, net::toString(network(state)->status()));
    return 1;
}

int isServer(lua_State* state) {
    return result(state, network(state)->isServer());
}

int isClient(lua_State* state) {
    return result(state, network(state)->isClient());
}

int localPlayer(lua_State* state) {
    lua_pushinteger(state, lua_Integer(network(state)->localEntity()));
    return 1;
}

int networkId(lua_State* state) {
    lua_pushinteger(state, lua_Integer(network(state)->networkIdFor(id(state))));
    return 1;
}

int networkOwner(lua_State* state) {
    lua_pushinteger(state, lua_Integer(network(state)->ownerOf(id(state))));
    return 1;
}

int hasAuthority(lua_State* state) {
    return result(state, network(state)->hasAuthority(id(state)));
}

int replicate(lua_State* state) {
    auto entityId = id(state);
    if (lua_isnoneornil(state, 2))
        return result(state, network(state)->replicate(entityId));
    auto owner = luaL_checkinteger(state, 2);
    if (owner < 0 || owner > 0xFFFFFFFELL)
        return luaL_argerror(state, 2, "invalid owner id");
    return result(state, network(state)->replicate(entityId, NetworkId(owner)));
}

int setOwner(lua_State* state) {
    auto entityId = id(state);
    auto owner = luaL_checkinteger(state, 2);
    if (owner < 0 || owner > 0xFFFFFFFELL)
        return luaL_argerror(state, 2, "invalid owner id");
    return result(state, network(state)->setOwner(entityId, NetworkId(owner)));
}

} // namespace

void registerFunctions(lua_State* state) {
    const luaL_Reg api[] = {{"log", guard<logMessage>},
                            {"delta_time", deltaTime},
                            {"create", guard<create>},
                            {"destroy", guard<destroy>},
                            {"find", guard<find>},
                            {"exists", exists},
                            {"name", name},
                            {"has", has},
                            {"position", localTransform<&Transform::position>},
                            {"rotation", localTransform<&Transform::rotation>},
                            {"scale", localTransform<&Transform::scale>},
                            {"world_position", guard<worldPosition>},
                            {"forward", guard<forward>},
                            {"set_position", setTransform<&Transform::position>},
                            {"set_rotation", setTransform<&Transform::rotation>},
                            {"set_scale", setTransform<&Transform::scale>},
                            {"translate", translate},
                            {"set_visible", visible},
                            {"set_color", color},
                            {"set_text", guard<text>},
                            {"get_text", getText},
                            {"set_progress", progress},
                            {"get_progress", getProgress},
                            {"play_animation", playAnimation},
                            {"velocity", velocity},
                            {"set_velocity", setVelocity},
                            {"force", guard<force<false>>},
                            {"impulse", guard<force<true>>},
                            {"raycast", guard<raycast>},
                            {"spherecast", guard<spherecast>},
                            {"contacts", contacts},
                            {"contact_events", contactEvents},
                            {"gravity", gravity},
                            {"set_gravity", setGravity},
                            {"grounded", grounded},
                            {"character_move", guard<characterMove>},
                            {"character_jump", guard<characterJump>},
                            {"move", move},
                            {"jump", jump},
                            {"key", key},
                            {"pressed", pressed},
                            {"action_down", actionState<false>},
                            {"action_pressed", actionState<true>},
                            {"mouse_down", mouseButton<false>},
                            {"mouse_pressed", mouseButton<true>},
                            {"mouse", mouse},
                            {"mouse_delta", mouseDelta},
                            {"wheel", wheel},
                            {"capture_mouse", captureMouse},
                            {"audio_play", guard<playAudio>},
                            {"audio_stop", stopAudio},
                            {"audio_volume", volume},
                            {"load_scene", guard<loadScene>},
                            {"network_role", guard<networkRole>},
                            {"network_status", guard<networkStatus>},
                            {"is_server", guard<isServer>},
                            {"is_client", guard<isClient>},
                            {"local_player", guard<localPlayer>},
                            {"network_id", guard<networkId>},
                            {"network_owner", guard<networkOwner>},
                            {"has_authority", guard<hasAuthority>},
                            {"replicate", guard<replicate>},
                            {"set_owner", guard<setOwner>},
                            {nullptr, nullptr}};
    for (const auto* function = api; function->name; ++function)
        lua_register(state, function->name, function->func);
}

} // namespace vae::lua
