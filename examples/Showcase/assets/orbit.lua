-- Animate the point light independently of camera movement.
local angle = 0

function OnUpdate(dt)
    angle = angle + dt * 0.7
    set_position(self, 3.5 * math.cos(angle), 1, 3.5 * math.sin(angle))
end
