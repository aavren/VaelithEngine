local hud
local total = 2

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
        count = count + 1
        set_text(hud, "Gems " .. count .. "/" .. total)
    end
    log("Collected gem " .. count .. "/" .. total)
    destroy(self)
end
