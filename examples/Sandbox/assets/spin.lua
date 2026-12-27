-- Face the spinner and press E. A UI button can send the same action.
local spinning = true
local angle = 0

local function interact()
    local camera = find("Camera")
    if camera == 0 then return end
    local x, y, z = world_position(camera)
    local dx, dy, dz = forward(camera)
    local hit = raycast(x, y, z, x + dx * 8, y + dy * 8, z + dz * 8, find("Player"))
    if hit ~= self then return end
    spinning = not spinning
    if spinning then
        set_color(self, 0.2, 0.8, 1)
    else
        set_color(self, 1, 0.5, 0.15)
    end
end

function OnUpdate(dt)
    if pressed("E") then interact() end
    if spinning then
        angle = (angle + 60 * dt) % 360
        set_rotation(self, 0, angle, 0)
    end
end

function OnUI(action)
    if action == "interact" then interact() end
end
