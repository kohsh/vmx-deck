#!/usr/bin/env python3
"""Unit tests for tools/release/package.py's multi-board firmware handling
(run by ctest as Tools.ReleasePackage): the board table against the board
catalog and the Release workflow, each board's asset names, and the check that
every board's package is present and made for its board before the apps or
the release are packaged."""

from __future__ import annotations

import contextlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "release"))
import package  # noqa: E402

VERSION = "9.8.7"


def fake_package(path: Path, board_id: int) -> None:
    """An .embr whose header starts like a real one: magic, version 1, size 256, board ID."""
    header = b"EMFW" + (1).to_bytes(2, "little") + (256).to_bytes(2, "little") + board_id.to_bytes(4, "little")
    path.write_bytes(header + b"\xff" * (256 - len(header)) + b"\x00" * 64)


def board_id(board: str) -> int:
    return package.full_image.flash_map(board)["VMXDECK_FLASH_BOARD_ID"]


class ReleaseBoardsTest(unittest.TestCase):
    def test_release_tags_match_the_board_catalog(self) -> None:
        catalog = (REPO / "src/host_service/BoardCatalog.cpp").read_text(encoding="utf-8")
        tags = re.findall(r'\.releaseTag\s*=\s*"([^"]+)"', catalog)
        self.assertEqual(tags, list(package.RELEASE_TAGS.values()))

    def test_every_release_board_has_presets_and_a_flash_map(self) -> None:
        for board in package.RELEASE_TAGS:
            self.assertIn(board, package.full_image.boards.BY_NAME)
            self.assertTrue(package.release_preset(board).endswith("-release"))
            self.assertGreater(board_id(board), 0)
        self.assertEqual(package.release_preset("stm32f411ce_blackpill"), "firmware-release")
        self.assertEqual(package.release_preset("esp32s3_feather"), "firmware-esp32s3-release")

    def test_the_release_workflow_builds_every_board(self) -> None:
        workflow = (REPO / ".github/workflows/release.yml").read_text(encoding="utf-8")
        self.assertIn("include: ${{ fromJSON(needs.boards.outputs.release) }}", workflow)
        boards = package.full_image.boards
        rows = [(r["board"], r["tag"], r["preset"]) for r in self._matrix(boards, "release-matrix")]
        self.assertEqual([(b, t) for b, t, _ in rows], list(package.RELEASE_TAGS.items()))
        for board, _, preset in rows:
            self.assertEqual(preset, package.release_preset(board))
        self.assertEqual(self._matrix(boards, "names"), list(package.RELEASE_TAGS))
        self.assertEqual(self._matrix(boards, "default"), [package.DEFAULT_BOARD])

    @staticmethod
    def _matrix(boards, command: str) -> list:
        """What `boards.py <command>` prints for the workflows, parsed."""
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            boards.main([command])
        return json.loads(out.getvalue())

    def test_full_image_formats_per_board(self) -> None:
        expected = {
            "stm32f411ce_blackpill": ".hex",
            "stm32g474ce_weact": ".hex",
            "rp2350_pico2_arm": ".uf2",
            "rp2350_pico2_riscv": ".uf2",
            "esp32p4_pico": ".bin",
            "esp32s3_feather": ".bin",
        }
        self.assertEqual({b: package.full_image_suffix(b) for b in package.RELEASE_TAGS}, expected)

    def test_asset_names_carry_the_release_tag(self) -> None:
        self.assertEqual(
            package.firmware_names(VERSION, "rp2350_pico2_riscv"),
            [
                "vmxdeck-firmware-9.8.7-pico2-rp2350-riscv.embr",
                "vmxdeck-firmware-9.8.7-pico2-rp2350-riscv-full.uf2",
                "vmxdeck-firmware-9.8.7-pico2-rp2350-riscv.elf",
                "vmxdeck-firmware-9.8.7-pico2-rp2350-riscv-licenses.zip",
            ],
        )
        # The Black Pill's names are unchanged from single-board releases.
        self.assertEqual(package.firmware_names(VERSION, "stm32f411ce_blackpill")[:2],
                         ["vmxdeck-firmware-9.8.7-blackpill-f411.embr",
                          "vmxdeck-firmware-9.8.7-blackpill-f411-full.hex"])


class FirmwareCheckTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self._tmp.name)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write_release(self) -> None:
        for board in package.RELEASE_TAGS:
            names = package.firmware_names(VERSION, board)
            fake_package(self.dir / names[0], board_id(board))
            for name in names[1:]:
                (self.dir / name).write_bytes(b"x")

    def test_a_complete_release_passes(self) -> None:
        self.write_release()
        package.check_firmware(VERSION, self.dir, self.dir)
        packages = package.board_packages(self.dir, VERSION)
        self.assertEqual(len(packages), len(package.RELEASE_TAGS))

    def test_a_missing_asset_is_refused(self) -> None:
        self.write_release()
        (self.dir / package.firmware_names(VERSION, "esp32p4_pico")[1]).unlink()
        with self.assertRaises(SystemExit) as raised:
            package.check_firmware(VERSION, self.dir, self.dir)
        self.assertIn("esp32p4-pico-full.bin", str(raised.exception))

    def test_a_missing_board_package_is_refused(self) -> None:
        self.write_release()
        (self.dir / package.firmware_names(VERSION, "stm32g474ce_weact")[0]).unlink()
        with self.assertRaises(SystemExit) as raised:
            package.board_packages(self.dir, VERSION)
        self.assertIn("weact-g474.embr", str(raised.exception))

    def test_a_package_for_another_board_is_refused(self) -> None:
        self.write_release()
        arm = self.dir / package.firmware_names(VERSION, "rp2350_pico2_arm")[0]
        fake_package(arm, board_id("rp2350_pico2_riscv"))
        with self.assertRaises(SystemExit) as raised:
            package.board_packages(self.dir, VERSION)
        self.assertIn("rp2350_pico2_arm", str(raised.exception))

    def test_a_file_that_is_not_a_package_is_refused(self) -> None:
        bogus = self.dir / "x.embr"
        bogus.write_bytes(b"not a package")
        with self.assertRaises(SystemExit):
            package.package_board_id(bogus)


MIT_SAMPLE = (
    "MIT License\n\nCopyright (c) 2026 Example\n\n"
    "Permission is hereby granted, free of charge, to any person obtaining a copy "
    "of this software and associated documentation files (the \"Software\"), to deal "
    "in the Software without restriction, including without limitation the rights "
    "to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies.\n"
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND.\n"
)

LINK_STUB_SAMPLE = (
    "# Copyright (c) 2017 STMicroelectronics\n\n"
    "This software component is licensed under the BSD 3-Clause license. "
    "You may obtain a copy of the license [here](https://opensource.org/licenses/BSD-3-Clause).\n"
)

#: What the Windows app says it ships.
DEPS_JSON = json.dumps({"targets": {".NETCoreApp,Version=v10.0/win-x64": {
    "VmxDeckMixer/9.9.9": {"runtime": {"VmxDeckMixer.dll": {}}},
    "Microsoft.Web.WebView2/1.0.9": {"runtime": {"WebView2.dll": {}}},
    "System.Drawing.Common/10.0.16": {"runtime": {"System.Drawing.Common.dll": {}}},
    "Only.For.Building/1.0.0": {"dependencies": {}},
}}, "libraries": {
    "VmxDeckMixer/9.9.9": {"type": "project"},
    "Microsoft.Web.WebView2/1.0.9": {"type": "package"},
    "System.Drawing.Common/10.0.16": {"type": "package"},
    "Only.For.Building/1.0.0": {"type": "package"},
}})

TINYSHA1_HEADER = (
    "/*\n"
    " * Copyright (c) 2012-22 SAURAV MOHAPATRA <mohaps@gmail.com>\n"
    " *\n"
    " * Permission to use, copy, modify, and distribute this software for any\n"
    " * purpose with or without fee is hereby granted, provided that the above\n"
    " * copyright notice and this permission notice appear in all copies.\n"
    " *\n"
    " * THE SOFTWARE IS PROVIDED \"AS IS\" AND THE AUTHOR DISCLAIMS ALL WARRANTIES.\n"
    " */\n"
    "#pragma once\n"
)


def _sample_text_for(lib: str) -> dict[str, str]:
    if lib == "crow":
        return {
            "LICENSE": MIT_SAMPLE,
            "TinySHA1-LICENSE.txt": "TinySHA1\nCopyright (c) 2012-22 SAURAV MOHAPATRA\n" + MIT_SAMPLE,
            "http_parser-LICENSE.txt": "Copyright Joyent, Inc. and other Node contributors.\n" + MIT_SAMPLE,
        }
    if lib == "emscripten":
        return {
            "LICENSE": MIT_SAMPLE,
            "musl-COPYRIGHT": "Copyright 2005-2020 Rich Felker, et al.\n" + MIT_SAMPLE,
            "compiler-rt-LICENSE.TXT": "Apache License v2.0 with LLVM Exceptions\n" + MIT_SAMPLE,
        }
    return {"LICENSE": MIT_SAMPLE}


def _populate_valid_notices_dir(root: Path, kind: str, board: str | None = None) -> None:
    root.mkdir(parents=True, exist_ok=True)
    shutil.copy2(REPO / "LICENSE", root / "LICENSE")
    shutil.copy2(REPO / "THIRD_PARTY_NOTICES.md", root / "THIRD_PARTY_NOTICES.md")
    for lib in package.expected_libraries(kind, board):
        lib_dir = root / "licenses" / lib
        lib_dir.mkdir(parents=True, exist_ok=True)
        for fname, text in _sample_text_for(lib).items():
            (lib_dir / fname).write_text(text, encoding="utf-8")


