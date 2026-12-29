# Gameplay

The editor and standalone player both run [Simulation](../engine/game/Simulation.cpp). A play session owns its Bullet world, script instances, audio resources and particles. The editor runs it on a copy of the scene so stopping play restores the authored version.

## Try the examples

Open a project from `examples` in the editor and press F5. Click the Game panel to give it input. In the editor, Escape releases the mouse, F6 pauses or resumes and Shift+F5 stops play. In the standalone player, Escape toggles pause and F5 reloads the starting scene.

| Project | Controls | Scripts |
| --- | --- | --- |
| Sandbox | WASD moves, Shift runs, mouse looks, Space jumps, V switches views and E toggles the spinner under the camera's aim. | [player.cpp](../examples/Sandbox/assets/player.cpp) and [spin.cpp](../examples/Sandbox/assets/spin.cpp) |
| TwoD | A and D or arrow keys move. Space or Up jumps. Collect three stars and press R to replay. Falling below the course respawns the hero. | [player.cpp](../examples/TwoD/assets/player.cpp) |
| Showcase | A point light orbits the scene. The script runs automatically. | [orbit.cpp](../examples/Showcase/assets/orbit.cpp) |
| GameplayDemo | WASD or arrows move, Shift runs, Space jumps and R resets. Collect both gems, enter the purple gate and reach the golden goal in the Crystal Vault. The HUD and score survive the scene change. | [player.cpp](../examples/GameplayDemo/assets/player.cpp), [gem.cpp](../examples/GameplayDemo/assets/gem.cpp), [portal.cpp](../examples/GameplayDemo/assets/portal.cpp), [goal.cpp](../examples/GameplayDemo/assets/goal.cpp) |

In Sandbox, the camera follows the player's right shoulder. A new collision with a ball or crate costs 20% health. The bar recovers after 1.5 seconds without another hit. Running out of health or falling below the terrain returns the player to the starting position.

GameplayDemo combines character control, project input actions, trigger contacts, a prefab crate, a two-scene switch, a persistent HUD entity and project settings. The persistent HUD stores its text in the scene component; scripts restart with fresh state when the scene changes, so durable state belongs in entities or components as the demo does with `Text()` and `SetText()`.

## Lua compatibility

For C++ scripts see [Getting started](../GETTING_STARTED.md).

Save this as `spin.lua` under the project's asset directory. Give a cube a Script component with the path `spin.lua` and press Play. For a solid rotating obstacle, give it a box collider and a kinematic Rigidbody.

```lua
local speed = 45

function OnStart()
    log("Started " .. name(self))
end

function OnUpdate(dt)
    local x, y, z = rotation(self)
    set_rotation(self, x, (y + speed * dt) % 360, z)
end

function OnUI(action)
    if action == "reverse" then
        speed = -speed
    end
end
```

A Button with action `reverse` will change direction. Scripts receive the same UI action independently. The player handles `pause`, `resume`, `restart` and `quit` directly.

Each scripted entity has its own Lua 5.4 state. `self` is the entity's integer ID. To share information, look up an entity by name and read or change its components. Restart play to reload script files. A script error disables that instance and writes a message with the path, ID and available stack trace to the log.

## Callback order

All callbacks are optional. Within each phase, scripts normally run in ascending entity ID order.

| Callback | When it runs |
| --- | --- |
| `OnStart()` | Once after loading the script. A script created by another script starts during the next frame's startup pass. |
| `OnUpdate(dt)` | Once per unpaused frame. Read one-shot inputs here. The elapsed time in seconds is capped at 0.1. |
| `OnFixedUpdate(dt)` | Before each physics step, with `dt` equal to the project fixed step (1/60 second by default, configurable from 10 to 240 Hz). Apply continuous forces or character movement here. A frame can contain zero to six steps. |
| `OnCollisionEnter(other)` | After a new solid contact. Both sides receive the other entity's ID. |
| `OnCollisionStay(other)` | On every fixed step while a solid contact remains. |
| `OnCollisionExit(other)` | Once after a solid contact separates. |
| `OnTriggerEnter(other)` | After a new overlap involving a trigger. The bodies pass through each other. |
| `OnTriggerStay(other)` | On every fixed step while a trigger overlap remains. |
| `OnTriggerExit(other)` | Once after a trigger overlap ends. |
| `OnUI(action)` | When the host forwards a button action. The script can receive this while paused. |
| `OnDestroy()` | When removing a script or its entity, or when stopping the session. A script disabled by an error receives no further callbacks. |

