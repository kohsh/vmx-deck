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

## What a Release Contains

| Asset | Made from | Packaging |
| :-- | :-- | :-- |
| `VMX-Deck-<v>-macos.dmg` | `macos-app` preset | Disk image: the app, an Applications link, licenses |
| `VMX-Deck-<v>-windows-x64-setup.exe` | `windows-app` preset | [Inno Setup](../../apps/windows/installer/VmxDeck.iss), per-user, no admin rights |
| `VMX-Deck-<v>-windows-x64.zip` | `windows-app` preset | The same app, portable |
| `vmxdeck-server-<v>-<platform>.{zip,tar.gz}` | `host-release` preset | `server` and licenses (macOS arm64, Windows x64, Linux x64) |
| `vmxdeck-firmware-<v>-blackpill-f411.{elf,bin,hex}` | `firmware-release` preset | As built, plus a licenses archive |
| `SHA256SUMS` | | Checksums of everything above |

[`tools/release/package.py`](../../tools/release/package.py) does the
packaging; it runs locally too (`python3 tools/release/package.py macos`
after building the presets the table names). The Windows packages carry the
Visual C++ runtime DLLs beside the executables, so users need not install it.
Every host build embeds the web mixer's .wasm, which a `web` job builds once
with Emscripten and hands to the others; packaging refuses a host build
without it, since its web mixer would only say how to add it.
Every package carries [`LICENSE`](../../LICENSE),
[`THIRD_PARTY_NOTICES.md`](../../THIRD_PARTY_NOTICES.md) and the license
text of each library it links. The release notes are the version's
[`CHANGELOG.md`](../../CHANGELOG.md) section, followed by
[`tools/release/release_notes.md`](../../tools/release/release_notes.md)
(downloads and first-launch steps).

Anyone can check a file came from this workflow:

```sh
gh attestation verify VMX-Deck-0.1.0-macos.dmg -R kohsh/vmx-deck
```

## App Icon

The icon is drawn in [`assets/icon/app_icon.svg`](../../assets/icon/app_icon.svg),
with a simplified [`app_icon_small.svg`](../../assets/icon/app_icon_small.svg)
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
