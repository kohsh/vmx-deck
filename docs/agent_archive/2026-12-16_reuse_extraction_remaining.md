# Reuse Extraction: What's Left

**Status:** executed (2026-12-16); archived. Both remaining parts of the
[reuse extraction plan](2026-12-14_reuse_extraction_plan.md) are done (Embr `v1.6.0` and
`v1.7.0`, deck PR #37 and the panel simulator refactor PR). Its graphics
milestone was dropped: the deck keeps its graphics, and Embr won't have a
graphics library.

Each part is one PR in Embr, with its own release, and one PR in the deck
that pins the release and deletes the moved code. Both get a full gate,
CI green, and their docs, `testing_strategy.md`, `build_architecture.md` and
the build graph updated in the same PR. Code moves with its tests. In
Embr, every new module or class carries `@since`, and the release bumps
Embr's minor version.

## 1. Firmware release catalog (`embr::boot_update`)

**Done** (Embr `v1.6.0`, `embr::boot_update` `1.2.0`): `ReleaseCatalog` operates
on a host-agnostic release list (`ReleaseEntry` / `ReleaseAsset` /
`FirmwareRelease`, plus Embr's small JSON release list shape) with a built-in
GitHub Releases adapter (`parseGitHubReleasesJson()` / `parseGitHubReleases()`),
board filtering (`filterForBoard()`) and `SHA256SUMS` checks
(`verifyDownload()`). `AppCore` exposes it for `"vmxdeck"`, and both the macOS
and Windows apps delegate to `AppCore` and deleted their duplicated parsing,
version and checksum rules and tests.

## 2. Panel simulator extraction & 1:1 digital twin pattern (`embr::sim_panel`, `embr::boot_bench`)

**Done** (Embr `v1.7.0`: `embr::sim_panel` `1.1.0`, `embr::boot_bench` `1.1.0`):
moved `PanelLayout`, generalized multi-knob `KnobController`, `PanelCli`
(options, timed steps, text wrapping), `RenodeBridgeClient::sendCommands()`,
`BenchSidebar` (with customizable `BenchSidebarLabels`), and drop-in `BenchHost`
into Embr, and documented the 1:1 `embr::drv_*` ↔ Renode digital twin ↔ host
simulator pattern in Embr's `docs/topics/digital_twins.md`. In the deck,
`vmxdeck::client_front_panel_sim` shrank to `DeckPanelSpec` and the 1,471-line
`main.cpp` split into thin `SdlDraw`, `DeckPanelRenderer`, `DeckPanelApp`, and
`main.cpp`.

## Done

Both parts are done and this plan is archived.