`destroy(id)` queues removal until the current callback phase ends. A script can still read the entity during its own destruction. Descendants are removed too. A scene request is processed by the host after the callback returns.

## Lua reference

Functions are globals. Vector arguments and results use separate numbers. Local positions and sizes are in scene units. Euler rotations use degrees. The camera looks along local negative Z, with Y up.

| Functions | Behavior |
| --- | --- |
| `log(message)`, `delta_time()` | Write to the engine log or read the current update or fixed-step interval. |
| `create(name [, scriptPath])` | Create an entity with a transform and an optional script. Returns its ID. |
| `find(name)`, `exists(id)`, `name(id)` | Find the first matching ID, check whether it exists or read its name. A missing name returns zero. Check `id ~= 0` because Lua treats zero as true. |
| `destroy(id)`, `load_scene(path)` | Schedule deletion or request a project-relative `.scene` file. The latter returns true if the path resolves to an existing scene file. The host validates its contents, carries persistent entities and restarts scripts. |
| `has(id, component)` | Check for `transform`, `mesh`, `sprite`, `tilemap`, `camera`, `light`, `body`, `collider`, `character`, `audio`, `listener`, `script`, `network`, `animator`, `emitter`, `terrain`, `ui` or `persistent`. |
| `position(id)`, `rotation(id)`, `scale(id)` | Read a local transform as three numbers. |
| `set_position(id,x,y,z)`, `set_rotation(id,x,y,z)`, `set_scale(id,x,y,z)`, `translate(id,x,y,z)` | Set a local transform or add a local position offset. |
| `world_position(id)`, `forward(id)` | Read the world position or normalized world forward direction. |
| `set_visible(id,show)`, `set_color(id,r,g,b [,a])` | Show or hide meshes and UI. Set mesh, sprite, light or UI color. Alpha defaults to one. |
| `set_text(id,text)`, `get_text(id)` | Change or read UI text. Reading an entity without UI returns an empty string. |
| `set_progress(id,value)`, `get_progress(id)` | Change or read a progress widget's fraction from zero to one. Reading an entity without UI returns zero. |
| `play_animation(id,clip)` | Start an Animator clip by zero-based index and reset its time. |
| `key(name)`, `pressed(name)` | Test a held physical key or a press this frame. Use letters, digits, `space`, `left`, `right`, `up`, `down`, `shift`, `leftshift`, `rightshift`, `ctrl`, `alt`, `tab`, `enter`, `escape`, `backspace`, `delete`, `home`, `end`, `pageup`, `pagedown`, `insert` or `f1` through `f12`. |
| `action_down(name)`, `action_pressed(name)` | Test a held or newly pressed input action from the project's `inputActions` map. Unknown actions fall back to the built-in WASD/Space/Shift defaults. |
| `mouse_down(button)`, `mouse_pressed(button)` | Test a held or newly pressed button. Left is 0, right is 1 and middle is 2. |
| `mouse()`, `mouse_delta()`, `wheel()` | Read viewport coordinates from the top left, movement in pixels or vertical scroll. |
| `capture_mouse(enabled)` | Request mouse capture until released or the script ends. The host controls focus and actual capture. |
| `audio_play(id)`, `audio_stop(id)`, `audio_volume(id,value)` | Restart or stop a clip and set its source volume. |
| `velocity(id)`, `set_velocity(id,x,y,z)` | Read a Rigidbody's velocity or assign a dynamic body's velocity in world units per second. |
| `force(id,x,y,z)`, `impulse(id,x,y,z)` | Apply force for the next physics step or a single impulse at the center of mass. |
| `grounded(id)`, `move(id,x,z)`, `jump(id,speed)` | Check for support, set horizontal velocity or launch upwards if grounded. |
| `character_move(id,dx,dz [,run])`, `character_jump(id)` | Drive a CharacterController for the next fixed step. `character_move` returns false without a dynamic body and controller; `character_jump` returns false unless grounded. |
| `raycast(x1,y1,z1,x2,y2,z2 [,ignoreId [,mask [,includeTriggers]]])` | Cast a world-space segment. Returns the closest ID, hit point and normal as seven numbers. A miss returns zero. |
| `spherecast(radius,x1,y1,z1,x2,y2,z2 [,ignoreId [,mask [,includeTriggers]]])` | Sweep a sphere along a segment. Returns the closest ID, hit point and normal as seven numbers, or zero on a miss. |
| `contacts()`, `contact_events()` | Return tables of current overlaps (`first`, `second`, `trigger`) or the last step's lifecycle events (`first`, `second`, `trigger`, `phase` = `enter`, `stay` or `exit`). |
| `gravity()`, `set_gravity(x,y,z)` | Read or change the scene's gravity vector. |
| `network_role()`, `network_status()`, `is_server()`, `is_client()`, `local_player()`, `network_id(id)`, `network_owner(id)`, `has_authority(id)`, `replicate(id [,enabled])`, `set_owner(id,owner)` | Inspect or configure replication for the integrated authoritative network session. |

