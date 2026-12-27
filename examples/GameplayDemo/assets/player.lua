-- Character controller demo. Movement uses project-defined input actions.
local camera, hud
local spawnX, spawnY, spawnZ = 0, 1, 0

local function updateCamera()
    local x, y, z = position(self)
    if camera ~= 0 then
        set_position(camera, x, y + 3.4, z + 9.5)
        set_rotation(camera, -19, 0, 0)
    end
end

function OnStart()
    camera = find("Camera")
    hud = find("HUD")
    spawnX, spawnY, spawnZ = position(self)
    updateCamera()
end

function OnFixedUpdate(dt)
    local dx = (action_down("move_right") and 1 or 0) - (action_down("move_left") and 1 or 0)
    local dz = (action_down("move_back") and 1 or 0) - (action_down("move_forward") and 1 or 0)
    character_move(self, dx, dz, action_down("run"))
    if action_pressed("jump") then
        character_jump(self)
    end
end

function OnUpdate(dt)
    updateCamera()
    if action_pressed("reset") then
        if hud ~= 0 then
            set_text(hud, "Gems 0/2")
        end
        load_scene("main.scene")
        return
    end
    local _, y = position(self)
    if y < -6 then
        set_position(self, spawnX, spawnY, spawnZ)
        set_velocity(self, 0, 0, 0)
    end
end
