# Mod loader

The Nookery mod loader runs Luau scripts from a `mods/` folder inside the data folder. It is
the PC port's extension point. The loader only exposes generic hooks and functions. Game rules
belong to mods.

## Where mods live

Mods are read from `<data folder>/mods` when the game starts. Each entry can be:

- a folder with the mod files, or
- a `.zip` package (the mod is at the root of the zip, or inside one top-level folder).

Zip packages are read once at startup and kept in memory. Icons are extracted to a cache
folder, because the UI loads images from files. Changes take effect after restarting the game.
The Mod tab in Settings has an "Open mods folder" button.

## Mod format

Each mod needs a `mod.json` file:

```json
{
  "id": "clock-test",
  "name": "Clock Test",
  "version": "0.1.0",
  "api_version": 1,
  "entry": "main.luau",
  "icon": "icon.png",
  "description": "Shifts the game clock back one hour on load."
}
```

| Field         | Required | Notes                                                       |
|---------------|----------|-------------------------------------------------------------|
| `id`          | yes      | Unique. A second mod with the same id is skipped.           |
| `name`        | no       | Display name. Defaults to `id`.                             |
| `version`     | no       | Shown in the Mod tab.                                       |
| `api_version` | yes      | Must match the host API version (currently `1`).            |
| `entry`       | no       | Entry script. Defaults to `main.luau`.                      |
| `icon`        | no       | PNG shown in the Mod tab. Missing files are reported.       |
| `description` | no       | Shown in the Mod tab.                                       |

## Script API (version 1)

| Function                          | Purpose                                                       |
|-----------------------------------|---------------------------------------------------------------|
| `acgc.log(message)`               | Writes a line to the log, prefixed with the mod id.           |
| `acgc.on_frame(callback)`         | Calls `callback(frame)` once per game frame.                  |
| `acgc.set_clock_offset_ms(ms)`    | Shifts the game clock by `ms` milliseconds (zero by default). |

Each mod runs in its own Luau thread with a sandboxed global table. Mods cannot change each
other's globals.

## Limits and failures

- Each script call has a 50 ms budget. A call that exceeds it disables that mod instead of
  freezing the game.
- A compile or runtime error disables only the mod that failed. The Mod tab shows it as
  `failed`, and the log has the reason.
- Zip packages are rejected when they use zip64, unsupported compression, unsafe paths
  (`..`), or entries larger than 16 MB (64 MB in total).

## Testing with the examples

`mods-examples/` contains five mods used for manual testing. They are not copied automatically.
Copy the folders you want into `<data folder>/mods`.

| Mod              | Expected result                                                        |
|------------------|------------------------------------------------------------------------|
| `hello-test`     | `loaded`; the log has `hello-test loaded`.                             |
| `clock-test`     | `loaded`; the in-game clock is one hour behind the system clock.       |
| `sandbox-escape` | `loaded`; `os`, `io`, `require`, `loadstring`, `_G` are nil in the log. |
| `infinite-loop`  | `failed` early on; the log says `time budget exceeded`.                |
| `isolated-error` | `failed` at frame 120; the other mods keep running.                    |

## Design rules

- The loader contains no game rules. Queues, authority, and multiplayer protocols live in mods.
- Hooks in the game code should be small. They ask the loader and do nothing when no mod
  responds.
- Future event hooks ask a mod for permission (allow or deny). With no mod subscribed, the
  answer is allow, so the game behaves as before.

See `hook_audit.md` for the list of candidate hook points and `roadmap.md` for planned work.