Use `exists(id)` before accessing an ID that might have been destroyed. Missing required entities or invalid arguments cause script errors. Component setters such as `set_text` return false when the target lacks the applicable component.

## Input actions and project settings

A `.vaelith` project file can define window defaults, graphics defaults, audio volumes, physics gravity and fixed tick rate, networking defaults and named input actions. Older project files without these fields load built-in defaults. The editor edits them under **Project > Project settings**; the standalone runtime applies project graphics, gravity, fixed step, input actions, audio volumes and network defaults on launch and after scene changes.

```json
{
  "graphics": { "shadowSize": 1024, "bloom": 0.15, "fxaa": true, "toneMapping": true },
  "audio": { "master": 0.8, "music": 0.5, "effects": 0.8 },
  "physics": { "gravity": [0, -9.81, 0], "tickRate": 60 },
  "network": { "port": 28100, "tickRate": 20 },
  "inputActions": {
    "move_right": ["D", "Right"],
    "jump": ["Space"],
    "run": ["LeftShift"],
    "reset": ["R"]
  }
}
```

Each action maps to up to eight key names. Unknown key names, out-of-range volumes or tick rates, and invalid network ports are rejected when saving or loading the project.

## Physics

The [physics world](../engine/physics/Physics.cpp) uses Bullet. A standalone collider is static. A static Rigidbody can also set friction and restitution. A kinematic Rigidbody follows its transform and can push dynamic objects. A dynamic Rigidbody uses mass, scene gravity, forces and collisions. With no collider it moves freely.

Collider sizes are full extents multiplied by world scale. A sphere uses the largest dimension as its diameter. A capsule stands along local Y and uses the larger X or Z extent as its diameter. A dynamic character typically uses a capsule and locked rotation.

A **Character controller** component on a dynamic body provides acceleration-limited planar movement, running, air control and grounded jumps. Attach it in the inspector and drive it from `OnFixedUpdate` so a wish lasts for the next fixed step:

```lua
function OnFixedUpdate(dt)
    local dx = (action_down("move_right") and 1 or 0) - (action_down("move_left") and 1 or 0)
    local dz = (action_down("move_back") and 1 or 0) - (action_down("move_forward") and 1 or 0)
    character_move(self, dx, dz, action_down("run"))
    if action_pressed("jump") then
        character_jump(self)
    end
end
```

