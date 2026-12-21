# App Core

**Component** (C++20, host). `AppCore`: the shared mixer, the apps' observer and the `ClientHost` behind
one handle the native apps bind to, with no exceptions, plain values and a C
wake callback. It also owns the paired devices
(Embr's [pairing store](https://github.com/kohsh/embr/blob/main/src/link/pairing/README.md)): `beginPairing()` gives the code,
link and QR code the apps' **Add Device** sheet shows, and
`pairedClients()` and `revokePairedClient()` back their **Paired Devices**
list. The host key for the encrypted channel is kept as `host-key.txt` beside
the pairing file (`hostKeyFingerprint()`). Given a file in `AppCore::create()`,
the mixer remembers each app's volume in it and sets it again when the app
next plays (VMX's volume memory; only macOS needs it, as Windows remembers app
volumes itself).
`setFirmwareDirectory()` takes the directory of bundled firmware packages
(one `.embr` per supported board, looked up by board ID via
`bundledFirmwareForBoard()`; `setFirmwarePackage()` takes a single package);
`canUpdateFirmware()` says which decks it would update (on USB, under a
bootloader, running older firmware) and `updateFirmware()` starts one. For
a package at all (a reinstall or a downgrade too), `firmwareInstallKind()`
says which of those it would be, `parseGitHubFirmwareReleases()`,
`filterFirmwareReleasesForBoard()` and `verifyFirmwareDownload()` wrap Embr's
`embr::boot_update` (`embr::boot::ReleaseCatalog`) for the `"vmxdeck"` product
prefix, `inspectFirmwarePackage()` and `firmwareFitsClient()` check a release
the app downloaded against the deck's board, and `installFirmware()` installs
it. Privately links [Secure Identity](../secure_identity/README.md),
[Web Assets](../web_assets/README.md) and `vmx::mock`. `vmxdeck_app_core_sdk`
packages it as a dynamic library for the macOS app.

Used by the [macOS App](../../apps/macos/README.md) and the [Windows App](../../apps/windows/README.md).

API: [`vmxdeck_app_core`](https://kohsh.github.io/vmx-deck/group__vmxdeck__app__core.html).
