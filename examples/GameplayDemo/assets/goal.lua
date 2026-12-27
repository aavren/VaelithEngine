local hud
local done = false

function OnStart()
    hud = find("HUD")
end

function OnTriggerEnter(other)
    if done or other ~= find("Player") then
        return
    end
    done = true
    if hud ~= 0 then
        set_text(hud, "Demo complete! R resets")
    end
    log("Gameplay demo complete")
end