def _write_zip_from_dir(src_dir: Path, out_zip: Path, wrapper: str | None = None) -> None:
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(src_dir.rglob("*")):
            if path.is_file():
                rel = path.relative_to(src_dir).as_posix()
                arcname = f"{wrapper}/{rel}" if wrapper else rel
                archive.write(path, arcname)


def _write_tar_from_dir(src_dir: Path, out_tar: Path, wrapper: str | None = None) -> None:
    with tarfile.open(out_tar, "w:gz") as archive:
        for path in sorted(src_dir.rglob("*")):
            if path.is_file():
                rel = path.relative_to(src_dir).as_posix()
                arcname = f"{wrapper}/{rel}" if wrapper else rel
                archive.add(path, arcname=arcname)


class LicenseTableTest(unittest.TestCase):
    def test_every_board_is_in_manifest_and_notices_table(self) -> None:
        self.assertEqual(set(package.BOARD_LIBRARIES), set(package.RELEASE_TAGS))
        notices_text = (REPO / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8")
        for kind, libs in package.ARTIFACT_LIBRARIES.items():
            self.assertIn("embr", libs, f"{kind} must require embr")
            for lib in libs:
                self.assertIn(lib, package.LIBRARY_NOTICE_PATTERNS)
                self.assertTrue(
                    package._notice_present(notices_text, lib),
                    f"{lib} missing expected notice pattern in THIRD_PARTY_NOTICES.md",
                )

    def test_desktop_apps_include_host_and_all_firmware_libraries(self) -> None:
        macos_libs = set(package.expected_libraries("macos"))
        windows_libs = set(package.expected_libraries("windows"))
        self.assertTrue(set(package.HOST_LIBRARIES).issubset(macos_libs))
        self.assertTrue(set(package.ALL_FIRMWARE_LIBRARIES).issubset(macos_libs))
        self.assertTrue(macos_libs.issubset(windows_libs))
        self.assertTrue(set(package.WINDOWS_APP_LIBRARIES).issubset(windows_libs))

    def test_not_shipped_excludes_build_only_and_test_deps(self) -> None:
        for dep in ("picotool", "ftxui", "sdl2", "sdl2_prebuilt", "googletest", "stm32-cmake", "xpack_riscv_gcc"):
            self.assertIn(dep, package.NOT_SHIPPED)

    def test_expected_libraries_rejects_unknown_kind_or_board(self) -> None:
        with self.assertRaises(ValueError):
            package.expected_libraries("unknown")
        with self.assertRaises(ValueError):
            package.expected_libraries("firmware", None)
        with self.assertRaises(ValueError):
            package.expected_libraries("firmware", "no_such_board")


class LicenseCollectionTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.build = self.root / "build"
        self.embr = self.root / "embr"
        self.embr.mkdir()
        (self.embr / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        # Folders made up here have no version of their own.
        fake = {"version": "v1", "commit": "a" * 40}
        for target, name, value in (
            (package.components, "source_version", fake),
            (package.components, "espidf_version", fake),
            (package.components, "gcc_version", {"version": "GCC 1"}),
            (package, "msvc_runtime_dlls", [Path("MSVC/14.0/x64/Microsoft.VC1.CRT/a.dll")]),
        ):
            patcher = mock.patch.object(target, name, return_value=value)
            patcher.start()
            self.addCleanup(patcher.stop)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def _make_fake_host_deps(self, preset: str) -> None:
        deps = self.build / preset / "_deps"
        for lib in ("asio", "cli11", "fmt", "monocypher", "vmx"):
            d = deps / f"{lib}-src"
            d.mkdir(parents=True)
            (d / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        # Multi-file + NOTICE + nested subdir + build-only deps that must be skipped
        (deps / "asio-src" / "NOTICE").write_text("Boost notice\n" + MIT_SAMPLE, encoding="utf-8")
        (deps / "asio-src" / "sub").mkdir()
        (deps / "asio-src" / "sub" / "LICENSE").write_text("Sub license\n" + MIT_SAMPLE, encoding="utf-8")
        for skipped in ("picotool", "sdl2_prebuilt", "ftxui"):
            d = deps / f"{skipped}-src"
            d.mkdir(parents=True)
            (d / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        crow = deps / "crow-src"
        (crow / "include" / "crow").mkdir(parents=True)
        (crow / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        (crow / "include" / "crow" / "TinySHA1.hpp").write_text(TINYSHA1_HEADER, encoding="utf-8")
        (crow / "include" / "crow" / "http_parser_merged.h").write_text("/* merged */\n", encoding="utf-8")

    def _make_fake_emscripten(self) -> Path:
        em = self.root / "emsdk" / "upstream" / "emscripten"
        (em / "system" / "lib" / "libc" / "musl").mkdir(parents=True)
        (em / "system" / "lib" / "compiler-rt").mkdir(parents=True)
        (em / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        (em / "emscripten-version.txt").write_text('"7.0.5"\n', encoding="utf-8")
        (em / "system" / "lib" / "libc" / "musl" / "COPYRIGHT").write_text(
            "Copyright 2005-2020 Rich Felker, et al.\n" + MIT_SAMPLE, encoding="utf-8"
        )
        (em / "system" / "lib" / "compiler-rt" / "LICENSE.TXT").write_text(
            "Apache License v2.0 with LLVM Exceptions\n" + MIT_SAMPLE, encoding="utf-8"
        )
        return em

    def test_server_collection_gathers_notices_and_skips_unshipped(self) -> None:
        self._make_fake_host_deps("host-release")
        em = self._make_fake_emscripten()
        out = self.root / "out_server"
        out.mkdir()
        env = {"VMXDECK_EMBR_SOURCE_DIR": str(self.embr), "EMSCRIPTEN_ROOT": str(em)}
        with mock.patch.object(package, "BUILD", self.build), mock.patch.dict(os.environ, env, clear=False):
            package.with_licenses(out, "host-release", kind="server")
        self.assertTrue((out / "licenses" / "embr" / "LICENSE").is_file())
        self.assertTrue((out / "licenses" / "asio" / "NOTICE").is_file())
        self.assertTrue((out / "licenses" / "asio" / "sub" / "LICENSE").is_file())
        self.assertTrue((out / "licenses" / "crow" / "TinySHA1-LICENSE.txt").is_file())
        self.assertTrue((out / "licenses" / "crow" / "http_parser-LICENSE.txt").is_file())
        self.assertTrue((out / "licenses" / "emscripten" / "musl-COPYRIGHT").is_file())
        self.assertTrue((out / "licenses" / "emscripten" / "compiler-rt-LICENSE.TXT").is_file())
        for skipped in ("picotool", "sdl2_prebuilt", "ftxui"):
            self.assertFalse((out / "licenses" / skipped).exists())
        self.assertEqual(package.check_notices_dir(out, kind="server"), [])

    def test_missing_expected_library_fails_collection(self) -> None:
        self._make_fake_host_deps("host-release")
        shutil.rmtree(self.build / "host-release" / "_deps" / "vmx-src")
        em = self._make_fake_emscripten()
        out = self.root / "out_missing"
        out.mkdir()
        env = {"VMXDECK_EMBR_SOURCE_DIR": str(self.embr), "EMSCRIPTEN_ROOT": str(em)}
        with (
            mock.patch.object(package, "BUILD", self.build),
            mock.patch.dict(os.environ, env, clear=False),
            self.assertRaises(SystemExit) as raised,
        ):
            package.with_licenses(out, "host-release", kind="server")
        self.assertIn("vmx", str(raised.exception))

    def test_espidf_collection_and_missing_failure(self) -> None:
        preset = package.release_preset("esp32p4_pico")
        mono = self.build / preset / "_deps" / "monocypher-src"
        mono.mkdir(parents=True)
        (mono / "LICENCE.md").write_text(MIT_SAMPLE, encoding="utf-8")
        idf = self.root / "espidf"
        (idf / "components" / "freertos" / "FreeRTOS-Kernel").mkdir(parents=True)
        (idf / "components" / "newlib").mkdir(parents=True)
        (idf / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        (idf / "components" / "freertos" / "FreeRTOS-Kernel" / "LICENSE.md").write_text(MIT_SAMPLE, encoding="utf-8")
        (idf / "components" / "newlib" / "COPYING.NEWLIB").write_text(MIT_SAMPLE, encoding="utf-8")

        out = self.root / "out_esp"
        out.mkdir()
        env = {"VMXDECK_EMBR_SOURCE_DIR": str(self.embr), "IDF_PATH": str(idf)}
        with mock.patch.object(package, "BUILD", self.build), mock.patch.dict(os.environ, env, clear=False):
            package.with_licenses(out, preset, kind="firmware", board="esp32p4_pico")
        self.assertEqual(package.check_notices_dir(out, kind="firmware", board="esp32p4_pico"), [])

        (idf / "components" / "newlib" / "COPYING.NEWLIB").unlink()
        out2 = self.root / "out_esp_fail"
        out2.mkdir()
        with (
            mock.patch.object(package, "BUILD", self.build),
            mock.patch.dict(os.environ, env, clear=False),
            self.assertRaises(SystemExit) as raised,
        ):
            package.with_licenses(out2, preset, kind="firmware", board="esp32p4_pico")
        self.assertIn("newlib", str(raised.exception))

    def test_stm32g4_hal_and_riscv_newlib_collection(self) -> None:
        g4_preset = package.release_preset("stm32g474ce_weact")
        g4_deps = self.build / g4_preset / "_deps"
        for lib in ("arm_gnu_toolchain", "freertos_kernel", "monocypher", "stm32-cmsis", "stm32-cmsis-g4"):
            d = g4_deps / f"{lib}-src"
            d.mkdir(parents=True)
            (d / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        hal_g4 = g4_deps / "stm32-hal-g4-src"
        hal_g4.mkdir(parents=True)
        (hal_g4 / "License.md").write_text(LINK_STUB_SAMPLE, encoding="utf-8")
        out_g4 = self.root / "out_g4"
        out_g4.mkdir()
        env = {"VMXDECK_EMBR_SOURCE_DIR": str(self.embr)}
        with mock.patch.object(package, "BUILD", self.build), mock.patch.dict(os.environ, env, clear=False):
            package.with_licenses(out_g4, g4_preset, kind="firmware", board="stm32g474ce_weact")
        self.assertTrue((out_g4 / "licenses" / "stm32-hal-g4" / "LICENSE-BSD-3-Clause.txt").is_file())
        self.assertEqual(package.check_notices_dir(out_g4, kind="firmware", board="stm32g474ce_weact"), [])

        rv_preset = package.release_preset("rp2350_pico2_riscv")
        rv_deps = self.build / rv_preset / "_deps"
        for lib in ("freertos_kernel", "monocypher", "pico_sdk", "picotool"):
            d = rv_deps / f"{lib}-src"
            d.mkdir(parents=True)
            (d / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        xpack = rv_deps / "xpack_riscv_gcc-src" / "distro-info" / "licenses"
        (xpack / "newlib-4.4").mkdir(parents=True)
        (xpack / "gcc-14.2").mkdir(parents=True)
        (xpack / "newlib-4.4" / "COPYING.NEWLIB").write_text(MIT_SAMPLE, encoding="utf-8")
        (xpack / "gcc-14.2" / "COPYING.RUNTIME").write_text(MIT_SAMPLE, encoding="utf-8")
        out_rv = self.root / "out_rv"
        out_rv.mkdir()
        with mock.patch.object(package, "BUILD", self.build), mock.patch.dict(os.environ, env, clear=False):
            package.with_licenses(out_rv, rv_preset, kind="firmware", board="rp2350_pico2_riscv")
        self.assertFalse((out_rv / "licenses" / "picotool").exists())
        self.assertFalse((out_rv / "licenses" / "xpack_riscv_gcc").exists())
        self.assertTrue((out_rv / "licenses" / "newlib" / "COPYING.NEWLIB").is_file())
        self.assertTrue((out_rv / "licenses" / "newlib" / "GCC-COPYING.RUNTIME").is_file())
        self.assertEqual(package.check_notices_dir(out_rv, kind="firmware", board="rp2350_pico2_riscv"), [])

    def test_windows_nuget_and_merged_firmware_collection(self) -> None:
        # The packages come from the test's folder only: the packager also looks in
        # ~/.nuget/packages, which on a machine that built the Windows app has the very
        # package this test takes away below.
        home = mock.patch.object(Path, "home", return_value=self.root / "home")
        home.start()
        self.addCleanup(home.stop)
        self._make_fake_host_deps("windows-app")
        em = self._make_fake_emscripten()
        nuget = self.root / "nuget"
        (nuget / "microsoft.windowsappsdk" / "2.7.2").mkdir(parents=True)
        (nuget / "microsoft.windowsappsdk" / "2.7.2" / "license.txt").write_text(
            "MICROSOFT SOFTWARE LICENSE TERMS\n" + MIT_SAMPLE, encoding="utf-8"
        )
        (nuget / "microsoft.windowsappsdk" / "2.7.2" / "NOTICE.txt").write_text(MIT_SAMPLE, encoding="utf-8")
        (nuget / "system.drawing.common" / "10.0.16").mkdir(parents=True)
        (nuget / "system.drawing.common" / "10.0.16" / "LICENSE.TXT").write_text(MIT_SAMPLE, encoding="utf-8")
        (nuget / "microsoft.netcore.app.runtime.win-x64" / "10.0.0").mkdir(parents=True)
        (nuget / "microsoft.netcore.app.runtime.win-x64" / "10.0.0" / "LICENSE.TXT").write_text(
            MIT_SAMPLE, encoding="utf-8"
        )
        (nuget / "h.notifyicon.winui" / "2.4.1").mkdir(parents=True)
        (nuget / "h.notifyicon.winui" / "2.4.1" / "H.NotifyIcon.WinUI.nuspec").write_text(
            '<package><metadata><license type="expression">MIT</license></metadata></package>', encoding="utf-8"
        )

        webview = nuget / "microsoft.web.webview2" / "1.0.9"
        webview.mkdir(parents=True)
        (webview / "LICENSE.txt").write_text(
            "Redistributions in binary form must reproduce the above\n" + MIT_SAMPLE, encoding="utf-8")
        app = self.build / "windows-app" / "VmxDeckMixer"
        app.mkdir(parents=True)
        (app / "VmxDeckMixer.deps.json").write_text(DEPS_JSON, encoding="utf-8")

        fw_dir = self.root / "fw_zips"
        fw_dir.mkdir()
        for board, tag in package.RELEASE_TAGS.items():
            stage = self.root / f"stage_{tag}"
            _populate_valid_notices_dir(stage, "firmware", board)
            _write_zip_from_dir(stage, fw_dir / f"vmxdeck-firmware-{VERSION}-{tag}-licenses.zip", f"fw-{tag}")

        out = self.root / "out_win"
        out.mkdir()
        env = {
            "VMXDECK_EMBR_SOURCE_DIR": str(self.embr),
            "EMSCRIPTEN_ROOT": str(em),
            "VMXDECK_NUGET_PACKAGES": str(nuget),
        }
        with mock.patch.object(package, "BUILD", self.build), mock.patch.dict(os.environ, env, clear=False):
            package.with_licenses(out, "windows-app", kind="windows", firmware_dir_path=fw_dir)
        self.assertEqual(package.check_notices_dir(out, kind="windows"), [])
        # What the app ships because something else needs it counts too.
        self.assertTrue((out / "licenses/nuget/microsoft.web.webview2/LICENSE.txt").is_file())
        record = json.loads((out / "licenses" / package.components.RECORD).read_text(encoding="utf-8"))
        self.assertEqual(record["nuget:Microsoft.Web.WebView2"]["license"], "BSD-3-Clause")
        self.assertNotIn("nuget:System.Drawing.Common", record)
        self.assertNotIn("nuget:Only.For.Building", record)
        self.assertNotIn("cli11", record)

        # Missing a NuGet package fails immediately naming the library.
        shutil.rmtree(nuget / "system.drawing.common")
        out2 = self.root / "out_win_fail"
        out2.mkdir()
        with (
            mock.patch.object(package, "BUILD", self.build),
            mock.patch.dict(os.environ, env, clear=False),
            self.assertRaises(SystemExit) as raised,
        ):
            package.with_licenses(out2, "windows-app", kind="windows", firmware_dir_path=fw_dir)
        self.assertIn("system_drawing_common", str(raised.exception))


class LinuxServerTest(unittest.TestCase):
    """The Linux server has to start on systems older than the one it was built on."""

    def test_reads_the_newest_c_library_a_program_needs(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "server"
            exe.write_bytes(b"\x00GLIBC_2.17\x00GLIBC_2.4\x00GLIBC_2.34\x00GLIBCXX_3.4.30\x00")
            self.assertEqual(package.newest_glibc(exe), (2, 34))
            self.assertLessEqual(package.newest_glibc(exe), package.OLDEST_GLIBC)
            exe.write_bytes(b"\x00GLIBC_2.42\x00")
            self.assertGreater(package.newest_glibc(exe), package.OLDEST_GLIBC)


class SbomTest(unittest.TestCase):
    VERSION = "9.9.9"

    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name) / "dist"
        self.out.mkdir()
        self.stage = Path(temp.name) / "stage"
        for board in package.RELEASE_TAGS:
            *files, licenses = package.firmware_names(self.VERSION, board)
            for name in files:
                (self.out / name).write_bytes(name.encode())
            self.archive(licenses, "firmware", board)
        for end in ("macos-arm64.zip", "windows-x64.zip", "linux-x64.tar.gz"):
            self.archive(f"vmxdeck-server-{self.VERSION}-{end}", "server")
        self.archive(f"VMX-Deck-{self.VERSION}-windows-x64.zip", "windows")
        (self.out / f"VMX-Deck-{self.VERSION}-windows-x64-setup.exe").write_bytes(b"setup")
        self.dmg = f"VMX-Deck-{self.VERSION}-macos.dmg"
        (self.out / self.dmg).write_bytes(b"dmg")
        self.beside = self.out / f"{self.dmg}.{package.components.RECORD}"
        self.beside.write_text(json.dumps(self.record("macos")), encoding="utf-8")

    def record(self, kind: str, board: str | None = None) -> dict[str, dict[str, str]]:
        return {lib: {"version": "v1", "commit": "a" * 40} for lib in package.recorded_libraries(kind, board)}

    def archive(self, name: str, kind: str, board: str | None = None, leave_out: str = "") -> None:
        shutil.rmtree(self.stage, ignore_errors=True)
        record = self.record(kind, board)
        record.pop(leave_out, None)
        package.components.write_record(self.stage, record)
        write = _write_tar_from_dir if name.endswith(".tar.gz") else _write_zip_from_dir
        write(self.stage, self.out / name, wrapper="top")

    def make(self) -> dict:
        package.package_sbom(self.VERSION, self.out, self.stage)
        return json.loads((self.out / f"vmxdeck-{self.VERSION}.spdx.json").read_text(encoding="utf-8"))

    def test_describes_every_download_and_what_is_in_it(self) -> None:
        doc = self.make()
        names = {p["SPDXID"]: p["name"] for p in doc["packages"]}
        inside: dict[str, set[str]] = {}
        described = set()
        for rel in doc["relationships"]:
            if rel["relationshipType"] == "DESCRIBES":
                described.add(names[rel["relatedSpdxElement"]])
            else:
                inside.setdefault(names[rel["spdxElementId"]], set()).add(names[rel["relatedSpdxElement"]])
        downloads = {p.name for p in self.out.iterdir()
                     if not p.name.endswith(("-licenses.zip", ".spdx.json"))}
        self.assertEqual(described, downloads)
        self.assertFalse(self.beside.exists())
        self.assertIn("Microsoft.WindowsAppSDK", inside[f"VMX-Deck-{self.VERSION}-windows-x64-setup.exe"])
        firmware = {n for n in downloads if n.endswith(".embr")}
        self.assertEqual(len(firmware), len(package.RELEASE_TAGS))
        self.assertLessEqual(firmware | {"Crow", "vmx"}, inside[self.dmg])
        self.assertIn("esp-idf", inside[f"vmxdeck-firmware-{self.VERSION}-esp32p4-pico.elf"])

    def test_refuses_a_download_it_cannot_describe(self) -> None:
        self.archive(f"vmxdeck-server-{self.VERSION}-windows-x64.zip", "server", leave_out="crow")
        (self.out / f"vmxdeck-server-{self.VERSION}-linux-x64.tar.gz").unlink()
        with self.assertRaises(SystemExit) as refused:
            self.make()
        self.assertIn("windows-x64.zip: crow: not in components.json", str(refused.exception))
        self.assertIn("linux-x64.tar.gz: missing", str(refused.exception))

    def test_names_the_release_beside_a_pin(self) -> None:
        releases = package.components.pinned_releases()
        self.assertGreaterEqual(len(releases), 5)
        commit, release = next(iter(releases.items()))
        with mock.patch("embr.sbom.git_source", return_value=(commit, commit, "")):
            self.assertEqual(package.components.source_version(self.out), {"version": release, "commit": commit})

    def test_knows_every_shipped_library(self) -> None:
        shipped = {lib for libs in package.ARTIFACT_LIBRARIES.values() for lib in libs}
        self.assertEqual(shipped - set(package.components.LIBRARIES), set())


class LicenseCheckTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self._tmp.name)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def _run_cli(self, *args: str) -> tuple[int, str, str]:
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = package.run_license_check(list(args))
        return code, out.getvalue(), err.getvalue()

    def test_valid_archives_and_unpacked_directory_pass(self) -> None:
        fw_dir = self.dir / "fw"
        _populate_valid_notices_dir(fw_dir, "firmware", "esp32p4_pico")
        fw_zip = self.dir / f"vmxdeck-firmware-{VERSION}-esp32p4-pico-licenses.zip"
        _write_zip_from_dir(fw_dir, fw_zip, wrapper="fw")

        srv_dir = self.dir / "srv"
        _populate_valid_notices_dir(srv_dir, "server")
        srv_tar = self.dir / f"vmxdeck-server-{VERSION}-linux-x64.tar.gz"
        _write_tar_from_dir(srv_dir, srv_tar, wrapper=f"vmxdeck-server-{VERSION}")
        srv_zip = self.dir / f"vmxdeck-server-{VERSION}-windows-x64.zip"
        _write_zip_from_dir(srv_dir, srv_zip, wrapper=f"vmxdeck-server-{VERSION}")

        win_dir = self.dir / "win"
        _populate_valid_notices_dir(win_dir, "windows")
        (win_dir / "VmxDeckMixer.deps.json").write_text(DEPS_JSON, encoding="utf-8")
        for name in ("microsoft.web.webview2", "system.drawing.common"):
            (win_dir / "licenses" / "nuget" / name).mkdir(parents=True)
            (win_dir / "licenses" / "nuget" / name / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")
        win_zip = self.dir / f"VMX-Deck-{VERSION}-windows-x64.zip"
        _write_zip_from_dir(win_dir, win_zip, wrapper="VMX Deck")

        mac_dir = self.dir / "mac_unpacked"
        _populate_valid_notices_dir(mac_dir / "Licenses", "macos")
        _populate_valid_notices_dir(mac_dir / "VMX Deck.app" / "Contents" / "Resources" / "Licenses", "macos")

        code, _, err = self._run_cli(str(fw_zip), str(srv_tar), str(srv_zip), str(win_zip))
        self.assertEqual(code, 0, err)
        code_dir, _, err_dir = self._run_cli("--kind", "macos", str(mac_dir))
        self.assertEqual(code_dir, 0, err_dir)

        shutil.rmtree(win_dir / "licenses" / "nuget" / "microsoft.web.webview2")
        _write_zip_from_dir(win_dir, win_zip, wrapper="VMX Deck")
        code, _, err = self._run_cli(str(win_zip))
        self.assertEqual(code, 1)
        self.assertIn("Microsoft.Web.WebView2: shipped without its licence", err)

    def test_reports_all_problem_kinds_not_just_first(self) -> None:
        bad = self.dir / "bad_g4"
        _populate_valid_notices_dir(bad, "firmware", "stm32g474ce_weact")
        # 1. Missing library (embr)
        shutil.rmtree(bad / "licenses" / "embr")
        # 2. Empty file (freertos_kernel)
        (bad / "licenses" / "freertos_kernel" / "LICENSE").write_text("", encoding="utf-8")
        # 3. Link-only stub (stm32-hal-g4)
        (bad / "licenses" / "stm32-hal-g4" / "LICENSE").write_text(LINK_STUB_SAMPLE, encoding="utf-8")
        # 4. Shipped extra library absent from THIRD_PARTY_NOTICES.md
        (bad / "licenses" / "unexpected_dep").mkdir()
        (bad / "licenses" / "unexpected_dep" / "LICENSE").write_text(MIT_SAMPLE, encoding="utf-8")

        zip_path = self.dir / f"vmxdeck-firmware-{VERSION}-weact-g474-licenses.zip"
        _write_zip_from_dir(bad, zip_path, wrapper="bad")

        code, _, err = self._run_cli(str(zip_path))
        self.assertEqual(code, 1)
        for expected_lib in ("embr", "freertos_kernel", "stm32-hal-g4", "unexpected_dep"):
            self.assertIn(expected_lib, err)
        for line in err.strip().splitlines():
            self.assertIn(zip_path.name, line)

    def test_reports_crow_emscripten_and_macos_app_resources_problems(self) -> None:
        srv_dir = self.dir / "bad_srv"
        _populate_valid_notices_dir(srv_dir, "server")
        (srv_dir / "licenses" / "crow" / "TinySHA1-LICENSE.txt").unlink()
        (srv_dir / "licenses" / "emscripten" / "musl-COPYRIGHT").unlink()
        srv_zip = self.dir / f"vmxdeck-server-{VERSION}-macos-arm64.zip"
        _write_zip_from_dir(srv_dir, srv_zip, wrapper="srv")
        code, _, err = self._run_cli(str(srv_zip))
        self.assertEqual(code, 1)
        self.assertIn("crow", err)
        self.assertIn("emscripten", err)

        mac_dir = self.dir / "bad_mac"
        _populate_valid_notices_dir(mac_dir / "Licenses", "macos")
        (mac_dir / "VMX Deck.app" / "Contents" / "Resources").mkdir(parents=True)
        code_mac, _, err_mac = self._run_cli("--kind", "macos", str(mac_dir))
        self.assertEqual(code_mac, 1)
        self.assertIn("VMX Deck.app/Contents/Resources/Licenses", err_mac)

    @unittest.skipUnless(sys.platform == "darwin" and shutil.which("hdiutil"), "macOS hdiutil only")
    def test_macos_dmg_inspection(self) -> None:
        stage = self.dir / "dmg_stage"
        _populate_valid_notices_dir(stage / "Licenses", "macos")
        _populate_valid_notices_dir(stage / "VMX Deck.app" / "Contents" / "Resources" / "Licenses", "macos")
        dmg = self.dir / f"VMX-Deck-{VERSION}-macos.dmg"
        subprocess.run(
            ["hdiutil", "create", "-volname", "Test", "-srcfolder", str(stage), "-fs", "HFS+", "-format", "UDZO", "-ov", str(dmg)],
            check=True,
            capture_output=True,
        )
        code, _, err = self._run_cli(str(dmg))
        self.assertEqual(code, 0, err)

    def test_usage_errors_exit_2(self) -> None:
        self.assertEqual(self._run_cli(str(self.dir))[0], 2)  # directory without --kind
        self.assertEqual(self._run_cli("--kind", "firmware", str(self.dir))[0], 2)  # firmware without --board
        unknown = self.dir / "weird.zip"
        unknown.write_bytes(b"")
        self.assertEqual(self._run_cli(str(unknown))[0], 2)  # cannot infer kind
        self.assertEqual(self._run_cli(str(self.dir / "missing.zip"))[0], 2)  # nonexistent path


if __name__ == "__main__":
    unittest.main()
