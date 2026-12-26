# Third-Party Notices

VMX Deck is MIT-licensed (see [LICENSE](LICENSE)). Its released binaries
include the open-source and redistributable software below. Each release
archive carries the license texts of the libraries it links, under `licenses/`.

| Software | Used in | License |
| :-- | :-- | :-- |
| [Embr](https://github.com/kohsh/embr) | Firmware, bootloader, host apps, server, web mixer | MIT |
| [vmx](https://github.com/kohsh/vmx) | Host apps, server | MIT |
| [asio](https://github.com/chriskohlhoff/asio) | Host apps, server | Boost Software License 1.0 |
| [Crow](https://github.com/CrowCpp/Crow) | Host apps, server (web mixer) | BSD 3-Clause (includes `TinySHA1`, ISC; `http-parser`, MIT — texts below) |
| [Monocypher](https://github.com/LoupVaillant/Monocypher) | Host apps, server, web mixer (encryption); bootloader (Ed25519 signature verification) | BSD 2-Clause or CC0 |
| [QR Code generator](https://github.com/nayuki/QR-Code-generator) | Host apps, server (pairing) | MIT (text below) |
| [CLI11](https://github.com/CLIUtils/CLI11) | Server | BSD 3-Clause |
| [{fmt}](https://github.com/fmtlib/fmt) | Server | MIT |
| [Emscripten](https://emscripten.org/) (`musl` and LLVM `compiler-rt`) | Host apps, server (embedded `vmxdeck_web_client.wasm`) | MIT / University of Illinois/NCSA (Emscripten), MIT (`musl`), Apache 2.0 with LLVM Exception (`compiler-rt`) |
| [FreeRTOS Kernel](https://github.com/FreeRTOS/FreeRTOS-Kernel) | Firmware (STM32F4, STM32G4, RP2350, ESP32) | MIT |
| [STM32CubeF4](https://github.com/STMicroelectronics/STM32CubeF4) & [STM32CubeG4](https://github.com/STMicroelectronics/STM32CubeG4) HAL and CMSIS | Firmware (STM32F411CE, STM32G474CE) | BSD 3-Clause (text below for STM32G4 HAL), Apache 2.0 (CMSIS) |
| [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) | Firmware (RP2350 Pico 2 ARM & RISC-V) | BSD 3-Clause |
| [ESP-IDF](https://github.com/espressif/esp-idf) | Firmware (ESP32-P4-Pico, ESP32-S3 Feather) | Apache 2.0 |
| [Arm GNU Toolchain](https://developer.arm.com/Tools%20and%20Software/GNU%20Toolchain) (`libgcc` and `newlib`) | Firmware (STM32F411CE, STM32G474CE, RP2350 Pico 2 ARM) | GPL-3.0 with GCC Runtime Library Exception 3.1, BSD / Red Hat (`newlib`) |
| [Newlib](https://sourceware.org/newlib/) (and RISC-V GCC runtime) | Firmware (RP2350 Pico 2 RISC-V, ESP32-P4-Pico, ESP32-S3 Feather) | BSD / Red Hat, GPL-3.0 with GCC Runtime Library Exception 3.1 |
| [.NET runtime](https://github.com/dotnet/runtime) | Windows app | MIT |
| [Microsoft.WindowsAppSDK](https://github.com/microsoft/WindowsAppSDK) | Windows app | Microsoft Software License Terms |
| [H.NotifyIcon](https://github.com/HavenDV/H.NotifyIcon) | Windows app | MIT |
| [System.Drawing.Common](https://github.com/dotnet/winforms) | Windows app | MIT |
| [Microsoft.Web.WebView2](https://www.nuget.org/packages/Microsoft.Web.WebView2) | Windows app (part of the Windows App SDK) | BSD 3-Clause |
| [Microsoft.Windows.AI.MachineLearning](https://www.nuget.org/packages/Microsoft.Windows.AI.MachineLearning) | Windows app (part of the Windows App SDK) | Microsoft Software License Terms |
| [Microsoft.Windows.SDK.NET.Ref](https://www.nuget.org/packages/Microsoft.Windows.SDK.NET.Ref) | Windows app | [Microsoft Windows SDK terms](https://aka.ms/WinSDKLicenseURL) |
| [Microsoft.Win32.SystemEvents](https://www.nuget.org/packages/Microsoft.Win32.SystemEvents), [System.Numerics.Tensors](https://www.nuget.org/packages/System.Numerics.Tensors) | Windows app | MIT |
| Microsoft Visual C++ runtime | Windows app, server | Microsoft Visual Studio redistributable terms |

On Linux, the server also uses the system's own
[libpulse](https://www.freedesktop.org/wiki/Software/PulseAudio/)
(LGPL-2.1-or-later). It opens the installed library when it runs. No release
contains or links it.

## Documentation Site

The published Doxygen documentation site additionally uses the theme below
(docs-site only; not shipped in release binaries):

| Software | Used in | License |
| :-- | :-- | :-- |
| [doxygen-awesome-css](https://github.com/jothepro/doxygen-awesome-css) | Documentation site only (`docs/theme/`, not shipped in release binaries) | MIT ([`docs/theme/LICENSE`](docs/theme/LICENSE)) |

## QR Code generator

The QR Code generator keeps its license in its README rather than a license
file, so its text is reproduced here:

> Copyright © 2022 Project Nayuki. (MIT License)
> <https://www.nayuki.io/page/qr-code-generator-library>
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of
> this software and associated documentation files (the "Software"), to deal in
> the Software without restriction, including without limitation the rights to
> use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
> the Software, and to permit persons to whom the Software is furnished to do so,
> subject to the following conditions:
>
> - The above copyright notice and this permission notice shall be included in
>   all copies or substantial portions of the Software.
>
> - The Software is provided "as is", without warranty of any kind, express or
>   implied, including but not limited to the warranties of merchantability,
>   fitness for a particular purpose and noninfringement. In no event shall the
>   authors or copyright holders be liable for any claim, damages or other
>   liability, whether in an action of contract, tort or otherwise, arising from,
>   out of or in connection with the Software or the use or other dealings in the
>   Software.

## Crow Bundled Components

Crow bundles `include/crow/TinySHA1.hpp` (ISC License) and
`include/crow/http_parser_merged.h` (from Node.js `http-parser`, MIT License),
whose notices do not appear in Crow's top-level `LICENSE`:

### TinySHA1

> Copyright (c) 2012-22 SAURAV MOHAPATRA <mohaps@gmail.com>
>
> Permission to use, copy, modify, and distribute this software for any
> purpose with or without fee is hereby granted, provided that the above
> copyright notice and this permission notice appear in all copies.
>
> THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
> WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
> MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
> ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
> WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN
> AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
> OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

### http-parser

> Copyright Joyent, Inc. and other Node contributors.
>
> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to
> deal in the Software without restriction, including without limitation the
> rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
> sell copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
> FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
> IN THE SOFTWARE.

## STM32CubeG4 HAL

Upstream `stm32g4xx_hal_driver`'s `License.md` only links to the BSD 3-Clause
license; its full text (with the copyright lines of that file and the driver's sources)
is reproduced here and shipped under `licenses/stm32-hal-g4/`:

> Copyright (c) 2017 STMicroelectronics.
> Copyright (c) 2018 STMicroelectronics.
> Copyright (c) 2019 STMicroelectronics.
> All rights reserved.
>
> Redistribution and use in source and binary forms, with or without modification,
> are permitted provided that the following conditions are met:
>
> 1. Redistributions of source code must retain the above copyright notice, this
> list of conditions and the following disclaimer.
>
> 2. Redistributions in binary form must reproduce the above copyright notice,
> this list of conditions and the following disclaimer in the documentation and/or
> other materials provided with the distribution.
>
> 3. Neither the name of the copyright holder nor the names of its contributors
> may be used to endorse or promote products derived from this software without
> specific prior written permission.
>
> THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
> AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
> WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
> DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
> FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
> (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
> LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
> ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
> (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
> SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
