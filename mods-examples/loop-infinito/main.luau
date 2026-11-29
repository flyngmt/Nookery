-- Teste: loop infinito no on_frame. Esperado: mod marcado como failed após ~50 ms, jogo segue rodando.
acgc.on_frame(function(frame)
    while true do end
end)

