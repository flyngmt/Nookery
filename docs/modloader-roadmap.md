# Modloader: roadmap a partir da v0

Estado de referência: branch de trabalho local, sem commit e sem push. Documento vivo.

## v0 (esta entrega)

Entregue no código:

- Descoberta de mods em `<dados>/mods`, com `mod.json` (`id`, `name`, `version`, `api_version`, `entry`, `icon`).
- Cada mod roda em thread Luau própria, com sandbox (`luaL_sandboxthread`) e globais isoladas.
- Erro de compilação ou de execução desativa só o mod que falhou.
- Limite de 50 ms por chamada de script (interrupt do VM). Estouro desativa o mod.
- API v1: `acgc.log`, `acgc.on_frame`, `acgc.set_clock_offset_ms`.
- Hook de frame em `game_main` (`pc_mods_frame`).
- Hook de relógio (A1) em `lbRTC_GetHardTime`, com deslocamento padrão zero.
- Aba "Mod" nas configurações, ao lado de "Gameplay": nome, versão, status e ícone do mod.
- Mods de teste em `mods-examples/`: `hello-test`, `loop-infinito`, `sandbox-escape`, `relogio-teste`, `erro-isolado`.

Removido da v0 por ser de teste: `set_wallet`, `get_wallet`, `set_ui_string`.

Critério para fechar a v0: build limpo, mods de teste se comportando como descrito abaixo, e
nenhuma alteração de estado do jogo feita pela API v1.

Como colocar os mods de teste no jogo: copiar as pastas desejadas de `mods-examples/` para
`<dados>/mods/` (em dev, `build/windows-msvc-relwithdebinfo/bin/mods/`). Não há cópia automática,
para que os mods que falham de propósito não fiquem ativos por padrão.

### Validação esperada (a fazer junto, com o jogo do usuário)

| Mod | Resultado esperado |
|---|---|
| hello-test | aparece na aba Mod como "loaded", com ícone; log `[hello-test] hello-test carregado` |
| loop-infinito | aparece como "failed"; log de "time budget exceeded"; jogo segue sem travar |
| sandbox-escape | `os`, `io`, `require`, `loadstring` e `_G` indisponíveis; nada alterado no jogo |
| relogio-teste | hora do jogo deslocada em uma hora, após carregar o mod |
| erro-isolado | falha após 120 frames; os demais mods seguem rodando |

## Pendências conhecidas da v0 (não bloqueiam a v0, mas precisam de registro)

1. **Log de arquivo bufferizado.** Mensagens dos mods podem não aparecer no arquivo de log até o jogo fechar. Causa provável: buffer do logger. Investigar o logger do borealis antes de depender do log para diagnóstico.
2. **Auto-abertura da ISO pelo Recomp Launcher.** Bug do launcher, não do modloader. Corrigir em fork separado, fora deste escopo.
3. **Teste de relógio in-game.** Ainda não validado pelo usuário.

## Próxima etapa (antes da v0.1)

- **API de assets:** o script ainda não lê arquivos da pasta do mod. Expor leitura restrita à pasta `assets/` do próprio mod, sem acesso a outros caminhos.
- **Validação de assets:** conferir ao carregar se os arquivos declarados existem e avisar no log/aba Mod se faltarem.
- **Botão da pasta de mods:** feito na aba Mod (`Open mods folder`). Testar em Windows com pasta contendo espaço no caminho.
- **Formato em `.zip`:** é o formato de distribuição. Na v0 o usuário extrai em `mods/`. Na v0.1, o loader lê o zip direto e carrega tudo em memória na inicialização (scripts, ícone e assets). Não há leitura de disco por frame, então o custo de desempenho fica só na inicialização.
- **Navegação e scroll da aba Mod no controle:** a lista usa o mesmo foco do resto da UI, mas ainda não testamos se o analógico/D-pad faz a lista rolar até o item focado. Testar com controle e com a roda do mouse.

## v0.1: PR 2, pontos de evento com aprovação

Depende da auditoria (`docs/modloader-hook-audit.md`):

- A2: confirmar qual variante de `Player_actor_request_main_pickup*` é o pegar do chão.
- A3: seguir `m_demo.c` até o ponto que inicia a conversa com NPC.
- A4: localizar o débito de bells numa compra.
- Contrato: o engine pergunta, o mod responde permitir ou negar. Default: permitir, sem mod inscrito.
- Decisões pendentes no mod, não no engine: ordem entre inscritos e desempate (sugestão: qualquer negação vence).

## v0.2: PR 3, primitivas para multiplayer

- A6: whitelist explícita de campos de save lidos e escritos pelo mod.
- A5: criação e remoção de atores (ator remoto).
- Transporte de rede (UDP). Protocolo, timeouts e reconciliação ficam no mod.
- Decidir se entra uma primitiva genérica de estado replicado (estilo sync tables do sm64coopdx) em vez de um hook por caso.

## Publicação

Antes de publicar:

1. Testar os cinco mods de teste com o jogo do usuário.
2. Revisar o diff da v0 contra o escopo acima.
3. Commit sem trailer de atribuição, conforme preferência global.
4. Abrir PR pequena, só com o núcleo e a aba Mod.
