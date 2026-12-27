-- The camera looks down -Z. The hero and platforms share the same Z coordinate.
local stars = {}
local collected = 0
local score, energy

local function updateHUD()
    local label = "Stars " .. collected .. "/3"
    if collected == 3 then
        label = "All stars collected!  R to replay"
    end
    if score ~= 0 then set_text(score, label) end
    if energy ~= 0 then set_progress(energy, collected / 3) end
end

function OnStart()
    score = find("Score")
    energy = find("Energy")
    for i = 1, 3 do
        local star = find("Star " .. i)
        if star ~= 0 then stars[star] = true end
    end
    updateHUD()
end

function OnTriggerEnter(other)
    if stars[other] then
        stars[other] = nil
        destroy(other)
        collected = collected + 1
        updateHUD()
    end
end

function OnUpdate(dt)
    local x, y, z = position(self)
    if y < -7 then
        set_position(self, -6, -2.5, 0)
        set_velocity(self, 0, 0, 0)
    end
    if collected == 3 and pressed("R") then
        load_scene("main.scene")
    end
    if pressed("space") or pressed("up") then
        jump(self, 6)
    end
end

function OnFixedUpdate(dt)
    local left = key("A") or key("left")
    local right = key("D") or key("right")
    local direction = (right and 1 or 0) - (left and 1 or 0)
    move(self, direction * 4, 0)
end