Grounding uses contact normals with a Y component above 0.6 from the last completed step. Let the character settle on a solid floor before jumping. With a fast or small object, keep travel per tick small relative to wall thickness because collision detection is discrete. The older `move`/`jump` helpers set velocity directly and remain available for platform-game style control.

Layers and masks are 16-bit flags. A collision requires each collider's mask to contain a bit from the other's layer. For instance, a character on layer 2 with mask 1 can interact with a floor on layer 1 with mask 2. Triggers use the same filtering and generate Enter, Stay and Exit callbacks and contact events. Lua raycasts and spherecasts default to all layers and skip triggers. For a ray that only checks layer 4 and ignores the script's entity, use `raycast(0, 5, 0, 0, -5, 0, self, 4)`.

Terrain automatically adds static collision tiles on layer 1 near the active camera and moving bodies. The tiles use the same height samples and unit grid as the full-resolution mesh. A ray far from those areas may miss an unloaded tile. Keep physics hierarchies free of shear and use positive scales, especially on terrain.

The runtime can draw collider outlines with `--physics-debug`, F4 or the console command `colliders [on|off|toggle]`. Scene gravity can be inspected or changed with the `gravity [x y z]` console command or `set_gravity` in Lua.

## Prefabs and persistent entities

The editor saves a selected subtree as a `.prefab` from **Assets > New > Prefab from selected** and instantiates prefabs by dragging them into the scene. An instantiated root remembers its source prefab path. `instantiate` accepts optional root name and transform overrides, and **Update from prefab** refreshes components and children while preserving the instance ID, parent, root name, root transform, persistent flag and prefab path. Prefab files are ordinary `.scene` files with exactly one root.

An entity marked **Persistent across scenes** (and all of its descendants) is carried into the next scene when the host changes scene. The editor's scene switch, the standalone runtime's F5/restart and Lua `load_scene` requests use the same copy path. If an incoming ID already exists in the destination scene, the persistent entity receives a fresh ID and parent links are remapped. Scripts restart when the host starts the new scene, so persistent data should live in entity components such as UI text.

## Multiplayer

The standalone runtime has an integrated server-authoritative replication layer. Start a host with `--server [port]` or the console command `host [port]`; join with `--client host[:port]` or `connect host[:port]`. `disconnect` leaves the session cleanly, and `net` prints role, status, peers, replicated count, ping and packet statistics. Use `--tick-rate N` or the project network defaults to configure snapshot frequency. The editor's **Multiplayer playtest** panel offers Host, Join, Disconnect, tick rate and a server-only action to replicate the selected entity.

The server owns replication IDs, transforms, spawn/destroy lifecycle and ownership. Clients are presentation-only: their scripts and physics are paused while connected, snapshots are interpolated, and local input is sent as unreliable state to the server. Reliable control messages use channel 0 and unreliable input/snapshot traffic uses channel 1. Existing `examples/Multiplayer/assets/main.scene` is the two-instance arena; `examples/Multiplayer/main.cpp` remains a separate legacy loopback demo.

## Runtime console and profiler

Press F3 or launch with `--profiler` to toggle the performance overlay; it shows frame/CPU/GPU/scene timings, physics/Lua/network/audio/particles timings, draws, triangles, culling, assets, entities, particles, network role/status/peers/ping/packets/rejected, resident memory on Linux and a rolling 60-frame time graph. Press the backtick key to open the console, or launch with `--console`.

The console supports Left/Right, Home/End, Delete/Backspace, Ctrl+A/E/U/K/W, Up/Down history, Tab command and argument completion, UTF-8 text, and severity filters. Runtime commands include `help`, `clear`, `stats`, `pause`, `resume`, `restart`, `scene <path>`, `entities [filter]`, `timescale <0..4>`, `filter [info|warning|error|all|none] [on|off]`, `profiler [on|off|toggle]`, `colliders [on|off|toggle]`, `gravity [x y z]`, `net`, `host [port]`, `connect <host[:port]>`, `disconnect`, `replicate [enabled]` and `quit`. `--physics-debug` starts with collider outlines enabled.
