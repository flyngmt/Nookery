# Mod loader: hook point audit

Working document. It separates what belongs to the **loader** (C, Nookery) from what belongs to
the **mod** (Luau). The loader only exposes generic mechanisms. Multiplayer rules, host
authority, timestamps, and networking always live in mods.

Status legend: **confirmed** (function identified), **candidate** (likely point, flow not yet
verified), **pending** (not located), **implemented**.

## Part A: loader hook points

| #   | Point                    | Status      | Location                                                                 | Notes |
|-----|--------------------------|-------------|--------------------------------------------------------------------------|-------|
| A1  | Clock offset             | implemented | `src/lb_rtc.c`, `lbRTC_GetHardTime()` calls `pc_mods_adjust_clock()`    | Single source of game time. Zero offset by default, so no effect without mods. |
| A2  | Request to pick up item  | candidate   | `src/game/m_player.c`: `Player_actor_request_main_pickup`, `..._pickup_jump`, `..._pickup_furniture` | Three variants. Need to confirm which one is pickup from the ground. All are `static`. |
| A3  | Start conversation (NPC) | candidate   | `src/game/m_camera2.c`, `Camera2_request_main_talk()`; request dispatch in `src/game/m_demo.c` | The camera is the visual part. The decision point is probably the dispatch in `m_demo.c`. |
| A4  | Shop purchase            | pending     | Bell debit not located. `mSP_get_sell_price` in `m_shop.c` handles selling. `mPr_GivePossessionBells` only adds. | The debit point of a purchase is still unknown. |
| A5  | Actor create and remove  | pending     | Not located                                                              | Needed for remote actors. |
| A6  | Save field read and write | pending (design) | Structures in `include/m_common_data.h` (`Save_Get`, `Common_Get`)  | Needs an explicit whitelist of allowed fields. This is an API, not a hook. |

### Notes on A2 and A3

- A2 and A3 are in `static` functions or in the camera. The hook can live inside the game file,
  but the diff must stay minimal: one call that asks the loader and, if denied, returns early.
- Confirming A2 and A3 means following the flow to the function that actually changes state
  (item removed from the ground, conversation started).

## Part B: mod responsibilities (not in the loader)

These live in Luau and must not appear in the Nookery diff:

- Who has authority over each transaction (the host).
- Timestamp tie-break for contested items.
- NPC conversation queue and the "one speaker at a time" rule.
- Accepting or denying purchases, with host confirmation.
- Network protocol, timeouts, and save reconciliation.
- Choosing the clock offset from the host's time.

## Permission contract for event hooks

- A hook only **asks**: "is this action about to happen, does the mod allow it?" Example: "a
  conversation with NPC X is about to start".
- The mod answers **allow** or **deny**. With no mod subscribed, the answer is allow, and the
  code path is the same as before.
- The engine has no game rules. Queues, priorities, and "one NPC at a time" live in the mod.
- Each hook passes only the context it needs (event type, ids, player), nothing more.

## Mods as libraries

- A mod can expose a queue (or another base rule) as a library and declare a dependency on it.
- Other mods extend the same behavior through the library's API instead of reimplementing it.
- Open decisions, left to the mod layer: execution order between subscribers, and how
  conflicts are resolved when one denies and another allows. Suggestion: any denial wins.

## PR split

### PR 1: loader core (this PR)

- Discovery in `mods/`, folders and zip packages, with `mod.json`.
- Sandboxed Luau per mod, with isolated errors and a per-call time budget.
- Minimal API: `acgc.log`, `acgc.on_frame`, `acgc.set_clock_offset_ms`.
- Mod tab in Settings, listing name, version, state, and description.
- Frame hook in `game_main` and clock hook (A1).

### PR 2: event points with approval

- Hooks A2 (pickup) and A3 (conversation), once confirmed.
- Hook A4 (purchase), once located.
- Contract: the script receives the event and answers allow or deny.

### PR 3: multiplayer primitives

- Save whitelist (A6).
- Remote actors (A5).
- UDP transport.

## Next audit steps

1. Confirm which `Player_actor_request_main_pickup*` variant is pickup from the ground (A2).
2. Follow `m_demo.c` to the point that starts a conversation (A3).
3. Locate the bell debit in a purchase (A4).
4. Locate actor creation (A5).
