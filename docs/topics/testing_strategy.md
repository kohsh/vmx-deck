# Testing Strategy

Layered five-tier verification strategy spanning pure C11 wire & embedded client unit tests (`vmxdeck_wire_protocol`, `vmxdeck_client_core`), Standalone Asio transports (`vmxdeck_server_transport`), in-process protocol state machines (`vmxdeck::server::ServerSession`, `vmxdeck::server_test_client::ClientModel`), two-process host integration tests, and **full-ELF STM32F411CE hardware-in-the-loop emulation in Renode** executing the exact FreeRTOS `client.elf` binary against the real host `server`.

## Overview & Five-Tier Validation Pyramid

VMX Deck is architected so that every defect is caught at the fastest, cheapest layer capable of exposing it — from sub-millisecond sanitizer-instrumented C11 unit tests all the way up to full ARM Cortex-M4F instruction-level FreeRTOS emulation with virtual ST7789VW SPI LCD and rotary encoders — without requiring physical STM32 hardware or active OS audio playback.
*(Click any box in the diagrams below to jump directly to its API documentation.)*

@dot "Five-Tier Validation Pyramid"
digraph testing_pyramid {
    rankdir=TB;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=11, shape=box, style="rounded,filled", margin="0.18,0.10"];
    edge [fontname="Helvetica", fontsize=10, color="#6272a4"];

    subgraph cluster_l5 {
        label="Tier 5: Full-ELF STM32F411CE Emulation (Renode + Real server)";
        style="rounded,dashed";
        color="#ec4899";
        fontcolor="#6272a4";
        renode_e2e [label="sim/renode/run_e2e.py (10 Automated E2E Checks) & sim/run_emulator.py (Interactive SDL2)\nExact ARM Cortex-M4F client.elf + FreeRTOS V11.3.3 <-> USART1 or USB OTG_FS <-> server --mock-mixer\n(verifies NVIC, TIM11, SPI1+DMA2 ST7789VW, TIM3/4 encoders, PB3/8 debounce, TIM2 PWM, PC13 LED)", fillcolor="#fce7f3", color="#db2777", URL="\ref client/main.c"];
    }

    subgraph cluster_l4 {
        label="Tier 4: Two-Process Black-Box Host Integration (CTest + Python)";
        style="rounded,dashed";
        color="#bd93f9";
        fontcolor="#6272a4";
        int_tcp [label="Integration.TwoProcessTcpLifecycle\nserver --mock-mixer <-> server_test_client --headless\n(connect, commands, SIGKILL, relaunch)", fillcolor="#f3e8ff", color="#9333ea", URL="\ref vmxdeck::server_transport::TcpServerTransport"];
        int_pty [label="Integration.TwoProcessSerialPty (macOS)\nserver --serial <-> bridged POSIX PTY <-> server_test_client --serial\n(verifies real SerialTransport end-to-end)", fillcolor="#f3e8ff", color="#9333ea", URL="\ref vmxdeck::server_transport::SerialTransport"];
    }

    subgraph cluster_l3 {
        label="Tier 3: In-Process Host Protocol & State-Machine Tests (GoogleTest)";
        style="rounded,dashed";
        color="#3b82f6";
        fontcolor="#6272a4";
        srv_test [label="ServerSessionTest\nFakeVmx -> VmxBridge -> ServerSession\n(snapshots, deltas, ACK/NACK, peak coalescing, heartbeat, reboot)", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server::ServerSession"];
        wire_golden [label="ServerWireGoldenTest\nScripted FakeVmx scenario,\nrecorded wire transcript", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server::VmxBridge"];
        cli_test [label="ClientModelTest\nServerSession <-> InMemoryTransport <-> ClientModel\n(full mirror sync, commands, peaks, link drop & reconnect)", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server_test_client::ClientModel"];
    }

    subgraph cluster_l2 {
        label="Tier 2: Host Transport Abstraction, OS I/O & Front-Panel Sim Core (GoogleTest)";
        style="rounded,dashed";
        color="#10b981";
        fontcolor="#6272a4";
        tr_test [label="TransportTest\nInMemoryTransport (chunking) | TcpServer/Client (come-and-go, auto-reconnect)\nSerialTransport (macOS PTY bidirectional stream)", fillcolor="#d1fae5", color="#059669", URL="\ref vmxdeck_server_transport"];
        fp_test [label="ClientFrontPanelSimTest\nPanel layout | FrontPanelInputController\nHost sidebar", fillcolor="#d1fae5", color="#059669", URL="\ref vmxdeck_client_front_panel_sim"];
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
| FreeRTOS `V11.3.3` scheduling, `SVC`/`PendSV`/`SysTick`, mutexes, task stack HWM | No (host has no RTOS) | **Yes** (real Cortex-M4F kernel execution) |
| NVIC interrupt priority nesting (`>= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`), `TIM11` HAL timebase | No | **Yes** (real NVIC & timer IRQs) |
| `USART1` RXNE/TXE ISRs, `SPI1` + `DMA2_Stream3` + `__REV16` byte-swap, ST7789VW commands | No | **Yes** (real peripheral register & DMA path) |
| USB `OTG_FS` through the STM32 HAL PCD driver: enumeration, CDC bulk data, suspend and resume | Driver logic only (`ClientDriversTest`, mock PCD) | **Yes** (HAL IRQ handler against `EmbrUsbOtgFs.cs`) |
| `TIM3`/`TIM4` quadrature encoder counters, `PB3`/`PB8` debouncer, `TIM2_CH2` PWM backlight duty | No | **Yes** (real GPIO/timer reads & `CCR2` inspection) |

---

## In-Process Deterministic Harness (Tiers 1–3)

Host audio backends (`CoreAudio` on macOS, `WASAPI` on Windows) depend on hardware devices,
OS permissions (TCC), and active media playback, and are unavailable on headless Linux CI
runners. To test every edge case deterministically and cleanly under **AddressSanitizer**
and **ThreadSanitizer**, Tier 1 compiles the exact zero-allocation C11 libraries
(`vmxdeck_wire_protocol` and `vmxdeck_client_core`) natively on host, and Tier 3 wires the real production
`vmxdeck::server::VmxBridge`, `vmxdeck::server::ServerSession`, and `vmxdeck::server_test_client::ClientModel`
over `vmxdeck::server_transport::InMemoryTransport` and a controllable
[`FakeVmx`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/FakeVmx.h) mixer:

@dot "In-Process Deterministic Test Harness"
digraph inprocess_harness {
    rankdir=LR;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=11, shape=box, style="rounded,filled", margin="0.16,0.10"];
    edge [fontname="Helvetica", fontsize=10, color="#475569"];

    fake [label="FakeVmx\n(Deterministic AudioDevice\n& AudioSession triggers)", fillcolor="#fef3c7", color="#d97706", URL="https://github.com/kohsh/vmx-deck/blob/main/tests/unit/FakeVmx.h"];
    bridge [label="VmxBridge\n(Real handle map,\nobservers, peak batching)", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server::VmxBridge"];
    session [label="ServerSession\n(Real handshake, snapshots,\nheartbeats, ACK/NACK)", fillcolor="#dbeafe", color="#2563eb", URL="\ref vmxdeck::server::ServerSession"];
    mem [label="InMemoryTransport\n(Linked pair + 1-byte chunking\n+ raw fault injection)", fillcolor="#d1fae5", color="#059669", URL="\ref vmxdeck::server_transport::InMemoryTransport"];
    client [label="ClientModel\n(or raw frame driver\nin ServerSessionTest)", fillcolor="#f3e8ff", color="#9333ea", URL="\ref vmxdeck::server_test_client::ClientModel"];

    fake -> bridge [label="vmx callbacks", dir=both];
    bridge -> session [label="vmxdeck_message_t", dir=both];
    session -> mem [label="COBS frames", dir=both];
    mem -> client [label="chunked bytes", dir=both];
}
@enddot

Key fault-injection capabilities exercised by Tiers 1–3:
- **1-byte RX fragmentation:** `vmxdeck::server_transport::InMemoryTransport::setMaxReceiveChunkSize()`
  delivers every wire byte individually to verify streaming COBS + CRC-16 reassembly in
  `vmxdeck_frame_decoder_feed()`.
- **Corrupted wire bytes & oversize bursts:** `vmxdeck::server_transport::InMemoryTransport::injectIncomingBytes()`
  feeds flipped CRC bits and garbage streams to verify `vmxdeck_frame_decoder_t` self-synchronizes
  at the next `VMXDECK_FRAME_DELIMITER` (`0x00`) boundary.
- **Simulated link drops & client reboots:** `vmxdeck::server_transport::InMemoryTransport::disconnect()` /
  `vmxdeck::server_transport::InMemoryTransport::connect()` and unsolicited `VMXDECK_MSG_CLIENT_HELLO` frames
  exercise `vmxdeck::server::ServerSession::sessionEpoch()` increments, peak-sampling gating via
  `vmxdeck::server::VmxBridge::setActivePeakSamplingPeriod()`, and atomic snapshot resynchronization.
- **Headless framebuffer verification at several panel sizes:** `ClientUiTest` invokes
  `vmxDeckUiRender()` with ping-pong strip buffers, asserting zero out-of-bounds flushes, distinct
  renders across all 5 `vmxDeckAppMode_t` screens, `vmxDeckUiPeakDirtyMask()` strip culling, and all-black
  sleep blackout. The parameterized `ClientUiReflowTest` repeats this for seven
  `vmxDeckUiDisplaySpec_t` sizes (240×240 up to 800×480, 15–40 px strips), checks that the header and
  footer border rows stay intact in every mode, and that a peak-only redraw of the
  `vmxDeckUiPeakDirtyMask()` strips gives exactly the frame a full redraw does. It also pins the
  viewport sizes (`vmxDeckUiMixerListRows()`, `vmxDeckUiFaderBankColumns()`) and rejects unsupported specs.
- **Pixel-exact 320×240 golden frames:** `ClientUiGoldenTest` renders 18 screens with `vmxDeckUiRender()`
  (every mode, all three Diagnostics pages, every Settings row, scrolled lists, mute / read-only rows,
  waiting overlays, sleep) and compares a 64-bit FNV-1a hash of each framebuffer with values
  recorded from the reference layout. It also pins `vmxDeckUiPeakDirtyMask()` per mode. Any change to
  what the Black Pill panel shows fails it; a deliberate visual change updates the table, and the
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
        sock [label="OS Loopback TCP\n127.0.0.1:<ephemeral>", shape=ellipse, fillcolor="#e2e8f0", color="#64748b", URL="\ref vmxdeck::server_transport::TcpServerTransport"];
        cli_tcp [label="server_test_client --headless\n(Run 1 -> SIGKILL -> Run 2)\nstdin cmds / stdout EVENTs", fillcolor="#f3e8ff", color="#9333ea", URL="\ref vmxdeck::server_test_client::runHeadless()"];

        srv_tcp -> sock [dir=both];
        sock -> cli_tcp [dir=both];
    }

    subgraph cluster_pty {
        label="Integration.TwoProcessSerialPty (macOS)";
        style="rounded";
        color="#10b981";
        fontcolor="#047857";

        srv_pty [label="server process\n--mock-mixer --serial /dev/ttysA", fillcolor="#dbeafe", color="#2563eb", URL="\ref server/main.cpp"];
        pty_bridge [label="Python PTY Bridge\nos.openpty() A <-> B\n(raw byte pump)", shape=ellipse, fillcolor="#d1fae5", color="#059669", URL="\ref vmxdeck::server_transport::SerialTransport"];
        cli_pty [label="server_test_client --headless\n--serial /dev/ttysB", fillcolor="#f3e8ff", color="#9333ea", URL="\ref vmxdeck::server_test_client::runHeadless()"];

        srv_pty -> pty_bridge [dir=both];
        pty_bridge -> cli_pty [dir=both];
    }
}
@enddot

---

## Full-ELF STM32F411CE Hardware-in-the-Loop Emulation (Tier 5)

Tier 5 closes the gap between host-compiled unit tests and physical Black Pill hardware by loading the
**exact cross-compiled firmware** (with zero `#ifdef SIMULATOR` branches) into
[Renode](https://renode.io/), as a deck runs it: the USB bootloader, which starts
`build/firmware-debug/src/client/client.bin` on trial from its slot, loaded from the full image a
release ships (`sim/renode/deck_firmware.py`), so the app must keep the bootloader's watchdog fed
and confirm itself. The emulated STM32F411CE executes real ARM Cortex-M4F
instructions, boots **FreeRTOS `V11.3.3`** (`ProtocolTask`, `InputTask`, `DisplayTask`), talks over
emulated `USART1` (`PA9`/`PA10`), or USB-C through an emulated `OTG_FS` controller and computer
(`EmbrUsbOtgFs.cs`), to the real host `server` executable, drives `SPI1` + `DMA2_Stream3`
into a custom C# `ST7789VW` SPI peripheral (`EmbrPanelBridge.cs`), reads hardware quadrature counters
(`TIM3`/`TIM4`) and pushbuttons (`PB3`/`PB8`), and updates `TIM2_CH2` PWM (`PA1`) and `PC13`.

@dot "Tier 5 Full-ELF Renode Emulation Topology"
digraph renode_hil {
    rankdir=LR;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=11, shape=box, style="rounded,filled", margin="0.16,0.10"];
    edge [fontname="Helvetica", fontsize=10, color="#475569"];

    srv [label="Host server process\n(--mock-mixer or CoreAudio/WASAPI)\n127.0.0.1:9000", fillcolor="#dbeafe", color="#2563eb", URL="\ref server/main.cpp"];

    subgraph cluster_renode {
        label="Renode STM32F411CE Emulator (stm32f411ce_vmxdeck.repl)";
        style="rounded";
        color="#db2777";
        fontcolor="#9d174d";

        elf [label="Exact client.elf (ARM Cortex-M4F)\nFreeRTOS V11.3.3 | TIM11 | vmxdeck_client_core\nProtocolTask | InputTask | DisplayTask", fillcolor="#fce7f3", color="#db2777", URL="\ref client/main.c"];
        usart [label="STM32_UART (USART1)\nRXNE ring + TXE ISR", fillcolor="#ffedd5", color="#ea580c", URL="\ref serial_uart.h"];
        hw [label="EmbrPanelBridge.cs\nSPI1+DMA2 ST7789VW Decoder\nTIM3/4 Enc + PB3/8 + TIM2 CCR2 + PC13", fillcolor="#fef3c7", color="#d97706", URL="\ref st7789.h"];

        usart -> elf [label="IRQ 37", dir=both];
        elf -> hw [label="SPI1/DMA2/GPIO/TIM", dir=both];
    }

    panel [label="client_front_panel_sim (SDL2 GUI)\nor run_e2e.py (Headless 10-Check Suite)\n127.0.0.1:9100", fillcolor="#d1fae5", color="#059669", URL="\ref client_front_panel_sim/main.cpp"];

    srv -> usart [label="COBS + CRC-16\n(TCP UART relay)", dir=both];
    hw -> panel [label="RGB565 + BL + LED ->\n<- Knob detents & SW", dir=both];
}
@enddot

The automated headless suite [`sim/renode/run_e2e.py`](https://github.com/kohsh/vmx-deck/blob/main/sim/renode/run_e2e.py) verifies 10 full-system assertions against the deck:
1. **FreeRTOS Boot & Initial Display Flush:** Confirms `client.elf` boots `vTaskStartScheduler()`, runs `vmxdeck_st7789_init()`, flushes all 10 ping-pong strips over `SPI1`+`DMA2_Stream3`, and powers `TIM2_CH2` backlight to `100%`. The panel size comes from the board's `spec.h` (read by `tools/board/board_spec.py`), and the suite fails with an explicit message if `EmbrPanelBridge.cs` frames advertise a different size, i.e. if the `.repl` panel `width:` / `height:` drift from the board package.
2. **Handshake & Snapshot Sync:** Connects the `USART1` relay to `server --mock-mixer`, confirms `VMXDECK_MSG_CLIENT_HELLO` → `VMXDECK_MSG_SERVER_HELLO` → `VMXDECK_MSG_SNAPSHOT_BEGIN`/`END`, asserts `PC13` LED turns solid ON, and confirms the LCD transitions from Waiting to synced Mixer List.
3. **Hardware Encoder Volume Control:** Injects `+5` detents into `TIM3` (Encoder 2) and asserts the real `server` logs `RX SET_DEVICE_VOLUME -> ACK(OK)`.
4. **Hardware Pushbutton Mute Toggle:** Drives `PB3` low/high across the `20 ms` debouncer (`vmxdeck_encoder_poll()`) and asserts the real `server` logs `RX SET_DEVICE_MUTE -> ACK(OK)`.
5. **Settings PWM Backlight Control:** Cycles to Settings mode via `PB8`, navigates to `LCD Backlight PWM`, turns Encoder 2 `-3` detents, and verifies real `TIM2->CCR2` drops from `100%` to `70%`.
6. **All 5 Modes Distinctly Rendered:** Cycles through Mixer List, Focus Big VU, Console Fader Bank, Settings, and Link Diagnostics, verifying SHA-256 distinct 320×240 RGB565 framebuffers decoded off the `SPI1` wire.
7. **Long-Press Sleep & Wake:** Holds `PB8` low past `VMXDECK_BTN_LONG_PRESS_MS` (`700 ms`), asserts `TIM2->CCR2 == 0%` and an all-black framebuffer, then nudges Encoder 1 and verifies immediate wake back to `70%` backlight.

Checks 8-10 boot the deck again on USB-C (`vmxdeck_client_usb.resc`): `EmbrUsbOtgFs.cs` models the `OTG_FS` controller and the computer on the other end of the cable, and the server runs with a 3 s heartbeat timeout.

8. **USB Enumeration:** The firmware finds the `OTG_FS` core, picks USB over `USART1`, and the emulated computer configures its CDC device (descriptors, address, `SET_CONFIGURATION`).
9. **Idle Suspend, Then Open:** The computer suspends the bus before any app has the port open (macOS does this to an idle device), then an app opens it (resume, `SET_LINE_CODING`, DTR): the deck must say hello and sync.
10. **Sleep and Wake:** The computer suspends the bus for longer than the heartbeat timeout (a closed laptop lid), so the server drops the session, then resumes it without reconfiguring the deck or repeating DTR, as a real host does: the deck must say hello again and resync.

Both 9 and 10 fail on the firmware before the suspend fix (it forgot its configuration on suspend, so it stayed silent after resume).

---

## Detailed Test Suite Inventory

| Tier | Suite & Source File | Target Library / Binary | Purpose & Key Scenarios Verified |
| :-: | :--- | :--- | :--- |
| **1** | **FrameTest** ([`tests/unit/FrameTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/FrameTest.cpp)) | `vmxdeck_wire_protocol` (`frame.h`) | Exercises `vmxdeck_frame_encode()`, `vmxdeck_frame_decoder_init()`, and `vmxdeck_frame_decoder_feed()` on single-byte streaming round-trips, back-to-back frames with idle `VMXDECK_FRAME_DELIMITER` bytes, CRC corruption rejection + next-frame recovery, oversize garbage burst recovery, and short-packet rejection. |
| **1** | **CodecTest** ([`tests/unit/CodecTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/CodecTest.cpp)) | `vmxdeck_wire_protocol` (`codec.h`, `vmx_serial_if.h`) | Exercises `vmxdeck_uq1_15_from_float()`, `vmxdeck_uq1_15_to_float()`, `vmxdeck_uq1_15_clamp()`, `vmxdeck_copy_name()`, `vmxdeck_encode_packet()`, and `vmxdeck_decode_packet()` for UTF-8-safe truncation, round-trip encode/decode of every `vmxdeck_msg_type_t` (including `VMXDECK_MAX_PEAK_BATCH_ENTRIES`), and strict rejection of invalid versions, trailing bytes, invalid enums, and bad bitmasks. |
| **1** | **ClientAuthTest** ([`tests/unit/ClientAuthTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientAuthTest.cpp)) | `vmxdeck_client_auth` (`vmxdeck::client_auth`) | Checks `Sha256` against the NIST vectors (including a million `a`s) and `equalConstantTime()`, and `PairingStore`: a code pairs once and issues a token that authenticates, `approve()` pairs without one, wrong and revoked tokens fail, codes expire (on an injected clock) and are cancelled after five wrong guesses, names are cleaned, paired devices survive a reload from the file, and the 64-device cap drops the least recently seen. |
| **1** | **SecureChannelTest** ([`tests/unit/SecureChannelTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/SecureChannelTest.cpp)) | `vmxdeck_secure_channel`, `vmxdeck_client_auth` (`HostKey`), `vmxdeck_server_transport` (secure transports) | The channel's records round-trip both ways in any chunks and hide their plaintext; altered, replayed, reordered and over-long records, a bad hello and a weak (all-zero) key fail; both ends agree on the host key; the host key survives a reload from its file and a damaged file is reported, not replaced. `SecureTransportTest`: a secure client and host talk in plain frames above, with what the host sent early held until the handshake; a client pinned to another key gets nothing; a plain client is dropped only when encryption is required. |
| **1** | **ClientCoreTest** ([`tests/unit/ClientCoreTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientCoreTest.cpp)) | `vmxdeck_client_core` (`client_state.h`, `client_proto.h`, `client_app.h`) | Exercises `vmxdeck_client_state_apply_message()` default-first ordering and selection cursor persistence, `vmxdeck_client_state_tick_peaks()` dwell & decay, `vmxdeck_client_proto_request_volume()` 25 Hz coalescing, the volume hold (stale host echoes don't pull a control back mid-gesture or cost encoder detents; the host's value wins after `VMXDECK_CLIENT_VOL_HOLD_MS`), link timeout reconnect, reconnecting after the host dropped the session while the computer slept, and resyncing after a USB suspend and resume whether or not the host dropped the session meanwhile (both against a real `ServerSession`), read-only session guards, Settings actions, and long-press sleep/wake. |
| **1** | **ClientUiGoldenTest** ([`tests/unit/ClientUiGoldenTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientUiGoldenTest.cpp)) | `vmxdeck_client_core` (`client_ui.h`) | Pins the reference 320×240 output: FNV-1a hashes of 18 full `vmxDeckUiRender()` framebuffers (all modes, pages, Settings rows, scroll offsets, mute / read-only rows, waiting overlays, sleep) and the per-mode `vmxDeckUiPeakDirtyMask()` values, so layout refactors must stay pixel-identical. |
| **1** | **ClientUiTest** ([`tests/unit/ClientUiTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientUiTest.cpp)) | `vmxdeck_client_core` (`gfx.h`, `client_ui.h`, `client_app.h`) | Exercises `vmxDeckUiRender()` with ping-pong strip buffers at 320×240 and, through `ClientUiReflowTest`, six other `vmxDeckUiDisplaySpec_t` sizes: bounds safety, distinct frames across all 5 `vmxDeckAppMode_t` modes, intact header/footer borders, `vmxDeckUiPeakDirtyMask()` partial redraws matching full redraws, viewport sizes fed to `vmxDeckClientAppSetViewport()`, spec validation, and all-black sleep blackout. |
| **2** | **SerialPortWatcherTest** ([`tests/unit/SerialPortWatcherTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/SerialPortWatcherTest.cpp)) | `vmxdeck_server_transport` (`vmxdeck::server_transport`) | Exercises `vmxdeck::server_transport::SerialPortWatcher` over a fake port list: matching ports reported as they are plugged in and unplugged (non-VMX Deck ports ignored), ports present at start reported before `start()` returns, `stop()` reporting nothing and `start()` reporting afresh, and a fixed port present while running. |
| **2** | **TcpListenerTest** ([`tests/unit/TcpListenerTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/TcpListenerTest.cpp)) | `vmxdeck_server_transport` (`vmxdeck::server_transport`) | Exercises `vmxdeck::server_transport::TcpListener` over loopback TCP: several clients served at once, each by its own single-use transport; the connection cap turning extra clients away and freeing slots when clients leave; `stop()` disconnecting every client and `start()` listening again; a server-side disconnect; and an invalid bind address. |
| **2** | **WebListenerTest** ([`tests/unit/WebListenerTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/WebListenerTest.cpp)) | `vmxdeck_web_service` (`vmxdeck::web_service`) | Exercises `vmxdeck::web_service::WebListener` over loopback, using the minimal client in [`tests/support/WebSocketTestClient.h`](https://github.com/kohsh/vmx-deck/blob/main/tests/support/WebSocketTestClient.h): the page served from the asset table (and nothing outside it); several requests over one keep-alive connection, a 404 not leaking into the next response; binary messages carried both ways, including ones past the short length; bytes sent before `start()` kept for it; the connection cap refusing extra clients and freeing slots; a client close reported once; `stop()` disconnecting everyone and `start()` listening again; SIGINT still reaching the process's own handler (Crow's signal handling is off); and an invalid bind address. |
| **1** | **WebOriginPolicyTest** ([`tests/unit/WebOriginPolicyTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/WebOriginPolicyTest.cpp)) | `vmxdeck_web_service` (`WebOriginPolicy.h`) | Allows IP literals, `localhost`, `.local` and one-word `Host` names and refuses public names (DNS rebinding); a WebSocket `Origin`, when sent, must match its `Host`. |
| **1** | **WebAssetsTest** ([`tests/unit/WebAssetsTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/WebAssetsTest.cpp)) | `vmxdeck_web_assets` (`vmxdeck::web_assets`) | Exercises `vmxdeck::web_assets::findWebAsset()`: the page's files embedded with their content types, nothing outside the page found, and the `.wasm` module present exactly when `vmxdeck::web_assets::hasWebClientModule()` says so (skipped when the `web` preset was not built first). |
| **2** | **TransportTest** ([`tests/unit/TransportTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/TransportTest.cpp)) | `vmxdeck_server_transport` (`vmxdeck::server_transport`) | Exercises `vmxdeck::server_transport::InMemoryTransport` bidirectional delivery and 1-byte chunking; `vmxdeck::server_transport::TcpServerTransport` / `vmxdeck::server_transport::TcpClientTransport` connect → send → drop → re-accept come-and-go lifecycle and auto-reconnect; and `vmxdeck::server_transport::SerialTransport` bidirectional streaming and hot-plug port resolution over a raw PTY from Embr's [`embr::sim_test_support`](https://github.com/kohsh/embr/blob/main/src/sim/test_support/README.md) (macOS today; the PTY tests `GTEST_SKIP()` where `PseudoTerminal::isSupported()` is false). |
| **2** | **ClientFrontPanelSimTest** ([`tests/unit/ClientFrontPanelSimTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientFrontPanelSimTest.cpp)) | `vmxdeck_client_front_panel_sim_core` (`vmxdeck::client_front_panel_sim`) | Exercises `vmxdeck::client_front_panel_sim::computePanelLayout()` (the 320×240 panel reproduces the original 700×692 enclosure; larger panels keep the LCD centred and the knobs below it, inside the window), the `vmxdeck::client_front_panel_sim::FrontPanelInputController` wheel/drag/click/long-press state machine, and `vmxdeck::client_front_panel_sim::HostSidebar` (layout, what each state enables, the package, fault and timing choices). The bridge's wire format, its client, the USB host link and the fault injection are Embr's, tested there. |
| **3** | **ServerSessionTest** ([`tests/unit/ServerSessionTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ServerSessionTest.cpp)) | `vmxdeck_server` (`vmxdeck::server`) | Exercises `vmxdeck::server::VmxBridge` and `vmxdeck::server::ServerSession` on `VMXDECK_MSG_CLIENT_HELLO` → `VMXDECK_MSG_SERVER_HELLO` + snapshot (`vmxdeck::server::VmxBridge::buildSnapshot()`) under 1-byte chunking; live deltas; client commands (`vmxdeck::server::VmxBridge::executeCommand()`) with `VMXDECK_MSG_ACK`/`VMXDECK_MSG_NACK`; `VMXDECK_MSG_PEAK_BATCH` coalescing; `VMXDECK_MSG_PING`/`VMXDECK_MSG_PONG`, heartbeat timeout, a goodbye in reply to a ping without a session, and reboot resync; pairing by code and by approval (`approvePairing()`); and the `vmxdeck::server::ServerSessionConfig::statusCallback` reports (link up, session opened with its epoch, session closed, link down). |
| **3** | **WebClientTest** ([`tests/unit/WebClientTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/WebClientTest.cpp)) | `vmxdeck_web_client` (`vmxdeck::web_client`) | Drives the browser client glue (`web_client.h`) on the host against a real `vmxdeck::server::ServerSession` over `InMemoryTransport`, moving bytes as the page's WebSocket handlers do: handshake and snapshot read through the accessors (names, volumes, default device, controllable and read-only sessions); volume and mute reaching the fake mixer, clamping and NaN; peaks following the requested period and decaying as the page ticks; link down and up; and out-of-range reads and noise. |
| **3** | **AppCoreTest** ([`tests/unit/AppCoreTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/AppCoreTest.cpp)) | `vmxdeck_app_core` (`vmxdeck::app_core`) | Exercises `vmxdeck::app_core::AppCore` on the mock mixer: an empty handle answering every call harmlessly; running the mixer observer and the TCP source together (snapshot, events, a volume command, animated peaks, the C wake handler); applying settings at run time, a failing TCP bind reported through `lastError()`, and copies sharing one core; and the web mixer: on by default, the embedded page served when on, switched off without touching TCP, and a failing bind reported; and deck firmware: the bundled package offered only to older decks under a bootloader, while device management may install any package (a reinstall or a downgrade) on such a deck, reads a package's version, board and flags, refuses another board's package, and names the board. |
| **3** | **ClientHostTest** ([`tests/unit/ClientHostTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientHostTest.cpp)) | `vmxdeck_host_service` (`vmxdeck::host_service`) | Exercises `vmxdeck::host_service::ClientHost`: a VMX Deck device on a PTY (played by a `MockWireClient` over the PTY master) and two TCP clients served at once, with a change made by one seen by the others; switching TCP off dropping only the TCP clients; VMX Deck devices served as a fake port list plugs and unplugs them, with the CLI's waiting and auto-detect log lines; unplug returning the serial source to waiting and replug serving again; TCP clients coming and going, each removed when it leaves, with session epochs that keep counting across clients; and source errors, run-time switching, restart and the wake callback. The PTY tests `GTEST_SKIP()` where `PseudoTerminal::isSupported()` is false; and the web source: the page served over HTTP, a browser (the page's `vmxdeck::web_client` C glue over a test WebSocket) handshaking, reading the mixer and setting a volume, switching the source off dropping it, a browser leaving being removed, and a bad bind address reported while TCP keeps running. Over this computer's network address (skipped without one), a plain client is dropped, an encrypted client pinned to the host key must pair first, a client on loopback need not, and revoking a device drops only its client. |
| **3** | **LocalMixerObserverTest** ([`tests/unit/LocalMixerObserverTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/LocalMixerObserverTest.cpp)) | `vmxdeck_local_mixer` (`vmxdeck::local_mixer`) | Exercises `vmxdeck::local_mixer::LocalMixerObserver` over a `FakeVmx` mixer: start-up announcements with full, untruncated records; ordered mixer-side changes; devices and sessions coming and going (a removed device's sessions first); command outcomes (clamping, unknown targets, read-only sessions, NaN, backend failure); peaks that follow the peak period and keep the latest level; one wake per drained batch; an undrained queue collapsing into a single `Resync`; stop and re-seed; running beside a `vmxdeck::server::VmxBridge` on one host; and `setWakeCallback()` waiting for a call in flight. |
| **3** | **AppVolumeMemoryTest** ([`tests/unit/AppVolumeMemoryTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/AppVolumeMemoryTest.cpp)) | `vmxdeck_volume_memory` (`vmxdeck::volume_memory`) | Exercises `vmxdeck::volume_memory::AppVolumeMemory` over a `FakeVmx` mixer: an app's remembered volume set on its session when it appears, and on apps already playing when it starts; changes from anywhere remembered and written soon after, and on stop; a relaunched app getting its last volume; waiting for full control (macOS's pending authorization) before restoring or remembering; a change after a restore remembered; sessions it can't control and mute changes left alone; an unreadable file reported while it keeps running. |
| **1** | **AppVolumeStoreTest** ([`tests/unit/AppVolumeStoreTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/AppVolumeStoreTest.cpp)) | `vmxdeck_volume_memory` (`AppVolumeStore`, `appVolumeKey()`) | App keys (system sounds, then icon path, then name; always one line); volumes clamped and rounded to the file's ten-thousandths; the exact file written and read back, its folder made, no temporary file left; unreadable lines skipped, a foreign file refused, a missing one empty; the least recently changed app forgotten first, and recency kept across a save. |
| **3** | **MixerHostTest** ([`tests/unit/MixerHostTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/MixerHostTest.cpp)) | `vmxdeck_mixer_host` (`vmxdeck::mixer_host`) | Exercises `vmxdeck::mixer_host::MixerHost` peak rate arbitration over a `FakeVmx` mixer: sampling starts off; the shortest non-zero `vmxdeck::mixer_host::PeakRateRequest` wins and withdrawing it falls back to the next; the mixer is only called when the effective period changes; moved-from requests are inert; requests may outlive the host; and 8 threads creating and updating requests settle back to 0. |
| **3** | **MockVolumeMixerTest** ([`tests/unit/MockVolumeMixerTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/MockVolumeMixerTest.cpp)) | `vmxdeck_mixer_mock` (`vmxdeck::mixer_mock`) | Exercises `vmxdeck::mixer_mock::MockVolumeMixer`: its two devices and two sessions with their names, defaults, volumes and PIDs; volume and mute changes; and peak animation that runs only while a non-zero sampling period is set. |
| **3** | **ServerWireGoldenTest** ([`tests/unit/ServerWireGoldenTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ServerWireGoldenTest.cpp)) | `vmxdeck_server` (`vmxdeck::server`) | Pins the exact wire stream `vmxdeck::server::VmxBridge` + `vmxdeck::server::ServerSession` send for a scripted `FakeVmx` scenario (handshake and snapshots, mixer-side updates, accepted and rejected commands, sessions and devices coming and going, ping, peak period and peaks, re-handshake): every frame is compared with a recorded transcript, per step as a sorted set with sequence numbers zeroed, so server refactors must stay byte-identical on the wire. |
| **3** | **VmxBridgeSharingTest** ([`tests/unit/VmxBridgeSharingTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/VmxBridgeSharingTest.cpp)) | `vmxdeck_server` (`vmxdeck::server`) | Runs several `vmxdeck::server::VmxBridge`s on one `vmxdeck::mixer_host::MixerHost`, as the multi-client host does: each bridge sees every mixer change, the mixer samples at the shortest peak period any bridge wants, stopping one bridge (or a client sending `VMXDECK_MSG_SET_PEAK_PERIOD` 0) leaves the others' peaks running, and the last one stopping turns sampling off. |
| **1** | **HostConfigTest** ([`tests/unit/HostConfigTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/HostConfigTest.cpp)) | `vmxdeck_server_app` (`HostConfig.h`) | Exercises `vmxdeck::server::makeClientHostConfig()`: the defaults serve auto-detected serial only, and every option (sources, bind address, port, client cap, serial port and baud, the web mixer's port and bind address, peak period, heartbeat timeout, log sink) maps onto the `vmxdeck::host_service::ClientHostConfig`, with the embedded page as the web source's assets. |
| **1** | **ServerOptionsTest** ([`tests/unit/ServerOptionsTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ServerOptionsTest.cpp)) | `vmxdeck_server_app` (`ServerOptions.h`) | Exercises `vmxdeck::server::parseServerOptions()` defaults (auto-serial mode, port/baud/period/timeout defaults), TCP mode with every option, explicit vs. `auto` serial selection, `--tcp` and `--serial` combining, `--max-clients`, `--web` (off by default; a bare `--web` takes port 8080, binds `0.0.0.0` unless `--web-bind` says otherwise, and adds to the other sources), unknown and malformed arguments, and `--help` output with a zero exit code. |
| **1** | **TestClientOptionsTest** ([`tests/unit/TestClientOptionsTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/TestClientOptionsTest.cpp)) | `vmxdeck_server_test_client_app` (`TestClientOptions.h`) | Exercises `vmxdeck::server_test_client::parseTestClientOptions()` defaults, every option in TCP and serial mode, rejection of malformed `--tcp` endpoints (missing host/port, port 0 or >65535, non-numeric), `--tcp`/`--serial` mutual exclusion, `--help`, and `parseHostPort()` splitting at the last colon. |
| **3** | **ClientModelTest** ([`tests/unit/ClientModelTest.cpp`](https://github.com/kohsh/vmx-deck/blob/main/tests/unit/ClientModelTest.cpp)) | `vmxdeck_server_test_client` (`vmxdeck::server_test_client`) | Exercises `vmxdeck::server::ServerSession` ↔ `vmxdeck::server_test_client::ClientModel` end-to-end mirror synchronization (`vmxdeck::server_test_client::ClientSnapshot`), command round-trips, live peak meter updates, `vmxdeck::server_test_client::ClientModel::rehandshake()` epoch bump, and transport disconnect → reconnect state recovery. |
| **4** | **Integration.TwoProcessTcpLifecycle** ([`tests/integration/test_tcp_lifecycle.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/integration/test_tcp_lifecycle.py)) | `server/main.cpp` + `server_test_client/main.cpp` | Real OS two-process lifecycle over ephemeral localhost TCP (`vmxdeck::server_transport::TcpServerTransport` ↔ `vmxdeck::server_transport::TcpClientTransport`): handshake, snapshot sync, device/session volume & mute commands, `vmxdeck::server_test_client::ClientModel::rehandshake()`, abrupt client `SIGKILL`, server survival, and clean second client launch (`epoch=2`). |
| **4** | **Integration.TwoProcessSerialPty** ([`tests/integration/test_serial_pty.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/integration/test_serial_pty.py)) | `server/main.cpp` + `server_test_client/main.cpp` | macOS end-to-end `vmxdeck::server_transport::SerialTransport` verification across two bridged POSIX PTYs (`server --serial` ↔ `server_test_client --serial`): handshake, snapshot, volume command round-trip, and clean shutdown. |
| **4** | **Integration.WebMixer** ([`tests/integration/test_web_mixer.mjs`](https://github.com/kohsh/vmx-deck/blob/main/tests/integration/test_web_mixer.mjs)) | `server/main.cpp` + the web page | Node 22+ plays two browsers against `server --mock-mixer --web`: fetches the page, the loader and the `.wasm` the server serves (and a 404 for anything else), imports that loader, opens `/ws` with each browser (one encrypted, one plain, as loopback allows), checks that a browser pinned to another host key is refused and one pinned to the right key syncs, syncs the mock mixer, and checks that peaks arrive and that a volume and a mute set by one browser reach the other through the host; then the server must exit cleanly on SIGINT. Skipped (exit 77) when the server was built without the `.wasm`. |
| **4** | **Tools.Changelog** ([`tests/tools/test_changelog.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/tools/test_changelog.py)) | `tools/release/changelog.py` | Commit subjects map to changelog headings (feat, fix, perf, breaking `!`; internal types left out), sections render in a fixed order, a new release goes first, `extract` returns exactly one release's notes, and `CHANGELOG.md` has a section for every release tag. |
| **4** | **Tools.FirmwareTools** ([`tests/tools/test_firmware_tools.py`](https://github.com/kohsh/vmx-deck/blob/main/tests/tools/test_firmware_tools.py)) | `tools/firmware/full_image.py`, `install_bootloader.py` | The full image puts the bootloader at the start of flash and the package in the slot (header, erased state words, body) with valid Intel HEX records, and refuses what doesn't fit; the one-time install refuses read protection, removes write protection before erasing, and sets exactly the option bytes the bootloader reports (WRP 0-2, BOR 3, RDP 0, software watchdog). |
| **5** | **Renode Full-ELF E2E** ([`sim/renode/run_e2e.py`](https://github.com/kohsh/vmx-deck/blob/main/sim/renode/run_e2e.py)) | The bootloader + exact `client` + `server/main.cpp` | 10-check hardware-in-the-loop verification of the real STM32F411CE FreeRTOS binary inside Renode: boot & ST7789VW SPI1+DMA2 flush, `USART1` handshake/snapshot + `PC13` LED, `TIM3` encoder volume & `PB3` mute commands, `TIM2_CH2` PWM dimming, all 5 mode framebuffers, and `PB8` long-press sleep/wake; then, on USB-C through `EmbrUsbOtgFs.cs`: enumeration, sync after an idle suspend and a later open, and resync after a suspend longer than the heartbeat. Every check runs on the client started on trial by the real bootloader from its slot, loaded from the full image a release ships (`tools/firmware/full_image.py`, `load_bootloader_slot.resc`), so the app must keep its watchdog fed throughout. |


### WebAssembly (Emscripten + Node)

The `web` preset compiles the portable C libraries with Emscripten, unchanged, along with the suites of their unit tests that have no host-only dependencies: COBS, CRC16, frame, codec, `ClientUiTest` and `ClientUiGoldenTest`. They run as `vmxdeck_wasm_tests` under Node (`ctest --preset web`, or `python3 vmxdeck.py --run web-test`). The golden test's framebuffer hashes match in WebAssembly, so the browser client renders and parses exactly as the host and the firmware do. `wasm_web_client_smoke` loads the browser module, `vmxdeck_web_client.wasm`, through the page's own loader (`src/web_client/page/vmxdeck-client.mjs`) and checks its hello frame, noise handling and hello retries. The only change needed was a test-binary setting: a 1 MB stack, because the golden test keeps a 150 KB framebuffer on the stack.

The page itself is checked by `Integration.WebMixer` (Tier 4), which needs a host build with the `.wasm` embedded: one that found Emscripten and built it (`VMXDECK_BUILD_WEB_CLIENT`), or one pointed at a `web` preset build. Otherwise it is skipped. `node tools/web/page_screenshot.mjs <server> docs/web_mixer.png` renders the README picture of it in headless Chrome, at phone size.

### macOS App (Swift)

The menu bar app's Swift layer has its own swift-testing suite, which SwiftPM builds and CTest runs as `macOS.VmxDeckKitTests`: `cmake --build --preset macos-app` then `ctest --preset macos-app` (or `python3 vmxdeck.py --run macos-test`) runs `swift test` in `apps/macos/` through `tools/macos/swift.sh`, which picks a macOS 26 SDK when the toolchain lacks the SwiftUI macro plugin (as the macOS 27 Command Line Tools do). The suites cover `VmxDeckModel` on the mock mixer (mixer control, peaks, the TCP source and its clients), the web mixer (a WebSocket upgrade showing up as a web client, switching it off, and the URLs the settings window lists), and `SettingsStore`.

| Suite | Target | What it covers |
| :--- | :--- | :--- |
| **VmxDeckModelTests** ([`apps/macos/Tests/VmxDeckKitTests/VmxDeckModelTests.swift`](https://github.com/kohsh/vmx-deck/blob/main/apps/macos/Tests/VmxDeckKitTests/VmxDeckModelTests.swift)) | `VmxDeckKit` | Runs `VmxDeckModel` over `vmxdeck::app_core::AppCore` on the mock mixer, through Swift's C++ interop: reading devices and sessions and changing their volume and mute; an unknown target reported as an error; peaks sampled only while active; and the client sources (TCP listening, a raw TCP connection listed as a client, network clients turned off, a bad bind address reported). |
| **FirmwareReleasesTests** ([`apps/macos/Tests/VmxDeckKitTests/FirmwareReleasesTests.swift`](https://github.com/kohsh/vmx-deck/blob/main/apps/macos/Tests/VmxDeckKitTests/FirmwareReleasesTests.swift)) | `VmxDeckKit` | Settings > Devices' firmware choices: a GitHub releases response read down to the published `.embr` packages that have a `SHA256SUMS` (no drafts, pre-releases or older releases without a package), `SHA256SUMS` lines and version codes parsed, and whether installing a version on a deck is an update, a reinstall or a downgrade, and fits its board. |
| **SettingsStoreTests** ([`apps/macos/Tests/VmxDeckKitTests/SettingsStoreTests.swift`](https://github.com/kohsh/vmx-deck/blob/main/apps/macos/Tests/VmxDeckKitTests/SettingsStoreTests.swift)) | `VmxDeckKit` | Exercises `SettingsStore` on scratch `UserDefaults`: the defaults (serial on, network clients off), every change saved and reloaded, defaults kept for keys an older version did not store, and unreadable data ignored. |

The macOS CI job runs the same preset pair on `macos-26` (the bundle signed ad hoc) and uploads the app.

### Windows App (C#)

The tray app's C# layers have xUnit suites, run on Windows only (they load the C++/CLI bridge). `cmake --build --preset windows-app` builds the bridge and publishes the app; `ctest --preset windows-app` then runs the suites through `dotnet test` (`Windows.VmxDeckBridgeTests`, `Windows.VmxDeckKitTests`) and five smoke tests of the WinUI layer, `Windows.Snapshot.Flyout` and `Windows.Snapshot.Settings`, `SettingsDevices`, `SettingsNetwork` and `SettingsPairing` (one per settings tab): the published app renders each window on the mock mixer to a PNG in `build/windows-app/snapshots/` (`apps/windows/run_snapshot.cmake` checks the exit code and the image, and prints the app's crash log on failure). `ci-windows-app.yml` runs this preset pair and uploads the app and the images.

| Suite | Target | What it covers |
| :--- | :--- | :--- |
| **VmxDeckCoreTests** ([`apps/windows/VmxDeckBridge.Tests/VmxDeckCoreTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckBridge.Tests/VmxDeckCoreTests.cs)) | `vmxdeck_bridge` | Drives `VmxDeck.Bridge.VmxDeckCore` over `vmxdeck::app_core::AppCore` on the mock mixer: settings defaults matching the core's and UTF-8 round trips; reading the mixer; commands changing it and raising the wake event; peaks only when asked; a TCP client; the web mixer page served over HTTP; a bad bind reported; and a disposed core answering harmlessly. |
| **VmxDeckModelTests** ([`apps/windows/VmxDeckKit.Tests/VmxDeckModelTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/VmxDeckModelTests.cs)) | `VmxDeckKit` | `VmxDeckModel` on the mock mixer: devices and sessions sorted, commands coming back through the wake, peaks only while active, network clients and their source, the web mixer, a bad bind, wakes coalesced into one hop to the UI thread, and change notifications only for real changes. |
| **FirmwareReleasesTests** ([`apps/windows/VmxDeckKit.Tests/FirmwareReleasesTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/FirmwareReleasesTests.cs)) | `VmxDeckKit` | The same release parsing and install kinds as the macOS suite, plus downloads through a fake `HttpClient`: kept only when they match the release's `SHA256SUMS`, and the model listing a deck's releases (or reporting that listing failed). |
| **SettingsTests** ([`apps/windows/VmxDeckKit.Tests/SettingsTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/SettingsTests.cs)) | `VmxDeckKit` | `HostSettings` defaults matching the core's; `SettingsStore` saving and reloading, and keeping the defaults for older or broken files; `LaunchAtLogin` writing the Run key (under a scratch registry key); the web mixer URLs; and the connection status wording. |
| **MixerPanelTests** ([`apps/windows/VmxDeckKit.Tests/MixerPanelTests.cs`](https://github.com/kohsh/vmx-deck/blob/main/apps/windows/VmxDeckKit.Tests/MixerPanelTests.cs)) | `VmxDeckKit` | The flyout's view model: the default device and its apps, picking another device, a slider moving the mixer, model changes updating rows without echoing commands back, and meters following peaks and going quiet when muted. |
### USB Bootloader

The USB bootloader ([design](https://github.com/kohsh/embr/blob/main/docs/design/embr_boot_design.md), [`src/bootloader/`](https://github.com/kohsh/vmx-deck/blob/main/src/bootloader/README.md)) has its own two tiers. The checks still open are in [`bootloader_validation_plan.md`](https://github.com/kohsh/vmx-deck/blob/main/docs/future_work/bootloader_validation_plan.md):

| Suite | Target | What it covers |
| :--- | :--- | :--- |
| **vmxdeck_bootloader_tests** ([`tests/bootloader/`](https://github.com/kohsh/vmx-deck/blob/main/tests/bootloader/README.md)) | `bootloader_core`, `firmware_update` | The image format and wire protocol; the boot decision (B01-B12) and whole updates through the real `Updater` (H01-H15) on a simulated device whose flash only clears bits, erases asynchronously and counts any attempt to set a bit; a power cut at every flash operation of an update, then recovery (X01-X04: the device stays safe, converges, and never violates the flash rules); updates over TCP (H16-H17); the host's whole deck update, `DeckFirmwareUpdate` (D01-D07: the touch, finding the bootloader by chip ID, refusals, a deck already in update mode) and `ClientHost::updateFirmware()` (D08). |
| **Renode bootloader e2e** ([`sim/renode/run_bootloader_e2e.py`](https://github.com/kohsh/vmx-deck/blob/main/sim/renode/run_bootloader_e2e.py)) | `vmxdeck_bootloader`, `vmxdeck_test_app_*`, `client`, `embr_boot_tool` | The real bootloader and test apps on the emulated STM32F411, updated by `embr_boot_tool` over the emulated USB cable: Embr Boot's scenarios (`embr.renode.boot_e2e`, E1-E9) on the deck's board (a fresh board, first install, the 1200-baud touch, an upgrade, a forged signature refused, a reset mid-upload then resumed without erasing, a hanging app ending in failed trials, a crashing app ending in a crash loop, and recovery), then E10: the deck's own image, `client`, installed through the bootloader and saying `CLIENT_HELLO` over USB; E11: the deck feeds the watchdog and confirms itself after 10 s healthy (`CLIENT_HELLO`'s capability bits); E12: the deck's own 1200-baud touch handler; E13: `server --update-firmware` installs a new image through the bootloader and the deck comes back running it; E14: the release key's slot (key ID 1) refuses a package signed with the test key (locally, `--release-key` also installs a release-signed one). Runs in CI after the deck's e2e. `EmbrStm32F4Flash.cs` replaces Renode's flash interface with the F411's real sector map, asynchronous erases and real option bytes (WRP, BOR). |

---

## Continuous Integration & Sanitizers

Every push and pull request runs 3 OS-consolidated CI workflows (`ci-ubuntu.yml`, `ci-macos.yml`, `ci-windows.yml`, backed by reusable templates `_reusable-host.yml`, `_reusable-firmware.yml`, and `_reusable-renode.yml`), the Windows tray app's `ci-windows-app.yml`, plus the independent Doxygen documentation workflow ([`docs.yml`](https://github.com/kohsh/vmx-deck/blob/main/.github/workflows/docs.yml)):

| Workflow | Status | Generators | Presets & Suites Enforced |
| :--- | :--- | :--- | :--- |
| **`ci-ubuntu.yml`** | [![Ubuntu CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-ubuntu.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-ubuntu.yml) | `Unix Makefiles` · `Ninja` | Host Debug/Release + `host-asan` (ASan+UBSan) + `host-tsan` (TSan) + `Ninja` host Debug (all running full CTest + verifying `client_front_panel_sim`), STM32F411CE `firmware-debug`/`firmware-release` (`Makefiles` & `Ninja`), **10-check Renode Full-ELF E2E**, the `web` job (Emscripten 7.0.5 from emsdk: the wasm tests under Node, then `Integration.WebMixer` against a host build that builds and embeds the `.wasm` itself, `VMXDECK_BUILD_WEB_CLIENT=ON`), and the `code-quality` job (`vmxdeck.py --run format-check` and `--run lint` with clang-format 23.1.5 and clang-tidy 23.1.6 from PyPI, on a Clang build) on `ubuntu-latest`. |
| **`ci-macos.yml`** | [![macOS CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-macos.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-macos.yml) | `Unix Makefiles` · `Ninja` | Every pull request: host Debug and Release (full CTest incl. macOS PTY tests + verifying `client_front_panel_sim`), STM32F411CE `firmware-debug`/`firmware-release` (`Makefiles` & `Ninja`), and the `macos-app` job (`cmake --build` / `ctest --preset macos-app`: the ad hoc signed app bundle and the Swift tests) on `macos-26`. Pushes to main and a nightly run add host Debug with `Ninja` (in the host-debug job), `host-asan` and `host-tsan` (one job) and the **10-check Renode Full-ELF E2E**, all of which Ubuntu runs on every pull request. |
| **`ci-windows.yml`** | [![Windows CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows.yml) | `Visual Studio 17 2022` · `Ninja` | Host Debug/Release (VS MSVC `/W4 /WX`) + `Ninja` host Debug (MSVC) (all running full CTest + verifying `client_front_panel_sim.exe`/`SDL2.dll`), STM32F411CE `firmware-debug`/`firmware-release` (VS Ninja bridge & direct `Ninja`), and **7-check Renode Full-ELF E2E** on `windows-latest`. |
| **`ci-windows-app.yml`** | [![Windows App CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows-app.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows-app.yml) | `Visual Studio` (bridge) · `dotnet` | The Windows tray app on `windows-latest`: `cmake --build --preset windows-app` (`vmxdeck_bridge`, then `dotnet publish` of `VmxDeckMixer`) and `ctest --preset windows-app` (the `VmxDeckBridge.Tests` and `VmxDeckKit.Tests` xUnit suites and the two snapshot smoke tests), with the app and the snapshots uploaded. |
| **`docs.yml`** | [![Docs](https://github.com/kohsh/vmx-deck/actions/workflows/docs.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/docs.yml) | — | Strict `WARN_AS_ERROR = FAIL_ON_WARNINGS` Doxygen + Graphviz HTML build (the topics, every target's page and the API reference) and automatic deployment to GitHub Pages. |
| **`release.yml`** | [![Release](https://github.com/kohsh/vmx-deck/actions/workflows/release.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/release.yml) | — | Started by hand only: builds and packages every release asset (dry run), or tags and creates the release. See [Releasing](releasing.md). |

The workflows are laid out for wall-clock time without dropping coverage:

- **One firmware job per OS** builds every variant (`firmware-debug`, `firmware-release`, and `firmware-debug` with Ninja): each build takes about a minute, so separate jobs would mostly spend runner start-up time, and runners are scarce (a public repository gets 20 jobs at once, 5 of them macOS). The debug build fetches the Arm toolchain and every source dependency, so the fetch path runs every time; the other two reuse those downloads (`STM32_TOOLCHAIN_PATH`, `FETCHCONTENT_SOURCE_DIR_<NAME>`, which the Windows Visual Studio bridge passes on to its inner Ninja build).
- **`host-release` is its own job**, and the Renode E2E needs only it and the firmware job, so the E2E doesn't wait for the sanitizer builds.
- **macOS runners are scarce**: five at a time for the whole account (vmx-deck, Embr and VMX share them), and GitHub's arm64 pool itself runs short at times. A pull request runs four macOS jobs; main and the nightly run six, folding builds into one job where they share a preset family (host-debug and its Ninja build; `host-asan` then `host-tsan`, through `_reusable-host.yml`'s `also_ninja` and `extra_presets`). Runs on main queue one behind another (`queue: max`) instead of overlapping when several pull requests merge in a row.
- **ccache** (every host job, and the Clang build the lint jobs need) keeps compiled objects in the Actions cache. The cache is keyed on the toolchain (compiler and SDK versions, or the Windows image, since runner images roll out gradually and objects from one toolchain don't fit another), the preset and the generator; on Linux and macOS ccache checks the compiler by its `--version` rather than its file's timestamp, and leaves the working directory out of the hash. On Windows, Ninja takes ccache as its compiler launcher; the Visual Studio generator has none, so MSBuild runs a copy of ccache named `cl.exe` (`CMAKE_VS_GLOBALS`), one file per call. ccache can't cache `/Zi`'s shared PDB, so the Windows CI builds keep debug information in the objects (`/Z7`, `CMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded`). Outside CI, Visual Studio builds compile each project's files in parallel (`/MP`).
- **clang-tidy runs one process per core** (`vmxdeck.py --run lint`, locally too), split across three jobs (`VMXDECK_LINT_SHARD=K/N`; together they lint every file).
- **Jobs GitHub never starts are retried.** When GitHub runs short of macOS arm64 runners it cancels a queued job after about 15 minutes ("The job was not acquired by Runner of type hosted"). `rerun-unacquired.yml` runs after each CI workflow that ends failed or cancelled, and reruns it (at most twice) only if one of its jobs never got a runner; real failures and runs superseded by a newer push are left alone (`.github/scripts/rerun_unacquired.py`, which takes `--dry-run`).
- **On Windows, bash is Git's.** The MSVC environment step adds only vcvars' new directories to `PATH`, and a guard step fails the job if `bash` would resolve to the WSL launcher in `WindowsApps`.
- **Superseded pull-request runs are cancelled** when a new commit is pushed to the PR; every push to `main` runs in full.
