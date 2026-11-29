-- Teste: lança erro em on_frame após 120 frames. Outros mods devem continuar rodando.
local count = 0
acgc.on_frame(function(frame)
    count = count + 1
    if count > 120 then error("erro proposital") end
end)

