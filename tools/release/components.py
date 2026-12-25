"""What a build of VMX Deck really contains, and the release's SBOM made from it.

While packaging, `record()` writes `licenses/components.json` beside the licence
texts: each library's version and commit, read from the sources that were built.
The release job gathers these records from the finished downloads and
`make_sbom()` writes one SPDX document that covers all of them:

  python3 tools/release/package.py sbom --out dist

A download without a record, or a library in package.py's licence table that no
record names, stops the release.
"""

from __future__ import annotations

import json
import re
import subprocess
import sys
import tarfile
import uuid
import zipfile
from dataclasses import dataclass
from pathlib import Path
from typing import TYPE_CHECKING, Any, Iterable

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "sim"))
from embr_paths import import_embr  # noqa: E402

import_embr()

if TYPE_CHECKING:
    from embr.sbom import Sbom

RECORD = "components.json"
HOME = "https://github.com/kohsh/vmx-deck"

GCC_RUNTIME = "GPL-3.0-or-later WITH GCC-exception-3.1"

@dataclass(frozen=True)
class Library:
    """What the SBOM says about a library whatever its version."""

    name: str
    license: str
    supplier: str
    url: str = ""
    #: For a NuGet package, its ID.
    nuget: str = ""


LIBRARIES: dict[str, Library] = {
    "arm_gnu_toolchain": Library("arm-gnu-toolchain-runtime", f"{GCC_RUNTIME} AND LicenseRef-Newlib", "Arm",
                                 "https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads"),
    "asio": Library("asio", "BSL-1.0", "Christopher M. Kohlhoff", "https://github.com/chriskohlhoff/asio"),
    "cli11": Library("CLI11", "BSD-3-Clause", "University of Cincinnati", "https://github.com/CLIUtils/CLI11"),
    "crow": Library("Crow", "BSD-3-Clause AND ISC AND MIT", "CrowCpp", "https://github.com/CrowCpp/Crow"),
    "dotnet": Library("Microsoft.NETCore.App.Runtime.win-x64", "MIT", "Microsoft",
                      "https://github.com/dotnet/runtime", "Microsoft.NETCore.App.Runtime.win-x64"),
    "embr": Library("embr", "MIT", "kohsh", "https://github.com/kohsh/embr"),
    "emscripten": Library("emscripten-runtime", "(MIT OR NCSA) AND MIT AND Apache-2.0 WITH LLVM-exception",
                          "Emscripten", "https://github.com/emscripten-core/emscripten"),
    "esp-idf": Library("esp-idf", "Apache-2.0", "Espressif Systems", "https://github.com/espressif/esp-idf"),
    "fmt": Library("fmt", "MIT", "Victor Zverovich", "https://github.com/fmtlib/fmt"),
    "freertos_kernel": Library("FreeRTOS-Kernel", "MIT", "Amazon Web Services",
                               "https://github.com/FreeRTOS/FreeRTOS-Kernel"),
    "h_notifyicon": Library("H.NotifyIcon.WinUI", "MIT", "HavenDV", "https://github.com/HavenDV/H.NotifyIcon",
                            "H.NotifyIcon.WinUI"),
    "monocypher": Library("Monocypher", "BSD-2-Clause OR CC0-1.0", "Loup Vaillant",
                          "https://github.com/LoupVaillant/Monocypher"),
    "msvc_runtime": Library("Microsoft Visual C++ runtime", "LicenseRef-Microsoft-Visual-Studio-Redistributable",
                            "Microsoft", "https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist"),
    "newlib": Library("newlib-and-gcc-runtime", f"{GCC_RUNTIME} AND LicenseRef-Newlib", "Red Hat",
                      "https://sourceware.org/newlib/"),
    "pico_sdk": Library("pico-sdk", "BSD-3-Clause", "Raspberry Pi Ltd", "https://github.com/raspberrypi/pico-sdk"),
    "qrcodegen": Library("QR-Code-generator", "MIT", "Project Nayuki",
                         "https://github.com/nayuki/QR-Code-generator"),
    "stm32-cmsis": Library("cmsis_core", "Apache-2.0", "Arm", "https://github.com/STMicroelectronics/cmsis_core"),
    "stm32-cmsis-f4": Library("cmsis_device_f4", "Apache-2.0", "STMicroelectronics",
                              "https://github.com/STMicroelectronics/cmsis_device_f4"),
    "stm32-cmsis-g4": Library("cmsis_device_g4", "Apache-2.0", "STMicroelectronics",
                              "https://github.com/STMicroelectronics/cmsis_device_g4"),
    "stm32-hal-f4": Library("stm32f4xx_hal_driver", "BSD-3-Clause", "STMicroelectronics",
                            "https://github.com/STMicroelectronics/stm32f4xx_hal_driver"),
    "stm32-hal-g4": Library("stm32g4xx_hal_driver", "BSD-3-Clause", "STMicroelectronics",
                            "https://github.com/STMicroelectronics/stm32g4xx_hal_driver"),
    "system_drawing_common": Library("System.Drawing.Common", "MIT", "Microsoft",
                                     "https://github.com/dotnet/winforms", "System.Drawing.Common"),
    "vmx": Library("vmx", "MIT", "kohsh", "https://github.com/kohsh/vmx"),
    "windows_app_sdk": Library("Microsoft.WindowsAppSDK", "LicenseRef-Microsoft-WindowsAppSDK", "Microsoft",
                               "https://github.com/microsoft/WindowsAppSDK", "Microsoft.WindowsAppSDK"),
}

