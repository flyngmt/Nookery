-- Throws an error inside on_frame after 120 frames. The other mods should keep running.
local count = 0
acgc.on_frame(function(frame)
    count = count + 1
    if count > 120 then error("erro proposital") end
end)

