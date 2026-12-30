# Releasing

Releases are built, packaged and published by the
[Release workflow](../../.github/workflows/release.yml), which runs only when
started by hand. Nothing is released on a push.

## Making a Release

1. Set the version in `project()` in [`CMakeLists.txt`](../../CMakeLists.txt).
   Everything takes its version from there: the macOS bundle, the Windows app
   and installer, `server --version` and the asset names.
2. Add the version's section to [`CHANGELOG.md`](../../CHANGELOG.md):

   ```sh
   python3 tools/release/changelog.py add 0.5.0
   ```

   It drafts the section from the commit subjects since the last tag: `feat`
   under Added, `fix` under Fixed, `perf` under Changed, and any commit marked
   `!` under Breaking. Other types (`docs`, `ci`, `test`, `build`, `chore`,
   `refactor`) are left out. Edit the draft so a user can follow it, then
   merge it to `main` with the version bump. The Release workflow refuses a
   draft or publish run whose version has no section.
3. Run the workflow on `main`, from Actions > Release > Run workflow, or:

   ```sh
   gh workflow run release.yml -f mode=dry-run   # build and package only
   gh workflow run release.yml -f mode=draft     # and a draft release to review
   gh workflow run release.yml -f mode=publish   # and publish it
   ```

   A dry run uploads every asset to the run (`vmxdeck-<version>-dry-run`) and
   creates nothing. A draft or publish run also tags the commit
   `v<version>`, attests each file's build provenance and creates the release.
   It refuses a version whose tag already exists.

### The Bootloader's Version

The bootloader has a version of its own, `VMXDECK_BL_VERSION_*` in
[`src/bootloader/firmware/CMakeLists.txt`](../../src/bootloader/firmware/CMakeLists.txt),
one for every board. A deck keeps the bootloader it was installed with, and
shows its version (the apps' Devices settings, the bootloader's screen), so the
version is how to tell which one a deck has. When a release's bootloader is
not the last release's, its version goes up once in that release, by the
biggest change in it:

| Bump | When |
| :-- | :-- |
| patch (0.1.0 to 0.1.1) | It fixes something; what the apps and packages see stays the same |
| minor (0.1.x to 0.2.0) | It adds something the apps or packages can use, and works with what came before: a capability bit, a command, a board |
| major (0.x to 1.0.0) | It breaks the contract: the info block, the update protocol, the flash map, the packages it accepts |

An update of Embr counts when it changes the bootloader's image. CI compares
the bootloader each Linux firmware build makes with the one in the last
release's full image
([`tools/firmware/check_bootloader_version.py`](../../tools/firmware/check_bootloader_version.py)):
other bytes need a higher version. An image that differs but behaves exactly as
before (a toolchain that only moves code) keeps the version when its line is in
[`src/bootloader/firmware/same_behaviour.txt`](../../src/bootloader/firmware/same_behaviour.txt);
the check prints the line. Clear that file when the version changes.

Before 0.1.1 this rule didn't exist: every release from 0.5.0 to 0.8.3 has a
bootloader that says 0.1.0, and they differ. A deck whose bootloader says 0.1.0
may well have every fix up to 0.8.3.

## What a Release Contains

