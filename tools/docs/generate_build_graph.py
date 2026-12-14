#!/usr/bin/env python3
"""Deterministic generator for docs/build_dependency_graph.svg.

Produces an accurate, bottom-up orthogonal schematic of every CMake target,
external dependency, deliverable executable, and testing/emulation offshoot
with NO hidden direct CMake links and strictly four legend-enumerated link
semantics:
  - PUBLIC              (solid sky blue):   headers & dependencies propagate upstream
  - INTERFACE           (dotted amber):     header contract / black-box runtime I/O
  - PRIVATE             (dashed pink):      internal impl link (stops inside target)
  - PRIVATE (unit test) (muted dashed violet): explicit vmxdeck_unit_tests links

Unit-test wires are dimmed and painted beneath production wires, and columns are
aligned bottom-up to keep line crossings to an absolute minimum.
"""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "sim"))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr.docs.build_graph import Box, Canvas, Net, render_svg, validate_geometry  # noqa: E402

REPO_ROOT = Path(__file__).resolve().parents[2]
OUT_SVG = REPO_ROOT / "docs/build_dependency_graph.svg"

CANVAS_W = 5040
CANVAS_H = 1710
SIDEBAR_W = 164
# Section 8 of build_diagram() opens a strip and a row (see there).
SHIFT_X = 1772  # wire points at or right of this move right
SHIFT_BOX_X = 1700  # boxes starting at or right of this move right
SHIFT_DX = 520
SHIFT_Y = 1190  # points and boxes at or below this move down
SHIFT_DY = 230  # Dedicated left tier-label column (zero wire crossings!)


# Strictly 4 connecting line semantics across the entire graph & legend:
# key -> (color, dash_style, width, opacity, legend_label)
LINK_STYLES: dict[str, tuple[str, str, float, float, str]] = {
    "public": ("#38bdf8", "solid", 2.4, 1.0, "PUBLIC — headers &amp; link interface propagate upstream"),
    "interface": ("#f59e0b", "dotted", 2.4, 1.0, "INTERFACE — header contract / black-box runtime I/O"),
    "private": ("#f472b6", "dashed", 2.2, 1.0, "PRIVATE — internal impl link (stops inside target)"),
    "unit_test": ("#a78bfa", "unit_dash", 1.7, 0.68, "PRIVATE (unit test) — linked by vmxdeck_unit_tests"),
}


