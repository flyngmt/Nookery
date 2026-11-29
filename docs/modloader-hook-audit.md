# Auditoria de pontos de hook para o modloader

Documento de trabalho. Separa o que é responsabilidade do **modloader** (Nookery, C) e o que é
responsabilidade do **mod** (Luau). O modloader só expõe mecanismos genéricos. Regras de
multiplayer, autoridade do host, timestamps e rede ficam sempre no mod.

Legenda de status: **confirmado** (função identificada), **candidato** (ponto provável, falta
confirmar o fluxo), **pendente** (não localizado) e **implementado**.

---

## Parte A: pontos de hook do modloader

Mecanismos genéricos. Cada um só avisa o script e, quando faz sentido, pergunta se pode continuar.

| # | Ponto | Status | Local no código | Observação |
|---|---|---|---|---|
| A1 | Deslocamento do relógio | implementado | `src/lb_rtc.c`, `lbRTC_GetHardTime()` → `pc_mods_adjust_clock()` | Fonte única do tempo do jogo. Padrão zero, sem efeito se o mod não usar. |
| A2 | Pedido de pegar item | candidato | `src/game/m_player.c:71-76`: `Player_actor_request_main_pickup`, `..._pickup_jump`, `..._pickup_furniture` | São três variantes. Falta confirmar qual é o pegar do chão. Todas são `static`, então o hook fica dentro do próprio arquivo. |
| A3 | Início de conversa com NPC | candidato | `src/game/m_camera2.c:1026`, `Camera2_request_main_talk()`; despacho de pedidos em `src/game/m_demo.c:816-887` | A câmera é a parte visual. O ponto de decisão provavelmente é o despacho em `m_demo.c`. Falta confirmar. |
| A4 | Compra na loja | pendente | Débito de bells não localizado. `src/game/m_shop.c:2059` (`mSP_get_sell_price`) trata venda. `mPr_GivePossessionBells` só adiciona. | Ainda sem o ponto de débito da compra. |
| A5 | Criação e remoção de atores | pendente | Não localizado | Necessário para ator remoto. |
| A6 | Leitura e escrita de campos de save | pendente (desenho) | Estruturas em `include/m_common_data.h` (`Save_Get`, `Common_Get`) | Precisa de uma lista explícita de campos permitidos. Não é um hook, é uma API. |

### Observações sobre A2 e A3

- A2 e A3 estão em funções `static` ou em câmera. O hook pode ficar dentro do arquivo do jogo, mas
  o diff deve ser mínimo: uma chamada que consulta o loader e, se negado, retorna cedo.
- Confirmar A2 e A3 exige seguir o fluxo até a função que de fato altera o estado (item retirado do
  chão, conversa iniciada). Isso fica para a próxima rodada da auditoria.

---

## Parte B: responsabilidade do mod (não entra no modloader)

Fica em Luau e não deve aparecer no diff do Nookery:

- Quem tem autoridade sobre cada transação (o host).
- Regra de desempate por timestamp para itens disputados.
- Fila de conversas com NPC e a regra de "só um fala por vez".
- Aceitar ou negar compras, com confirmação do host.
- Protocolo de rede, timeouts, reconciliação de save.
- Escolha do deslocamento do relógio a partir da hora do host.

---

## Sugestão de divisão em PRs

Objetivo: cada PR pequena o bastante para revisão.

### PR 1: núcleo do modloader (candidata a entrar primeiro)

- Descoberta de mods em `mods/`, `mod.json` com `id`, `name`, `version`, `api_version`, `entry`, `icon`.
- Sandbox Luau por mod, com globais isoladas.
- Isolamento de erro (mod com erro é desativado) e limite de tempo por chamada.
- API mínima: `acgc.log`, `acgc.on_frame`.
- Aba "Mod" nas configurações, listando nome, versão e status.
- Hook de frame em `game_main` e deslocamento do relógio (A1), que são pequenos e isolados.

Removido da PR 1: `set_wallet`, `get_wallet` e `set_ui_string`. Eram de teste. Só entram se houver
um caso de uso real e documentado.

### PR 2: pontos de evento com aprovação

- Hooks A2 (pegar item) e A3 (conversa), depois de confirmados.
- Hook A4 (compra), depois de localizado.

#### Contrato do hook de permissão

- O hook só **pergunta**: "esta ação vai acontecer, o mod permite?". Ex.: "uma conversa com o NPC X vai começar".
- O mod responde **permitir** ou **negar**. Sem mod inscrito, a resposta padrão é permitir, e o caminho de código é o mesmo de antes.
- O engine não conhece regra de jogo. Fila, prioridade e "um NPC por vez" ficam no mod.
- Cada hook passa só o contexto necessário (tipo do evento, ids, jogador), nada mais.

#### Mods como biblioteca

- Um mod pode expor uma fila (ou outra regra base) como biblioteca e declarar dependência nela.
- Outros mods estendem o mesmo comportamento pela API da biblioteca, em vez de cada um reimplementar a fila.
- Pendente de decisão no mod: ordem de execução entre inscritos (prioridade) e o que acontece quando dois negam ou um nega e outro permite (sugestão: qualquer negação vence).

### PR 3: primitivas para o multiplayer

- Whitelist de save (A6).
- Ator remoto (A5).
- Transporte UDP.

---

## Próximos passos da auditoria

1. Confirmar qual variante de `Player_actor_request_main_pickup*` é o pegar do chão (A2).
2. Seguir o fluxo de `m_demo.c` até o ponto que inicia a conversa (A3).
3. Localizar o débito de bells numa compra (A4).
4. Localizar a criação de atores (A5).