| Asset | Made from | Packaging |
| :-- | :-- | :-- |
| `VMX-Deck-<v>-macos.dmg` | `macos-app` preset | Disk image: the app (with `Contents/Resources/Licenses/`), an Applications link, top-level `Licenses/` |
| `VMX-Deck-<v>-windows-x64-setup.exe` | `windows-app` preset | [Inno Setup](../../apps/windows/installer/VmxDeck.iss), per-user, no admin rights |
| `VMX-Deck-<v>-windows-x64.zip` | `windows-app` preset | The same app, portable |
| `vmxdeck-server-<v>-<platform>.{zip,tar.gz}` | `host-release` preset | `server` and licenses (macOS arm64, Windows x64, Linux x64). The Linux one is built on Ubuntu 22.04, and packaging refuses one that needs a newer glibc |
| `vmxdeck-firmware-<v>-<tag>.elf` | the board's release preset | The app, linked in the bootloader's slot: for its symbols (debuggers, crash addresses), not for flashing; plus a licenses archive (`-<tag>-licenses.zip`) |
| `vmxdeck-firmware-<v>-<tag>.embr` | the same, with `EMBR_BOOT_TOOL` | The deck's image as an update package, signed with the release key (see Signing, below); both apps carry every board's in their `firmware/` folder, and the Black Pill's also as `client.embr`, and offer them to older decks |
| `vmxdeck-firmware-<v>-<tag>-full.hex` / `.uf2` / `.bin` | the same, and the bootloader | The bootloader with that package installed in its slot (built via `tools/firmware/full_image.py` / Embr's `embr.boot.full_image`), for the one-time install: Intel HEX over SWD on STM32, UF2 over BOOTSEL on RP2350, a whole-flash image for esptool on ESP32 (`tools/firmware/install_bootloader.py` / `embr.boot.install_bootloader`; [Hardware](hardware.md#flashing)) |
| `vmxdeck-<v>.spdx.json` | the `licenses/components.json` in each package | The software bill of materials (SPDX 2.3): every download with its checksum, and each library in it with its version, commit and licence |
| `SHA256SUMS` | | Checksums of everything above |

The firmware assets come once per deck board, `<tag>` being its release tag:
`blackpill-f411`, `weact-g474`, `pico2-rp2350-arm`, `pico2-rp2350-riscv`,
`esp32p4-pico` and `esp32s3-feather` ([Hardware](hardware.md#boards)). The
workflow's `firmware` job builds and packages each board in its own matrix
job (`package.py firmware --board <board>`), and `firmware-gather` collects
them into one artifact, after checking every board's assets are there and
each `.embr` names its own board (`package.py firmware-check`). The macOS and
Windows jobs bundle every board's `.embr` from it (`$VMXDECK_FIRMWARE_DIR`;
packaging refuses a missing or mismatched one), and the apps pick a deck's
package by the board ID it reports. The apps' **Other Versions** list picks
a deck's downloads from a release by the same tag.

[`tools/release/package.py`](../../tools/release/package.py) does the
packaging; it runs locally too (`python3 tools/release/package.py macos`
after building the presets the table names). The Windows packages carry the
Visual C++ runtime DLLs beside the executables, so users need not install it.
Every host build embeds the web mixer's .wasm, which a `web` job builds once
with Emscripten and hands to the others; packaging refuses a host build
without it, since its web mixer would only say how to add it.
Every package carries [`LICENSE`](../../LICENSE),
[`THIRD_PARTY_NOTICES.md`](../../THIRD_PARTY_NOTICES.md) and the license
text of each library it ships (including host dependencies, Emscripten's
embedded web client notices, Windows NuGet/.NET packages, and—for desktop
apps—all six firmware boards merged from the firmware `-licenses.zip`
archives). On macOS, `tools/macos/bundle_app.sh` places those notices inside
`VMX Deck.app/Contents/Resources/Licenses/` before code signing as well as at
the disk image's top-level `Licenses/` folder.

### License Compliance Check

`tools/release/package.py license-check` verifies finished release artifacts
against the single manifest table in `package.py`:

```sh
python3 tools/release/package.py license-check dist/vmxdeck-firmware-*.zip dist/vmxdeck-server-* dist/VMX-Deck-*
python3 tools/release/package.py license-check --kind macos path/to/unpacked-dir
python3 tools/release/package.py license-check --kind firmware --board esp32p4_pico path/to/dir
```

It infers the artifact kind from published filenames (or takes `--kind` and
`--board` for an unpacked directory) and exits `1` (listing one line per
problem naming the artifact and library) if any required library is missing
from `licenses/`, any file is empty or only a URL stub lacking full license
text, any bundled sub-component notice (`Crow` `TinySHA1` / `http-parser`,
`Emscripten` `musl` / `compiler-rt`) is missing, a shipped library is absent
from `THIRD_PARTY_NOTICES.md`, or `VMX Deck.app/Contents/Resources/Licenses/`
is missing in a macOS disk image. The Release workflow runs `license-check` on
every artifact before anything is published or uploaded, including dry runs.

The Windows app ships packages that others bring along. .NET lists them all in
`VmxDeckMixer.deps.json`, so packaging collects each one's licence into
`licenses/nuget/<package>/` from that list, and `license-check` compares the
finished archive with it.

### Software Bill of Materials

While packaging, [`components.py`](../../tools/release/components.py) records the
version and commit of every library, read from the sources that were built, in
`licenses/components.json`. The Release workflow then runs

```sh
python3 tools/release/package.py sbom --out dist
```

which checks the records against the same table as the licence check and writes
one SPDX document for all downloads. The apps contain the six boards' firmware,
so the document says that too. It refuses a download without a record, a
library nobody recorded, and one without a version.

The release notes are the version's
[`CHANGELOG.md`](../../CHANGELOG.md) section, followed by
[`tools/release/release_notes.md`](../../tools/release/release_notes.md)
(downloads and first-launch steps).

Anyone can check a file came from this workflow:

```sh
gh attestation verify VMX-Deck-0.5.3-macos.dmg -R kohsh/vmx-deck
```

## App Icon

The icon is drawn in [`assets/icon/app_icon.svg`](../../assets/icon/app_icon.svg)
(with a tight-cropped [`docs/logo.svg`](../logo.svg) for the README and Doxygen
site header) and a simplified [`app_icon_small.svg`](../../assets/icon/app_icon_small.svg)
for 16 to 32 px. After editing either, render every format and commit them:

```sh
python3 tools/icons/render_icons.py   # needs rsvg-convert (brew install librsvg)
```

It writes the macOS `AppIcon.icns`, the Windows `AppIcon.ico` (the
executable, installer and settings window), `docs/app_icon.png` for the
README, and the web mixer's favicon.

## Signing

Releases are unsigned for now, and the release notes tell users how to open
them. The workflow's signing steps are written and switch on when their
repository secrets exist (Settings > Secrets and variables > Actions).

### macOS: Developer ID and Notarization

Needs the Apple Developer Program. Then:

| Secret | Value |
| :-- | :-- |
| `MACOS_CERTIFICATE_P12` | The Developer ID Application certificate and key, exported as .p12, base64-encoded |
| `MACOS_CERTIFICATE_PASSWORD` | The .p12's password |
| `MACOS_SIGN_IDENTITY` | The identity's name: `Developer ID Application: <name> (<team id>)` |
| `APPLE_API_KEY_P8` | An App Store Connect API key (.p8 contents), for `notarytool` |
| `APPLE_API_KEY_ID`, `APPLE_API_ISSUER_ID` | That key's ID and issuer |

With the certificate, `bundle_app.sh` signs for the hardened runtime with
[`VmxDeck.entitlements`](../../apps/macos/Resources/VmxDeck.entitlements),
and the server is signed too. With the API key as well, the disk image and
server archive are notarized and the disk image is stapled. Check the audio
permission prompt on a clean Mac with the first signed build: the hardened
runtime may need entitlements beyond audio input.

### Windows: Azure Artifact Signing

Needs an Azure Artifact Signing (formerly Trusted Signing) account and
certificate profile, and an app registration allowed to sign with it:

| Secret | Value |
| :-- | :-- |
| `AZURE_TENANT_ID`, `AZURE_CLIENT_ID`, `AZURE_CLIENT_SECRET` | The app registration |
| `AZURE_SIGNING_ENDPOINT` | The account's region endpoint, e.g. `https://eus.codesigning.azure.net/` |
| `AZURE_SIGNING_ACCOUNT` | The signing account's name |
| `AZURE_CERTIFICATE_PROFILE` | The certificate profile's name |

The app's executable and DLLs and `server.exe` are signed before packaging,
and the installer after.

Once both platforms are signed, remove "Unsigned builds" from
`tools/release/release_notes.md`.

### Deck Firmware: the Release Key

The deck's bootloader checks an Ed25519 signature on every update package
against the keys it holds, by key ID:

| Key ID | Key | Signs |
| :-- | :-- | :-- |
| 0 | The test key: its seed is in the repo (`tests/bootloader/keys/`) | Development builds, the Renode suites, anyone's own firmware |
| 1 | The release key: only its public half is in the repo (`src/bootloader/include/vmxdeck/bootloader/bl_keys.h`) | Release packages |

Release bootloaders keep trusting the test key, so anyone can build firmware
for their own deck; installing it still needs the deck's button. What the
release key adds is that a package signed with it came from this workflow.

| Secret | Value |
| :-- | :-- |
| `VMXDECK_FIRMWARE_SIGNING_KEY` | The release key's seed (64 hex digits, as `embr_boot_tool keygen` writes it) |

The Firmware job builds `embr_boot_tool`, writes the seed to a file only for
its own build, signs `client.embr` as key ID 1, and deletes the file. The
workflow runs only by hand, never for a pull request. Without the secret it
signs with the test key and warns.

The seed was made offline with `embr_boot_tool keygen --out <file>`. Keep it
out of the repository, with a backup somewhere safe: a lost seed means a new
key, which only new bootloaders trust. `embr_boot_tool pubkey --key <file>`
prints the public half the bootloader holds.

**Rotating the key.** The bootloader holds two keys (`EMBR_BOOT_MAX_KEYS`),
both in use, and it doesn't update itself. So a new key goes into the
bootloader first (key ID 2 replacing 1, its public half in `bl_keys.h`), reaches
decks through the bootloader install path, and only after that does the
workflow sign with it. Until then, packages signed with the new key are
refused by decks with the old bootloader, and the test key still works on
every deck. A leaked release key is the same exercise, done sooner.
