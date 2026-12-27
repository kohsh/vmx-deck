# Licensing Compliance Plan: VMX Deck

**Status:** done (2026-12-25). A release dry run built and checked every artifact
on its own platform, and the macOS image's signature verifies with the notices
inside the app. The releases up to v0.6.2 still lack them.
For DL-09, both STM32 HAL headers were written afresh (the G4 one also followed
ST's template); the firmware's object files came out identical.

VMX Deck is MIT-licensed ([`LICENSE`](../../LICENSE)). A compliance audit
across VMX Deck, [Embr](https://github.com/kohsh/embr), and
[VMX](https://github.com/kohsh/vmx) confirmed **zero copyleft
(GPL/LGPL/AGPL/MPL) compatibility issues**: every direct, transitive, and
vendored library is permissive (`MIT`, `BSD-2-Clause` / `CC0`, `BSD-3-Clause`,
`ISC`, `Apache-2.0`, `Boost-1.0`, plus `Zlib` for sim-only SDL2), alongside
standard platform/toolchain runtimes.

However, auditing `tools/release/package.py`, `tools/macos/bundle_app.sh`,
`THIRD_PARTY_NOTICES.md`, and the published `v0.6.2` GitHub release archives
uncovered concrete attribution and notice-packaging gaps in shipped binaries.
Sibling plans cover
[Embr](https://github.com/kohsh/embr/blob/main/docs/agent_archive/2026-12-24_licensing_compliance_plan.md)
and
[VMX](https://github.com/kohsh/vmx/blob/main/docs/agent_archive/2026-12-24_licensing_compliance_plan.md).

## Work items

Priority: **P1** is a missing or inaccurate required notice in published binary
releases, **P2** is a transitive/in-tree notice gap or packaging fragility,
**P3** is automated enforcement in CI and release workflows.

### Phase 1 — Fix missing required notices in published binaries

| ID | Pri | Affected artifacts / files | Finding | Action |
| :-- | :-- | :-- | :-- | :-- |
| DL-01 | P1 | `vmxdeck-firmware-*-esp32*-licenses.zip`, `tools/release/package.py` | Verified in `v0.6.2`: `esp32p4-pico-licenses.zip` contains **only** `LICENSE`, `THIRD_PARTY_NOTICES.md`, and `licenses/monocypher/LICENCE.md`. Because ESP-IDF lives outside `build/<preset>/_deps/*-src`, `with_licenses()` omits ESP-IDF's Apache-2.0 `LICENSE` (required by **Apache-2.0 §4(a)**), its bundled `components/freertos/FreeRTOS-Kernel/LICENSE.md` (MIT), and its `newlib`/toolchain runtime notices. | **Done:** Extend `package.py` to locate ESP-IDF (`$IDF_PATH` or `.espidf/esp-idf`) for ESP32 firmware boards and copy `LICENSE` (`licenses/esp-idf/LICENSE`), `components/freertos/FreeRTOS-Kernel/LICENSE.md` (`licenses/freertos_kernel/LICENSE.md`), and the ESP-IDF `newlib`/toolchain license notices. |
| DL-02 | P1 | All release archives, `tools/release/package.py` | Verified in `v0.6.2`: `licenses/embr/LICENSE` is absent from every firmware, server, macOS, and Windows archive. `VmxDeckEmbr.cmake` checks Embr out into `.embr/src` rather than `build/<preset>/_deps/embr-src`, so `with_licenses()` skips it (MIT requires reproducing the copyright and permission notice text, not just a table row). | **Done:** Have `with_licenses()` always copy Embr's `LICENSE` (from `.embr/src/LICENSE` or `VMXDECK_EMBR_SOURCE_DIR`) into `licenses/embr/LICENSE`. |
| DL-03 | P1 | `VMX-Deck-*-macos.dmg`, `VMX Deck.app`, `VMX-Deck-*-windows-x64.{zip,setup.exe}`, `tools/release/package.py`, `tools/macos/bundle_app.sh`, `.github/workflows/release.yml` | Both desktop apps ship all six boards' `firmware/*.embr` (plus `client.embr`), yet `package_macos()` and `package_windows()` only run `with_licenses()` on host presets (`macos-app`, `windows-app`, `host-release`), omitting **all** firmware library licenses (FreeRTOS, STM32CubeF4/G4, CMSIS, Pico SDK, ESP-IDF, embedded `newlib`). Furthermore, `bundle_app.sh` does not copy notices into `VMX Deck.app/Contents/Resources/`, so dragging the app out of the `.dmg` to `/Applications` leaves `Licenses/` behind. | **Done:** Pass the gathered firmware `-licenses.zip` archives to the macOS and Windows packaging jobs and merge their `licenses/` trees into each desktop app's `licenses/` directory (deduplicated). On macOS, also bundle `LICENSE`, `THIRD_PARTY_NOTICES.md`, and `licenses/` inside `VMX Deck.app/Contents/Resources/Licenses/` before code signing (keeping the top-level `.dmg` `Licenses/` folder as well). |
| DL-04 | P1 | `VMX-Deck-*-windows-x64.{zip,setup.exe}`, `THIRD_PARTY_NOTICES.md`, `apps/windows/VmxDeckMixer/VmxDeckMixer.csproj` | The self-contained Windows app redistributes `.NET 10` (MIT), `Microsoft.WindowsAppSDK` (**Microsoft Software License Terms** — proprietary redistributable, *not* MIT), `H.NotifyIcon.WinUI` (MIT), and `System.Drawing.Common` (MIT). None live in `build/*/_deps/`, so none of their license texts are shipped in `licenses/`. `THIRD_PARTY_NOTICES.md` also mislabels `Windows App SDK` as `MIT` and omits `System.Drawing.Common`. | **Done:** Collect license texts for `.NET` runtime, `H.NotifyIcon.WinUI`, `System.Drawing.Common`, and `Microsoft.WindowsAppSDK` from the NuGet package cache / SDK during `package_windows()` into `licenses/` (failing if missing). Update `THIRD_PARTY_NOTICES.md` to label `Microsoft.WindowsAppSDK` as `Microsoft Software License Terms` and add `System.Drawing.Common` (MIT). |
| DL-05 | P1 | `vmxdeck-firmware-*-weact-g474-licenses.zip`, `tools/release/package.py` | Verified in `v0.6.2`: `licenses/stm32-hal-g4/License.md` is 291 bytes and contains only a hyperlink to `opensource.org/licenses/BSD-3-Clause` instead of the 3-clause BSD conditions and disclaimer required by BSD-3 §2 for binary redistributions. | **Done:** Include the full STMicroelectronics BSD 3-Clause license text (copyright, 3 clauses, disclaimer) alongside upstream's `License.md` in `licenses/stm32-hal-g4/` (and/or in a dedicated section of `THIRD_PARTY_NOTICES.md`). |
| DL-06 | P1 | `vmxdeck-firmware-*-pico2-rp2350-riscv-licenses.zip`, `tools/release/package.py` | Verified in `v0.6.2`: ARM firmware archives include `licenses/arm_gnu_toolchain/license.txt` (553 KB, covering `libgcc` + `newlib`) because ARM GCC is fetched into `_deps/`, whereas RP2350 RISC-V uses an external/system RISC-V GCC toolchain and ships no `newlib`/GCC runtime notice. | **Done:** Locate and package the RISC-V GCC / `newlib` license text (e.g. `COPYING.NEWLIB` / toolchain license file) for `pico2-rp2350-riscv-licenses.zip`. |

### Phase 2 — Transitive notices, in-tree files, and `package.py` hardening

| ID | Pri | Affected artifacts / files | Finding | Action |
| :-- | :-- | :-- | :-- | :-- |
| DL-07 | P2 | Server & desktop archives (embedded `vmxdeck_web_client.wasm`), `THIRD_PARTY_NOTICES.md`, `tools/release/package.py` | Every host binary embeds `vmxdeck_web_client.wasm`, which links Emscripten's `musl` (MIT) and LLVM `compiler-rt` (Apache-2.0 with LLVM Exception). Neither is listed in `THIRD_PARTY_NOTICES.md` or shipped in `licenses/`. | **Done:** Extract Emscripten's `LICENSE` (`musl` MIT + LLVM Apache-2.0-with-LLVM-exception notices) during web/host packaging into `licenses/emscripten/` and document it in `THIRD_PARTY_NOTICES.md`. |
| DL-08 | P2 | Server & desktop archives (`Crow`), `THIRD_PARTY_NOTICES.md`, `tools/release/package.py` | Crow bundles `include/crow/TinySHA1.hpp` (**ISC License**, `Copyright (c) 2012-22 SAURAV MOHAPATRA`, requiring the copyright and permission notice in all copies) and `include/crow/http_parser_merged.h` (from Node.js `http-parser`, MIT), which are not present in Crow's top-level `LICENSE`. | **Done:** Reproduce `TinySHA1`'s ISC notice (and attribute `http-parser`) in `THIRD_PARTY_NOTICES.md` and/or alongside `licenses/crow/LICENSE`. |
| DL-09 | P2 | `src/client/boards/stm32_common/config/stm32f4xx_hal_conf.h` | File is copied from STMicroelectronics (`Copyright (c) 2017 STMicroelectronics`, BSD 3-Clause) with only a URL to BSD-3-Clause and no full BSD-3 text in-tree. | **(Preferred)** Replace with a clean VMX-Deck-authored config header (matching `src/client/boards/stm32_common/config/stm32g4xx_hal_conf.h`), or include ST's full BSD-3-Clause text in `THIRD_PARTY_NOTICES.md`. |
| DL-10 | P2 | `tools/release/package.py` | `LICENSE_NAME` (`^(licen[cs]e\|copying)([._-].*)?$`) ignores Apache-2.0 `NOTICE` files (Apache-2.0 §4(d)); `texts[:2]` silently drops any 3rd license file; `picotool` (build-only) is missing from `NOT_SHIPPED` and unnecessarily copied into `pico2-*-licenses.zip`; and `with_licenses()` silently succeeds even if an expected dependency's license is missing. | **Done:** Broaden `LICENSE_NAME` to include `notice` files; remove the `[:2]` cap (preserving unique relative paths); add `picotool` to `NOT_SHIPPED`; and require an explicit manifest of expected license directories per target so missing licenses fail packaging immediately. |
| DL-11 | P2 | `THIRD_PARTY_NOTICES.md`, `Doxyfile`, `docs/theme/LICENSE` | `doxygen-awesome-css` (MIT, vendored in `docs/theme/`) is omitted from `THIRD_PARTY_NOTICES.md`, and `docs/theme/LICENSE` is not listed in `HTML_EXTRA_FILES` in `Doxyfile` for the published docs site. | **Done:** Add `doxygen-awesome-css` to `THIRD_PARTY_NOTICES.md` (clearly marked as docs-site only) and add `docs/theme/LICENSE` to `HTML_EXTRA_FILES` in `Doxyfile`. |

### Phase 3 — Automated compliance verification gate

| ID | Pri | Scope | Finding | Action |
| :-- | :-- | :-- | :-- | :-- |
| DL-12 | P3 | `tools/release/package.py`, `.github/workflows/release.yml`, CI tests | None of the missing-license bugs above were caught by `firmware-check` or CI, so they shipped in `v0.6.2`. | **Done:** Add a `license-check` command to `tools/release/package.py` (invoked by `release.yml` and covered by Python unit tests) that inspects every produced archive (`-licenses.zip`, server tar/zip, `VMX Deck.app/Contents/Resources/Licenses/`, `.dmg` `Licenses/`, Windows `.zip`, and installer staging directory) and fails if: (a) any required library for that artifact is absent from `licenses/`, (b) any license file is empty or a bare URL stub lacking full license text, or (c) `THIRD_PARTY_NOTICES.md` is missing a shipped dependency. |

## Implementation notes

- **Inno Setup (`apps/windows/installer/VmxDeck.iss`) needs no special-casing**
  beyond `package_windows()`: it already copies `{#SourceDir}\*` recursively
  into `{app}`, so everything `package.py` places under `licenses/` is
  automatically installed alongside the Windows app.
- **macOS signing order matters for DL-03:** `VMX Deck.app/Contents/Resources/Licenses/`
  must be populated *before* `codesign` runs in `tools/macos/bundle_app.sh`
  (or the bundle must be re-signed if modified in `package_macos()`), otherwise
  the app signature will break.
- **Coordinate DL-09 with Embr's EL-01/EL-02** so both repos treat STM32 HAL
  config headers consistently.

## Verification

- Run `package.py` across all 6 firmware boards, Linux server, macOS app/server,
  and Windows app/server, and verify `package.py license-check` passes on every
  generated artifact.
- Inspect `VMX-Deck-*-macos.dmg` to confirm `VMX Deck.app/Contents/Resources/Licenses/`
  contains host, web-client, and all 6 boards' firmware licenses, and that
  `codesign --verify --deep --strict "VMX Deck.app"` passes.
- Inspect `vmxdeck-firmware-*-esp32p4-pico-licenses.zip`,
  `esp32s3-feather-licenses.zip`, `weact-g474-licenses.zip`, and
  `pico2-rp2350-riscv-licenses.zip` to confirm every gap in Phase 1 is closed.
- Inspect Doxygen HTML output to confirm `doxygen-awesome-css`'s full MIT
  license text is included.
