-- Tries to reach APIs outside the sandbox and logs which ones exist. Does not change the game.
local names = {"os","io","loadstring","require","_G","getfenv","setfenv","debug","package"}
for _, n in ipairs(names) do
    local ok, v = pcall(function() return (getfenv and getfenv(0) or _G)[n] end)
    acgc.log(n .. " = " .. tostring(ok and v or nil))
end

