# Linux Plan: VMX Deck

**Status:** done, released as 0.7.0 with VMX 0.6.0 (2026-12-26). It built on
[VMX's Linux backend plan](https://github.com/kohsh/vmx/blob/main/docs/agent_archive/2026-12-25_linux_backend_plan.md).

What changed on the way:

- **USB access goes by name.** Decks use their chip makers' USB numbers, which
  many devices share, so the udev rule matches "VMX Deck" instead.
- **The option has no live switch.** `--max-volume` is read at the start; to
  change it, run `--install` again. Nothing has to say hello again.
- **The web mixer is for this computer only** after a plain `--install`.
- **The release is built on Ubuntu 22.04.** The 0.6.4 download needed glibc
  2.42 and started only on the newest distributions.
- **By hand, in the virtual machine:** a USB deck simulated by the kernel's
  gadget driver took the place of a Black Pill passed through, as none was
  plugged in. So a real deck on a real Linux PC is still to be tried.
- **`--install` was tried on Ubuntu 24.04.** On 22.04 and Debian 12 the server
  itself ran; Fedora wasn't tried.

The Linux server is published today but only works with `--mock-mixer`: VMX has
no Linux backend, so it stops at start otherwise. The goal is someone's
everyday Linux PC with a deck on USB: install it once, plug in the deck, and
turn the knob.

It has three parts: real audio, volumes above 100 %, and installing.

## 1. Real audio

- The server uses VMX's Linux backend. `--mock-mixer` stays for testing.
- If libpulse is missing, it says which package to install and exits. If the
  sound server isn't running yet, it starts with an empty mixer and waits.
- The deck has room for 8 devices and 24 apps, and Linux can have more. The
  default device comes first, then devices with something playing.

## 2. Volumes above 100 %

Linux allows it, macOS and Windows don't, and VMX's `maxVolume()` says which.

### What the user sees

- **The option** is on the computer and counts for all decks: "Allow more than
  100 %", off at first. `server --max-volume 150`, and the setting the installer
  writes. The desktop apps don't offer it, as their platforms don't have it.
- **Above 100 %,** the gauge is full in its normal colour, and the number shows
  the real value with a red highlight. Muted keeps its red bar and `MUTE` label.
  If both apply, muted wins.
- **Turning up stops at 100 %.** To go on, pause and turn again: clicks count as
  one turn until the knob has rested for 300 ms. The most is 150 %.
- **With the option off,** a volume that another program raised to 130 % still
  shows as 130 % in red. Turning down goes to 100 % or below at once, and turning
  up does nothing.
- **The web mixer** shows the same number in red, but its slider ends at 100 %,
  whatever the option says.

### Protocol

`vmxDeckUq115_t` can hold up to 199 %, but every released deck and server refuses
a message with more than 100 %. So both sides say what they can take:

| Bit | Sent by | Means |
| :-- | :-- | :-- |
| `VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE` | The client, in `CLIENT_HELLO` | It accepts volumes above 100 % |
| `VMXDECK_SERVER_CAP_VOLUME_ABOVE_ONE` | The server, in `SERVER_HELLO` | It accepts commands above 100 %: the platform can do it, and the option is on |

- To a client without the bit, the server sends at most 100 %. Older decks keep
  working.
- A client sends more than 100 % only to a server with the bit. The server
  enforces the limit itself: 100 % without the option, 150 % with it.
- When the option changes, the server says hello again, and clients follow.
- Peaks stay at 100 % at most.

## 3. Installing

The archive stays a `.tar.gz` for every distribution. A new command sets the
rest up, and undoes it:

```sh
./server --install      # and --uninstall
```

- It copies the server to `~/.local/share/vmxdeck/`, with a link in
  `~/.local/bin/`.
- It adds a systemd **user** service, which starts at login. The service has to
  run as the user: that is who the sound server belongs to.
- It offers to add a udev rule that gives the logged-in user access to VMX
  Deck's own USB IDs, the bootloader's included. It shows the rule first and
  asks for the administrator password through `pkexec` or `sudo`. Everything
  else works without it.
- If the server meets a deck it may not open, it says so, with the command that
  fixes it.

No desktop app is part of this. The web mixer is the screen, on the same
computer as well.

## Phases

| Phase | Work | Done when |
| :-- | :-- | :-- |
| 1 | The server on VMX's backend; the order of devices; messages | An end-to-end test in CI changes a real sink's volume from a test client |
| 2 | Protocol bits, codec limits, server rules. Fuzz targets DF-01, DF-02, DF-04 to DF-06, DF-10, DF-11 and DF-14 with the new limits | Old deck with new server, and new deck with old server, both work. Each fuzz target finds a planted bug at the new limits |
| 3 | The deck: the number, the stop at 100 %, both simulators. The web mixer | Golden pictures for 100, 101 and 150 %, muted and not. Renode runs on all six boards |
| 4 | `--install`, `--uninstall`, the udev rule, the service | Works on fresh Ubuntu 22.04, Debian 12 and Fedora, and leaves nothing behind |
| 5 | In the virtual machine: a Black Pill over USB, a firmware update, GNOME's volume control beside ours, a restart | The checklist passes |
| 6 | Docs, notices, SBOM, both releases | Published, and marked as new on Linux |

A deck needs new firmware for part 2. The Linux server offers it as the desktop
apps do, with `--update-firmware`.

## Not covered

- **A desktop or tray app for Linux.** It would be a plan of its own.
- **`.deb`, `.rpm` or Flatpak packages.** The archive works everywhere.
- **An ARM download.** Everything builds for it, so it can follow if people ask.
- **Bluetooth, headphone jacks and real sound cards** aren't tested before the
  release, and the notes say so.
