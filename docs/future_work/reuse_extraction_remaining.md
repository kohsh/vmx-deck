# Reuse Extraction: What's Left

**Status:** proposed; each part waits for a go-ahead. Two parts remain of
the [reuse extraction plan](../agent_archive/reuse_extraction_plan.md),
whose milestones 1 to 4 are done (VMX 0.4.0 and 0.5.0, Embr 1.4.0 and
1.5.0). Its graphics milestone was dropped: the deck keeps its graphics,
and Embr won't have a graphics library.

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

## 2. Panel simulator review (`embr::sim_panel`)

Formerly milestone 7.

`client_front_panel_sim` (about 2,800 lines) already runs on
`embr::sim_panel`. Review which of its window, layout and knob code is
generic, and move that into `embr::sim_panel`. The deck keeps its panel art
and the USB sidebar. The review may find little worth moving; if so, record
that here and close the part without a release.

## Done

When both parts are done, move this file to
[`../agent_archive/`](../agent_archive/) and add a row there.