def build_diagram() -> tuple[list[Box], list[Net], list[tuple[str, str, int, int, int, int, str, str]]]:
    boxes: list[Box] = []

    def add(box: Box) -> Box:
        boxes.append(box)
        return box

    # Tier bands: (tier_code, tier_sub, x, y, w, h, color, style)
    band_w = CANVAS_W - 56
    tier_bands = [
        ("TIER 6", "Testing & HIL\nOffshoots", 28, 114, band_w, 118, "#a855f7", "dotted"),
        ("TIER 5", "Executables &\nApps", 28, 378, band_w, 112, "#38bdf8", "solid"),
        ("TIER 4", "BSP, Drivers, Sim\n& App Cores", 28, 608, band_w, 112, "#ea580c", "solid"),
        ("TIER 3", "HAL / OS Impl &\nCore Libraries", 28, 840, band_w, 112, "#d97706", "solid"),
        ("TIER 2", "Interfaces, Mixer\n& Transport", 28, 1072, band_w, 112, "#ca8a04", "solid"),
        ("TIER 1", "Protocol, Crypto\n& Auth", 28, 1302, band_w, 112, "#a16207", "solid"),
        ("TIER 0", "External Libs &\nToolchains", 28, 1520, band_w, 112, "#64748b", "dashed"),
    ]

    # ---- Tier 0: External Libraries & Toolchains (y = 1304, h = 84) ---------
    # Col 1 (OS) | Col 2 (STM32) | Host Libraries aligned right under consumers
    ext_rtos = add(Box("ext_rtos", 196, 1304, 210, 84, "FreeRTOS-Kernel V11.3.3", "GCC_ARM_CM4F · heap_4", "EXT (FW)", "external", True))
    ext_stm = add(Box("ext_stm", 448, 1304, 222, 84, "STM32CubeF4 & CMSIS", "stm32-cmake · arm-none-eabi-gcc", "EXT (FW)", "external", True))
    ext_sdl = add(Box("ext_sdl", 1310, 1304, 148, 84, "SDL2 2.32.10", "Desktop GUI (or Sys)", "EXT (HOST)", "external", True))
    ext_vmx = add(Box("ext_vmx", 1470, 1304, 208, 84, "vmx v0.3.0 (vmx::core)", "CoreAudio · WASAPI bridge", "EXT (HOST)", "external", True))
    ext_asio = add(Box("ext_asio", 1690, 1304, 206, 84, "Standalone Asio 1.36.0", "Threads · IOKit / setupapi", "EXT (HOST)", "external", True))
    ext_cli = add(Box("ext_cli", 1908, 1304, 166, 84, "CLI11 & fmt", "v2.7.2 · 12.2.1 (shared)", "EXT (HOST)", "external", True))
    ext_ftxui = add(Box("ext_ftxui", 2086, 1304, 148, 84, "FTXUI v6.1.9", "Interactive TUI", "EXT (HOST)", "external", True))

    # ---- Tier 1: Interfaces, Wire Protocol & Transport (y = 1086, h = 84) ---
    os_if = add(Box("os_if", 248, 1086, 198, 84, "embr::os", "os.h (RTOS contract)", "INTERFACE (C11)", "shared"))
    hal_start = add(Box("hal_start", 458, 1086, 300, 84, "embr::board_stm32f411ce_blackpill", "start-up · faults · syscalls · sysmem", "OBJECT (FW)", "firmware"))
    hal_if = add(Box("hal_if", 780, 1086, 232, 84, "embr::hal", "gpio | pwm | qtim | spi | uart | usb", "INTERFACE (C11)", "shared"))
    wp = add(Box("wp", 1048, 1086, 255, 84, "vmxdeck::wire_protocol", "frame (embr::codec) · codec · vmx_if", "STATIC (C11)", "shared"))
    transport = add(Box("transport", 1518, 1086, 250, 84, "vmxdeck::server_transport", "TcpListener · Serial · PortWatcher", "STATIC (C++20)", "host"))
    mixer_host = add(Box("mixer_host", 2280, 1086, 230, 84, "vmxdeck::mixer_host", "MixerHost · PeakRateRequest", "STATIC (C++20)", "host"))
    mixer_mock = add(Box("mixer_mock", 2530, 1086, 220, 84, "vmxdeck::mixer_mock", "MockVolumeMixer (--mock-mixer)", "STATIC (C++20)", "host"))

    # ---- Tier 2: Concrete Backends & Core Libraries (y = 854, h = 84) -------
    client_os = add(Box("client_os", 196, 854, 202, 84, "embr::os_freertos", "os_freertos.c (zero HAL)", "STATIC (FW)", "firmware"))
    client_hal = add(Box("client_hal", 740, 854, 212, 84, "embr::hal_backend", "stm32f4/* | host_hal_stub", "STATIC (C11)", "shared"))
    client_core = add(Box("client_core", 1048, 854, 255, 84, "vmxdeck::client_core", "state · proto · app · gfx · ui", "STATIC (C11)", "shared"))
    server_core = add(Box("server_core", 1482, 854, 280, 84, "vmxdeck::server_core", "VmxBridge · ServerSession", "STATIC (C++20)", "host"))
    test_cli_core = add(Box("test_cli_core", 1824, 854, 305, 84, "vmxdeck::server_test_client", "vmxdeck_server_test_client_core (ClientModel)", "STATIC (C++20)", "host"))
    local_mixer = add(Box("local_mixer", 2280, 854, 190, 84, "vmxdeck::local_mixer", "LocalMixerObserver (apps)", "STATIC (C++20)", "host"))
    volume_memory = add(Box("volume_memory", 2820, 854, 250, 84, "vmxdeck::volume_memory", "AppVolumeMemory · AppVolumeStore", "STATIC (C++20)", "host"))

    # ---- Tier 3: BSP, Drivers & Headless Sim Core (y = 622, h = 84) ---------
    board = add(Box("board", 482, 622, 248, 84, "vmxdeck::board (BSP OBJECT)", "stm32f411ce_blackpill (IRQs via hook)", "OBJECT (FW)", "firmware"))
    drivers = add(Box("drivers", 756, 622, 272, 84, "embr::drv (6)", "led · backlight · enc · st7789 · uart · usb", "INTERFACE (C11)", "shared"))
    fp_core = add(Box("fp_core", 1168, 622, 280, 84, "vmxdeck::client_front_panel_sim", "_core: Layout · Knobs · Sidebar", "STATIC (C++20)", "host"))
    host_service = add(Box("host_service", 1572, 622, 196, 84, "vmxdeck::host_service", "ClientHost · status", "STATIC (C++20)", "host"))
    app_core = add(Box("app_core", 2820, 622, 300, 84, "vmxdeck::app_core", "AppCore · AppSettings (+ _sdk dylib on macOS)", "STATIC (C++20)", "host"))

    # ---- Tier 4: Runnable Executables (y = 392, h = 84) ---------------------
    client_elf = add(Box("client_elf", 196, 392, 650, 84, "client (client.elf in the slot · client.embr)", "main.c · system_context · tasks/*", "EXECUTABLE (FW)", "firmware"))
    fp_exe = add(Box("fp_exe", 1168, 392, 268, 84, "client_front_panel_sim", "main.cpp (Virtual Hardware Panel GUI)", "EXECUTABLE", "host_exe"))
    server_exe = add(Box("server_exe", 1482, 392, 280, 84, "server", "server/main.cpp (WASAPI/CoreAudio/Mock)", "EXECUTABLE", "host_exe"))
    test_cli_exe = add(Box("test_cli_exe", 1824, 392, 305, 84, "server_test_client", "main · HeadlessRunner · InteractiveRunner", "EXECUTABLE", "host_exe"))
    mac_app = add(Box("mac_app", 2820, 392, 250, 84, "VMX Deck.app (macOS)", "VmxDeckMenuBar · VmxDeckKit (SwiftUI)", "MENU BAR APP", "host_exe"))
    win_app = add(Box("win_app", 3100, 392, 300, 84, "VMX Deck (Windows)", "VmxDeckMixer (WinUI 3) · VmxDeckBridge (C++/CLI)", "TRAY APP", "host_exe"))

    # ---- Tier 5: Testing & Verification Offshoots (y = 130, h = 86) ---------
    ext_renode = add(Box("ext_renode", 196, 130, 224, 86, "Renode v1.17.1", "STM32F411CE + EmbrPanelBridge.cs", "EXT HIL", "external", True))
    renode_hil = add(Box("renode_hil", 446, 130, 320, 86, "Tier 5: Renode Full-ELF HIL", "sim/renode/run_e2e.py (10 checks) · run_emulator.py", "END-TO-END", "test"))
    ext_py = add(Box("ext_py", 1072, 130, 220, 86, "Python 3 & CTest", "OS subprocess + POSIX PTY", "EXT TEST", "external", True))
    int_tests = add(Box("int_tests", 1316, 130, 392, 86, "Tier 4: Two-Process Integration", "test_tcp_lifecycle.py · test_serial_pty.py · test_web_mixer.mjs", "INTEGRATION", "test"))
    unit_tests = add(Box("unit_tests", 1712, 130, 316, 86, "vmxdeck_unit_tests (Tiers 1–3)", "GoogleTest / GMock across all core libs", "UNIT SUITE", "test"))
    ext_gtest = add(Box("ext_gtest", 2048, 130, 196, 86, "GoogleTest v1.17.0", "GTest::gtest_main · gmock", "EXT TEST", "external", True))
    app_tests = add(Box("app_tests", 2820, 130, 580, 86, "Desktop app tests", "VmxDeckKitTests (swift test) · VmxDeckKit.Tests & VmxDeckBridge.Tests (xUnit) · snapshots", "APP SUITES", "test"))

    # =========================================================================
    # ROUTING NETS — 100% orthogonal, dimmed unit-test bus, minimal line jumps
    # =========================================================================
    nets: list[Net] = []

    def new_net(net_id: str, kind: str) -> Net:
        color, style, width, opacity, _ = LINK_STYLES[kind]
        n = Net(net_id, kind, color, style, width, opacity)
        nets.append(n)
        return n

    # --- 1. Tier 0 -> Tier 1 / Tier 2 / Tier 4 -------------------------------
    # FreeRTOS-Kernel -> embr::os_freertos (PRIVATE, straight up left of os_if)
    n_rtos = new_net("rtos_to_os", "private")
    n_rtos.connect_up((218, ext_rtos.top), (218, client_os.bottom))

    # STM32CubeF4 -> embr::board_stm32f411ce_blackpill (INTERFACE, straight up)
    n_stm_start = new_net("stm32_to_startup", "interface")
    n_stm_start.connect_up((568, ext_stm.top), (568, hal_start.bottom))

    # STM32CubeF4 -> embr::hal_backend (PRIVATE HAL::STM32::F4*, clean gap between hal_start & hal_if)
    n_stm_hal = new_net("stm32_to_hal", "private")
    n_stm_hal.route_trunk_up((648, ext_stm.top), 758, 1244, 1244, (758, client_hal.bottom))

    # vmx::core -> vmxdeck::server_core (PUBLIC, clean left of transport)
    n_vmx = new_net("vmx_to_server_core", "public")
    n_vmx.connect_up((1496, ext_vmx.top), (1496, server_core.bottom))
    n_vmx.connect_up((1600, ext_vmx.top), (2300, mixer_host.bottom), bus_y=1262)
    n_vmx.dots.append((2300, 1262))
    n_vmx.add_seg(2300, 1262, 2640, 1262)
    n_vmx.add_seg(2640, 1262, 2640, mixer_mock.bottom)
    n_vmx.up_arrows.append((2640, mixer_mock.bottom))

    # Standalone Asio -> vmxdeck::server_transport (PRIVATE, straight up)
    n_asio = new_net("asio_to_transport", "private")
    n_asio.connect_up((1720, ext_asio.top), (1720, transport.bottom))

    # SDL2 -> client_front_panel_sim EXE (PRIVATE, rises cleanly in 1436..1460 corridor)
    n_sdl = new_net("sdl_to_fp_exe", "private")
    n_sdl.route_trunk_up((1384, ext_sdl.top), 1448, 1244, 520, (1402, fp_exe.bottom))

    # CLI11 & fmt -> server & server_test_client EXEs (PRIVATE, center gutter x=1818? No, 1794 right of server_core 1762 & left of test_cli_core 1824)
    n_cli = new_net("cli_to_exes", "private")
    n_cli.route_trunk_up((1936, ext_cli.top), 1796, 1244, 524, (1716, server_exe.bottom))
    n_cli.dots.append((1796, 524))
    n_cli.add_seg(1796, 524, 1862, 524)
    n_cli.add_seg(1862, 524, 1862, test_cli_exe.bottom)
    n_cli.up_arrows.append((1862, test_cli_exe.bottom))

    # FTXUI -> server_test_client EXE (PRIVATE, x=2142 cleanly inside unit_tests trunk x=2182)
    n_ftx = new_net("ftxui_to_test_cli_exe", "private")
    n_ftx.route_trunk_up((2142, ext_ftxui.top), 2142, 1244, 524, (2096, test_cli_exe.bottom))

    # --- 2. Tier 1 -> Tier 2 / Tier 3 / Tier 4 -------------------------------
    # embr::os -> embr::os_freertos & embr::drv (PUBLIC)
    n_os_if = new_net("os_if_pub", "public")
    n_os_if.connect_up((322, os_if.top), (322, client_os.bottom))
    n_os_if.connect_up((432, os_if.top), (710, 994), bus_y=994, with_arrow=False)
    n_os_if.add_seg(710, 994, 710, 748)
    n_os_if.add_seg(710, 748, 774, 748)
    n_os_if.add_seg(774, 748, 774, drivers.bottom)
    n_os_if.up_arrows.append((774, drivers.bottom))

    # embr::board_stm32f411ce_blackpill -> client.elf (PRIVATE, left of board)
    n_start_elf = new_net("hal_start_to_elf", "private")
    n_start_elf.connect_up((466, hal_start.top), (466, client_elf.bottom))

    # embr::hal -> embr::hal_backend & embr::drv (PUBLIC, straight up)
    n_hal_if = new_net("hal_if_pub", "public")
    n_hal_if.connect_up((858, hal_if.top), (858, client_hal.bottom))
    n_hal_if.connect_up((988, hal_if.top), (988, drivers.bottom))

    # vmxdeck::wire_protocol -> client_core, server_core & test_cli_core (PUBLIC)
    n_wp_pub = new_net("wp_pub", "public")
    n_wp_pub.connect_up((wp.cx, wp.top), (wp.cx, client_core.bottom))
    n_wp_pub.connect_up((1262, wp.top), (1592, server_core.bottom), bus_y=1022)
    n_wp_pub.dots.append((1592, 1022))
    n_wp_pub.add_seg(1592, 1022, 2005, 1022)
    n_wp_pub.add_seg(2005, 1022, 2005, test_cli_core.bottom)
    n_wp_pub.up_arrows.append((2005, test_cli_core.bottom))

    # vmxdeck::server_transport -> server_core & test_cli_core (PUBLIC)
    # Note: lands LEFT of wp_pub on test_cli_core (1910 < 2005) -> 0 crossings between wp & transport!
    n_tr_pub = new_net("transport_pub", "public")
    n_tr_pub.connect_up((transport.cx, transport.top), (1682, server_core.bottom), bus_y=994)
    n_tr_pub.dots.append((transport.cx, 994))
    n_tr_pub.add_seg(transport.cx, 994, 1910, 994)
    n_tr_pub.add_seg(1910, 994, 1910, test_cli_core.bottom)
    n_tr_pub.up_arrows.append((1910, test_cli_core.bottom))

    # --- 3. Tier 2 -> Tier 3 / Tier 4 (Explicit Direct Links) ----------------
    # embr::os_freertos -> client.elf (PRIVATE, straight up on far left)
    n_os_elf = new_net("client_os_to_elf", "private")
    n_os_elf.connect_up((296, client_os.top), (296, client_elf.bottom))

    # embr::hal_backend -> embr::drv & vmxdeck::board (PRIVATE)
    n_hal_priv = new_net("client_hal_priv", "private")
    n_hal_priv.connect_up((858, client_hal.top), (858, drivers.bottom))
    n_hal_priv.dots.append((858, 778))
    n_hal_priv.add_seg(858, 778, 646, 778)
    n_hal_priv.add_seg(646, 778, 646, board.bottom)
    n_hal_priv.up_arrows.append((646, board.bottom))

    # embr::drv -> vmxdeck::board & client.elf (PRIVATE, zero crossing between board & drivers)
    n_drv_priv = new_net("drivers_priv", "private")
    n_drv_priv.add_seg(drivers.left, drivers.cy, board.right, board.cy)
    n_drv_priv.left_arrows.append((board.right, board.cy))
    n_drv_priv.connect_up((780, drivers.top), (780, client_elf.bottom))

    # vmxdeck::client_core -> client.elf DIRECTLY (PRIVATE — cleanly decoupled from vmxdeck::board!)
    n_cc_elf = new_net("client_core_to_elf", "private")
    n_cc_elf.connect_up((1120, client_core.top), (822, client_elf.bottom), bus_y=518)

    # vmxdeck::server_core -> server EXE (PRIVATE, straight up)
    n_srv_exe = new_net("server_core_to_exe", "private")
    n_srv_exe.connect_up((1515, server_core.top), (1515, server_exe.bottom))

    # vmxdeck::server_core -> vmxdeck::host_service (PUBLIC, straight up)
    n_srv_hs = new_net("server_core_to_host_service", "public")
    n_srv_hs.connect_up((1650, server_core.top), (1650, host_service.bottom))

    # vmxdeck::server_transport -> vmxdeck::host_service (PUBLIC, via the 1762..1824 gap)
    n_tr_hs = new_net("transport_to_host_service", "public")
    n_tr_hs.dots.append((1780, 994))
    n_tr_hs.add_seg(1780, 994, 1780, 780)
    n_tr_hs.add_seg(1780, 780, 1735, 780)
    n_tr_hs.add_seg(1735, 780, 1735, host_service.bottom)
    n_tr_hs.up_arrows.append((1735, host_service.bottom))

    # vmxdeck::mixer_host -> local_mixer, server_core & host_service (PUBLIC)
    n_mh = new_net("mixer_host_pub", "public")
    n_mh.connect_up((2300, mixer_host.top), (2300, local_mixer.bottom))
    n_mh.dots.append((2300, 1050))
    n_mh.add_seg(2300, 1050, 1740, 1050)
    n_mh.add_seg(1740, 1050, 1740, server_core.bottom)
    n_mh.up_arrows.append((1740, server_core.bottom))
    n_mh.dots.append((2300, 1006))
    n_mh.add_seg(2300, 1006, 1812, 1006)
    n_mh.add_seg(1812, 1006, 1812, 760)
    n_mh.add_seg(1812, 760, 1752, 760)
    n_mh.add_seg(1752, 760, 1752, host_service.bottom)
    n_mh.up_arrows.append((1752, host_service.bottom))

    # vmxdeck::host_service -> server EXE (PRIVATE, straight up)
    n_hs_exe = new_net("host_service_to_exe", "private")
    n_hs_exe.connect_up((1650, host_service.top), (1650, server_exe.bottom))

    # vmxdeck::mixer_mock -> server EXE (PRIVATE, over the unit-test bus)
    n_mock_exe = new_net("mixer_mock_to_exe", "private")
    n_mock_exe.connect_up((2700, mixer_mock.top), (1745, server_exe.bottom), bus_y=500)

    # vmxdeck::server_test_client -> server_test_client EXE (PRIVATE, straight up)
    n_cli_exe = new_net("test_cli_core_to_exe", "private")
    n_cli_exe.connect_up((1965, test_cli_core.top), (1965, test_cli_exe.bottom))

    # --- 4. Tier 3 -> Tier 4 -------------------------------------------------
    # vmxdeck::board -> client.elf (PRIVATE, straight up)
    n_brd_elf = new_net("board_to_elf", "private")
    n_brd_elf.connect_up((board.cx, board.top), (board.cx, client_elf.bottom))

    # vmxdeck::client_front_panel_sim_core -> client_front_panel_sim EXE (PRIVATE, straight up)
    n_fp_exe = new_net("fp_core_to_exe", "private")
    n_fp_exe.connect_up((1302, fp_core.top), (1302, fp_exe.bottom))

    # --- 5. Tier 4 -> Tier 5 Runtime Interfaces (INTERFACE — 0 crossings!) ---
    n_hil = new_net("renode_hil_if", "interface")
    n_hil.connect_up((520, client_elf.top), (520, renode_hil.bottom))
    n_hil.connect_up((1236, fp_exe.top), (620, renode_hil.bottom), bus_y=316)
    n_hil.connect_up((1546, server_exe.top), (710, renode_hil.bottom), bus_y=294)

    n_int = new_net("integration_if", "interface")
    n_int.connect_up((1600, server_exe.top), (1600, int_tests.bottom))
    n_int.connect_up((1892, test_cli_exe.top), (1648, int_tests.bottom), bus_y=340)

    # Tier 5 External Test Tools (PRIVATE / unit_test)
    n_ext_t = new_net("ext_test_tools", "private")
    n_ext_t.add_seg(ext_renode.right, ext_renode.cy, renode_hil.left, renode_hil.cy)
    n_ext_t.right_arrows.append((renode_hil.left, renode_hil.cy))
    n_ext_t.add_seg(ext_py.right, ext_py.cy, int_tests.left, int_tests.cy)
    n_ext_t.right_arrows.append((int_tests.left, int_tests.cy))

    n_ut_gtest = new_net("unit_tests_gtest", "unit_test")
    n_ut_gtest.add_seg(ext_gtest.left, ext_gtest.cy, unit_tests.right, unit_tests.cy)
    n_ut_gtest.left_arrows.append((unit_tests.right, unit_tests.cy))

    # --- 6. Muted vmxdeck_unit_tests Bus (unit_test, painted behind prod lines) ---
    # Explicitly collects all 17 testable core libs (volume_memory and app_core join in
    # section 7; the crypto, auth and web libraries in section 8; Embr's drivers are
    # tested in Embr):
    #   wire_protocol, client_core, client_front_panel_sim,
    #   server_transport, server_core, server_test_client, host_service,
    #   local_mixer, mixer_host, mixer_mock
    # Merged along y=546, rising up far-right gutter x=2158 (outside ALL Tier 4->5 lines!).
    n_ut = new_net("unit_tests_bus", "unit_test")
    n_ut.route_trunk_up((1076, wp.top), 1042, 1044, 546, (1042, 546), with_arrow=False)  # wire_protocol
    n_ut.add_seg(1152, client_core.top, 1152, 546)  # client_core
    n_ut.dots.append((1152, 546))
    n_ut.add_seg(1240, fp_core.top, 1240, 546)  # client_front_panel_sim
    n_ut.dots.append((1240, 546))
    n_ut.route_trunk_up((1572, transport.top), 1464, 966, 546, (1464, 546), with_arrow=False)  # server_transport
    n_ut.dots.append((1464, 546))
    n_ut.add_seg(1542, server_core.top, 1542, 546)  # server_core
    n_ut.dots.append((1542, 546))
    n_ut.add_seg(2056, test_cli_core.top, 2056, 546)  # server_test_client
    n_ut.dots.append((2056, 546))
    n_ut.add_seg(1590, host_service.top, 1590, 546)  # host_service
    n_ut.dots.append((1590, 546))
    n_ut.add_seg(2440, local_mixer.top, 2440, 546)  # local_mixer
    n_ut.dots.append((2440, 546))
    n_ut.add_seg(2490, mixer_host.top, 2490, 546)  # mixer_host
    n_ut.dots.append((2490, 546))
    n_ut.add_seg(2560, mixer_mock.top, 2560, 546)  # mixer_mock
    n_ut.dots.append((2182, 546))
    n_ut.add_seg(1042, 546, 2560, 546)
    n_ut.route_trunk_up((2182, 546), 2182, 546, 256, (1940, unit_tests.bottom))

    # --- 7. Desktop apps (right-hand column, clear of every other gutter) ---
    # vmxdeck::local_mixer & vmxdeck::mixer_host -> vmxdeck::volume_memory (PUBLIC)
    n_vm = new_net("volume_memory_pub", "public")
    n_vm.add_seg(local_mixer.right, 920, volume_memory.left, 920)
    n_vm.right_arrows.append((volume_memory.left, 920))
    n_vm.connect_up((2400, mixer_host.top), (2860, volume_memory.bottom), bus_y=1034)

    # vmxdeck::local_mixer & vmxdeck::host_service -> vmxdeck::app_core (PUBLIC)
    n_ac = new_net("app_core_pub", "public")
    n_ac.connect_up((2360, local_mixer.top), (2860, app_core.bottom), bus_y=790)
    n_ac.add_seg(1710, host_service.top, 1710, 580)
    n_ac.add_seg(1710, 580, 3320 - SHIFT_DX, 580)
    n_ac.add_seg(3320 - SHIFT_DX, 580, 3320 - SHIFT_DX, 650)
    n_ac.add_seg(3320 - SHIFT_DX, 650, app_core.left, 650)
    n_ac.right_arrows.append((app_core.left, 650))

    # vmxdeck::volume_memory -> vmxdeck::app_core (PRIVATE, straight up)
    n_vm_ac = new_net("volume_memory_to_app_core", "private")
    n_vm_ac.connect_up((2980, volume_memory.top), (2980, app_core.bottom))

    # vmxdeck::volume_memory -> server EXE (via vmxdeck_server_app, PUBLIC)
    n_vm_srv = new_net("volume_memory_to_server", "public")
    n_vm_srv.route_trunk_up((3040, volume_memory.top), 3150, 820, 532, (1700, server_exe.bottom))

    # vmxdeck::app_core -> the apps (PRIVATE: the _sdk dylib on macOS, VmxDeckBridge on Windows)
    n_ac_apps = new_net("app_core_to_apps", "private")
    n_ac_apps.connect_up((2900, app_core.top), (2900, mac_app.bottom))
    n_ac_apps.connect_up((3060, app_core.top), (3200, win_app.bottom), bus_y=560)

    # The apps -> their test suites (PRIVATE)
    n_app_t = new_net("apps_to_app_tests", "private")
    n_app_t.connect_up((2945, mac_app.top), (2945, app_tests.bottom))
    n_app_t.connect_up((3250, win_app.top), (3250, app_tests.bottom))

    # vmxdeck_unit_tests also links volume_memory and app_core: join the bus
    # from their left sides, clear of the app column's own wires.
    n_ut.add_seg(volume_memory.left, 880, 2790, 880)
    n_ut.add_seg(app_core.left, 690, 2790, 690)
    n_ut.dots.append((2790, 690))
    n_ut.add_seg(2790, 880, 2790, 546)
    n_ut.dots.append((2560, 546))
    n_ut.add_seg(2560, 546, 2790, 546)

    # =========================================================================
    # 8. Make room, then add the crypto, auth, web and board-spec targets
    # =========================================================================
    # Everything right of x=1772 moves right by SHIFT_DX (a clear strip for the
    # web libraries), everything below y=1190 moves down by SHIFT_DY (a new
    # Tier 1 row), and wire_protocol drops into that row.
    def shift_pt(x: int, y: int) -> tuple[int, int]:
        return (x + SHIFT_DX if x >= SHIFT_X else x, y + SHIFT_DY if y >= SHIFT_Y else y)

    for b in boxes:
        if b.x >= SHIFT_BOX_X:
            b.x += SHIFT_DX
        if b.y >= SHIFT_Y:
            b.y += SHIFT_DY
    for n in nets:
        n.segments = [(*shift_pt(x1, y1), *shift_pt(x2, y2)) for (x1, y1, x2, y2) in n.segments]
        for pts in (n.up_arrows, n.left_arrows, n.right_arrows, n.dots):
            pts[:] = [shift_pt(x, y) for (x, y) in pts]

    old_wp_top = wp.top
    wp.y = 1316
    for n in nets:
        n.segments = [
            tuple(
                (x, wp.top) if (y == old_wp_top and wp.left <= x <= wp.right) else (x, y)
                for (x, y) in ((x1, y1), (x2, y2))
            )
            for (x1, y1, x2, y2) in n.segments
        ]
        n.segments = [(a[0], a[1], b[0], b[1]) for (a, b) in n.segments]

    board_spec = add(Box("board_spec", 480, 854, 220, 84, "vmxdeck::board_spec", "display · panel geometry", "INTERFACE (C11)", "shared"))
    secure_channel = add(Box("secure_channel", 790, 1316, 240, 84, "vmxdeck::secure_channel", "encrypted host ↔ client channel", "STATIC (C11)", "shared"))
    client_auth = add(Box("client_auth", 1730, 1316, 260, 84, "vmxdeck::client_auth", "pairing · who may connect", "STATIC (C++20)", "host"))
    web_service = add(Box("web_service", 1830, 854, 240, 84, "vmxdeck::web_service", "WebListener · HTTP + WebSocket", "STATIC (C++20)", "host"))
    web_assets = add(Box("web_assets", 1830, 622, 240, 84, "vmxdeck::web_assets", "web mixer page + .wasm, embedded", "STATIC (C++20)", "host"))
    web_client = add(Box("web_client", 2110, 622, 180, 84, "vmxdeck::web_client", "web mixer client (C11)", "STATIC (C11)", "shared"))
    wasm = add(Box("wasm", 870, 392, 270, 84, "vmxdeck_web_client_wasm", "web mixer module (Emscripten)", "EXECUTABLE (WASM)", "host_exe"))
    wasm_tests = add(Box("wasm_tests", 785, 130, 270, 86, "WebAssembly tests (Node)", "vmxdeck_wasm_tests · web_client_smoke.mjs", "WASM SUITE", "test"))
    ext_mono = add(Box("ext_mono", 800, 1534, 180, 84, "Monocypher 4.0.2", "crypto primitives (C99)", "EXT (SHARED)", "external", True))
    ext_crow = add(Box("ext_crow", 1910, 1534, 190, 84, "Crow v1.3.5", "HTTP + WebSocket headers", "EXT (HOST)", "external", True))

    # Monocypher -> secure_channel; Crow -> web_service (PRIVATE, straight up)
    n_mono = new_net("monocypher_to_secure_channel", "private")
    n_mono.connect_up((890, ext_mono.top), (890, secure_channel.bottom))
    n_crow = new_net("crow_to_web_service", "private")
    n_crow.connect_up((2000, ext_crow.top), (2000, web_service.bottom))

    # vmxdeck::secure_channel -> client_auth, server_transport, web_client, the .wasm (PRIVATE)
    n_sc = new_net("secure_channel_priv", "private")
    n_sc.add_seg(1000, secure_channel.bottom, 1000, 1420)
    n_sc.add_seg(1000, 1420, 2250, 1420)
    n_sc.add_seg(1760, 1420, 1760, client_auth.bottom)
    n_sc.up_arrows.append((1760, client_auth.bottom))
    n_sc.dots.append((1760, 1420))
    n_sc.add_seg(1700, 1420, 1700, transport.bottom)
    n_sc.up_arrows.append((1700, transport.bottom))
    n_sc.dots.append((1700, 1420))
    n_sc.add_seg(2250, 1420, 2250, web_client.bottom)
    n_sc.up_arrows.append((2250, web_client.bottom))
    n_sc.add_seg(1020, secure_channel.top, 1020, 1290)
    n_sc.add_seg(1020, 1290, 1033, 1290)
    n_sc.add_seg(1033, 1290, 1033, wasm.bottom)
    n_sc.up_arrows.append((1033, wasm.bottom))

    # vmxdeck::wire_protocol -> client_auth (PUBLIC, along Tier 1)
    n_wp_ca = new_net("wire_protocol_to_client_auth", "public")
    n_wp_ca.add_seg(wp.right, 1350, client_auth.left, 1350)
    n_wp_ca.right_arrows.append((client_auth.left, 1350))

    # vmxdeck::client_auth -> server_transport, host_service, server (PUBLIC)
    n_ca = new_net("client_auth_pub", "public")
    n_ca.connect_up((1750, client_auth.top), (1750, transport.bottom))
    n_ca.add_seg(1800, client_auth.top, 1800, 532)
    n_ca.dots.append((1800, 696))
    n_ca.add_seg(1800, 696, host_service.right, 696)
    n_ca.left_arrows.append((host_service.right, 696))
    n_ca.dots.append((1800, 532))  # joins the PUBLIC bus into server (vmxdeck_server_app)

    # vmxdeck::server_transport -> web_service (PUBLIC)
    n_tr_ws = new_net("transport_to_web_service", "public")
    n_tr_ws.add_seg(transport.right, 1110, 1860, 1110)
    n_tr_ws.add_seg(1860, 1110, 1860, web_service.bottom)
    n_tr_ws.up_arrows.append((1860, web_service.bottom))

    # vmxdeck::web_service -> web_assets & host_service (PUBLIC)
    n_ws = new_net("web_service_pub", "public")
    n_ws.connect_up((1960, web_service.top), (1960, web_assets.bottom))
    n_ws.add_seg(web_service.left, 900, 1822, 900)
    n_ws.add_seg(1822, 900, 1822, 676)
    n_ws.add_seg(1822, 676, host_service.right, 676)
    n_ws.left_arrows.append((host_service.right, 676))

    # vmxdeck::web_assets -> server (PUBLIC, via vmxdeck_server_app) & app_core (PRIVATE)
    n_vm_srv.add_seg(1880, web_assets.top, 1880, 532)
    n_vm_srv.dots.append((1880, 532))
    n_wa_ac = new_net("web_assets_to_app_core", "private")
    n_wa_ac.add_seg(2050, web_assets.top, 2050, 596)
    n_wa_ac.add_seg(2050, 596, 3300, 596)
    n_wa_ac.add_seg(3300, 596, 3300, 670)
    n_wa_ac.add_seg(3300, 670, app_core.left, 670)
    n_wa_ac.right_arrows.append((app_core.left, 670))

    # vmxdeck::client_core -> web_client (PUBLIC) & the .wasm (PRIVATE)
    n_cc_wc = new_net("client_core_to_web_client", "public")
    n_cc_wc.connect_up((1280, client_core.top), (2160, web_client.bottom), bus_y=800)
    n_cc_wasm = new_net("client_core_to_wasm", "private")
    n_cc_wasm.connect_up((1090, client_core.top), (1090, wasm.bottom))

    # vmxdeck::board_spec -> client.elf (PRIVATE) & client_front_panel_sim core (PUBLIC)
    n_bs_elf = new_net("board_spec_to_elf", "private")
    n_bs_elf.connect_up((690, board_spec.top), (742, client_elf.bottom), bus_y=800)
    n_bs_fp = new_net("board_spec_to_fp_core", "public")
    n_bs_fp.connect_up((600, board_spec.top), (1300, fp_core.bottom), bus_y=760)

    # The .wasm -> its tests under Node (INTERFACE: the smoke test loads the module)
    n_wasm_t = new_net("wasm_tests_if", "interface")
    n_wasm_t.connect_up((920, wasm.top), (920, wasm_tests.bottom))

    # vmxdeck_unit_tests -> secure_channel, client_auth, web_service, web_assets, web_client
    n_ut.add_seg(900, secure_channel.top, 900, 1300)
    n_ut.add_seg(900, 1300, 1076, 1300)
    n_ut.dots.append((1076, 1300))
    n_ut.add_seg(1811, client_auth.top, 1811, 546)
    n_ut.dots.append((1811, 546))
    n_ut.add_seg(1930, web_assets.top, 1930, 546)
    n_ut.dots.append((1930, 546))
    n_ut.add_seg(web_service.right, 880, 2090, 880)
    n_ut.add_seg(2090, 880, 2090, 546)
    n_ut.dots.append((2090, 546))
    n_ut.add_seg(2270, web_client.top, 2270, 546)
    n_ut.dots.append((2270, 546))

    # =========================================================================
    # 9. The USB bootloader (Embr Boot in src/embr/, the deck's in src/bootloader/)
    # =========================================================================
    # Three columns right of the desktop apps: firmware (A), the shared C
    # libraries (B) and the host side (C), with gutters between them.
    col_a, col_b, col_c = 3980, 4330, 4680
    bl_image = add(Box("bl_image", col_b, 1316, 270, 84, "embr::boot_image", "header · CRC-32 · hash · Ed25519", "STATIC (C11)", "shared"))
    bl_proto = add(Box("bl_proto", col_c, 1316, 290, 84, "embr::boot_protocol", "COBS frames · commands · INFO", "STATIC (C11)", "shared"))
    bl_contract = add(Box("bl_contract", col_b, 1086, 270, 84, "embr::boot_contract", "slot words · mailbox · info block", "STATIC (C11)", "shared"))
    bl_core = add(Box("bl_core", col_b, 854, 270, 84, "embr::boot_core", "boot decision · update session", "STATIC (C11)", "shared"))
    bl_board = add(Box("bl_board", col_b, 622, 270, 84, "vmxdeck::bootloader_board", "F411 flash map · slot · mailbox", "STATIC (C11)", "shared"))
    bl_port = add(Box("bl_port", col_a, 854, 270, 84, "embr::boot_port_stm32f4", "lite HAL · flash · clocks · USB CDC", "STATIC (FW)", "firmware"))
    bl_disp = add(Box("bl_disp", col_a - 300, 622, 280, 84, "embr::boot_port_stm32f4_display", "status screen · ST7789 · DMA", "STATIC (FW)", "firmware"))
    boot_app = add(Box("boot_app", col_a - 300, 1086, 280, 84, "embr::boot_app (+ _stm32f4)", "watchdog · confirm · touch · faults", "STATIC (FW)", "firmware"))
    bl_bsp = add(Box("bl_bsp", col_a, 622, 270, 84, "vmxdeck::bootloader_bsp", "Black Pill pins · clocks · LCD", "STATIC (FW)", "firmware"))
    fw_update = add(Box("fw_update", col_c, 622, 290, 84, "embr::boot_update · bench", "Updater · FirmwareBench · faults", "STATIC (C++20)", "host"))
    bl_elf = add(Box("bl_elf", col_a, 392, 270, 84, "vmxdeck_bootloader", "sectors 0-2 · runs from RAM", "EXECUTABLE (FW)", "firmware"))
    bl_apps = add(Box("bl_apps", col_b, 392, 270, 84, "vmxdeck_test_app_*", "good · nusb · hang · crsh · late", "EXECUTABLE (FW)", "firmware"))
    fwtool = add(Box("fwtool", col_c, 392, 290, 84, "embr_boot_tool", "pack · info · update · 1200 touch", "EXECUTABLE", "host_exe"))
    bl_tests = add(Box("bl_tests", col_a, 130, 590, 86, "vmxdeck_bootloader_tests", "sim device · strict flash · every power cut · TCP", "UNIT SUITE", "test"))
    bl_e2e = add(Box("bl_e2e", col_c, 130, 320, 86, "Renode bootloader e2e", "run_bootloader_e2e.py (E1-E14)", "END-TO-END", "test"))

    # External and shared inputs, along tracks under Tier 1
    n_wp_bp = new_net("wire_protocol_to_bootloader_protocol", "private")
    n_wp_bp.add_seg(1250, wp.bottom, 1250, 1440)
    n_wp_bp.add_seg(1250, 1440, 4930, 1440)
    n_wp_bp.add_seg(4930, 1440, 4930, bl_proto.bottom)
    n_wp_bp.up_arrows.append((4930, bl_proto.bottom))
    n_mono_img = new_net("monocypher_to_firmware_image", "private")
    n_mono_img.add_seg(960, ext_mono.top, 960, 1456)
    n_mono_img.add_seg(960, 1456, 4440, 1456)
    n_mono_img.add_seg(4440, 1456, 4440, bl_image.bottom)
    n_mono_img.up_arrows.append((4440, bl_image.bottom))
    n_mono_fu = new_net("monocypher_to_firmware_update", "public")
    n_mono_fu.add_seg(940, ext_mono.top, 940, 1510)
    n_mono_fu.add_seg(940, 1510, 5000, 1510)
    n_mono_fu.add_seg(5000, 1510, 5000, 740)
    n_mono_fu.add_seg(5000, 740, 4950, 740)
    n_mono_fu.add_seg(4950, 740, 4950, fw_update.bottom)
    n_mono_fu.up_arrows.append((4950, fw_update.bottom))

    # Embr's boot_update and boot_bench (with sim_panel) -> client_front_panel_sim
    # core (PUBLIC: its sidebar runs updates), back along a track above Tier 2
    n_fu_fp = new_net("firmware_update_to_fp_core", "public")
    n_fu_fp.add_seg(fw_update.left, 690, 4660, 690)
    n_fu_fp.add_seg(4660, 690, 4660, 828)
    n_fu_fp.add_seg(4660, 828, 1420, 828)
    n_fu_fp.add_seg(1420, 828, 1420, fp_core.bottom)
    n_fu_fp.up_arrows.append((1420, fp_core.bottom))
    # ... and -> vmxdeck::host_service (PUBLIC: DeckFirmwareUpdate runs them)
    n_fu_fp.dots.append((1690, 828))
    n_fu_fp.add_seg(1690, 828, 1690, host_service.bottom)
    n_fu_fp.up_arrows.append((1690, host_service.bottom))

    # firmware_image -> bootloader_core & firmware_update (PUBLIC)
    n_img_pub = new_net("firmware_image_pub", "public")
    n_img_pub.add_seg(4500, bl_image.top, 4500, 1250)
    n_img_pub.add_seg(4500, 1250, 4620, 1250)
    n_img_pub.add_seg(4620, 1250, 4620, 730)
    n_img_pub.add_seg(4620, 960, 4560, 960)
    n_img_pub.add_seg(4560, 960, 4560, bl_core.bottom)
    n_img_pub.up_arrows.append((4560, bl_core.bottom))
    n_img_pub.dots.append((4620, 960))
    n_img_pub.add_seg(4620, 730, 4700, 730)
    n_img_pub.add_seg(4700, 730, 4700, fw_update.bottom)
    n_img_pub.up_arrows.append((4700, fw_update.bottom))
    # firmware_image -> boot_contract (PRIVATE)
    n_img_priv = new_net("firmware_image_to_boot_contract", "private")
    n_img_priv.connect_up((4380, bl_image.top), (4380, bl_contract.bottom))

    # bootloader_protocol -> firmware_update & bootloader_core (PUBLIC)
    n_bp_pub = new_net("bootloader_protocol_pub", "public")
    n_bp_pub.add_seg(4900, bl_proto.top, 4900, fw_update.bottom)
    n_bp_pub.up_arrows.append((4900, fw_update.bottom))
    n_bp_pub.add_seg(4900, 1230, 4640, 1230)
    n_bp_pub.dots.append((4900, 1230))
    n_bp_pub.add_seg(4640, 1230, 4640, 980)
    n_bp_pub.add_seg(4640, 980, 4540, 980)
    n_bp_pub.add_seg(4540, 980, 4540, bl_core.bottom)
    n_bp_pub.up_arrows.append((4540, bl_core.bottom))

    # boot_contract -> embr::boot_app (PUBLIC), straight left
    n_bc_app = new_net("boot_contract_to_boot_app", "public")
    n_bc_app.add_seg(bl_contract.left, 1128, boot_app.right, 1128)
    n_bc_app.left_arrows.append((boot_app.right, 1128))
    # embr::boot_app -> client.elf (PRIVATE), along a track above the apps
    n_app_elf = new_net("boot_app_to_client", "private")
    n_app_elf.add_seg(boot_app.left, 1128, 3640, 1128)
    n_app_elf.add_seg(3640, 1128, 3640, 490)
    n_app_elf.add_seg(3640, 490, 838, 490)
    n_app_elf.add_seg(838, 490, 838, client_elf.bottom)
    n_app_elf.up_arrows.append((838, client_elf.bottom))

    # boot_contract -> bootloader_core -> bootloader_board & the port;
    # the board and the port -> the BSP (PUBLIC)
    n_bc_core = new_net("boot_contract_to_bootloader_core", "public")
    n_bc_core.connect_up((4420, bl_contract.top), (4420, bl_core.bottom))
    n_core_board = new_net("bootloader_core_to_board", "public")
    n_core_board.connect_up((4465, bl_core.top), (4465, bl_board.bottom))
    n_core_port = new_net("bootloader_core_to_port", "public")
    n_core_port.add_seg(bl_core.left, 896, bl_port.right, 896)
    n_core_port.left_arrows.append((bl_port.right, 896))
    n_port_bsp = new_net("port_to_bootloader_bsp", "public")
    n_port_bsp.connect_up((4115, bl_port.top), (4115, bl_bsp.bottom))
    n_board_bsp = new_net("bootloader_board_to_bsp", "public")
    n_board_bsp.add_seg(bl_board.left, 664, bl_bsp.right, 664)
    n_board_bsp.left_arrows.append((bl_bsp.right, 664))

    # the port -> the display (PUBLIC); the display -> the bootloader
    # (PRIVATE: VMXDECK_BL_DISPLAY opts in)
    n_port_disp = new_net("port_to_display", "public")
    n_port_disp.add_seg(bl_port.left, 910, 3820, 910)
    n_port_disp.add_seg(3820, 910, 3820, bl_disp.bottom)
    n_port_disp.up_arrows.append((3820, bl_disp.bottom))
    n_disp = new_net("display_priv", "private")
    n_disp.add_seg(3820, bl_disp.top, 3820, 520)
    n_disp.add_seg(3820, 520, 4030, 520)
    n_disp.add_seg(4030, 520, 4030, bl_elf.bottom)
    n_disp.up_arrows.append((4030, bl_elf.bottom))

    # the BSP -> the bootloader and the test apps (PRIVATE)
    n_plat = new_net("bootloader_bsp_priv", "private")
    n_plat.connect_up((4100, bl_bsp.top), (4100, bl_elf.bottom))
    n_plat.add_seg(4200, bl_bsp.top, 4200, 550)
    n_plat.add_seg(4200, 550, 4400, 550)
    n_plat.add_seg(4400, 550, 4400, bl_apps.bottom)
    n_plat.up_arrows.append((4400, bl_apps.bottom))

    # bootloader_board -> the bootloader tests (PRIVATE)
    n_board_priv = new_net("bootloader_board_priv", "private")
    n_board_priv.add_seg(4560, bl_board.top, 4560, 560)
    n_board_priv.add_seg(4560, 560, 4640, 560)
    n_board_priv.add_seg(4640, 560, 4640, 300)
    n_board_priv.add_seg(4640, 300, 4520, 300)
    n_board_priv.add_seg(4520, 300, 4520, bl_tests.bottom)
    n_board_priv.up_arrows.append((4520, bl_tests.bottom))

    # firmware_update -> fwtool & the bootloader tests (PRIVATE)
    n_fu_priv = new_net("firmware_update_priv", "private")
    n_fu_priv.connect_up((4800, fw_update.top), (4800, fwtool.bottom))
    n_fu_priv.add_seg(4950, fw_update.top, 4950, 600)
    n_fu_priv.add_seg(4950, 600, 4995, 600)
    n_fu_priv.add_seg(4995, 600, 4995, 280)
    n_fu_priv.add_seg(4995, 280, 4545, 280)
    n_fu_priv.add_seg(4545, 280, 4545, bl_tests.bottom)
    n_fu_priv.up_arrows.append((4545, bl_tests.bottom))

    # The e2e runs fwtool against the bootloader and test apps (INTERFACE)
    n_e2e = new_net("bootloader_e2e_if", "interface")
    n_e2e.connect_up((4900, fwtool.top), (4900, bl_e2e.bottom))
    n_e2e.add_seg(4100, bl_elf.top, 4100, 340)
    n_e2e.add_seg(4100, 340, 4900, 340)
    n_e2e.add_seg(4450, bl_apps.top, 4450, 340)
    n_e2e.dots.append((4450, 340))
    n_e2e.dots.append((4900, 340))

    return boxes, nets, tier_bands


