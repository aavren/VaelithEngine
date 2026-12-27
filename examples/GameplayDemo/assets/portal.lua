local hud
local announced = false

function OnStart()
    hud = find("HUD")
end

function OnTriggerEnter(other)
    if other ~= find("Player") then
        return
    end
    local count = 0
    if hud ~= 0 then
        count = tonumber(string.match(get_text(hud), "%d+")) or 0
    end
    if count >= 2 then
        load_scene("level2.scene")
    elseif not announced then
        announced = true
        log("The gate needs both gems.")
    end
end
