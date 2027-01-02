# Testing Strategy

Layered five-tier verification strategy spanning pure C11 wire & embedded client unit tests (`vmxdeck_wire_protocol`, `vmxdeck_client_core`), the host's transports and the secure channel, pairing and secure transports on them (Embr Link's, which Embr tests), in-process protocol state machines (`vmxdeck::server::ServerSession`, `vmxdeck::server_test_client::ClientModel`), two-process host integration tests, and **full-ELF hardware-in-the-loop emulation in Renode** of every deck board (STM32F411CE, STM32G474CE, RP2350 ARM and RISC-V, ESP32-P4, ESP32-S3) executing the exact firmware binary against the real host `server`.

## Overview & Five-Tier Validation Pyramid

VMX Deck is architected so that every defect is caught at the fastest, cheapest layer capable of exposing it — from sub-millisecond sanitizer-instrumented C11 unit tests all the way up to instruction-level FreeRTOS emulation across all six supported boards (Cortex-M4F, Cortex-M33, Hazard3/ESP32-P4 RISC-V, and Xtensa LX7) with virtual ST7789VW SPI LCD and rotary encoders — without requiring physical hardware or active OS audio playback.
*(Click any box in the diagrams below to jump directly to its API documentation.)*

@dot "Five-Tier Validation Pyramid"
digraph testing_pyramid {
    rankdir=TB;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=11, shape=box, style="rounded,filled", margin="0.18,0.10"];
    edge [fontname="Helvetica", fontsize=10, color="#6272a4"];

    subgraph cluster_l5 {
        label="Tier 5: Full-ELF Multi-Board Emulation (Renode + Real server)";
        style="rounded,dashed";
        color="#ec4899";
        fontcolor="#6272a4";
        renode_e2e [label="sim/renode/run_e2e.py (10 Automated E2E Checks) & sim/run_emulator.py (Interactive SDL2)\nExact board firmware + FreeRTOS (6 targets: STM32F4/G4, RP2350 ARM/RISC-V, ESP32-P4/S3) <-> UART or USB <-> server --mock-mixer\n(verifies IRQs, timebase, SPI+DMA ST7789VW, quadrature encoders, button debounce, PWM/LEDC backlight, status LED)", fillcolor="#fce7f3", color="#db2777", URL="\ref client/main.c"];
    }

    subgraph cluster_l4 {
        label="Tier 4: Two-Process Black-Box Host Integration (CTest + Python)";
        style="rounded,dashed";
        color="#bd93f9";
        fontcolor="#6272a4";
        int_tcp [label="Integration.TwoProcessTcpLifecycle\nserver --mock-mixer <-> server_test_client --headless\n(connect, commands, SIGKILL, relaunch)", fillcolor="#f3e8ff", color="#9333ea", URL="https://kohsh.github.io/embr/group__embr__link__transport.html"];
        int_pty [label="Integration.TwoProcessSerialPty (macOS)\nserver --serial <-> bridged POSIX PTY <-> server_test_client --serial\n(verifies real SerialTransport end-to-end)", fillcolor="#f3e8ff", color="#9333ea", URL="https://kohsh.github.io/embr/group__embr__link__serial.html"];
    }

    subgraph cluster_l3 {
        label="Tier 3: In-Process Host Protocol & State-Machine Tests (GoogleTest)";
        style="rounded,dashed";
        color="#3b82f6";
        fontcolor="#6272a4";
        srv_test [label="ServerSessionTest\nvmx::mock fakes -> VmxBridge -> ServerSession\n(snapshots, deltas, ACK/NACK, peak coalescing, heartbeat, reboot)", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server::ServerSession"];
        wire_golden [label="ServerWireGoldenTest\nScripted vmx::mock scenario,\nrecorded wire transcript", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server::VmxBridge"];
        cli_test [label="ClientModelTest\nServerSession <-> InMemoryTransport <-> ClientModel\n(full mirror sync, commands, peaks, link drop & reconnect)", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server_test_client::ClientModel"];
    }

    subgraph cluster_l2 {
        label="Tier 2: Host Transport Abstraction, OS I/O & Front-Panel Sim Core (GoogleTest)";
        style="rounded,dashed";
        color="#10b981";
        fontcolor="#6272a4";
        tr_test [label="Embr Link's own tests (in Embr)\nInMemoryTransport (chunking) | TCP (come-and-go, auto-reconnect)\nSerialTransport (macOS PTY bidirectional stream) | port watcher\nsecure channel, pairing, secure transports", fillcolor="#d1fae5", color="#059669", URL="https://kohsh.github.io/embr/group__embr__link__transport.html"];
        fp_test [label="ClientFrontPanelSimTest\nDeckPanelSpec (layout, K1/K2 knobs,\nbench config, scripted --press validation;\npanel engine & bench tested in Embr)", fillcolor="#d1fae5", color="#059669", URL="\ref vmxdeck_client_front_panel_sim"];
        fpa_test [label="DeckPanelRendererTest, DeckPanelAppTest\nSDL2 drawing and event loop without a display:\npixels, text snapshots, commands sent\nto a stand-in Renode bridge", fillcolor="#d1fae5", color="#059669", URL="\ref vmxdeck_client_front_panel_sim"];
    }

    subgraph cluster_l1 {
        label="Tier 1: Portable C11 Wire Protocol & Embedded Client Core Unit Tests (GoogleTest + ASan/TSan)";
        style="rounded,dashed";
        color="#f59e0b";
        fontcolor="#6272a4";
        frame_test [label="FrameTest\n1-byte RX streaming,\nCRC error & oversize recovery", fillcolor="#fef3c7", color="#d97706", URL="\ref frame.h"];
        codec_test [label="CodecTest\nUQ1.15 clamping, UTF-8 names,\nall message round-trips", fillcolor="#fef3c7", color="#d97706", URL="\ref codec.h"];
        ccore_test [label="ClientCoreTest\nFixed-cap mirror, peak hold,\nvolume coalescing & hold, 5-mode app", fillcolor="#ffedd5", color="#ea580c", URL="\ref vmxdeck_client_core"];
        cui_test   [label="ClientUiTest\n7 panel sizes, ping-pong,\npeak-only = full redraw, all 5 modes", fillcolor="#ffedd5", color="#ea580c", URL="\ref client_ui.h"];
        cuig_test  [label="ClientUiGoldenTest\nPixel-exact 320x240 hashes,\n18 screens + peak masks", fillcolor="#ffedd5", color="#ea580c", URL="\ref client_ui.h"];
    }

    renode_e2e -> int_tcp   [style=dotted, arrowhead=none];
    renode_e2e -> fp_test   [style=dotted, arrowhead=none];
    renode_e2e -> ccore_test [style=dotted, arrowhead=none];
    renode_e2e -> cui_test   [style=dotted, arrowhead=none];
    cui_test -> cuig_test    [style=dotted, arrowhead=none];
    int_tcp -> srv_test     [style=dotted, arrowhead=none];
    int_pty -> tr_test      [style=dotted, arrowhead=none];
    cli_test -> srv_test    [style=dotted, arrowhead=none];
    srv_test -> tr_test     [style=dotted, arrowhead=none];
    wire_golden -> srv_test [style=dotted, arrowhead=none];
    tr_test -> frame_test   [style=dotted, arrowhead=none];
    ccore_test -> codec_test [style=dotted, arrowhead=none];
}
@enddot

### Why Split Embedded Client Validation Across Tier 1 and Tier 5?

| Validation Concern | Caught in **Tier 1** (`vmxdeck_client_core` on Host) | Caught in **Tier 5** (Exact `client.elf` in Renode) |
| :--- | :---: | :---: |
| Buffer overruns, integer overflows, UB, strip-clipping OOB | **Yes** (instant ASan/UBSan on every build) | Secondary |
| Snapshot ordering, cursor persistence, peak-hold decay, volume coalescing & hold | **Yes** (deterministic millisecond-exact unit tests) | Verified end-to-end |
| FreeRTOS scheduling (`V11.3.3` / ESP-IDF SMP), context switches, mutexes, task stack HWM | No (host has no RTOS) | **Yes** (real MCU execution across all 6 boards) |
| Interrupt priority nesting and HAL timebase timer | No | **Yes** (real NVIC / CLIC / Xtensa IRQs & timebase) |
| UART ISRs, SPI + DMA/GDMA + byte-swap, ST7789VW commands | No | **Yes** (real peripheral register & DMA path) |
| USB device controller through Embr's PCD drivers: enumeration, CDC bulk data, suspend and resume | Driver logic tested in Embr (`embr_drv_tests`, mock PCD) | **Yes** (real IRQ handler against each board's USB twin) |
| Quadrature encoder counters (`TIM` / `PIO0` / `PCNT`), button debouncer, PWM/LEDC backlight duty | No | **Yes** (real GPIO/timer/PCNT/PWM reads & inspection) |

---

## In-Process Deterministic Harness (Tiers 1–3)

Host audio backends (`CoreAudio` on macOS, `WASAPI` on Windows) depend on hardware devices,
OS permissions (TCC), and active media playback, and are unavailable on CI runners. (Linux is the
exception: `Integration.LinuxMixer` below uses real sound servers.) To test every edge case deterministically and cleanly under **AddressSanitizer**
and **ThreadSanitizer**, Tier 1 compiles the exact zero-allocation C11 libraries
(`vmxdeck_wire_protocol` and `vmxdeck_client_core`) natively on host, and Tier 3 wires the real production
`vmxdeck::server::VmxBridge`, `vmxdeck::server::ServerSession`, and `vmxdeck::server_test_client::ClientModel`
over `embr::link::InMemoryTransport` and a controllable
fake mixer from VMX's `vmx::mock` (`FakeVolumeMixer`, `FakeAudioDevice`, `FakeAudioSession`):

@dot "In-Process Deterministic Test Harness"
digraph inprocess_harness {
    rankdir=LR;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=11, shape=box, style="rounded,filled", margin="0.16,0.10"];
    edge [fontname="Helvetica", fontsize=10, color="#475569"];

    fake [label="vmx::mock fakes\n(Deterministic AudioDevice\n& AudioSession triggers)", fillcolor="#fef3c7", color="#d97706", URL="https://github.com/kohsh/vmx/tree/main/include/vmx/mock"];
    bridge [label="VmxBridge\n(Real handle map,\nobservers, peak batching)", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server::VmxBridge"];
    session [label="ServerSession\n(Real handshake, snapshots,\nheartbeats, ACK/NACK)", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server::ServerSession"];
    mem [label="InMemoryTransport\n(Linked pair + 1-byte chunking\n+ raw fault injection)", fillcolor="#d1fae5", color="#059669", URL="https://kohsh.github.io/embr/group__embr__link__transport.html"];
    client [label="ClientModel\n(or raw frame driver\nin ServerSessionTest)", fillcolor="#f3e8ff", color="#9333ea", URL="\ref vmxdeck::server_test_client::ClientModel"];

    fake -> bridge [label="VMX callbacks", dir=both];
    bridge -> session [label="vmxDeckMessage_t", dir=both];
    session -> mem [label="COBS frames", dir=both];
    mem -> client [label="chunked bytes", dir=both];
}
@enddot

Key fault-injection capabilities exercised by Tiers 1–3:
- **1-byte RX fragmentation:** `embr::link::InMemoryTransport::setMaxReceiveChunkSize()`
  delivers every wire byte individually to verify streaming COBS + CRC-16 reassembly in
  `vmxDeckFrameDecoderFeed()`.
- **Corrupted wire bytes & oversize bursts:** `embr::link::InMemoryTransport::injectIncomingBytes()`
  feeds flipped CRC bits and garbage streams to verify `vmxDeckFrameDecoder_t` self-synchronizes
  at the next `VMXDECK_FRAME_DELIMITER` (`0x00`) boundary.
- **Simulated link drops & client reboots:** `embr::link::InMemoryTransport::disconnect()` /
  `embr::link::InMemoryTransport::connect()` and unsolicited `VMXDECK_MSG_CLIENT_HELLO` frames
  exercise `vmxdeck::server::ServerSession::sessionEpoch()` increments, peak-sampling gating via
  `vmxdeck::server::VmxBridge::setActivePeakSamplingPeriod()`, and atomic snapshot resynchronization.
- **Headless framebuffer verification at several panel sizes:** `ClientUiTest` invokes
  `vmxDeckUiRender()` with ping-pong strip buffers, asserting zero out-of-bounds flushes, distinct
  renders across all 5 `vmxDeckAppMode_t` screens, `vmxDeckUiPeakDirtyMask()` strip culling, and all-black
  sleep blackout. The parameterized `ClientUiReflowTest` repeats this for seven
  `vmxDeckUiDisplaySpec_t` sizes (240×240 up to 800×480, 15–40 px strips), checks that the header and
  footer border rows stay intact in every mode, and that a peak-only redraw of the
  `vmxDeckUiPeakDirtyMask()` strips gives exactly the frame a full redraw does, and that sending only what has changed does, too, with a limit to
  how much that is for each knob. It also pins the
  viewport sizes (`vmxDeckUiMixerListRows()`, `vmxDeckUiFaderBankColumns()`) and rejects unsupported specs.
- **Pixel-exact 320×240 golden frames:** `ClientUiGoldenTest` renders 18 screens with `vmxDeckUiRender()`
  (every mode, all five Diagnostics pages, every Settings row, scrolled lists, mute / read-only rows,
  waiting overlays, sleep) and compares a 64-bit FNV-1a hash of each framebuffer with values
  recorded from the reference layout. It also pins `vmxDeckUiPeakDirtyMask()` per mode. Any change to
  what the 320×240 deck panel shows fails it; a deliberate visual change updates the table, and the
  failure message prints the new hash.

---

## Two-Process Black-Box Host Integration Tests (Tier 4)

Tier 4 spawns the actual compiled `server` (`server/main.cpp`) and `server_test_client` (`server_test_client/main.cpp`)
executables as independent OS processes to verify CLI parsing, OS socket/PTY I/O, process termination
(`SIGKILL`), and cross-process protocol handshakes end-to-end.

@dot "Two-Process Integration Topologies"
digraph twoprocess_topologies {
    rankdir=LR;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=11, shape=box, style="rounded,filled", margin="0.16,0.10"];
    edge [fontname="Helvetica", fontsize=10, color="#475569"];

    subgraph cluster_tcp {
        label="Integration.TwoProcessTcpLifecycle (Linux, macOS, Windows)";
        style="rounded";
        color="#3b82f6";
        fontcolor="#1d4ed8";

        srv_tcp [label="server process\n--mock-mixer --tcp 0\n(stays alive across client restarts)", fillcolor="#dbeafe", color="#2563eb", URL="\ref server/main.cpp"];
        sock [label="OS Loopback TCP\n127.0.0.1:<ephemeral>", shape=ellipse, fillcolor="#e2e8f0", color="#64748b", URL="https://kohsh.github.io/embr/group__embr__link__transport.html"];
        cli_tcp [label="server_test_client --headless\n(Run 1 -> SIGKILL -> Run 2)\nstdin cmds / stdout EVENTs", fillcolor="#f3e8ff", color="#9333ea", URL="\ref vmxdeck::server_test_client::runHeadless()"];

        srv_tcp -> sock [dir=both];
        sock -> cli_tcp [dir=both];
    }

    subgraph cluster_pty {
        label="Integration.TwoProcessSerialPty (Linux, macOS)";
        style="rounded";
        color="#10b981";
        fontcolor="#047857";

        srv_pty [label="server process\n--mock-mixer --serial /dev/ttysA", fillcolor="#dbeafe", color="#2563eb", URL="\ref server/main.cpp"];
        pty_bridge [label="Python PTY Bridge\nos.openpty() A <-> B\n(raw byte pump)", shape=ellipse, fillcolor="#d1fae5", color="#059669", URL="https://kohsh.github.io/embr/group__embr__link__serial.html"];
        cli_pty [label="server_test_client --headless\n--serial /dev/ttysB", fillcolor="#f3e8ff", color="#9333ea", URL="\ref vmxdeck::server_test_client::runHeadless()"];

        srv_pty -> pty_bridge [dir=both];
        pty_bridge -> cli_pty [dir=both];
    }
}
@enddot

---

## Full-ELF Hardware-in-the-Loop Emulation (Tier 5)

Tier 5 runs identically across all six deck boards: `run_e2e.py` and
`run_bootloader_e2e.py` take `--board <board>`, and CI runs both suites on
all six boards ([Emulation](emulation.md#supported-board-twins) lists each
board's twin).

Tier 5 closes the gap between host-compiled unit tests and physical bench hardware by loading each
board's **exact cross-compiled firmware** (with zero `#ifdef SIMULATOR` branches) into
[Renode](https://renode.io/), as a deck runs it: the USB bootloader, which starts
`build/<preset>/src/client/client.bin` on trial from its slot, loaded from the full image a
release ships (`sim/renode/deck_firmware.py`), so the app must keep the bootloader's watchdog fed
and confirm itself. The emulated MCU executes real target instructions, boots FreeRTOS
(`ProtocolTask`, `InputTask`, `DisplayTask`, `HealthTask`), talks over its emulated debug UART or
USB device controller to the real host `server` executable, drives SPI + DMA/GDMA into Embr's C#
`ST7789VW` SPI peripheral (`EmbrSt7789.cs` + `EmbrPanelBridge.cs`), reads hardware quadrature
counters (`TIM3`/`TIM4`, `PIO0`, or `PCNT`) and pushbuttons, and updates its PWM/LEDC backlight
and status LED.

@dot "Tier 5 Full-ELF Renode Emulation Topology"
digraph renode_hil {
    rankdir=LR;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=11, shape=box, style="rounded,filled", margin="0.16,0.10"];
    edge [fontname="Helvetica", fontsize=10, color="#475569"];

    srv [label="Host server process\n(--mock-mixer or CoreAudio/WASAPI)\n127.0.0.1:9000", fillcolor="#dbeafe", color="#2563eb", URL="\ref server/main.cpp"];

    subgraph cluster_renode {
        label="Renode Multi-Board Emulator (sim/renode/<board>.repl)";
        style="rounded";
        color="#db2777";
        fontcolor="#9d174d";

        elf [label="Exact Board Firmware (6 Targets)\nFreeRTOS | Timebase | vmxdeck_client_core\nProtocolTask | InputTask | DisplayTask | HealthTask", fillcolor="#fce7f3", color="#db2777", URL="\ref client/main.c"];
        usart [label="Board UART (USART1 / UART0) or USB Twin\nUART ISRs or USB CDC bulk endpoints", fillcolor="#ffedd5", color="#ea580c", URL="https://kohsh.github.io/embr/group__embr__drv__serial__usb.html"];
        hw [label="Embr Renode Panel Models\nEmbrSt7789.cs (SPI+DMA) | Quadrature Twin (TIM/PIO/PCNT)\nEmbrPanelBridge.cs (Switches + PWM/LEDC + Status LED)", fillcolor="#fef3c7", color="#d97706", URL="https://kohsh.github.io/embr/topic_digital_twins.html"];

        usart -> elf [label="IRQ", dir=both];
        elf -> hw [label="SPI/DMA/GPIO/PWM", dir=both];
    }

    panel [label="client_front_panel_sim (SDL2 GUI)\nor run_e2e.py (Headless 10-Check Suite)\nany free port (Renode logs it)", fillcolor="#d1fae5", color="#059669", URL="\ref client_front_panel_sim/main.cpp"];

    srv -> usart [label="COBS + CRC-16\n(TCP relay)", dir=both];
    hw -> panel [label="RGB565 + BL + LED ->\n<- Knob detents & SW", dir=both];
}
@enddot

The automated headless suite [`sim/renode/run_e2e.py`](https://github.com/kohsh/vmx-deck/blob/main/sim/renode/run_e2e.py) verifies 10 full-system assertions against every deck board:
1. **FreeRTOS Boot & Initial Display Flush:** Confirms the firmware boots FreeRTOS, runs Embr's `embrDrvSt7789Init()`, flushes all 10 ping-pong strips over SPI+DMA, and powers the PWM/LEDC backlight to `100%`. The panel size comes from the board's `spec.h` (read by `tools/board/board_spec.py`, wrapping `embr.board_spec`), and the suite fails with an explicit message if `EmbrPanelBridge.cs` frames advertise a different size, i.e. if the `.repl` panel `width:` / `height:` drift from the board package.
2. **Handshake & Snapshot Sync:** Connects the debug UART relay to `server --mock-mixer`, confirms `VMXDECK_MSG_CLIENT_HELLO` → `VMXDECK_MSG_SERVER_HELLO` → `VMXDECK_MSG_SNAPSHOT_BEGIN`/`END`, asserts the status LED turns solid ON, and confirms the LCD transitions from Waiting to synced Mixer List.
3. **Hardware Encoder Volume Control:** Injects `+5` detents into Encoder 2 (K2) and asserts the real `server` logs `RX SET_DEVICE_VOLUME -> ACK(OK)`.
4. **Hardware Pushbutton Mute Toggle:** Drives Encoder 2's switch low/high across the `20 ms` debouncer (Embr's `embrDrvEncoderPoll()`) and asserts the real `server` logs `RX SET_DEVICE_MUTE -> ACK(OK)`.
5. **Settings PWM Backlight Control:** Cycles to Settings mode via Encoder 1's switch, navigates to `LCD Backlight PWM`, turns Encoder 2 `-3` detents, and verifies real PWM/LEDC duty drops from `100%` to `70%`.
6. **All 5 Modes Distinctly Rendered:** Cycles through Mixer List, Focus Big VU, Console Fader Bank, Settings, and Link Diagnostics, verifying SHA-256 distinct 320×240 RGB565 framebuffers decoded off the SPI wire.
7. **Long-Press Sleep & Wake:** Holds Encoder 1's switch low past `VMXDECK_BTN_LONG_PRESS_MS` (`700 ms`), asserts backlight duty `== 0%` and an all-black framebuffer, then nudges Encoder 1 and verifies immediate wake back to `70%` backlight.

Checks 8-10 boot the deck again on USB (`vmxdeck_client_usb.resc` + each board's `vmxdeck_usb_*.resc`): Embr's USB device and host twins model the board's USB controller and the computer on the other end of the cable, and the server runs with a 3 s heartbeat timeout.

8. **USB Enumeration:** The firmware detects the USB controller, picks USB over its debug UART, and the emulated computer configures its CDC device (descriptors, address, `SET_CONFIGURATION`).
9. **Idle Suspend, Then Open:** The computer suspends the bus before any app has the port open (macOS does this to an idle device), then an app opens it (resume, `SET_LINE_CODING`, DTR): the deck must say hello and sync.
10. **Sleep and Wake:** The computer suspends the bus for longer than the heartbeat timeout (a closed laptop lid), so the server drops the session, then resumes it without reconfiguring the deck or repeating DTR, as a real host does: the deck must say hello again and resync.

Both 9 and 10 fail on the firmware before the suspend fix (it forgot its configuration on suspend, so it stayed silent after resume).

---

## Detailed Test Suite Inventory

| Tier | Suite & Source File | Target Library / Binary | Purpose & Key Scenarios Verified |
| :-: | :--- | :--- | :--- |
| **1** | **FrameTest** ([`tests/unit/FrameTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/FrameTest.cpp)) | `vmxdeck_wire_protocol` (`frame.h`, over `embr::codec`) | Exercises `vmxDeckFrameEncode()`, `vmxDeckFrameDecoderInit()`, `vmxDeckFrameDecoderReset()`, and `vmxDeckFrameDecoderFeed()` on single-byte streaming round-trips, back-to-back frames with idle `VMXDECK_FRAME_DELIMITER` bytes, CRC corruption rejection + next-frame recovery, oversize garbage burst recovery, short-packet rejection, out-of-range encode lengths, NULL argument/callback handling, insufficient output capacity, and partial-frame reset preserving counters. |
| **1** | **CodecTest** ([`tests/unit/CodecTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/CodecTest.cpp)) | `vmxdeck_wire_protocol` (`codec.h`, `vmx_serial_if.h`) | Exercises `vmxDeckUq115FromFloat()`, `vmxDeckUq115ToFloat()`, `vmxDeckUq115Clamp()`, `vmxDeckVolumeFromFloat()`, `vmxDeckVolumeToFloat()`, `vmxDeckCopyName()`, `vmxDeckEncodePacket()`, `vmxDeckDecodePacket()`, and `vmxDeckEncodeMessage()` for UQ1.15/volume edge cases, UTF-8-safe truncation and NULL/empty name handling, round-trip encode/decode of every `vmxDeckMsgType_t` (including `VMXDECK_MAX_PEAK_BATCH_ENTRIES`, empty names, 0-entry peak batches, full/single-bit update masks, boolean normalization, and destination zero-initialization), short-buffer encode rejection, truncated-payload and trailing-byte decode rejection across every message type, and strict rejection of NULL arguments, invalid versions, oversized headers, invalid enums, out-of-range booleans/peaks/names, and bad bitmasks. |
| **1** | **ClientCoreTest** ([`tests/unit/ClientCoreTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientCoreTest.cpp)) | `vmxdeck_client_core` (`client_state.h`, `client_proto.h`, `client_app.h`) | Exercises `vmxDeckClientStateApplyMessage()` default-first ordering and selection cursor persistence, `vmxDeckClientStateTickPeaks()` dwell & decay, `vmxDeckClientProtoRequestVolume()` 25 Hz coalescing, the volume hold (stale host echoes don't pull a control back mid-gesture or cost encoder detents; the host's value wins after `VMXDECK_CLIENT_VOL_HOLD_MS`), link timeout reconnect, reconnecting after the host dropped the session while the computer slept, and resyncing after a USB suspend and resume whether or not the host dropped the session meanwhile (both against a real `ServerSession`), read-only session guards, Settings actions, and long-press sleep/wake. |
| **1** | **ClientUiGoldenTest** ([`tests/unit/ClientUiGoldenTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientUiGoldenTest.cpp)) | `vmxdeck_client_core` (`client_ui.h`) | Pins the reference 320×240 output: FNV-1a hashes of 18 full `vmxDeckUiRender()` framebuffers (all modes, pages, Settings rows, scroll offsets, mute / read-only rows, waiting overlays, sleep) and the per-mode `vmxDeckUiPeakDirtyMask()` values, so layout refactors must stay pixel-identical. |
| **1** | **ClientUiTest** ([`tests/unit/ClientUiTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientUiTest.cpp)) | `vmxdeck_client_core` (`gfx.h`, `client_ui.h`, `client_app.h`) | Exercises `vmxDeckUiRender()` with ping-pong strip buffers at 320×240 and, through `ClientUiReflowTest`, six other `vmxDeckUiDisplaySpec_t` sizes: bounds safety, distinct frames across all 5 `vmxDeckAppMode_t` modes, intact header/footer borders, `vmxDeckUiPeakDirtyMask()` partial redraws matching full redraws, viewport sizes fed to `vmxDeckClientAppSetViewport()`, spec validation, and all-black sleep blackout. |
| **2** | **WebListenerTest** ([`tests/unit/WebListenerTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/WebListenerTest.cpp)) | `vmxdeck_web_service` (`vmxdeck::web_service`) | Exercises `vmxdeck::web_service::WebListener` over loopback, using the minimal client in [`tests/support/WebSocketTestClient.h`](https://github.com/kohsh/vmx-deck/blob/main/tests/support/WebSocketTestClient.h): the page served from the asset table (and nothing outside it); several requests over one keep-alive connection, a 404 not leaking into the next response; binary messages carried both ways, including ones past the short length; bytes sent before `start()` kept for it; the connection cap refusing extra clients and freeing slots; a client close reported once; `stop()` disconnecting everyone and `start()` listening again; SIGINT still reaching the process's own handler (Crow's signal handling is off); and an invalid bind address. |
| **1** | **WebOriginPolicyTest** ([`tests/unit/WebOriginPolicyTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/WebOriginPolicyTest.cpp)) | `vmxdeck_web_service` (`WebOriginPolicy.h`) | Allows IP literals, `localhost`, `.local` and one-word `Host` names and refuses public names (DNS rebinding); a WebSocket `Origin`, when sent, must match its `Host`. |
| **1** | **WebAssetsTest** ([`tests/unit/WebAssetsTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/WebAssetsTest.cpp)) | `vmxdeck_web_assets` (`vmxdeck::web_assets`) | Exercises `vmxdeck::web_assets::findWebAsset()`: the page's files embedded with their content types, nothing outside the page found, and the `.wasm` module present exactly when `vmxdeck::web_assets::hasWebClientModule()` says so (skipped when the `web` preset was not built first). |
| **2** | **ClientFrontPanelSimTest** ([`tests/unit/ClientFrontPanelSimTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientFrontPanelSimTest.cpp)) | `vmxdeck_client_front_panel_sim_core` (`vmxdeck::client_front_panel_sim`) | Exercises VMX Deck's panel specification (`DeckPanelSpec.h`): board-sized layout (`makeDeckLayout()`), K1/K2 knob definitions (`makeDeckKnobs()`), deck sidebar labels and `BenchHostConfig` (`makeDeckBenchConfig()`), and scripted `--press` action validation (`parseDeckSidebarAction()`, `validateDeckSteps()`). Generic layout, multi-knob input, CLI parsing, Renode bridge, USB host link, bench sidebar and `BenchHost` are tested in Embr (`embr_sim_panel_tests` and `embr_boot_bench_tests`). |
| **2** | **DeckPanelRendererTest** ([`tests/unit/DeckPanelRendererTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/DeckPanelRendererTest.cpp)) | `vmxdeck_client_front_panel_sim_app` (`DeckPanelRenderer.h`, `SdlDraw.h`) | Draws the simulator's panel with SDL2's software renderer into memory, without a display: the status strip's LED, backlight and connection, the LCD with its bezel and dimming, pressed and turned knobs, the sidebar's labels, buttons and progress bar, the tour caption's wrapping, the font's fallback, and both BMP captures read back. Five regions are compared with text drawings in `tests/unit/snapshots/` (`panel_*.txt`, one character per pixel, rewritten when `VMXDECK_UPDATE_SNAPSHOTS=1`): exactly, except that 0.5 % of a knob's pixels may differ. |
| **2** | **DeckPanelAppTest** ([`tests/unit/DeckPanelAppTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/DeckPanelAppTest.cpp)) | `vmxdeck_client_front_panel_sim_app` (`DeckPanelApp.h`) | Runs the simulator's event loop on SDL2's `dummy` video driver against a stand-in for Renode's panel bridge: refused options and a missing video driver, every way to quit, the exact command each key, click, drag and right click sends, auto-repeat, long presses that end by themselves, scripted `--press`, `--caption` and `--snapshot`, F12's capture of the frame received, and the USB sidebar with nobody on the port. |
| **3** | **ServerSessionTest** ([`tests/unit/ServerSessionTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ServerSessionTest.cpp)) | `vmxdeck_server` (`vmxdeck::server`) | Exercises `vmxdeck::server::VmxBridge` and `vmxdeck::server::ServerSession` on `VMXDECK_MSG_CLIENT_HELLO` → `VMXDECK_MSG_SERVER_HELLO` + snapshot (`vmxdeck::server::VmxBridge::buildSnapshot()`) under 1-byte chunking; live deltas; client commands (`vmxdeck::server::VmxBridge::executeCommand()`) with `VMXDECK_MSG_ACK`/`VMXDECK_MSG_NACK`; `VMXDECK_MSG_PEAK_BATCH` coalescing; `VMXDECK_MSG_PING`/`VMXDECK_MSG_PONG`, heartbeat timeout, a goodbye in reply to a ping without a session, and reboot resync; pairing by code and by approval (`approvePairing()`); and the `vmxdeck::server::ServerSessionConfig::statusCallback` reports (link up, session opened with its epoch, session closed, link down). |
| **3** | **WebClientTest** ([`tests/unit/WebClientTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/WebClientTest.cpp)) | `vmxdeck_web_client` (`vmxdeck::web_client`) | Drives the browser client glue (`web_client.h`) on the host against a real `vmxdeck::server::ServerSession` over `InMemoryTransport`, moving bytes as the page's WebSocket handlers do: handshake and snapshot read through the accessors (names, volumes, default device, controllable and read-only sessions); volume and mute reaching the fake mixer, clamping and NaN; peaks following the requested period and decaying as the page ticks; link down and up; and out-of-range reads and noise. |
| **3** | **AppCoreTest** ([`tests/unit/AppCoreTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/AppCoreTest.cpp)) | `vmxdeck_app_core` (`vmxdeck::app_core`) | Exercises `vmxdeck::app_core::AppCore` on the mock mixer: an empty handle answering every call harmlessly; idempotent `start()`/`stop()` and `applySettings()` while stopped; running the mixer observer and the TCP source together (snapshot, events, device and session volume/mute commands, animated peaks, the C wake handler); applying every serial/TCP/web setting at run time, failing TCP and web binds combined through `lastError()`, and copies sharing one core; the web mixer: on by default, the embedded page served when on, switched off without touching TCP, and a failing bind reported; pairing and host keys: `host-key.txt` persistence beside `pairingFile` and ephemeral fallback on a corrupt key file, pairing codes with web links and QR codes, pairing by code and by approval (`approveClient()`, over this computer's network address when available), listing and persisting `pairedClients()`, and `revokePairedClient()`; and deck firmware: the bundled package offered only to older decks under a bootloader, device management installing any package (reinstall or downgrade), reading a package's version, board, flags, signature and `gitSha`, directory edge cases and clearing on bad packages, refusing another board's package and non-serial clients, blocking concurrent updates while one runs, naming the board, and delegating GitHub release catalog parsing, board filtering and `SHA256SUMS` verification (including null/empty payloads) to Embr's `ReleaseCatalog`. |
| **3** | **ClientHostTest** ([`tests/unit/ClientHostTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientHostTest.cpp)) | `vmxdeck_host_service` (`vmxdeck::host_service`) | Exercises `vmxdeck::host_service::ClientHost`: a VMX Deck device on a PTY (played by a `MockWireClient` over the PTY master) and two TCP clients served at once, with a change made by one seen by the others; switching TCP off dropping only the TCP clients; VMX Deck devices served as a fake port list plugs and unplugs them, with the CLI's waiting and auto-detect log lines; unplug returning the serial source to waiting and replug serving again; TCP clients coming and going, each removed when it leaves, with session epochs that keep counting across clients; and source errors, run-time switching, restart and the wake callback. The PTY tests `GTEST_SKIP()` where `PseudoTerminal::isSupported()` is false; and the web source: the page served over HTTP, a browser (the page's `vmxdeck::web_client` C glue over a test WebSocket) handshaking, reading the mixer and setting a volume, switching the source off dropping it, a browser leaving being removed, and a bad bind address reported while TCP keeps running. Over this computer's network address (skipped without one), a plain client is dropped, an encrypted client pinned to the host key must pair first, a client on loopback need not, and revoking a device drops only its client. |
| **3** | **MixerModelTest** ([`tests/unit/MixerModelTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/MixerModelTest.cpp)) | `vmxdeck_mixer_model` (`vmxdeck::mixer_model`) | Exercises `vmxdeck::mixer_model::MixerModel` over a `vmx::mock::FakeVolumeMixer`: start-up announcements with full, untruncated records; ordered mixer-side changes; devices and sessions coming and going (a removed device's sessions first); command outcomes (clamping, unknown targets, read-only sessions, NaN, backend failure); peaks at the peak period's nearest `vmx::PeakRate`, keeping the latest level, and the period kept across stop and start; one wake per drained batch; an undrained queue collapsing into a single `Resync`; stop and re-seed; running beside a `vmxdeck::server::VmxBridge` on one mixer, each with its own peak rate; and `setWakeCallback()` waiting for a call in flight. |
| **3** | **ServerWireGoldenTest** ([`tests/unit/ServerWireGoldenTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ServerWireGoldenTest.cpp)) | `vmxdeck_server` (`vmxdeck::server`) | Pins the exact wire stream `vmxdeck::server::VmxBridge` + `vmxdeck::server::ServerSession` send for a scripted `vmx::mock::FakeVolumeMixer` scenario (handshake and snapshots, mixer-side updates, accepted and rejected commands, sessions and devices coming and going, ping, peak period and peaks, re-handshake): every frame is compared with a recorded transcript, per step as a sorted set with sequence numbers zeroed, so server refactors must stay byte-identical on the wire. |
| **3** | **VmxBridgeSharingTest** ([`tests/unit/VmxBridgeSharingTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/VmxBridgeSharingTest.cpp)) | `vmxdeck_server` (`vmxdeck::server`) | Runs several `vmxdeck::server::VmxBridge`s on one shared `vmx::VolumeMixer`, as the multi-client host does: each bridge sees every mixer change, the mixer samples at the fastest peak rate any bridge wants (each period rounded to the nearest `vmx::PeakRate`), stopping one bridge (or a client sending `VMXDECK_MSG_SET_PEAK_PERIOD` 0) leaves the others' peaks running, and the last one stopping turns sampling off. |
| **1** | **HostConfigTest** ([`tests/unit/HostConfigTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/HostConfigTest.cpp)) | `vmxdeck_server_app` (`HostConfig.h`) | Exercises `vmxdeck::server::makeClientHostConfig()`: the defaults serve auto-detected serial only, and every option (sources, bind address, port, client cap, serial port and baud, the web mixer's port and bind address, peak period, heartbeat timeout, log sink) maps onto the `vmxdeck::host_service::ClientHostConfig`, with the embedded page as the web source's assets. |
| **1** | **PortAccessTest** ([`tests/unit/PortAccessTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/PortAccessTest.cpp)) | `vmxdeck_server_app` (`PortAccess.h`) | Exercises `vmxdeck::server::decksWithoutAccess()`: `ReportsNothingWhenNoDeckRefuses` checks empty lists, accessible decks, non-decks and unplugged paths on every platform (including `PortAccess_windows.cpp`); `ReportsOnlyDecksThatRefuse` verifies that only deck ports refusing read/write access are reported (skipped on Windows and as root; run as `nobody` in the Linux coverage job). |
| **1** | **ServerOptionsTest** ([`tests/unit/ServerOptionsTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ServerOptionsTest.cpp)) | `vmxdeck_server_app` (`ServerOptions.h`) | Exercises `vmxdeck::server::parseServerOptions()` defaults (auto-serial mode, port/baud/period/timeout defaults), TCP mode with every option, explicit vs. `auto` serial selection, `--tcp` and `--serial` combining, `--max-clients`, `--web` (off by default; a bare `--web` takes port 8080, binds `0.0.0.0` unless `--web-bind` says otherwise, and adds to the other sources), unknown and malformed arguments, and `--help` output with a zero exit code. |
| **1** | **ShutdownSignalTest** ([`tests/unit/ShutdownSignalTest_windows.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ShutdownSignalTest_windows.cpp)) | `vmxdeck_server_app` (`ShutdownSignal_windows.cpp`) | Windows only: calls `vmxdeck::server::handleConsoleCtrl()` directly for every handled console control event (`CTRL_C_EVENT`, `CTRL_BREAK_EVENT`, `CTRL_CLOSE_EVENT`, `CTRL_LOGOFF_EVENT`, `CTRL_SHUTDOWN_EVENT`) and an unknown event, and raises `SIGINT` and `SIGTERM`, verifying `vmxdeck::server::installShutdownHandlers()`, `vmxdeck::server::isShutdownRequested()`, and `vmxdeck::server::removeShutdownHandlers()`. |
| **1** | **InstallCommandTest** ([`tests/unit/InstallCommandTest_other.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/InstallCommandTest_other.cpp)) | `vmxdeck_server_app` (`InstallCommand_other.cpp`) | Non-Linux (macOS and Windows): exercises `vmxdeck::server::runInstall()` and `vmxdeck::server::runUninstall()`, verifying both return `EXIT_FAILURE` and explain on `stderr` that `--install` is for Linux and the VMX Deck app handles startup on this platform. |
| **1** | **TestClientOptionsTest** ([`tests/unit/TestClientOptionsTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/TestClientOptionsTest.cpp)) | `vmxdeck_server_test_client_app` (`TestClientOptions.h`) | Exercises `vmxdeck::server_test_client::parseTestClientOptions()` defaults, every option in TCP and serial mode, rejection of malformed `--tcp` endpoints (missing host/port, port 0 or >65535, non-numeric), `--tcp`/`--serial` mutual exclusion, `--help`, and `parseHostPort()` splitting at the last colon. |
| **3** | **InteractiveViewTest** ([`tests/unit/InteractiveViewTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/InteractiveViewTest.cpp)) | `vmxdeck_server_test_client_app` (`InteractiveView.h`, `InteractiveInput.h`, `InteractiveRunner.h`, `MixerRows.h`) | Exercises `buildMixerRows()`, `resolveSelection()`, `toPercent()`, and `truncateLabel()`; compares offscreen `ftxui::Screen` renders of a fixed mixer state at 80×24 and 120×40 against golden text snapshots in `tests/unit/snapshots/` (rewritten when `VMXDECK_UPDATE_SNAPSHOTS=1`); checks every connection state, frozen protocol log, and serial footer; feeds FTXUI navigation, command, and resize events to `InteractiveInput` against an in-process `ServerSession` + `vmx::mock::FakeVolumeMixer` host; and runs `runInteractiveOffscreen()` for live frames, input, quit keys, and start failure. |
| **3** | **ClientModelTest** ([`tests/unit/ClientModelTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientModelTest.cpp)) | `vmxdeck_server_test_client` (`vmxdeck::server_test_client`) | Exercises `vmxdeck::server::ServerSession` ↔ `vmxdeck::server_test_client::ClientModel` end-to-end mirror synchronization (`vmxdeck::server_test_client::ClientSnapshot`), command round-trips, live peak meter updates, `vmxdeck::server_test_client::ClientModel::rehandshake()` epoch bump, and transport disconnect → reconnect state recovery. |
| **4** | **Integration.TwoProcessTcpLifecycle** ([`tests/integration/test_tcp_lifecycle.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/integration/test_tcp_lifecycle.py)) | `server/main.cpp` + `server_test_client/main.cpp` | Real OS two-process lifecycle over ephemeral localhost TCP (Embr Link's `embr::link::TcpServerTransport` ↔ `embr::link::TcpClientTransport`): handshake, snapshot sync, device/session volume & mute commands, `vmxdeck::server_test_client::ClientModel::rehandshake()`, abrupt client `SIGKILL`, server survival, and clean second client launch (`epoch=2`). |
| **4** | **Integration.LinuxMixer** ([`tests/integration/test_linux_mixer.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/integration/test_linux_mixer.py)) | `server/main.cpp` with VMX's Linux backend | Linux only, once with PipeWire and once with PulseAudio, each private and with a virtual device: a client changes real volumes, also above 100 %, `pactl` confirms them, and an app comes and goes. Skipped where the sound server isn't installed. |
| **4** | **Integration.LinuxInstall** ([`tests/integration/test_linux_install.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/integration/test_linux_install.py)) | `server/InstallCommand_linux.cpp` | Linux only: `server --install` and `--uninstall` in a home folder of their own, with stand-ins for `systemctl` and `sudo`: files and their permissions, the unit, the question about USB access, a missing systemd, and other people's files left alone. |
| **4** | **Integration.PanelNeedsADisplay** | `client_front_panel_sim` | Linux only: without a display the simulator says so, and doesn't run unseen. |
| **4** | **Integration.TwoProcessSerialPty** ([`tests/integration/test_serial_pty.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/integration/test_serial_pty.py)) | `server/main.cpp` + `server_test_client/main.cpp` | macOS end-to-end Embr Link `embr::link::SerialTransport` verification across two bridged POSIX PTYs (`server --serial` ↔ `server_test_client --serial`): handshake, snapshot, volume command round-trip, and clean shutdown. |
| **4** | **Integration.WebMixer** ([`tests/integration/test_web_mixer.mjs`](https://github.com/kohsh/vmx-deck/blob/main/tests/integration/test_web_mixer.mjs)) | `server/main.cpp` + the web page | Node 22+ plays two browsers against `server --mock-mixer --web`: fetches the page, the loader and the `.wasm` the server serves (and a 404 for anything else), imports that loader, opens `/ws` with each browser (one encrypted, one plain, as loopback allows), checks that a browser pinned to another host key is refused and one pinned to the right key syncs, syncs the mock mixer, and checks that peaks arrive and that a volume and a mute set by one browser reach the other through the host; then the server must exit cleanly on SIGINT. Skipped (exit 77) when the server was built without the `.wasm`. |
| **4** | **Tools.Changelog** ([`tests/tools/test_changelog.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/tools/test_changelog.py)) | `tools/release/changelog.py` | Commit subjects map to changelog headings (feat, fix, perf, breaking `!`; internal types left out), sections render in a fixed order, a new release goes first, `extract` returns exactly one release's notes, and `CHANGELOG.md` has a section for every release tag. |
| **4** | **Tools.FirmwareTools** ([`tests/tools/test_firmware_tools.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/tools/test_firmware_tools.py)) | `tools/firmware/full_image.py`, `install_bootloader.py`, `validate_images.py` | Verifies VMX Deck's thin wrappers around Embr's `embr.boot.full_image`, `embr.boot.install_bootloader` and `embr.boot.validate_images` (whose full rule checks live in Embr's `BootTools.Python`): reading each board's flash map into a valid full image (Intel HEX, RP2350 UF2, ESP32 whole-flash `.bin`), delegating `--dry-run` output with VMX Deck wording, and finding the deck's images in a build (and in a Visual Studio build's inner Ninja tree). |
| **4** | **Tools.BootloaderVersion** ([`tests/tools/test_bootloader_version.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/tools/test_bootloader_version.py)) | `tools/firmware/check_bootloader_version.py` | Reads the bootloader's share of a full image (Intel HEX, UF2, raw) and its info block's version; passes the same bytes, or other bytes with a higher version or listed in `same_behaviour.txt` for that board; fails other bytes with the same version (printing the line to add) and a lower version. CI runs the check itself after every Linux firmware build, against the last release |
| **4** | **Tools.ReleasePackage** ([`tests/tools/test_release_package.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/tools/test_release_package.py)) | `tools/release/package.py` | The multi-board release: the board table matches `BoardCatalog.cpp`'s release tags and `release.yml`'s firmware matrix, each board's assets are named by its tag with the right full-image format, and packaging refuses a release missing a board's asset or carrying a package whose header names another board. |
| **4** | **Tools.CoverageReport** ([`tests/tools/test_coverage_report.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/tools/test_coverage_report.py)) | `tools/coverage/coverage_report.py` | Windows (OpenCppCoverage) and gcovr paths made relative to the repository, files outside the included folders dropped, `llvm-cov`'s LCOV (the macOS app) turned into Cobertura, an empty result an error, the placeholder page the docs serve before the first report, and `compare` (totals' change against the previous `main` run, files whose line coverage fell by more than 2 points, the top-10 missed-lines watch list, Markdown step-summary appending, and non-failing workflow warnings on a total-line drop of more than 1 point). |
| **4** | **Tools.Boards** ([`tests/tools/test_boards.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/tools/test_boards.py)) | `tools/board/boards.py`, `tools/board/board_pins.py`, `tools/docs/generate_wiring.py` | The one table of deck boards: every board has its presets, its board package, its flash map and its Renode scripts, with unique names and release tags; the pins read back from each board package wire every signal once, like boards (the two STM32 boards, the two Pico 2 builds) share their wiring, and the wiring diagrams are current with the pins (`generate_wiring.py --check`). |
| **5** | **Renode Full-ELF E2E** ([`sim/renode/run_e2e.py`](https://github.com/kohsh/vmx-deck/blob/main/sim/renode/run_e2e.py)) | The bootloader + exact `client` + `server/main.cpp` | 10-check hardware-in-the-loop verification of the real firmware inside Renode across all six boards (`--board <board>`): boot & ST7789VW SPI+DMA flush, UART handshake/snapshot + status LED, Encoder 2 volume & mute commands, PWM/LEDC backlight dimming, all 5 mode framebuffers, and Encoder 1 long-press sleep/wake; then, on USB through each board's USB twin: enumeration, sync after an idle suspend and a later open, and resync after a suspend longer than the heartbeat. Every check runs on the client started on trial by the real bootloader from its slot, loaded from the full image a release ships (`tools/firmware/full_image.py`), so the app must keep its watchdog fed throughout. |


### WebAssembly (Emscripten + Node)

The `web` preset compiles the portable C libraries with Emscripten, unchanged, along with the suites of their unit tests that have no host-only dependencies: `FrameTest`, `CodecTest`, `ClientUiTest` and `ClientUiGoldenTest` (COBS and CRC-16 live in Embr's `embr::codec` and are tested in Embr). They run as `vmxdeck_wasm_tests` under Node (`ctest --preset web`, or `python3 vmxdeck.py --run web-test`). The golden test's framebuffer hashes match in WebAssembly, so the browser client renders and parses exactly as the host and the firmware do. `wasm_web_client_smoke` loads the browser module, `vmxdeck_web_client.wasm`, through the page's own loader (`src/web_client/page/vmxdeck-client.mjs`) and checks its hello frame, noise handling and hello retries. The only change needed was a test-binary setting: a 1 MB stack, because the golden test keeps a 150 KB framebuffer on the stack.

The page itself is checked by `Integration.WebMixer` (Tier 4), which needs a host build with the `.wasm` embedded: one that found Emscripten and built it (`VMXDECK_BUILD_WEB_CLIENT`), or one pointed at a `web` preset build. Otherwise it is skipped. `node tools/web/page_screenshot.mjs <server> docs/web_mixer.png` renders the README picture of it in headless Chrome, at phone size.

### macOS App (Swift)

The menu bar app's Swift layer has its own swift-testing suite, which SwiftPM builds and CTest runs as `macOS.VmxDeckKitTests`: `cmake --build --preset macos-app` then `ctest --preset macos-app` (or `python3 vmxdeck.py --run macos-test`) runs `swift test` in `apps/macos/` through `tools/macos/swift.sh`, which picks a macOS 26 SDK when the toolchain lacks the SwiftUI macro plugin (as the macOS 27 Command Line Tools do). The suites cover `VmxDeckModel` on the mock mixer (mixer control, peaks, the TCP source and its clients), the web mixer (a WebSocket upgrade showing up as a web client, switching it off, and the URLs the settings window lists), and `SettingsStore`.

| Suite | Target | What it covers |
| :--- | :--- | :--- |
| **VmxDeckModelTests** ([`apps/macos/Tests/VmxDeckKitTests/VmxDeckModelTests.swift`](https://github.com/kohsh/vmx-deck/blob/main/apps/macos/Tests/VmxDeckKitTests/VmxDeckModelTests.swift)) | `VmxDeckKit` | Runs `VmxDeckModel` over `vmxdeck::app_core::AppCore` on the mock mixer, through Swift's C++ interop: reading devices and sessions and changing their volume and mute; an unknown target reported as an error; peaks sampled only while active; and the client sources (TCP listening, a raw TCP connection listed as a client, network clients turned off, a bad bind address reported). |
| **FirmwareReleasesTests** ([`apps/macos/Tests/VmxDeckKitTests/FirmwareReleasesTests.swift`](https://github.com/kohsh/vmx-deck/blob/main/apps/macos/Tests/VmxDeckKitTests/FirmwareReleasesTests.swift)) | `VmxDeckKit` | App-side firmware install rules: whether installing a version on a deck is an update, a reinstall or a downgrade, and whether a package fits the deck's board (release list parsing and `SHA256SUMS` rules are covered in Embr's `ReleaseCatalogTest` and `AppCoreTest`). |
| **SettingsStoreTests** ([`apps/macos/Tests/VmxDeckKitTests/SettingsStoreTests.swift`](https://github.com/kohsh/vmx-deck/blob/main/apps/macos/Tests/VmxDeckKitTests/SettingsStoreTests.swift)) | `VmxDeckKit` | Exercises `SettingsStore` on scratch `UserDefaults`: the defaults (serial on, network clients off), every change saved and reloaded, defaults kept for keys an older version did not store, and unreadable data ignored. |

The macOS CI job runs the same preset pair on `macos-26` (the bundle signed ad hoc) and uploads the app.

### Windows App (C#)

The tray app's C# layers have xUnit suites, run on Windows only (they load the C++/CLI bridge). `cmake --build --preset windows-app` builds the bridge and publishes the app; `ctest --preset windows-app` then runs the suites through `dotnet test` (`Windows.VmxDeckBridgeTests`, `Windows.VmxDeckKitTests`) and five smoke tests of the WinUI layer, `Windows.Snapshot.Flyout` and `Windows.Snapshot.Settings`, `SettingsDevices`, `SettingsNetwork` and `SettingsPairing` (one per settings tab): the published app renders each window on the mock mixer to a PNG in `build/windows-app/snapshots/` (`apps/windows/run_snapshot.cmake` checks the exit code and the image, and prints the app's crash log on failure). `ci-windows-app.yml` runs this preset pair and uploads the app and the images.

| Suite | Target | What it covers |
| :--- | :--- | :--- |
| **VmxDeckCoreTests** ([`apps/windows/VmxDeckBridge.Tests/VmxDeckCoreTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckBridge.Tests/VmxDeckCoreTests.cs)) | `vmxdeck_bridge` | Drives `VmxDeck.Bridge.VmxDeckCore` over `vmxdeck::app_core::AppCore` on the mock mixer: settings defaults matching the core's and UTF-8 round trips; reading the mixer; commands changing it and raising the wake event; peaks only when asked; a TCP client; the web mixer page served over HTTP; a bad bind reported; and a disposed core answering harmlessly. |
| **VmxDeckModelTests** ([`apps/windows/VmxDeckKit.Tests/VmxDeckModelTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/VmxDeckModelTests.cs)) | `VmxDeckKit` | `VmxDeckModel` on the mock mixer: devices and sessions sorted, commands coming back through the wake, peaks only while active, network clients and their source, the web mixer, a bad bind, wakes coalesced into one hop to the UI thread, and change notifications only for real changes. |
| **FirmwareReleasesTests** ([`apps/windows/VmxDeckKit.Tests/FirmwareReleasesTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/FirmwareReleasesTests.cs)) | `VmxDeckKit` | App-side firmware install kinds and board matching, plus downloads through a fake `HttpClient` (kept only when `VmxDeckCore.VerifyFirmwareDownload()` accepts them against `SHA256SUMS`) and the model listing a deck's releases or reporting failure. |
| **SettingsTests** ([`apps/windows/VmxDeckKit.Tests/SettingsTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/SettingsTests.cs)) | `VmxDeckKit` | `HostSettings` defaults matching the core's; `SettingsStore` saving and reloading, and keeping the defaults for older or broken files; `LaunchAtLogin` writing the Run key (under a scratch registry key); the web mixer URLs; and the connection status wording. |
| **FlyoutSlideTests** ([`apps/windows/VmxDeckKit.Tests/FlyoutSlideTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/FlyoutSlideTests.cs)) | `VmxDeckKit` | `FlyoutSlide`, the flyout's slide: opening runs from hidden to open and slows to a stop, closing is quicker and speeds up, and the window's top between its place and the taskbar's edge. |
| **ShutdownWatchdogTests** ([`apps/windows/VmxDeckKit.Tests/ShutdownWatchdogTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/ShutdownWatchdogTests.cs)) | `VmxDeckKit` | `ShutdownWatchdog`, which Quit arms before stopping the audio backend: it fires once after its timeout, and never once disposed. |
| **MixerPanelTests** ([`apps/windows/VmxDeckKit.Tests/MixerPanelTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/MixerPanelTests.cs)) | `VmxDeckKit` | The flyout's view model: the default device and its apps, picking another device, a slider moving the mixer, model changes updating rows without echoing commands back, and meters following peaks and going quiet when muted. |
### USB Bootloader

The USB bootloader ([design](https://github.com/kohsh/embr/blob/main/docs/design/embr_boot_design.md), [`src/bootloader/`](https://github.com/kohsh/vmx-deck/blob/main/src/bootloader/README.md)) has its own two tiers. The checks that need a real deck are in [`2026-12-28_bootloader_bench_checks_plan.md`](https://github.com/kohsh/vmx-deck/blob/main/docs/future_work/2026-12-28_bootloader_bench_checks_plan.md):

| Suite | Target | What it covers |
| :--- | :--- | :--- |
| **vmxdeck_bootloader_tests** ([`tests/bootloader/`](https://github.com/kohsh/vmx-deck/blob/main/tests/bootloader/README.md)) | `host_service`, `bootloader_board`, `vmxdeck_server_app` | VMX Deck's own bootloader host integration tests: bootloader USB identity strings avoiding released-host matches and staying in sync with `usb_identity.h`; `DeckFirmwareUpdate` wiring VMX Deck's `VXD-` / `VXB-` identity and busy hint onto `embr::boot::DeviceUpdater` against Embr's simulated board (`embr::boot_sim`) with the deck's layout; `ClientHost::updateFirmware()` (D08: pausing the serial source, running the update, and resuming); and `PortListingTest` / `FirmwareUpdateCommandTest` (`tests/bootloader/FirmwareUpdateCommandTest.cpp`) driving `server --list-ports` and `server --update-firmware` with fake serial discovery (no deck, one deck, two decks, explicit port) and against `embr::boot_sim` (whole update with stage and percentage progress output, unsigned-package consent prompt, refused bad-signature and wrong-board packages, mid-write dropped link, and `TcpSimServer` over the default `StreamTransport`). Generic Embr Boot core, protocol, image, power-cut (X01-X04), transport, and `DeviceUpdater` host tests live in Embr (`embr_boot_tests`). |
| **Renode bootloader e2e** ([`sim/renode/run_bootloader_e2e.py`](https://github.com/kohsh/vmx-deck/blob/main/sim/renode/run_bootloader_e2e.py)) | `vmxdeck_bootloader`, `vmxdeck_test_app_*`, `client`, `embr_boot_tool` | The real bootloader and test apps on every emulated board (`--board <board>`), updated by `embr_boot_tool` over the emulated USB cable: Embr Boot's scenarios (`embr.renode.boot_e2e`, E1-E9) on the deck's board (a fresh board, first install, the 1200-baud touch, an upgrade, a forged signature refused, a reset mid-upload then resumed without erasing, a hanging app ending in failed trials, a crashing app ending in a crash loop, and recovery), then E10: the deck's own image, `client`, installed through the bootloader and saying `CLIENT_HELLO` over USB; E11: the deck feeds the watchdog and confirms itself after 10 s healthy (`CLIENT_HELLO`'s capability bits); E12: the deck's own 1200-baud touch handler; E13: `server --update-firmware` installs a new image through the bootloader and the deck comes back running it; E14: the release key's slot (key ID 1) refuses a package signed with the test key, and a cross-board package is refused (locally, `--release-key` also installs a release-signed one). Runs in CI after the deck's e2e using each board's flash twin (`EmbrStm32F4Flash.cs`, `EmbrStm32G4Flash.cs` with 2 KB ECC pages, `EmbrRp2350Flash.cs` with 4 KB QSPI sectors, or `EmbrEspSpiFlash.cs` with the real mask ROM). With `--stack` it measures the bootloader's stack instead: half has to be left. |
| **Install rehearsal** ([`sim/renode/run_install_rehearsal.py`](https://github.com/kohsh/vmx-deck/blob/main/sim/renode/run_install_rehearsal.py)) | `vmxdeck_bootloader`, `client`, `install_bootloader.py` | The one-time install with a debug probe, on the STM32 boards. OpenOCD runs the installer's own script; only the probe is emulated (`embr.renode.openocd_probe`). On the Black Pill it starts from v0.4.0, the last firmware without a bootloader: that runs, the install succeeds, the deck runs under the bootloader and confirms itself, and update mode reports the option bytes. Then the install again over a protected bootloader, a cable that comes off after the erase, and a chip with read protection, which it refuses. |
| **Old bootloader** ([`sim/renode/run_old_bootloader.py`](https://github.com/kohsh/vmx-deck/blob/main/sim/renode/run_old_bootloader.py)) | `client`, `embr_boot_tool` | A deck keeps the bootloader it was installed with, so today's firmware and tools have to work with the first one, 0.5.0's (0.1.0). On the Black Pill, v0.5.0's full image from its release (SHA-256 pinned) runs alone; today's firmware installs, runs and confirms itself, and the bootloader still says 0.1.0. Then a version that used up its three trial starts installs again, and an update cut while it erases is followed at once by one that works (both fixed in 0.6.3 by the updater, for older bootloaders). |

### Fuzz Harnesses & Corpus Replay

LibFuzzer harnesses live in [`tests/fuzz/`](https://github.com/kohsh/vmx-deck/blob/main/tests/fuzz/) and are built using Embr's `embr_add_fuzzer()` helper (`EMBR_BUILD_FUZZERS` is forced `OFF` so Embr's own fuzzers are not built alongside VMX Deck's). Setting `-DVMXDECK_BUILD_FUZZERS=ON` (configured by the `host-fuzz` preset) instruments VMX Deck and Embr libraries with `-fsanitize=fuzzer-no-link,address,undefined` and outputs fuzz executables into `build/host-fuzz/fuzz/<name>`:

- **Wire & framing:** `df01_decode` (`vmxDeckDecodePacket`), `df02_encode` (`vmxDeckEncodePacket`, `vmxDeckEncodeMessage`, `vmxDeckCopyName` round-trip and buffer canary checks), `df03_frames` (arbitrary byte-chunk framing + decode invariants).
- **Session, bridge & host:** `df04_session_locked` (locked `ServerSession`: allowed replies only, zero mixer calls, rejection after `maxAuthFailures` or `authTimeout`), `df05_session_open` (authenticated `ServerSession` + `vmx::mock::FakeVolumeMixer` + reference mixer model), `df06_bridge` (`VmxBridge` command/snapshot/observer delta convergence against a reference model), `df09_client_host` (in-memory `ClientHost` accept/framing/revocation/housekeeping driving multiple clients without sockets). Both `ServerSessionConfig` (`Clock`, `bManualHousekeeping`) and `ClientHostConfig` (`clock`, `bManualHousekeeping`) accept optional deterministic clocks and manual housekeeping steps (`runHousekeeping()`) so fuzz inputs replay without wall-clock jitter.
- **Web mixer boundary:** `df07_origin` (`WebOriginPolicy`: every well-formed local host gets in, no public name does, and an `Origin` must be the host itself), `df08_websocket` (`WebSocketTransport` pre-start buffering, single-disconnect guarantees, and two-thread safety under ASan/UBSan and TSan).
- **Deck & web client:** `df10_client_proto` (`vmxDeckClientProto_t` against hostile server bytes, `nowMs` wrap-around, `NotifyLinkDown`, and link timeouts), `df11_client_state` (`vmxDeckClientStateApplyMessage`, `TickPeaks`, `MoveSelection` against a reference model and unknown-handle no-ops), `df12_client_ui` (`vmxDeckUiRender` across supported panel sizes with guard words on both sides of the strip buffers, `vmxDeckUiPeakDirtyMask` parity, and `vmxDeckClientAppHandleInput`), `df13_web_client` (native `vmxdeck_web_client` C boundary checks for buffer over-reads and `AUTH_RESULT` token invariants), `df14_convergence` (`ServerSession` against `vmxDeckClientProto_t` over drops, delays, chunking, items lost from a snapshot, mixer mutations, and knob inputs converging to the mixer's state).
- **Local input:** `df15_options` (`parseServerOptions`, `parseTestClientOptions`, `parseHostPort` without exceptions and with ports in range), `df16_links_boards` (`PairingLink`, `BoardCatalog`, `DeckFirmwareUpdate` port/UID rules), `df17_app_core` (`AppCore::parseGitHubFirmwareReleases`, download verification, and `noexcept` settings/lifecycle methods on the mock mixer).

Run fuzzers locally via `python3 vmxdeck.py --run fuzz [--target NAME] [--seconds N]`. In every normal host preset (`host-debug`, `host-release`, `host-asan`, `host-tsan`), each harness also builds as `<name>_replay` and replays its checked-in seeds under `tests/fuzz/corpus/<name>/` as `FuzzCorpus.<name>` (CTest label `fuzz-corpus`).

When a target fails, replay its input with `build/host-fuzz/fuzz/<name> <file>`, fix the code or the harness, and commit the input to `tests/fuzz/corpus/<name>/` under a name that says what it is. A bug in the code also gets a unit test. [Embr's guide](https://github.com/kohsh/embr/blob/main/docs/topics/development.md#fuzzing) covers making an input smaller, finding the check that failed and adding a target.

---

## Continuous Integration & Sanitizers

Every push and pull request runs 3 OS-consolidated CI workflows (`ci-ubuntu.yml`, `ci-macos.yml`, `ci-windows.yml`, whose steps are the actions `.github/actions/host-build` and `.github/actions/firmware-board`, used directly on macOS and through `_reusable-host.yml` and `_reusable-firmware.yml` elsewhere), the Windows tray app's `ci-windows-app.yml`, plus the independent Doxygen documentation workflow ([`docs.yml`](https://github.com/kohsh/vmx-deck/blob/main/.github/workflows/docs.yml)):

| Workflow | Status | Generators | Presets & Suites Enforced |
| :--- | :--- | :--- | :--- |
| **`ci-ubuntu.yml`** | [![Ubuntu CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-ubuntu.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-ubuntu.yml) | `Unix Makefiles` · `Ninja` | Host Debug/Release + `host-asan` (ASan+UBSan) + `host-tsan` (TSan) + `Ninja` host Debug (all running full CTest + verifying `client_front_panel_sim`), then on **all six deck boards** (a `board` matrix): the board's debug and release presets (`Makefiles` & `Ninja`; ESP-IDF boards always Ninja) with the vendor image checks (`tools/firmware/validate_images.py`: `picotool info` on RP2350, `esptool image_info` and `gen_esp32part` on ESP32), and the **10-check Renode Full-ELF E2E + 14-check Bootloader E2E (E1–E14)**, the `web` job (Emscripten 7.0.5 from emsdk: the wasm tests under Node, then `Integration.WebMixer` against a host build that builds and embeds the `.wasm` itself, `VMXDECK_BUILD_WEB_CLIENT=ON`), and the `code-quality` job (`vmxdeck.py --run format-check` and `--run lint` with clang-format 23.1.5 and clang-tidy 23.1.6 from PyPI, on a Clang build) on `ubuntu-latest`. |
| **`ci-macos.yml`** | [![macOS CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-macos.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-macos.yml) | `Unix Makefiles` · `Ninja` | One job on every pull request: host Release and Debug (full CTest incl. macOS PTY tests + verifying `client_front_panel_sim`), the app (`macos-app`: the ad hoc signed bundle and the Swift tests) and the Black Pill's firmware presets (`Makefiles` & `Ninja`). Pushes to main, a nightly run and manual dispatches add host Debug with `Ninja`, `host-asan`, `host-tsan`, the firmware of the other five boards, and the **10-check Renode Full-ELF E2E + 14-check Bootloader E2E (E1–E14)** on all six, all of which Ubuntu runs on every pull request; the two ESP32 boards have a second job. Both on `macos-26`. |
| **`ci-windows.yml`** | [![Windows CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows.yml) | `Visual Studio 17 2022` · `Ninja` | Host Debug/Release (VS MSVC `/W4 /WX`) + `Ninja` host Debug (MSVC) (all running full CTest + verifying `client_front_panel_sim.exe`/`SDL2.dll`), the deck firmware (VS Ninja bridge & direct `Ninja`; ESP-IDF boards Ninja only) and **10-check Renode Full-ELF E2E + 14-check Bootloader E2E (E1–E14)** on `windows-latest`: all but the two ESP32 boards on a pull request, all six boards on main, the nightly run and manual dispatches. |
| **`ci-windows-app.yml`** | [![Windows App CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows-app.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows-app.yml) | `Visual Studio` (bridge) · `dotnet` | The Windows tray app on `windows-latest`: `cmake --build --preset windows-app` (`vmxdeck_bridge`, then `dotnet publish` of `VmxDeckMixer`) and `ctest --preset windows-app` (the `VmxDeckBridge.Tests` and `VmxDeckKit.Tests` xUnit suites and the five snapshot smoke tests), with the app and the snapshots uploaded. |
| **`docs.yml`** | [![Docs](https://github.com/kohsh/vmx-deck/actions/workflows/docs.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/docs.yml) | — | Strict `WARN_AS_ERROR = FAIL_ON_WARNINGS` Doxygen + Graphviz HTML build (the topics, every target's page and the API reference) and automatic deployment to GitHub Pages. |
| **`release.yml`** | [![Release](https://github.com/kohsh/vmx-deck/actions/workflows/release.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/release.yml) | — | Started by hand only: builds and packages every release asset (dry run; the firmware once per board, gathered and checked into `release-firmware`), or tags and creates the release. See [Releasing](releasing.md). |
| **`layout.yml`** | [![Layout](https://github.com/kohsh/vmx-deck/actions/workflows/layout.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/layout.yml) | The preset's own · `Ninja` | Each GCC board's release preset with the expected compiler only (`EMBR_REQUIRE_TOOLCHAIN_VERSION=ON`): Embr's `layout.py ties` fails on a loaded section from two members of one toolchain archive in an order the linker script leaves to the archive, which differs by host package; then the bootloader's, its test apps' and the client's layout is dumped, compared with a `Ninja` build on Linux, and each host's compared with Linux's. A pull request: the Black Pill on Ubuntu and Windows; a push to main: the four GCC boards; nightly and by hand: macOS as well. The ESP32 boards come with Embr's reproducible plan's stage 7. |
| **`coverage.yml`** | [![Coverage](https://github.com/kohsh/vmx-deck/actions/workflows/coverage.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/coverage.yml) | The preset's own (MSVC on Windows) | Weekly and by hand (and on a pull request that changes it, publishing nothing): line coverage of the host tests on Linux (`host-coverage` with Emscripten/Node for `Integration.WebMixer` and an unprivileged `nobody` run of `PortAccessTest`, gcovr), macOS (`host-coverage`, gcovr) and Windows (`host-debug` under OpenCppCoverage), and of the macOS and Windows apps' own suites, merged into one report on the docs site. See [Code Coverage](coverage.md). |
| **`fuzz-pr.yml`** | — | `Unix Makefiles` (Clang) | Pull requests touching `src/`, `tests/fuzz/`, or the Embr/VMX dependency pins (`git diff --quiet` gate): builds `host-fuzz` on Ubuntu and fuzzes every target (`df01`..`df17`) for 30 s, uploading crashing inputs on failure. |
| **`fuzz-soak.yml`** | — | `Unix Makefiles` (Clang) | Weekly Ubuntu soak (1 h per target across `df01`..`df17`, at most 8 at a time, in 10-minute slices because AddressSanitizer keeps memory for every thread ever started) with compacted corpus caching via `-merge=1`, input minimization, and failure artifact upload. |

The workflows are laid out for wall-clock time without dropping coverage:

- **One firmware job per board** (on Ubuntu and Windows) builds every variant of the board (its debug and release presets, and debug again with Ninja): each build takes about a minute, so separate jobs would mostly spend runner start-up time, and runners are scarce (a public repository gets 20 jobs at once). The debug build fetches the toolchain and every source dependency, so the fetch path runs every time; on the Black Pill the other two reuse those downloads (`STM32_TOOLCHAIN_PATH`, `FETCHCONTENT_SOURCE_DIR_<NAME>`, which the Windows Visual Studio bridge passes on to its inner Ninja build).
- **`host-release` is its own job** on Ubuntu and Windows, and the board jobs need only it, so they don't wait for the sanitizer builds.
- **macOS runners are scarce**: five at a time for the whole account (VMX Deck, Embr and VMX share them), and GitHub's arm64 pool itself runs short, worst from about 14:00 to 21:00 UTC, when it cancels about a quarter of the jobs without ever starting them. Jobs asked for together are lost far more often than one asked for alone, so `ci-macos.yml` needs one runner for a pull request and two, one after the other, for a full run: one for the host presets, the app and the STM32 and RP2350 boards, one for the slower ESP32 boards. Each goes through its builds and boards in turn, and a failure doesn't stop the ones after it; the ESP32 job is skipped only if the first never got a runner, and runs when that one is retried. The nightly run is timed so that GitHub's usual six to ten hours' delay lands it in the quiet hours, and runs on main queue one behind another (`queue: max`).
- **ccache** (every host job, and the Clang build the lint jobs need) keeps compiled objects in the Actions cache. The cache is keyed on the toolchain (compiler and SDK versions, or the Windows image, since runner images roll out gradually and objects from one toolchain don't fit another), the preset and the generator; on Linux and macOS ccache checks the compiler by its `--version` rather than its file's timestamp, and leaves the working directory out of the hash. On Windows, Ninja takes ccache as its compiler launcher; the Visual Studio generator has none, so MSBuild runs a copy of ccache named `cl.exe` (`CMAKE_VS_GLOBALS`), one file per call. ccache can't cache `/Zi`'s shared PDB, so the Windows CI builds keep debug information in the objects (`/Z7`, `CMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded`). Outside CI, Visual Studio builds compile each project's files in parallel (`/MP`).
- **Builds run one job per core** (`CMAKE_BUILD_PARALLEL_LEVEL`): a bare `cmake --build --parallel` is `make -j` with no limit, which has run macOS runners out of processes.
- **clang-tidy runs one process per core** (`vmxdeck.py --run lint`, locally too), split across three jobs (`VMXDECK_LINT_SHARD=K/N`; together they lint every file).
- **A known failure stays visible without failing the run.** A caller of
  `_reusable-firmware.yml` can pass `e2e_known_failure` (an issue's URL) for a
  board: its 10-check suite still runs, a failure becomes a warning that links
  the issue, and the bootloader e2e still counts. None is currently active.
- **Jobs GitHub never starts are retried.** When GitHub runs short of macOS arm64 runners it cancels a queued job after about 15 minutes ("The job was not acquired by Runner of type hosted"). `rerun-unacquired.yml` runs after each CI workflow that ends failed or cancelled, and reruns it (up to five attempts in all) only if one of its jobs never got a runner; real failures and runs superseded by a newer push are left alone (`.github/scripts/rerun_unacquired.py`, which takes `--dry-run`).
- **On Windows, bash is Git's.** The MSVC environment step adds only vcvars' new directories to `PATH`, and a guard step fails the job if `bash` would resolve to the WSL launcher in `WindowsApps`.
- **Superseded pull-request runs are cancelled** when a new commit is pushed to the PR; every push to `main` runs in full.
