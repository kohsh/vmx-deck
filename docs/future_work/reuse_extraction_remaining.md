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

Formerly milestone 6.

The apps find firmware on GitHub Releases with the same rules written
twice, in `apps/macos/Sources/VmxDeckKit/FirmwareReleases.swift` and
`apps/windows/VmxDeckKit/FirmwareReleases.cs`, each with its own tests:

- the asset name `<product>-firmware-<version>-<board>.embr`
- `SHA256SUMS`, to check a download
- skipping drafts and prereleases
- version order

The rules move into C++ as `ReleaseCatalog` in `embr::boot_update`: parse a
release list, pick the assets for a board, and check a download against
`SHA256SUMS`. The deck supplies its product name and board tags
(`host_service/BoardCatalog`).

In the deck, in this order:

1. `AppCore` exposes the catalog.
2. The macOS app and the Windows app use it, keep only the download, and
   delete their copies of the rules and those rules' tests.

**Open decision:** whether `ReleaseCatalog` assumes GitHub Releases, or
takes any release list in a small JSON shape that a GitHub adapter
produces.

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
