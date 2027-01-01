# Windows App

**Container.** The VMX Deck tray app for Windows 10 2004 and later. Its icon
opens a flyout like the Windows 11 volume flyout: the output device, its
master volume and every app playing on it, each with volume, mute (click its
icon) and a live level meter, then the connections and links to Settings,
**Add Device…** (the pairing code in a window of its own) and Quit. Like
the system's flyouts it slides up from behind the taskbar and drops back when
it closes, in acrylic throughout, and just appears when Windows' animation
effects are off (as over Remote Desktop). A network
client waiting to be approved is listed with **Approve**, which pairs it
without a code. A deck running older firmware than the app bundles
(`firmware/` beside the executable, containing packages for all six supported
boards matched automatically by board ID) is listed with **Update Firmware**,
and the update's progress shows below the connections. Like the macOS app, it
hosts hardware decks, network clients and the
web mixer, with the same settings in the same four tabs (**General**, **Devices**, where
any deck under its bootloader can take the bundled firmware or another
release whatever it runs, **Network** and **Paired Devices**; see
[Security](../../docs/topics/security.md)). Per-app volumes are remembered
natively by Windows' audio engine (unlike macOS, where VMX persists them in
`app-volumes.txt`).

![The tray flyout](../../docs/windows_tray.png)

On Windows 10 it uses acrylic or a solid background in place of Mica, and
square corners.

## Installing

Each [release](https://github.com/kohsh/vmx-deck/releases/latest) has an
installer (`VMX-Deck-<version>-windows-x64-setup.exe`), which installs for the
current user without administrator rights, and the same app as a portable zip.
The installer is built from [`installer/VmxDeck.iss`](installer/VmxDeck.iss);
see [Releasing](../../docs/topics/releasing.md).

## Building

It needs the .NET 10 SDK and Visual Studio 2026 (MSBuild 18, which .NET 10
asks for) with C++/CLI support and the .NET SDK component, and CMake 4.2 or
later for that Visual Studio's generator. `python3 vmxdeck.py` checks for all
of it and installs what's missing (Prerequisites).

```console
cmake --preset windows-app
cmake --build --preset windows-app --parallel     :: build\windows-app\VmxDeckMixer\
cmake --build --preset windows-app --target run_windows_app
ctest --preset windows-app                        :: the C# tests and the snapshot smoke tests
```

`VmxDeckMixer.exe --mock` runs it on the mock mixer, and `--snapshot <png>`
renders the flyout to an image, which is how CI checks it and how the picture
above is made.

## Inside

- `VmxDeckBridge`: a C++/CLI (`/clr:netcore`) bridge to the C++
  [App Core](../../src/app_core/README.md) (CMake target `vmxdeck_bridge`).
- `VmxDeckKit`: the model and settings in C#.
- `VmxDeckMixer`: the WinUI 3 app (Windows App SDK, unpackaged and
  self-contained).
- `VmxDeckBridge.Tests`, `VmxDeckKit.Tests`: xUnit suites.
