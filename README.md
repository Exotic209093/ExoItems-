# ExoItems+

ArkApi plugin for ARK: Survival Evolved that remakes the practical item-management parts of the old Items+ style feature set under a new, cleaner codebase.

## First-pass runtime features

- Exact blueprint-path rule matching after normalization.
- Effective carry-weight scaling via `UPrimalInventoryComponent.GetItemWeightMultiplier`.
- Blueprint craft limits that can be set globally or per item, with quality-specific overrides.
- Blocking item additions, blueprint additions, item use, engram unlocks, and ARK tribute uploads from JSON rules.
- SteamID-backed permission groups with per-feature bypass groups and per-rule bypass opt-outs.
- MySQL-backed cluster item uploads for rules marked with `tribute_upload = "deny"`.
- Tribute-terminal-triggered `/upload` prompting and manual `/download` retrieval on another server.
- ODBC-backed persistence of serialized `FItemNetInfo` payloads, including quality/durability/stat data.
- Console and RCON commands:
  - `ExoItems.Reload`
  - `ExoItems.Validate`
  - `ExoItems.List [filter] [page]`
  - `ExoItems.Resolve <blueprint>`
  - `ExoItems.Explain <blueprint> [steamid]`
  - `ExoItems.Groups <steamid>`
  - `ExoItems.PendingUploads <steamid>`

## Cluster uploads

- Enable `mysql.enabled` and `cluster_uploads.enabled` together.
- Install a MySQL ODBC driver on the game server. The default config expects `MySQL ODBC 8.0 Unicode Driver`.
- Mark items that should route through the plugin with `tribute_upload = "deny"`.
- When a player tries to move one of those items into a tribute inventory, `ExoItems` blocks the vanilla upload and opens a timed `/upload` window.
- `/upload` removes the matching items from the player inventory, serializes them, and stores them in MySQL.
- `/download` restores queued items into the player inventory. By default this is blocked on the same `server_id` they were uploaded from.

This first MySQL pass is deliberately pragmatic:

- Chat commands are registered as `/upload` and `/download`.
- Delivery is manual; there is no delayed auto-download yet.
- The codec preserves the practical `FItemNetInfo` fields used by normal items, but this is not yet a full crash-dupe-protected cluster system.

## Planned next layers

- Death inventory recovery.
- Overflow protection and more transfer automation.
- Shoulder pet transfer handling.
- Per-map import/export rules and delayed delivery.

## Current config notes

- Use `default_weight_multiplier` and `weight_multiplier` for weight behavior.
- Deprecated aliases `default_weight_scale` and `weight_scale` are still accepted for compatibility, but the runtime treats the value as a multiplier, not a percentage.
- Blueprint craft limits are initialized non-destructively:
  existing blueprints with a positive remaining count keep that count, and runtime state is bounded so long-lived servers do not accumulate unlimited cache entries.
- Permission groups are local to this plugin for now and are keyed by SteamID64 values in `permissions.groups`.
- `cluster_uploads.server_id` must be unique per map/server in your cluster.
- `cluster_uploads.enabled` requires `mysql.enabled`.

## Project layout

- `ExoItems.vcxproj`: Visual Studio project.
- `ArkApi.props`: ArkApi include/library path configuration.
- `ArkApi/Plugins/ExoItems/config.json`: deployed config file.
- `ArkApi/Plugins/ExoItems/config.example.jsonc`: commented reference config.
- `ArkApi/Plugins/ExoItems/PluginInfo.json`: ArkApi plugin metadata.

## Build notes

1. Open `ExoItems.vcxproj` in Visual Studio 2022.
2. If your ArkApi SDK is not at the default path in `ArkApi.props`, update `ArkApiRoot` or set `ARKAPI_ROOT`.
3. Build `Release|x64`.
4. The DLL output goes directly to `ArkApi/Plugins/ExoItems`.