#: Licences without an SPDX identifier. The full texts ship in licenses/.
OTHER_LICENSES: dict[str, tuple[str, str]] = {
    "LicenseRef-Newlib": ("Newlib's notices", "Newlib is a collection of works under BSD-style and similar "
                          "permissive licences. The full text is in each download's licenses/ folder."),
    "LicenseRef-Microsoft-WindowsAppSDK": ("Microsoft Software License Terms: Windows App SDK",
                                           "The full text is in the download's licenses/windows_app_sdk/ folder."),
    "LicenseRef-Microsoft-Visual-Studio-Redistributable": (
        "Microsoft Visual Studio redistributable terms",
        "The runtime's DLLs are distributed under the Distributable Code terms of the Microsoft Visual Studio "
        "licence: https://visualstudio.microsoft.com/license-terms/"),
}

Record = dict[str, dict[str, str]]


def source_version(folder: Path) -> dict[str, str]:
    """{version, commit} of the checkout at @p folder; {} if it isn't one."""
    from embr.sbom import git_source

    found = git_source(folder)
    if not found:
        return {}
    version, commit, _ = found
    # A checkout updated to a newer pin may lack its tag.
    return {"version": pinned_releases().get(commit, version), "commit": commit}


def pinned_releases(repo: Path = Path(__file__).resolve().parents[2]) -> dict[str, str]:
    """{commit: release} of the pins written as `GIT_TAG <commit> # <release>`."""
    files = [*(repo / "cmake").glob("*.cmake"), *(repo / "src").glob("*/CMakeLists.txt")]
    return {match[1]: match[2] for path in files
            for match in re.finditer(r"GIT_TAG\s+([0-9a-f]{40}) # (\S+)", path.read_text(encoding="utf-8"))}


def espidf_version(folder: Path) -> dict[str, str]:
    """{version, commit} of the ESP-IDF at @p folder, cloned or unpacked."""
    found = source_version(folder)
    if found:
        return found
    text = (folder / "tools/cmake/version.cmake").read_text(encoding="utf-8")
    numbers = [re.search(rf"IDF_VERSION_{part} (\d+)", text) for part in ("MAJOR", "MINOR", "PATCH")]
    return {"version": "v" + ".".join(n[1] for n in numbers if n)} if all(numbers) else {}


