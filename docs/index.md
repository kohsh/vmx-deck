# VMX Deck Documentation

VMX Deck controls the volume of every audio device and app on a computer from
a menu bar or tray app, a hardware deck or a phone. It builds on
[vmx](https://kohsh.github.io/vmx/) for cross-platform audio mixing and
[Embr](https://kohsh.github.io/embr/) for embedded firmware modules, the USB
bootloader, encrypted link transports, digital-twin simulation, and developer
workbench tooling. The project's
[README](https://github.com/kohsh/vmx-deck#readme) introduces it; this site is for working on it.

The documentation has two halves, and the second follows the
[C4 model](https://c4model.com/)'s levels of zoom:

- **Topics** explain how things work across the project: the architecture,
  the development workflow, building, testing and CI, the hardware, the
  emulator, the coding style and these docs.
- **Targets** describe each thing the build produces:
  - **Applications and executables** (C4 *containers*): the desktop apps, the
    web mixer, the firmware, the host server and the development tools.
  - **Libraries** (C4 *components*): the parts the containers are built from.
  - **API Reference** (C4 *code*): every library's public types and functions.

Start with [Architecture](topics/architecture.md), which draws the system
context and the containers and links each to its page.
