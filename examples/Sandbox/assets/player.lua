-- Attach to a dynamic, rotation-locked capsule. Camera is an unparented entity.
local camera, status, healthBar
local yaw, pitch = 0, -10
local firstPerson = false
local spawnX, spawnY, spawnZ
local health, recoveryDelay = 1, 0

local function respawn()
    set_position(self, spawnX, spawnY, spawnZ)
    set_velocity(self, 0, 0, 0)
    health, recoveryDelay = 1, 2
end

local function placeCamera()
    local x, y, z = world_position(self)
    y = y + 0.65
    set_rotation(camera, pitch, yaw, 0)
    local dx, dy, dz = forward(camera)
    if firstPerson then
        set_position(camera, x, y, z)
        set_visible(self, false)
        return
    end

    -- Place the camera over the right shoulder and shorten the entire boom
    -- if it would pass through a wall.
    local angle = math.rad(yaw)
    local bx = -dx * 3.8 + math.cos(angle) * 0.8
    local by = -dy * 3.8
    local bz = -dz * 3.8 - math.sin(angle) * 0.8
    local length = math.sqrt(bx^2 + by^2 + bz^2)
    local hit, hx, hy, hz = raycast(x, y, z, x + bx, y + by, z + bz, self)
    local fraction = 1
    if hit ~= 0 then
        local distance = math.sqrt((hx-x)^2 + (hy-y)^2 + (hz-z)^2)
        fraction = math.max(0, (distance - 0.15) / length)
    end
    set_position(camera, x + bx * fraction, y + by * fraction, z + bz * fraction)
    set_visible(self, length * fraction > 0.7)

    -- Both views aim at the same point 2.8 units in front of the player.
    local reach = 2.8 + 3.8 * fraction
    local horizontal = reach * math.cos(math.rad(pitch))
    local shoulder = 0.8 * fraction
    local offset = math.deg(math.atan(shoulder, horizontal))
    local aimPitch = math.deg(math.atan(dy * reach, math.sqrt(horizontal^2 + shoulder^2)))
    set_rotation(camera, aimPitch, yaw + offset, 0)
end

local function switchView()
    firstPerson = not firstPerson
    placeCamera()
    if status ~= 0 then
        set_text(status, firstPerson and "First person" or "Third person")
    end
end

function OnStart()
    camera = find("Camera")
    status = find("Status")
    healthBar = find("Health")
    spawnX, spawnY, spawnZ = position(self)
    assert(camera ~= 0, "Add a camera named Camera")
    capture_mouse(true)
    placeCamera()
end

function OnUpdate(dt)
    local _, height = position(self)
    if height < -12 then respawn() end
    if recoveryDelay > 0 then
        recoveryDelay = math.max(0, recoveryDelay - dt)
    else
        health = math.min(1, health + 0.06 * dt)
    end
    if healthBar ~= 0 then set_progress(healthBar, health) end

    local dx, dy = mouse_delta()
    yaw = (yaw - dx * 0.15) % 360
    pitch = math.max(-75, math.min(75, pitch - dy * 0.15))
    set_rotation(self, 0, yaw, 0)
    if pressed("V") then
        switchView()
    end
    if pressed("space") and jump(self, 5.5) then
        audio_play(self)
    end
    placeCamera()
end

function OnCollisionEnter(other)
    local label = name(other)
    if recoveryDelay > 0 or (label ~= "Ball" and label ~= "Crate") then return end
    health = health - 0.2
    recoveryDelay = 1.5
    if health < 0.001 then respawn() end
    if healthBar ~= 0 then set_progress(healthBar, health) end
end

function OnFixedUpdate(dt)
    local right = (key("D") and 1 or 0) - (key("A") and 1 or 0)
    local ahead = (key("W") and 1 or 0) - (key("S") and 1 or 0)
    local speed = (key("shift") and 7 or 4) / math.max(1, math.sqrt(right^2 + ahead^2))
    local angle = math.rad(yaw)
    move(self, speed * (right * math.cos(angle) - ahead * math.sin(angle)),
               speed * (-right * math.sin(angle) - ahead * math.cos(angle)))
end

function OnUI(action)
    if action == "view" then
        switchView()
    end
end