def gcc_version(compiler: str) -> dict[str, str]:
    """{version} of the GCC at @p compiler, whose runtime libraries firmware links."""
    if not compiler:
        return {}
    done = subprocess.run([compiler, "-dumpfullversion"], capture_output=True, text=True)
    return {"version": f"GCC {done.stdout.strip()}"} if done.returncode == 0 and done.stdout.strip() else {}


def write_record(folder: Path, record: Record) -> None:
    path = folder / "licenses" / RECORD
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(record, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def read_record(download: Path) -> Record | None:
    """The record inside an archive, None if there isn't one."""
    def pick(names: Iterable[str]) -> str | None:
        return next((n for n in names if n.endswith(f"licenses/{RECORD}")), None)

    if download.name.endswith(".zip"):
        with zipfile.ZipFile(download) as archive:
            name = pick(archive.namelist())
            return json.loads(archive.read(name)) if name else None
    if download.name.endswith(".tar.gz"):
        with tarfile.open(download, "r:gz") as tar:
            name = pick(tar.getnames())
            member = tar.extractfile(name) if name else None
            return json.load(member) if member else None
    return None


def check_record(label: str, record: Record, expected: Iterable[str]) -> list[str]:
    """What keeps @p record from describing a download that ships @p expected."""
    problems = [f"{label}: {lib}: not in {RECORD}" for lib in expected if lib not in record]
    for lib, found in sorted(record.items()):
        if lib not in LIBRARIES and not (lib.startswith("nuget:") and found.get("license")):
            problems.append(f"{label}: {lib}: unknown to components.py")
        if not found.get("version"):
            problems.append(f"{label}: {lib}: no version recorded")
    return problems


def _add(sbom: Sbom, whole: str, record: Record) -> None:
    from embr.sbom import Component, github_purl

    for lib, found in sorted(record.items()):
        version, inside = found["version"], found.get("inside", "")
        if lib.startswith("nuget:"):
            name = lib.removeprefix("nuget:")
            info = Library(name, found["license"], found.get("supplier", ""),
                           f"https://www.nuget.org/packages/{name}/{version}", name)
            if info.license.startswith("LicenseRef-"):
                sbom.license_text(info.license, f"{name}'s licence",
                                  f"The full text is in the download's licenses/nuget/{name.lower()}/ folder.")
        else:
            info = LIBRARIES[lib]
        purl = f"pkg:nuget/{info.nuget}@{version}" if info.nuget else github_purl(info.url, version)
        sbom.contains(whole, sbom.add(Component(
            name=info.name, version=version, license=info.license, supplier=info.supplier, url=info.url,
            commit=found.get("commit", ""), purl="" if inside else purl,
            comment=f"The copy inside {inside}." if inside else "")))


def make_sbom(version: str, downloads: dict[Path, Record], carries: dict[Path, list[Path]]) -> dict[str, Any]:
    """The SPDX document for a release. @p downloads: what is in each file;
    @p carries: the downloads that are also inside another (the apps' firmware)."""
    from embr.sbom import Component, Sbom, sha256

    sbom = Sbom(f"vmx-deck-{version}", f"{HOME}/releases/tag/v{version}/sbom-{uuid.uuid4()}", "kohsh")
    for ref, (name, text) in OTHER_LICENSES.items():
        sbom.license_text(ref, name, text)
    ids: dict[Path, str] = {}
    for path, record in sorted(downloads.items()):
        ids[path] = sbom.add(Component(
            name=path.name, version=version, license="MIT", supplier="kohsh",
            url=f"{HOME}/releases/download/v{version}/{path.name}", file=path.name, sha256=sha256(path),
            comment="VMX Deck's own code is MIT-licensed; the libraries it contains keep their own licences."))
        sbom.describe(ids[path])
        _add(sbom, ids[path], record)
    for path, parts in carries.items():
        for part in parts:
            sbom.contains(ids[path], ids[part])
    return sbom.document()
