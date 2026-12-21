# macOS App

**Container.** The VMX Deck menu bar app for macOS 26 and later: a panel with
the output device and every app playing on it, each with volume, mute and a
live level meter, and the status of each connection. **Add Device…** there
shows a pairing code without opening Settings, and a network client waiting to
be approved is listed with **Approve**, which pairs it without a code. A deck
running older firmware than the app bundles (`Contents/Resources/firmware/`,
containing packages for all six supported boards matched automatically by
board ID) is listed with **Update Firmware**, and the update's progress shows
below the connections. It is also the host for
hardware decks, network clients and the web mixer, so `server` isn't needed
alongside it.

![The menu bar panel](../../docs/macos_menu_bar.png)

## Using It

To control each app's volume, allow **System Audio Recording** when macOS asks
(System Settings → Privacy & Security → Screen & System Audio Recording);
until then the panel shows app levels read-only and links to that setting.
**System Sounds** (alerts and sound effects, macOS's `systemsoundserverd`) is
always listed, last on its device with the Sound settings icon, as on
Windows. Transient built-in macOS system daemons (such as `PowerChime`,
`NotificationCenter`, `ControlCenter`, and Siri/speech agents) are filtered out
of the session list while still contributing to the device's peak meter, and
WebKit XPC helpers (`com.apple.WebKit.GPU`/`WebContent`) are attributed back
to their owning host app (Safari, Mail, Safari Web Apps) with its icon and
volume memory key (via `vmx`). Each app's volume is remembered (in
`app-volumes.txt` in Application Support/VMX Deck) and set again when the app
next plays, since macOS would otherwise start it at 100%.
The settings window has four tabs: **General** (launch at login, the serial
port, auto-detected by default), **Devices** (each deck on USB with its board,
serial number, port, firmware, whether that is still on trial, and bootloader;
a deck under its bootloader can always take the bundled firmware, as an
update, a reinstall or a downgrade, or another version from
[GitHub Releases](https://github.com/kohsh/vmx-deck/releases) under **Other
Versions**, checked against the release's `SHA256SUMS` and the deck's board;
a downgrade asks first), **Network** (network clients, off by
default, this Mac only or the local network; the web mixer, on by default,
listing the addresses to open on a phone when on) and **Paired Devices**: **Add Device** shows a pairing
code and QR code for a phone or computer on the network, and each paired
device has **Revoke** (see [Security](../../docs/topics/security.md)).

## Installing

Each [release](https://github.com/kohsh/vmx-deck/releases/latest) has a disk
image (`VMX-Deck-<version>-macos.dmg`): open it and drag VMX Deck to
Applications. See [Releasing](../../docs/topics/releasing.md) for how it is
built and signed.

## Building

The Command Line Tools are enough; Xcode isn't needed.

```console
tools/macos/make_signing_cert.sh     # once: a local signing identity, so the audio permission survives rebuilds
cmake --preset macos-app
cmake --build --preset macos-app     # build/macos-app/VMX Deck.app
cmake --build --preset macos-app --target run_macos_app   # build and open it
ctest --preset macos-app             # the Swift tests
```

`VmxDeckMenuBar --snapshot <png>` renders the panel on the mock mixer, which is
how the picture above is made.

## Inside

A Swift package: `VmxDeckKit` (the model and settings, tested by
`VmxDeckKitTests`) and `VmxDeckMenuBar` (the SwiftUI app), bound to the C++
[App Core](../../src/app_core/README.md) through Swift's C++ interop
(`CVmxDeckAppCore`). [`tools/macos/`](../../tools/macos) builds and bundles it.
