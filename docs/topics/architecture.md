# Architecture

This page describes VMX Deck at the first two levels of the
[C4 model](https://c4model.com/): the system in its context, then the
containers it is made of. Each container's page goes one level further, to
the libraries (components) inside it, and each library's page links to its
API (code).

## Level 1: System Context

A person at a computer wants to see and change how loud each device and each
app is, without hunting through the operating system's settings. VMX Deck
reads and changes the operating system's mixer through [`vmx`](https://github.com/kohsh/vmx),
builds its firmware, bootloader, encrypted networking, simulator and developer
workbench on [`Embr`](https://github.com/kohsh/embr), and shows the mixer
wherever that person is: on the screen, on a deck on the desk, or on a phone
across the room.

```mermaid
flowchart TB
    person(["Person<br/>at the computer or across the room"])
    deck["VMX Deck<br/>[software system]<br/>Shows and controls each device's and app's volume, mute and level"]
    os["Operating system audio<br/>[external system]<br/>CoreAudio on macOS, WASAPI on Windows"]
    apps["Apps playing audio<br/>[external]"]

    person -- "sees levels, turns knobs, drags sliders" --> deck
    deck -- "reads and sets volume and mute, reads peaks (via vmx)" --> os
    apps -- "play through" --> os
```

## Level 2: Containers

Each box is something that runs on its own: an app, a program, firmware or a
web page. They talk to each other in one binary
[wire protocol](../../src/wire_protocol/README.md), over USB serial, TCP or a
WebSocket, so every client speaks the same language whatever its link.

```mermaid
flowchart TB
    person(["Person"])

    subgraph host ["Host computer: one of these hosts"]
        direction LR
        macapp["macOS menu bar app<br/>[Swift]"]
        winapp["Windows tray app<br/>[C#, WinUI 3]"]
        server["server<br/>[C++20 command line]"]
    end

    firmware["Hardware deck firmware<br/>[C11, FreeRTOS, 6 supported boards]"]
    web["Web mixer<br/>[C compiled to WebAssembly]<br/>in a phone's browser"]
    os["OS audio<br/>[CoreAudio / WASAPI]"]

    person --> host & firmware & web
    firmware -- "wire protocol over USB serial" --> host
    web -- "wire protocol over a WebSocket" --> host
    host -- "vmx" --> os
```

The desktop apps and `server` are interchangeable hosts: each holds the one
mixer and serves any number of decks, network clients and browsers at once,
each in its own session.

| Container | What it is | Page |
| :-- | :-- | :-- |
| macOS menu bar app | The host on macOS, with its own mixer panel | [macOS App](../../apps/macos/README.md) |
| Windows tray app | The host on Windows, with its own mixer flyout | [Windows App](../../apps/windows/README.md) |
| Web mixer | A browser client, served by the host | [Web Client](../../src/web_client/README.md) |
| Hardware deck firmware | `client.elf` (`client.embr`) running from the app slot on any of the six supported boards ([Hardware](hardware.md#boards)) | [Firmware](../../src/client/README.md) |
| USB bootloader | `vmxdeck_bootloader` (board-defined bootloader region / partition, built on Embr Boot) starting the deck's app and taking signed updates over USB | [USB Bootloader](../../src/bootloader/README.md) |
| `server` | The host as a command-line program, for any platform | [Server](../../src/server/README.md) |

Development adds four more containers that stand in for the real ones:

| Container | Stands in for | Page |
| :-- | :-- | :-- |
| `server_test_client` | A hardware deck: a terminal client that shows the protocol | [Server Test Client](../../src/server_test_client/README.md) |
| Renode + `client_front_panel_sim` | The deck's hardware across all six supported boards: the real bootloader and firmware, emulated with Embr's Renode models (`EmbrSt7789`, `EmbrQuadEncoder`, `EmbrRp2350PioEncoder`, `EmbrEspPcnt`, `EmbrPanelBridge`, and each board's USB and flash twins) and a virtual front panel built on `embr::sim_panel` and `embr::boot_bench` | [Front-Panel Simulator](../../src/client_front_panel_sim/README.md), [Emulation](emulation.md) |
| `embr_boot_tool` (from Embr) | Standalone CLI to sign/pack `.embr` images, inspect `INFO`, and drive bootloader updates | [Embr Boot Tool](https://github.com/kohsh/embr/blob/main/src/boot/tool/README.md) |
| `vmxdeck_unit_tests`, `vmxdeck_bootloader_tests`, and integration tests | Everything, under test | [Tests](../../tests/README.md) |

## Level 3: Components

The containers are built from small libraries with one job each, kept in
strict layers: the firmware's C libraries go HAL, then OS, then drivers, then
the app, and no vendor or RTOS header crosses a layer. Several C libraries
are shared by the firmware, the host and the web mixer, so the deck, the test
client and the browser run the same protocol code.

| Container | Built from |
| :-- | :-- |
| Firmware | [wire_protocol](../../src/wire_protocol/README.md) (on Embr's `embr::codec`), [client_core](../../src/client_core/README.md), [board_spec](../../src/board_spec/README.md), `vmxdeck::board` (selected by `VMXDECK_BOARD` across all six boards), Embr's [drivers](https://github.com/kohsh/embr/blob/main/src/drv/README.md) (`embr::drv`), [HAL](https://github.com/kohsh/embr/blob/main/src/hal/README.md) (`embr::hal_backend`: `stm32f4`, `stm32g4`, `rp2350`, or `espidf`), [OS](https://github.com/kohsh/embr/blob/main/src/os/README.md) (`embr::os_freertos` or `embr::os_espidf`), the selected bare board (`embr::board_*`, or ESP-IDF start-up), and boot app contract (`embr::boot_app`, `embr::boot_app_*`) |
| USB bootloader | Per-board [Bootloader Board](../../src/bootloader/README.md) packages (`stm32f411ce_blackpill`, `stm32g474ce_weact`, `rp2350_pico2_arm`, `rp2350_pico2_riscv`, `esp32p4_pico`, `esp32s3_feather`; `vmxdeck::bootloader_board`, `vmxdeck::bootloader_bsp`) wired to [Embr Boot](https://github.com/kohsh/embr/blob/main/src/boot/README.md) (`embr::boot_core`, `embr::boot_contract`, `embr::boot_protocol`, `embr::boot_image`, `embr::boot_port_*`, and optional `embr::boot_port_*_display`) |
| Web mixer | [wire_protocol](../../src/wire_protocol/README.md) (on `embr::codec`), [client_core](../../src/client_core/README.md), [secure_identity](../../src/secure_identity/README.md) with Embr's `embr::link_channel`, and its page, served by [web_service](../../src/web_service/README.md) from [web_assets](../../src/web_assets/README.md) |
| Desktop apps | [app_core](../../src/app_core/README.md), over [host_service](../../src/host_service/README.md), [mixer_model](../../src/mixer_model/README.md), [web_service](../../src/web_service/README.md), [web_assets](../../src/web_assets/README.md), [secure_identity](../../src/secure_identity/README.md), Embr Link (`embr::link_transport`, `embr::link_serial`, `embr::link_channel`, `embr::link_pairing`, `embr::link_secure`), Embr Boot (`embr::boot_update` for `ReleaseCatalog` and `DeviceUpdater`), and VMX (`vmx::core` with volume memory on macOS, and `vmx::mock`) |
| `server` | [host_service](../../src/host_service/README.md), its own session library (`vmxdeck::server_core`), [web_service](../../src/web_service/README.md), [web_assets](../../src/web_assets/README.md), [secure_identity](../../src/secure_identity/README.md), Embr Link (`embr::link_transport`, `embr::link_serial`, `embr::link_channel`, `embr::link_pairing`, `embr::link_secure`), Embr Boot (`embr::boot_update` via `host_service` for `--update-firmware`), and VMX (`vmx::core` and `vmx::mock`) |
| Front-panel simulator | [client_front_panel_sim](../../src/client_front_panel_sim/README.md) (`DeckPanelSpec` + SDL2 window) over [board_spec](../../src/board_spec/README.md), Embr's `embr::sim_panel` (bridge client, knob controller, layout, CLI, USB host link) and `embr::boot_bench` (`FirmwareBench`, `BenchHost`, `BenchSidebar`) |

[Build Architecture](build_architecture.md) draws every library and test
target with its dependencies, and lists which headers each may see.
