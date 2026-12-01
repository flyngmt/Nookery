# Mod loader roadmap

Current state: branch `feature/modloader`, open as a pull request against upstream `master`.
Living document.

## v0 (this PR)

Implemented:

- Discovery in `<data folder>/mods`, as folders or `.zip` packages (read once at startup).
- `mod.json` with `id`, `name`, `version`, `api_version`, `entry`, `icon`, `description`.
- One sandboxed Luau thread per mod. Errors disable only the failing mod.
- 50 ms budget per script call (VM interrupt). Exceeding it disables the mod.
- API v1: `acgc.log`, `acgc.on_frame`, `acgc.set_clock_offset_ms`.
- Frame hook in `game_main` (`pc_mods_frame`).
- Clock hook (A1) in `lbRTC_GetHardTime`, zero offset by default.
- Mod tab next to Gameplay: name, version, state, icon, and description, with an
  "Open mods folder" button.
- Example mods in `mods-examples/`: `hello-test`, `clock-test`, `sandbox-escape`,
  `infinite-loop`, `isolated-error`.

Removed from v0 because they were test-only: `set_wallet`, `get_wallet`, `set_ui_string`.

### Expected results (manual validation)

See the table in `README.md`.

### Known issues

1. **Log file buffering.** Mod log lines may only reach the log file when the game closes.
   Check the borealis logger before relying on the file for diagnostics.
2. **Recomp Launcher auto-open.** A launcher issue, not a loader issue. Separate fork.
3. **Scroll and controller navigation in the Mod tab.** Mouse wheel scrolling works. Controller
   focus scrolling is not verified yet.

## Next step (before v0.1)

- **Asset API.** Scripts cannot read files from the mod yet. Expose read access restricted to
  the mod's own `assets/` folder, with everything loaded in memory at startup (no per-frame
  disk reads).
- **Asset validation.** On load, check that declared files exist and report missing ones in the
  log and in the Mod tab.

## v0.1: PR 2, event points with approval

Depends on `hook_audit.md`:

- A2: confirm which `Player_actor_request_main_pickup*` variant is pickup from the ground.
- A3: follow `m_demo.c` to the point that starts an NPC conversation.
- A4: locate the bell debit in a purchase.
- Contract: the engine asks, the mod answers allow or deny. Default: allow with no mod subscribed.
- Decisions left to the mod layer: order between subscribers, and conflict resolution
  (suggestion: any denial wins).

## v0.2: PR 3, multiplayer primitives

- A6: explicit whitelist of save fields that mods can read and write.
- A5: actor creation and removal (remote actors).
- Network transport (UDP). Protocol, timeouts, and reconciliation live in the mod.
- Decide whether a generic replicated-state primitive (similar to sm64coopdx sync tables) is
  better than one hook per case.
