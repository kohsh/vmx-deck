# Third-Party Notices

VMX Deck is MIT-licensed (see [LICENSE](LICENSE)). Its released binaries
include the open-source software below. Each release archive carries the
license texts of the libraries it links, under `licenses/`.

| Software | Used in | License |
| :-- | :-- | :-- |
| [Embr](https://github.com/kohsh/embr) | Firmware, bootloader, host apps, server, web mixer | MIT |
| [vmx](https://github.com/kohsh/vmx) | Host apps, server | MIT |
| [asio](https://github.com/chriskohlhoff/asio) | Host apps, server | Boost Software License 1.0 |
| [Crow](https://github.com/CrowCpp/Crow) | Host apps, server (web mixer) | BSD 3-Clause |
| [Monocypher](https://github.com/LoupVaillant/Monocypher) | Host apps, server, web mixer (encryption); bootloader (Ed25519 signature verification) | BSD 2-Clause or CC0 |
| [QR Code generator](https://github.com/nayuki/QR-Code-generator) | Host apps, server (pairing) | MIT (text below) |
| [CLI11](https://github.com/CLIUtils/CLI11) | Server | BSD 3-Clause |
| [{fmt}](https://github.com/fmtlib/fmt) | Server | MIT |
| [FreeRTOS Kernel](https://github.com/FreeRTOS/FreeRTOS-Kernel) | Firmware (STM32F4, STM32G4, RP2350) | MIT |
| [STM32CubeF4](https://github.com/STMicroelectronics/STM32CubeF4) & [STM32CubeG4](https://github.com/STMicroelectronics/STM32CubeG4) HAL and CMSIS | Firmware (STM32F411CE, STM32G474CE) | BSD 3-Clause, Apache 2.0 |
| [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) | Firmware (RP2350 Pico 2 ARM & RISC-V) | BSD 3-Clause |
| [ESP-IDF](https://github.com/espressif/esp-idf) | Firmware (ESP32-P4-Pico, ESP32-S3 Feather) | Apache 2.0 |
| [.NET runtime](https://github.com/dotnet/runtime) | Windows app | MIT |
| [Windows App SDK](https://github.com/microsoft/WindowsAppSDK) | Windows app | MIT |
| [H.NotifyIcon](https://github.com/HavenDV/H.NotifyIcon) | Windows app | MIT |
| Microsoft Visual C++ runtime | Windows app, server | Microsoft Visual Studio redistributable terms |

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