CANVAS = Canvas(
    width=CANVAS_W,
    height=CANVAS_H,
    sidebar_w=SIDEBAR_W,
    title="VMX Deck — Bottom-Up Component &amp; Test Dependency Graph",
    subtitle=(
        "Strict bottom-up dependency flow with explicit CMake links, dimmed unit-test offshoots, "
        "and minimal crossings"
    ),
    aria_label="VMX Deck Bottom-Up Component Dependency Graph",
    link_styles=LINK_STYLES,
    zone_legend=[
        (130, "#db2777", "Firmware only (arm-none-eabi-gcc)"),
        (485, "#d97706", "Shared C11 (host &amp; firmware)"),
        (825, "#2563eb", "Host C++20 UI-free libs"),
        (1145, "#38bdf8", "Runnable Executables"),
        (1450, "#9333ea", "Test / Verification Targets"),
        (1810, "#6e7681", "External / FetchContent"),
    ],
)


def main() -> int:
    boxes, nets, tier_bands = build_diagram()
    validate_geometry(CANVAS, boxes, nets)
    svg_text, total_jumps = render_svg(CANVAS, boxes, nets, tier_bands)
    OUT_SVG.write_text(svg_text, encoding="utf-8")
    print(f"Generated {OUT_SVG} ({len(boxes)} boxes, {len(nets)} nets, {total_jumps} line jumps, 0 overlaps).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
