-- Infinite loop inside on_frame. Expected: the mod is marked failed after about 50 ms, and the game keeps running.
acgc.on_frame(function(frame)
    while true do end
end)

