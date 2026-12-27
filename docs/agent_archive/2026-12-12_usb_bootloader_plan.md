# USB Bootloader Plan: Firmware Updates over the Deck's USB-C Cable

Status: **implemented, archived 2026-12-14** (revision 3). The design lives
on, product-neutral, as Embr's
[`docs/design/embr_boot_design.md`](https://github.com/kohsh/embr/blob/main/docs/design/embr_boot_design.md),
with the same section numbers; the deck shipped it in 0.5.0. The checks
still open from §6.3 and §9 are in
[`../future_work/2026-12-14_bootloader_validation_plan.md`](../future_work/2026-12-14_bootloader_validation_plan.md).

Revision 2 rethought revision 1 against the corner cases in §5 and the
open-source bootloaders in §3. Revision 3 goes back to **one app slot**, so the
app can grow to 447.5 KB (larger screens, fonts and images), and keeps the
rest of revision 2. The main points:

| Point | Why |
| :-- | :-- |
| **One app slot** of 448 KB (sectors 4–7) | Revision 2's staging slot capped the app at 191.5 KB. The price: from the moment an upload erases the old app until it finishes, the deck has no app and waits in the bootloader. The host resumes from where it stopped (§4.5) |
| **Everything that can be checked is checked before the old app is erased**: the whole package on the host, then the header, board, size and signature (or the consent press) at `BEGIN` | The signature covers the body's hash, so the header alone proves the image will be accepted. The old app is lost only to a cut cable or power, and those resume |
| A **separate USB identity** for the bootloader (serial `VXB-…`, manufacturer and product without "VMX Deck") | Hosts already released match any port whose serial starts with `VXD-` or whose manufacturer contains "VMX Deck" (`scoreSerialPort()` in `SerialDiscovery.cpp`). They would open the bootloader's port and hold it during an update |
| **Write-once flags** that count a torn value the safe way, and a flash model with **unstable bits** | On the STM32F4 a program or erase cut short leaves bits that can read differently on each read |
| A resumed `WRITE` **always programs its words again** | A bit left half-programmed by a cut can read correctly by chance and fail later. Revision 2 skipped words that already read correctly |
| **Reset-based hand-off**: the bootloader only jumps to the app from a fresh reset, before it has started any clock or peripheral | No de-initialisation code to get wrong, and the app always starts from the chip's reset state |
| **Ed25519 signatures in v1**, with a physical consent press for unsigned builds | The bootloader is never updated, so anything it must enforce has to be in its first version |
| **Watchdog rules** for an IWDG that can't be stopped, an LSI clock that can be anywhere from 17 to 47 kHz, and erases of up to seconds | Revision 1 started the IWDG only before the jump and assumed its timeout |
| **Crash-loop detection** | A confirmed app that later crashes on every boot ends up waiting for the host instead of resetting for ever |
| A **host-handshake confirm** on the first boot after an update | A new build that breaks USB or the app protocol can't confirm itself while the host is watching |
| Hardware **CRC unit** at boot; SHA-256 and the signature at upload | Boot stays fast at the 16 MHz reset clock, and the strong checks run once per update |
| A stronger **validation plan**: an exhaustive crash simulator, a branch-coverage gate, fuzzing, strict Renode models, and an optional automated power-cut rig | "Rock-solid before hardware" needs evidence, not only test count |

## 1. Goal and Invariants

A user updates the deck's firmware from the host app over the USB-C cable the
deck already uses. No debugger, no drivers, and no buttons in the normal case.

These invariants are the acceptance criteria. Every test in §7 checks one or
more of them.

| ID | Invariant |
| :-- | :-- |
| I-1 | **Never brick.** Whatever happens (power cut at any instant, cable pull, host crash, corrupt, wrong or hostile file, a new app that hangs, crashes or breaks USB), the deck ends up running a valid app or waiting in the bootloader. The ROM bootloader and SWD are never disabled. |
| I-2 | **Never run a bad image.** The bootloader only jumps to an image whose header and body pass their checks at that boot, and whose hash and signature policy were verified before its magic was written. |
| I-3 | **Erase only for an image that will be accepted.** The bootloader erases the app only after the new header has passed every check, including the signature or the consent press. An interrupted upload leaves the deck in update mode, never running a partial image. |
| I-4 | **Bounded trials.** A newly installed app gets at most 3 trial boots, counted in flash, across any mix of resets and power cuts. |
| I-5 | **Protected regions.** Sectors 0–2 (bootloader) and 3 (app settings) are never erased or programmed by the bootloader or by the update path. |
| I-6 | **Converges.** After any interruption, repeating the host's update procedure finishes the update, resuming where it can. |
| I-7 | **Stable interface.** Every future host can find, identify and update every bootloader ever shipped. Versions are negotiated with capability bits, never by assuming the other side's version. |
| I-8 | **Proven before hardware.** The real bootloader and app binaries run in Renode against a strict flash model that injects power cuts, and the real host code drives them. Hardware comes last, as a short checklist. |

Out of scope for v1: updating the bootloader over USB, a staging copy of the
app (§4.17), reverting to the previous app automatically, encrypted images,
delta updates, and updates over TCP or from the web mixer.

## 2. Decisions to Confirm

The plan proceeds on the recommended option for each of these.

| # | Question | Recommended | Why | Alternative |
| :-- | :-- | :-- | :-- | :-- |
| D1 | Own bootloader, a port of MCUboot, or the STM32's ROM DFU? | **Own bootloader**, small and auditable (about 1,500 lines of core logic), reusing MCUboot's proven ideas (§3) | MCUboot on bare metal needs a port for this flash, our own USB CDC, and SMP/CBOR for serial recovery, in about 48 KB. The ROM DFU needs a WinUSB driver on Windows. Our own bootloader uses the CDC serial driver every OS has. | Port MCUboot (single-slot mode with serial recovery over CDC); ROM DFU |
| D2 | How does the host put a running deck into the bootloader? | **The 1200-baud touch** (open the port at 1200 baud and drop DTR), plus **holding the volume knob** (encoder 2's switch) for 1 s while plugging in | The touch lives in the USB driver, below the app protocol, so it never changes with app versions. The knob is on the outside of the case; the Black Pill's KEY button works too but may be inside. | A new app-protocol message |
| D3 | One slot or a staging slot? | **One slot** (decided, revision 3): the app occupies sectors 4–7 | The largest app is 447.5 KB instead of 191.5 KB, room for larger screens and assets. Cost: an interrupted upload leaves the deck in the bootloader until the host resumes it, and a corrupted app can't be repaired on the chip. Mitigated by I-3, resume, and the host keeping packages (§4.14) | A staging slot (revision 2); external flash for staging later (§4.17) |
| D4 | Signed images? | **Ed25519 in v1.** Images signed by the release key install silently. Unsigned or unknown-key images install only after a **press of the volume knob** on the bootloader's screen. Two key slots allow one key rotation. | The bootloader is never updated, so signing can't be added later. The consent press keeps debug builds easy. Monocypher is already in the tree. | Integrity only (SHA-256): smaller, no key to manage, no protection against a hostile host |
| D5 | Does the bootloader draw on the screen? | **Yes, minimal**: "UPDATE MODE", the reason, progress, and the consent prompt | It shows the deck is alive and why it stopped, and D4's consent needs it. Dropped first if the size budget is tight. | Status-LED blink codes only (D4's consent would then use the LED) |
| D6 | The bootloader's USB identity | **Separate**: manufacturer "VMXD", product "VMXD Bootloader", serial `VXB-<UID>`, same VID/PID | Released hosts score this port 0 and leave it alone (§4.9). Cost: on Windows it gets its own COM port, set up automatically the first time (a few seconds). | Same strings as the app except the product (revision 1); released hosts would grab the port |
| D7 | Which USB stack in the bootloader? | **Reuse the app's CDC driver** (ST HAL PCD), with its RTOS coupling factored out. Phase 0 measures size; TinyUSB is the fallback. | One stack for app and bootloader, already proven on hardware and in the Renode USB model | TinyUSB (MIT, small, well tested) |
| D8 | Can the bootloader update itself? | **Never over USB.** Sectors 0–2 stay write-protected; a new bootloader is a debugger or ROM-bootloader job | A self-update has a window where a power cut bricks the deck, which breaks I-1. Frozen protocol and capability bits make a new bootloader unnecessary. | A guarded self-update with a verified copy |
| D9 | When does a new app confirm itself? | **After 10 s with every task healthy**, and, on the first boot after a host-driven update, **only after a host handshake** (within 120 s) | A build that breaks USB or the protocol can't confirm while the host watches. A deck on a charger still confirms by stability, because a power cut clears the "first boot after update" note. | Stability only (revision 1) |
| D10 | Downgrades? | **Allowed**, with a warning in the host. A `security_counter` header field is reserved for anti-rollback later. | A user must be able to go back to a working version. Anti-rollback without secure storage only blocks that. | Refuse downgrades |
| D11 | Option bytes | Set once at the debugger or ROM install: **WRP on sectors 0–2, BOR level 3 (about 2.7 V), RDP level 0, software watchdog**. Firmware never writes option bytes. | WRP guards the bootloader. BOR resets the chip before the supply drops below safe flash-programming voltage. A power cut while writing option bytes can corrupt them, so firmware never writes them. RDP 1 or 2 would block recovery. | Leave BOR off (the factory default) |
| D12 | An automated hardware power-cut rig before v1 ships? | **Yes, if a USB hub with per-port power switching is at hand** (`uhubctl`): 1,000 real power cuts at random moments, with the ST-Link attached for recovery | Emulation can't prove the chip's analog behaviour. The rig is cheap evidence. | Manual cable pulls only (§9) |

## 3. Prior Art: What to Use and What to Learn From

| Project | Licence | Decision | What this plan takes from it |
| :-- | :-- | :-- | :-- |
| [MCUboot](https://docs.mcuboot.com/design.html) | Apache-2.0 | **Learn** (D1) | Its single-application-slot mode with serial recovery, the same shape as this design; write-once trailer flags programmed separately; test-then-confirm semantics; a signed header that binds the body by hash; [the simulator](https://raw.githubusercontent.com/mcu-tools/mcuboot/main/sim/README.rst) that counts flash operations and fails at each one in turn |
| mcumgr / SMP image upload | Apache-2.0 | Learn | Offset-based, idempotent writes; the device reports state; the host can resend any chunk safely |
| [wolfBoot](https://github.com/wolfssl/wolfboot) | GPL-3.0 or commercial | Learn only (licence) | Flags updated by programming zeroes; a [power-fail simulator in CI](https://www.github.com/wolfSSL/wolfBoot/blob/672e90bb32c4a269a96fb6cced14521d4df67dfa/.github/workflows/test-powerfail-simulator.yml); its warning that a write-once mode breaks fail-safe swapping |
| [TinyUSB](https://github.com/hathach/tinyusb) | MIT | Fallback for D7 | A small, well-tested CDC device stack with an STM32F4 OTG FS (dwc2) driver |
| [TinyUF2](https://github.com/adafruit/tinyuf2) and [UF2](https://microsoft.github.io/uf2/) | MIT | Not for v1 | Drag-and-drop updates need a FAT emulation and give no progress or confirm path; the host app drives updates here anyway. Taken: double-tap-reset style entry ideas, and the "family ID" check (our `board_id`) |
| STM32 ROM bootloader ([AN2606](https://www.st.com/resource/en/application_note/cd00167594-stm32-microcontroler-system-memory%20-Boot-mode-stmicroelectronics.pdf), [AN3155](https://www.st.com/resource/en/application_note/an3155-how-to-use-the-usart-protocol-in-the-bootloader-on-stm32-mcus-stmicroelectronics.pdf) USART, AN3156 DFU) | ROM | **Recovery path** | BOOT0 + NRST gives USB DFU on PA11/PA12, and the USART bootloader on USART1 PA9/PA10, the same pins as the deck's debug UART. Reports that ROM DFU is [unreliable on some 25 MHz Black Pills](https://www.stm32duino.com/viewtopic.php?p=8166) make the USART path the dependable one |
| USB DFU 1.1, DfuSe, dfu-util | spec; GPL tool | Recovery only | Used with the ROM bootloader; not our protocol (Windows needs a WinUSB driver) |
| [OpenBLT](https://github.com/rusefi/openblt) | GPL-3.0 or commercial | Learn only | A small bootloader with a checksum check before starting the app, and a USB CDC transport (its F4 port moved to TinyUSB) |
| libopencm3 `usbdfu` example | LGPL-3.0 | Learn only | How small a register-level USB device can be |
| [Interrupt: a bootloader from scratch](https://interrupt.memfault.com/blog/how-to-write-a-bootloader-from-scratch) and [the DFU cookbook](https://interrupt.memfault.com/blog/device-firmware-update-cookbook) | articles | Learn | Reboot-loop detection, a bootable-app checklist, keeping update code apart from the app, recovering from a failed update or power loss |
| Arduino's 1200-baud touch | convention | **Adopt** (D2) | Entering a bootloader by opening the port at 1200 baud and dropping DTR |
| [Monocypher](https://monocypher.org) | BSD-2 / CC0 | **Use** (D4) | Ed25519 verification (its optional `monocypher-ed25519` with SHA-512, so standard tools can sign); already a dependency of `secure_channel` |

## 4. Design

### 4.1 Flash and RAM map (STM32F411CE: 512 KB flash, 128 KB SRAM)

| Sector | Address | Size | Use | Erased or programmed by |
| :-- | :-- | :-- | :-- | :-- |
| 0–2 | `0x08000000`–`0x0800BFFF` | 48 KB | Bootloader (size gate 44 KB), including the info block at `0x08000200` | Debugger or ROM bootloader only; WRP |
| 3 | `0x0800C000`–`0x0800FFFF` | 16 KB | App settings, kept across updates | The app only |
| 4–7 | `0x08010000`–`0x0807FFFF` | 448 KB (64 + 3 × 128) | **The app slot** | The bootloader (upload); the app (only its confirm word) |

The slot's layout:

| Offset | Size | Contents |
| :-- | :-- | :-- |
| `0x000` | 256 B | Image header (§4.2), its magic programmed last |
| `0x100` | 256 B | State words (§4.3), each written once per erase |
| `0x200` | up to 447.5 KB | Body: the app's vector table and code, linked to run at `0x08010200` |

The app is linked at `0x08010200`. The vector table needs 512-byte alignment
(102 vectors × 4 bytes, rounded up to a power of two), which this meets. The
largest body is 458,240 bytes; CI warns at 400 KB.

An upload erases only the sectors the body needs: sector 4 always, then
sector 5 for bodies over 65,024 bytes, 6 over 196,096 and 7 over 327,168.
Today's 108 KB app erases sectors 4 and 5.

RAM: the bootloader runs entirely from SRAM (§4.13). The top 64 bytes,
`0x2001FFC0`–`0x2001FFFF`, are the **mailbox**: `.noinit` in both linker
scripts, with both stacks ending below it. It survives a system reset
(software, watchdog, NRST) but not a power cut.

### 4.2 Image header (format version 1, 256 bytes, little-endian)

| Offset | Size | Field | Notes |
| :-- | :-- | :-- | :-- |
| 0 | 4 | `magic` | `"VXFW"`. Not covered by the CRC or the signature; programmed **last** |
| 4 | 2 | `header_version` | 1 |
| 6 | 2 | `header_size` | 256 |
| 8 | 4 | `board_id` | From `board_spec`; any other value is refused |
| 12 | 4 | `load_address` | `0x08010200` |
| 16 | 4 | `body_size` | 1 … 458,240, a multiple of 4 (the packager pads with `0xFF`) |
| 20 | 4 | `body_crc` | The F4 CRC unit's CRC-32 over the body as 32-bit words (§4.11) |
| 24 | 32 | `body_sha256` | SHA-256 of the body (as implemented: the first 32 bytes of SHA-512, see below) |
| 56 | 4 | `version` | major u8, minor u8, patch u16 |
| 60 | 4 | `security_counter` | Reserved for anti-rollback; 0 in v1 |
| 64 | 2 | `min_protocol_minor` | The oldest bootloader protocol 1.x this image needs |
| 66 | 2 | `flags` | bit 0: debug build; others 0 |
| 68 | 20 | `git_sha` | For support |
| 88 | 40 | `reserved_a` | `0xFF` |
| 128 | 2 | `signature_scheme` | 0 none, 1 Ed25519 |
| 130 | 1 | `key_id` | Which public key slot signed it |
| 131 | 1 | `reserved_b` | `0xFF` |
| 132 | 64 | `signature` | Ed25519 over bytes 4–127; zero when unsigned |
| 196 | 56 | `reserved_c` | `0xFF` |
| 252 | 4 | `header_crc` | CRC (same algorithm) over bytes 4–251 |

**Implementation note:** the body hash is the first 32 bytes of the body's
SHA-512, not SHA-256. Ed25519 already needs SHA-512 (Monocypher's), so the
bootloader carries one hash function instead of two, about 2 KB less; a
truncated SHA-512 is as strong as SHA-256 for this use. The field keeps its
name and size.

The signature covers `body_sha256`, so it binds the whole body, and it can be
checked from the header alone, before anything is erased. New fields go
only into reserved space, and readers ignore reserved bytes, which still count
in the CRC. A package (`.vxfw`) is the header followed by the body.
`tools/firmware/make_package.py` writes it from `client.bin`, and
`tools/firmware/sign_package.py` signs it; the release workflow signs with a
key held in a GitHub Actions secret.

### 4.3 State words: write-once flags

Each state word is 32 bits at a fixed offset in the slot's state area. After
an erase it reads `0xFFFFFFFF` (unset), and it is programmed at most once, to
its own constant (set). Any other value is **torn**: a program was cut short,
and its bits may read differently on each read.

| Offset | Word | Written by | When | A torn value counts as |
| :-- | :-- | :-- | :-- | :-- |
| `0x100` | `UPLOAD_OPEN` | bootloader | `BEGIN` has erased and blank-checked the sectors and written header bytes 4–255 | Unset: the next `BEGIN` erases again |
| `0x104` | `CONSENTED` | bootloader | At `BEGIN`, for an unsigned or unknown-key image the user approved with a press | Unset: the user is asked again |
| `0x108`–`0x110` | `TRIAL[0..2]` | bootloader | Before each trial boot | Burned: one trial fewer |
| `0x114` | `CONFIRMED` | the app | Health criteria met (D9) | Set, and solidified |

The header's **magic** acts as the "verified" flag. `FINISH` programs it only
after the body's SHA-256 matches the header and the signature policy holds,
both re-checked from flash. A torn magic doesn't read as `"VXFW"`, so the app
counts as unfinished and the next `FINISH` programs it again.

**The rule: a torn value always counts the safe way** (erase again, ask
again, one trial fewer). Where it counts as set, the bootloader first programs
the word to its set value, so it reads the same afterwards. Programming zeroes
over a torn word is allowed on the F4, which has no flash ECC; Phase 0
confirms this against RM0383.

**Invalidate before erase.** Before `BEGIN` erases, it programs the magic to
`0x00000000`. A cut erase can leave random bits in sector 4, but the magic,
the header CRC and the body CRC would all have to match by chance for that
data to run.

No sector is ever erased only to update state: the state area is reset by the
same erase that replaces the image. Flash endurance (10,000 erase cycles) is
not a constraint.

### 4.4 Boot flow

The fast path runs at the reset clock (16 MHz HSI) with no peripherals
started except the CRC unit, the IWDG and two GPIO inputs.

```text
reset
 ├─ read and clear RCC_CSR reset flags; read the mailbox (valid only if its CRC is good)
 ├─ configure IWDG (§4.6); freeze it under the debugger
 ├─ mailbox: "enter bootloader" (touch from the app) → UPDATE MODE (reason: requested)
 ├─ volume knob or KEY held for 1 s                 → UPDATE MODE (reason: button)
 ├─ magic is not "VXFW"
 │    ├─ UPLOAD_OPEN set                            → UPDATE MODE (reason: update not finished)
 │    └─ otherwise                                  → UPDATE MODE (reason: no valid app)
 ├─ header or body CRC fails                        → UPDATE MODE (reason: corrupt app)
 ├─ not confirmed and 3 TRIAL words used            → UPDATE MODE (reason: new firmware failed to start)
 ├─ confirmed and the crash counter ≥ 5             → UPDATE MODE (reason: app keeps restarting)
 ├─ not confirmed → program the next TRIAL word     → JUMP (trial n of 3)
 └─ confirmed                                       → JUMP
```

- **Crash counter.** It is kept in the mailbox. It goes up on every boot of a
  confirmed app that follows a watchdog reset, a lockup, or a fault the app's
  fault handler recorded. The app clears it after 60 s of healthy running. A
  power cut clears it, so a deck that keeps crashing tries five more times
  after each power-up, then waits for the host.
- **Update mode** raises the clock to 96 MHz (HSE and PLL), starts USB, the
  display and the protocol, and stays until the host or the idle timeout
  ends it. It always ends with a system reset into the fast path (§4.7).
- **Idle timeout.** If update mode was entered by request or by the button,
  the app is valid and confirmed, and no `BEGIN` has arrived within 30 s, the
  bootloader resets into the app. A stray touch therefore never strands the
  deck. After a `BEGIN`, or with no valid app, it never times out.
- **Boot-time budget:** the CRC covers only `body_size`, so today's 108 KB
  body takes about 15 ms at 16 MHz and the largest about 60 ms. Reset to the
  app's reset handler stays within 20 ms for today's app and 70 ms for the
  largest. Phase 0 measures it; if it is too slow, DMA feeds the CRC unit. CI
  checks the cycle count in Renode.

### 4.5 Upload

1. **On the host, first:** the whole package is checked (board, size, header
   CRC, body hashes, and the signature against the keys the host knows). The
   host never sends an image it expects the bootloader to refuse.
2. **`BEGIN(header, flags)`:** the bootloader checks the header (board,
   address, size, protocol needs, CRC) **and its signature**, before touching
   flash. An unsigned or unknown-key image shows the consent prompt now; no
   press within 60 s gives `ERR_CONSENT_DENIED` with flash untouched.
   - **Resume:** if `UPLOAD_OPEN` reads set, header bytes 4–255 in flash equal
     the request, and flag bit 0 ("erase anyway") is clear, nothing is erased
     and the reply says `resumed`.
   - **Otherwise:** program the magic to zero, erase the sectors the body
     needs (in the background, with the host polling `STATUS`), blank-check
     them, program header bytes 4–255, then `CONSENTED` if consent was given,
     then `UPLOAD_OPEN`.
3. **`WRITE(offset, data)`:** inside `body_size`, word-aligned. Every word is
   programmed **even if flash already reads equal**, then read back: a bit
   left half-programmed by a cut can read correctly by chance, and
   programming zeroes over zeroes is harmless. A word that would need a
   cleared bit set gives `ERR_NOT_ERASED`; the host then sends `BEGIN` with
   "erase anyway". Retries and resends are therefore idempotent.
4. **`FINISH`:** re-reads the header from flash and checks its CRC, the body
   SHA-256 against it, and the signature again (or `CONSENTED`). Only then
   does it program the magic, read it back, and note "first boot after
   update" in the mailbox. A mismatch gives `ERR_HASH_MISMATCH` and leaves the
   magic unwritten. `FINISH` on an app whose magic is already set re-checks
   and answers `OK` without writing.
5. **`REBOOT(0)`:** resets; the fast path boots the new app as trial 1.

If power or the cable is cut:

| During | At the next power-up | The host's retry |
| :-- | :-- | :-- |
| `BEGIN`'s checks or the consent prompt | The old app boots, untouched | Starts again |
| Zeroing the magic, or the erase | Update mode, "no valid app" | `BEGIN` erases again |
| Programming the header, before `UPLOAD_OPEN` | Update mode, "no valid app" | `BEGIN` erases again |
| The `WRITE`s | Update mode, "update not finished" | `BEGIN` resumes; the host resends every chunk (about 10 s for 448 KB) |
| `FINISH` | The new app (magic set), or update mode, "update not finished" (magic torn or unset) | `BEGIN` resumes; `FINISH` programs the magic again |

### 4.6 Watchdog

- The IWDG can't be stopped once started, keeps running through a system
  reset, and its LSI clock can be anywhere from 17 to 47 kHz. Every timeout
  is designed for that whole range.
- The option bytes keep the software watchdog mode, so the IWDG starts only
  when firmware starts it.
- The bootloader starts or re-programs the IWDG at the top of every boot,
  with a timeout of about 8 s nominal (at least 5.4 s at the fastest LSI). It
  refreshes it at least every 1 s, including while it polls a flash erase
  from RAM.
- The bootloader jumps with the IWDG running. The app must refresh it within
  5 s of its reset handler (its contract, §4.10), so a hang anywhere becomes a
  reset.
- `DBGMCU` freezes the IWDG while the core is halted, so debugging doesn't
  reset the chip.
- If the bootloader itself hangs, the watchdog resets it into the bootloader
  again. The mailbox counts bootloader resets, and the screen reports them.

### 4.7 Hand-off to the app

The bootloader only jumps from the fast path, before it has changed a clock or
started a peripheral beyond the CRC unit and two GPIO inputs. When update mode
ends, it resets and comes back through the fast path. The jump
then needs no de-initialisation:

1. Return the GPIO and CRC clocks it enabled to their reset values.
2. Check the image's initial stack pointer (inside SRAM, below the mailbox,
   8-byte aligned) and reset vector (inside the body, Thumb bit set).
3. Set `VTOR` to `0x08010200`, set MSP, and branch.

The app's startup sets `VTOR` itself from a linker symbol too, so it doesn't
depend on the bootloader having done so.

### 4.8 Entering update mode

- **1200-baud touch** (in the app's `serial_usb.c`, permanent). On
  `SET_LINE_CODING` with 1200 baud, followed by DTR dropping while at
  1200 baud, the app writes "enter bootloader" to the mailbox and resets.
  - Every app version must keep this. A Renode check on every app build
    enforces it (C-05).
  - Other baud rates and DTR toggles behave as today.
- **Button.** The volume knob's switch (encoder 2, PB3) or the KEY button
  (PA0), held for 1 s at reset. Only a power-up with the button held costs any
  time, so normal boots don't wait.
- **Automatic:** no valid app, failed trials, a crash loop, or an unfinished
  update.

### 4.9 USB identity and host discovery

| | App | Bootloader |
| :-- | :-- | :-- |
| VID:PID | `0483:5740` | `0483:5740` |
| Manufacturer | "VMX Deck" | **"VMXD"** |
| Product | "VMX Deck Audio Controller" | **"VMXD Bootloader"** |
| Serial | `VXD-<UID>` | **`VXB-<UID>`** (the same 96-bit UID) |
| `bcdDevice` | app version | `0xB1nn` (protocol 1, minor `nn`) |

- **Why the bootloader's strings differ.** `scoreSerialPort()` in hosts
  already released adds points for a `VXD-` serial (45), "VMX Deck Audio
  Controller" in the product (35), and "VMX Deck" in the manufacturer (20).
  It opens the best-scoring port, so any of those would make a released host
  open the bootloader's port. The bootloader's strings score 0. A test pins
  this against the released scoring code (C-07).
- **New hosts.** A port is a bootloader if its serial starts with `VXB-` and
  `GET_INFO` answers. The answer is authoritative; the strings are only hints.
  `ClientHost` shows "Deck is in update mode" for such a port instead of
  ignoring it.
- **The same deck.** The host pairs `VXB-<UID>` with `VXD-<UID>`.
- **Windows** gives the bootloader its own COM port. The first time, it sets
  the device up with the in-box `usbser` driver (CDC ACM class), which can
  take several seconds, so the host waits up to 60 s the first time and 15 s
  afterwards. Later re-enumerations reuse the same COM port.
- **macOS** names the device node from the USB location, so after
  re-enumeration it may reuse the same `/dev/cu.usbmodem…` name. The host
  closes every handle before the touch and never reuses a file descriptor
  across re-enumeration.

### 4.10 The app's contract

Every app image must:

1. Link at `0x08010200`, set `VTOR` itself, and keep its stack and data out of
   the mailbox.
2. Refresh the IWDG within 5 s of reset and keep task-health supervision (the
   watchdog is fed only while every task checks in).
3. Implement the 1200-baud touch.
4. Confirm itself (D9) by programming its `CONFIRMED` word through a small
   module that can program only that one address, with bounds checks.
5. Clear the mailbox crash counter after 60 s of healthy running, and record
   the fault address in the mailbox from its fault handler before resetting.
6. Read the reset reason from the mailbox, because the bootloader has cleared
   `RCC_CSR`.
7. Report its version, its image's SHA-256 prefix, and the bootloader's
   version and capabilities (read from the bootloader info block) in
   `CLIENT_HELLO`, as a backward-compatible extension.
8. Keep its settings in sector 3 versioned, so a downgrade reads newer
   settings safely or ignores them.

The bootloader **info block** is a fixed 64-byte structure at `0x08000200`
(after the bootloader's vector table): magic, bootloader version, protocol
version, capability bits, board ID, and a CRC. It lets the app and the host
learn about the bootloader without entering it.

### 4.11 Integrity and authenticity

- **At every boot:** A's header CRC, then the body CRC with the hardware CRC
  unit. That unit computes CRC-32 with polynomial `0x04C11DB7`, initial value
  `0xFFFFFFFF`, over 32-bit words, with no reflection and no final XOR (the
  MPEG-2 variant). The host and the tests implement the same algorithm, and
  U-03 pins its test vectors.
- **At `BEGIN`** (the header and its signature, before any erase) **and at
  `FINISH`** (all of it again, plus the body SHA-256), the signature policy:
  - `signature_scheme` 1 with a `key_id` whose public key is in the
    bootloader, and a valid Ed25519 signature over header bytes 4–127:
    **signed**.
  - Scheme 0, an unknown key, or a bad signature: **needs consent** (D4). A
    bad signature on an image that claims a known key is reported as
    `ERR_BAD_SIGNATURE`, and the screen says so.
- **Keys.** Two public-key slots: slot 0 is the release key, and slot 1 is
  its successor for a single rotation. The private keys never enter the repo.
  The release workflow signs from a secret, and an offline copy is kept.
- **Version rules.** `min_protocol_minor` above the bootloader's own minor
  version gives `ERR_NEEDS_NEWER_BOOTLOADER`. Downgrades are allowed (D10).

### 4.12 Bootloader protocol v1

Code lives in `src/bootloader_protocol/` (C11, shared by the bootloader, the
host and the tests). The spec goes into `docs/topics/bootloader_protocol.md`.

**Framing.**
- The same COBS framing and CRC-16 as the app's wire protocol, with `0x00` as
  the frame delimiter.
- An 8-byte header: `'V' 'B'`, `protocol_major` (1), `type`, `seq`, `flags`
  (0), and a u16 payload length. A response's type is the request's with bit
  7 set, and it echoes `seq`.
- One request at a time. The device's maximum payload is in `INFO`
  (at least 1,024 bytes); the host never exceeds it.
- Frames that fail COBS, CRC, magic or length checks are dropped silently.
  App-protocol frames therefore can't confuse the bootloader, nor the other
  way round.

**Commands.** Codes are never reused or renumbered. Every response payload
starts with a u8 status.

| Code | Command | Request payload | Response payload after the status |
| :-- | :-- | :-- | :-- |
| `0x01` | `GET_INFO` | — | `INFO` (below) |
| `0x02` | `BEGIN` | 256-byte header, u8 flags (bit 0: erase anyway) | u8 `resumed` |
| `0x03` | `WRITE` | u32 offset, data | u32 bytes accepted |
| `0x04` | `FINISH` | — | u8 policy (signed, consented) |
| `0x05` | reserved for `INSTALL` (a staging bootloader, §4.17) | | |
| `0x06` | `STATUS` | — | u8 state, u8 operation, u32 done, u32 total, u8 last error |
| `0x07` | `ABORT` | — | — (a running erase finishes first) |
| `0x08` | `REBOOT` | u8: 0 = app if valid, 1 = stay in the bootloader | — (then a reset) |
| `0x09`–`0x7F` | reserved for later minor versions | | |

**Status codes** (frozen, numbered in this order from 0): `OK`, `BUSY`,
`ERR_UNSUPPORTED`, `ERR_BAD_FRAME`, `ERR_BAD_STATE`, `ERR_BAD_HEADER`,
`ERR_WRONG_BOARD`, `ERR_TOO_LARGE`, `ERR_NEEDS_NEWER_BOOTLOADER`,
`ERR_OUT_OF_RANGE`, `ERR_NOT_ERASED`, `ERR_FLASH`, `ERR_HASH_MISMATCH`,
`ERR_BAD_SIGNATURE`, `ERR_CONSENT_DENIED`, `ERR_UNSAFE_POWER`.

**`INFO` fixed prefix** (64 bytes in v1.0; its own length is a field, so it can
grow):

| Offset | Size | Field |
| :-- | :-- | :-- |
| 0 | 2 | `protocol_major` (1) |
| 2 | 2 | `protocol_minor` |
| 4 | 2 | `prefix_length` (64) |
| 6 | 2 | `max_payload` |
| 8 | 4 | `capabilities` (bit 0 Ed25519, 1 resume, 2 staging (0 in v1), 3 consent, 4 display, 5 crash report) |
| 12 | 4 | `bootloader_version` |
| 16 | 4 | `board_id` |
| 20 | 12 | MCU UID |
| 32 | 4 | app slot address |
| 36 | 4 | app slot size |
| 40 | 4 | staging address (0: none) |
| 44 | 4 | staging size (0: none) |
| 48 | 1 | state |
| 49 | 1 | entry reason |
| 50 | 1 | app status (none, confirmed, trial *n*, failed trials, crash loop, corrupt) |
| 51 | 1 | upload status (none, open, finished) |
| 52 | 4 | app version |
| 56 | 4 | app SHA-256 prefix |
| 60 | 4 | option-byte report (WRP sectors, BOR level, RDP level) |

TLVs follow the prefix: u8 type, u8 length, then the data. v1.0 defines the
bootloader's git SHA, reset flags, the crash counter and last fault address,
key IDs, and the header in flash. Unknown TLV types are skipped.

**Compatibility rules.**
1. Major version 1 is forever. A different major would be a different
   protocol on a different serial prefix, and the host would keep its v1
   client.
2. A minor version only adds commands, TLVs, capability bits and `INFO`
   prefix bytes.
3. The host decides by capability bits, never by comparing versions.
4. Both sides accept longer payloads than they expect and ignore what they
   don't know.
5. An unknown command gets `ERR_UNSUPPORTED`, never a hang.
6. Fixtures recorded from each release are never edited (C-01, C-02).

### 4.13 Bootloader code rules

- C11; no heap, no recursion; every loop bounded; static buffers only.
- Built with the project's strict warnings as errors, `-Os`, and
  `-fstack-usage`. CI gates the worst-case stack depth and the 44 KB size.
- **Runs from SRAM.** Its startup copies code, read-only data and the vector
  table into RAM and sets `VTOR` there. Nothing is fetched from flash while a
  flash operation runs; the F411 has one bank, so a fetch would stall the
  bus for the whole erase.
- **The flash driver is the only code that writes flash:**
  - It allows only the app slot's range.
  - It unlocks just before an operation and locks just after.
  - It clears error flags first and checks every error flag after.
  - It uses 32-bit parallelism and reads back every programmed word.
  - It refuses to write if the BOR level is below level 3, returning
    `ERR_UNSAFE_POWER`, or if the supply is reported low.
- **Structure:**
  - `bootloader_core` is platform-free logic (boot decision, upload,
    the state words, the protocol handler) behind a HAL interface: flash,
    CRC, clock and time, watchdog, buttons, display, reset, the byte stream.
  - Platform code sits under `src/bootloader/stm32f4/`.
  - The core compiles for the host unchanged.

### 4.14 Host side

- **New libraries:**
  - `vmxdeck::firmware_image` (C11, shared): the header, CRC, SHA-256, and
    signature checks.
  - `vmxdeck::bootloader_protocol` (C11, shared).
  - `vmxdeck::firmware_update` (C++20, host): `Package`, `BootloaderClient`
    (timeouts and retries over any byte transport), and `Updater` (the state
    machine below, which reports progress events).
- **The update is run by whichever host process owns the deck's port**: the
  menu bar or tray app, or `server`. `ClientHost` pauses the deck's session
  and gives the port back afterwards. `server --update-firmware` refuses with
  "quit the VMX Deck app first" if the port is busy. The port is opened
  exclusively (`TIOCEXCL` on macOS; COM ports are exclusive on Windows).

```text
find deck (VXD-<UID>) → check CLIENT_HELLO: has bootloader? bootloader caps?
 → check the whole package locally (board, size, CRC, hashes, signature)
 → close every handle → touch 1200 → wait for VXB-<UID> (15 s; 60 s the first time on Windows)
 → GET_INFO → check board, size, caps, min protocol, signature policy
 → BEGIN (consent on the deck if unsigned; resume if possible) → poll STATUS through the erase
 → WRITE every chunk (each retried up to 5×; idempotent) → FINISH → REBOOT
 → wait for VXD-<UID> → handshake → check version and SHA prefix → done (the app confirms)
```

- **Unfinished updates.** The host keeps the package it is sending in its data
  folder until the new app has confirmed. Whenever it finds a `VXB-` device
  reporting "update not finished", it resumes with that package, or, if it
  doesn't have it (another computer), starts afresh with its bundled one.
- **Timeouts:**

  | Step | Timeout |
  | :-- | :-- |
  | `GET_INFO`, `WRITE` | 0.5 s |
  | `FINISH` | 5 s |
  | An erase (polled) | 30 s |
  | Waiting for the app after `REBOOT` | 60 s |
  | The whole update | 5 min |

  Retries back off.
- **Keeping the computer awake** during an update: a power assertion on macOS
  (`IOPMAssertionCreateWithName`) and `SetThreadExecutionState` on Windows,
  in platform files, never behind `#if` in shared code.
- **Recovery UI:**
  - If anything fails before `BEGIN`'s erase, the deck still runs its old
    app; the host says so and offers to retry.
  - After the erase, the deck's screen says "Update not finished: connect to
    the computer", and the host resumes as soon as it sees the deck.
  - If the new app fails its trials, the host offers the previous version.
    It keeps the last good package and the bundled one.
  - If the deck never re-appears after a touch, the host shows the
    knob-at-power-up instructions.
- **Where users find it:**
  - an "Update deck firmware" row in both apps when the bundled firmware is
    newer than the deck's, and never automatically
  - `server --update-firmware <file> [--serial <port>]`
  - a `vmxdeck.py` item
- **Release assets:**
  - `vmxdeck-firmware-<v>-blackpill-f411.vxfw` (signed)
  - `…-full.hex` (bootloader + app, for the one-time install)
  - `bootloader-<v>.elf` and `client-<v>.elf`

### 4.15 Recovery ladder

From least to most invasive. Each step needs only the step below it to be
intact.

| Step | Needs | How |
| :-- | :-- | :-- |
| 1 | The host app | Automatic retry and resume |
| 2 | The bootloader | Hold the volume knob while plugging in, then update from the host |
| 3 | The ROM | BOOT0 + NRST: USB DFU with STM32CubeProgrammer or dfu-util, or the **USART bootloader on PA9/PA10** with any USB-serial adapter (more dependable on 25 MHz Black Pills) |
| 4 | SWD pads | ST-Link |

The ROM and SWD can't be lost, because RDP stays at level 0 (D11). The
one-time install script sets WRP and BOR and prints the option bytes it read
back.

### 4.16 Moving existing decks to the bootloader

Decks on v0.4.0 have the app at `0x08000000`, and an app can't replace the
flash it runs from. Each one is moved once, through step 3 or 4 of the
ladder, with `…-full.hex`. `tools/firmware/install_bootloader.py` wraps
STM32CubeProgrammer's command line for the three paths (SWD, USB DFU, USART),
writes the option bytes, and verifies. A host that finds a deck without the
bootloader capability shows "needs a one-time install" and links to the steps.

### 4.17 Growing later

- The single slot gives the app 447.5 KB. If a larger screen's fonts and
  images outgrow that, they can move to an external SPI flash chip that the
  app reads at run time, without changing this design.
- External flash could also hold a staging copy, bringing back revision 2's
  benefits (the old app survives an interrupted upload, self-repair) without
  shrinking the app. That needs a new bootloader, installed through the ROM
  bootloader or SWD (D8). The protocol already reserves `INSTALL` (`0x05`),
  the staging fields in `INFO` and capability bit 2, so hosts can learn it
  through capabilities.
- A chip with more flash gets its own `board_id` and memory map. `INFO`
  reports the slot's address and size, so hosts never assume them.

## 5. Corner Cases

Each line names the case, the design's answer, and the tests that prove it.

### 5.1 Power and flash

| ID | Case | Answer | Tests |
| :-- | :-- | :-- | :-- |
| K-01 | Power cut during an erase leaves bits that may read either way | Never trust a possibly interrupted erase: `BEGIN` erases unless `UPLOAD_OPEN` (written after the erase and a blank check) reads set, and a torn `UPLOAD_OPEN` counts as unset | X-01, X-09, X-10 |
| K-02 | Power cut during a program leaves a torn word | State words follow §4.3; data words are always programmed again on `WRITE` and read back; `FINISH` hashes the whole body | X-03 to X-05, X-09, B-17 |
| K-03 | Torn bits read differently on each read | The flash model makes them unstable (random on every read, seeded); resumed writes re-program every word; every decision is re-derived from re-checked data | X-09, X-13 |
| K-04 | A torn header magic | Magic is programmed last and excluded from the CRC; a torn magic means "update not finished", and `FINISH` programs it again | X-03, X-11, B-40 |
| K-05 | The supply sags during programming (brown-out) | BOR level 3 resets the chip before flash becomes unsafe; the flash driver refuses writes when BOR isn't set | B-34, HW-02 |
| K-06 | Executing from flash during an erase stalls the bus for seconds | The bootloader runs entirely from SRAM, with its vector table in SRAM | E-16, E-17 |
| K-07 | Flash wear | One erase of the needed sectors per update; state words reset by the same erase | B-25, E-12 |
| K-08 | The F4 might reject programming over programmed bits | Phase 0 confirms against RM0383 and on hardware (HW-10); if rejected, torn words count as unset or burned and a fresh erase replaces re-programming | Phase 0, HW-10 |
| K-09 | A bug writes into the bootloader or settings | The flash driver's whitelist, WRP on sectors 0–2, and the app's confirm module writing only its one word | B-24, E-13 |
| K-10 | The app's own flash write touches the slot it runs in | The app only programs one word (`CONFIRMED`), a short stall the F4 tolerates | E-07 |

### 5.2 Boot decision and images

| ID | Case | Answer | Tests |
| :-- | :-- | :-- | :-- |
| K-11 | Wrong board, too large, wrong load address, needs a newer bootloader | Refused by the host first, then at `BEGIN` before any flash change, with its own status code | B-11, B-13, H-02, H-03 |
| K-12 | Wrong signing key or tampered image | Refused at `BEGIN`, before the erase: `ERR_BAD_SIGNATURE`, or the consent prompt for unknown keys | B-36, E-22 |
| K-13 | Unsigned debug builds | The consent press at `BEGIN`, before the erase; Renode presses the knob in tests | B-37, E-21 |
| K-14 | Bad stack pointer or reset vector in a valid-looking image | Checked before the jump; such an image is treated as corrupt | B-31 |
| K-15 | A new app hangs or crashes before confirming | 3 trials, counted in flash, then update mode | B-03, B-04, E-07 |
| K-16 | A new app runs but breaks USB or the protocol | D9: on the first boot after an update it confirms only after a host handshake | B-38, E-23 |
| K-17 | A confirmed app later crashes on every boot | The mailbox crash counter; update mode after 5 | B-39, E-08 |
| K-18 | The app is corrupted later (bit rot, a stray write) | The CRC fails at boot; update mode, "corrupt app"; the host reflashes with the package it kept or its bundled one | B-09, E-24 |
| K-19 | Downgrade | Allowed; the host warns; the app's settings are versioned | E-04 |
| K-20 | A cut erase leaves random bits that look like a valid app | The magic is zeroed before the erase; the magic, header CRC and body CRC would all have to match by chance | B-44, X-10 |

### 5.3 Watchdog, resets and RAM

| ID | Case | Answer | Tests |
| :-- | :-- | :-- | :-- |
| K-21 | The IWDG keeps running after the app resets into the bootloader | The bootloader re-programs and refreshes it from its first instructions | B-41, E-25 |
| K-22 | LSI drift (17 to 47 kHz) | Timeouts designed for the whole range; refresh every 1 s or faster | E-25 (fast and slow LSI) |
| K-23 | A long erase outlasts the watchdog | The bootloader refreshes while it polls `BSY` from RAM | E-16 |
| K-24 | SRAM holds garbage after power-up | The mailbox is valid only if its magic and CRC match | B-07 |
| K-25 | The stack grows into the mailbox | Both linker scripts end the stack below `0x2001FFC0`; a link-map check in CI | B-42 |
| K-26 | The bootloader clears `RCC_CSR`, hiding the reset cause from the app | The cause is passed in the mailbox | B-43 |
| K-27 | The debugger halts the core and the IWDG fires | `DBGMCU` freezes the IWDG while halted | HW-11 |

### 5.4 Hand-off

| ID | Case | Answer | Tests |
| :-- | :-- | :-- | :-- |
| K-28 | Peripheral, clock or interrupt state left over from the bootloader | Reset-based hand-off: the jump only happens from the fast path | B-31, E-01 |
| K-29 | A pending interrupt fires into the app's vector table too early | No interrupt is enabled on the fast path | B-31 |
| K-30 | The app assumes the reset clock configuration | It gets exactly that (HSI, no PLL) | E-01 |

### 5.5 USB and the host

| ID | Case | Answer | Tests |
| :-- | :-- | :-- | :-- |
| K-31 | A released host opens the bootloader's port | The bootloader's strings score 0 in `scoreSerialPort()` | C-07, E-26 |
| K-32 | Two host programs (the app and `server`) fight over the port | The update runs in the process that owns the port; exclusive open; a clear message otherwise | H-16 |
| K-33 | Windows' first-time setup of the bootloader device is slow | 60 s first-time wait | HW-04 |
| K-34 | A stray 1200-baud touch from another program | The idle timeout returns to the app after 30 s | B-27, E-10 |
| K-35 | The cable is pulled, or the deck unplugged, during an upload | Before the erase, the old app runs. After it, update mode with "update not finished", and the host resumes when it sees the deck | E-06, X-01 |
| K-36 | The deck moves to another computer mid-update | That host finds "update not finished" and starts afresh with its bundled package | H-19, E-27 |
| K-37 | The computer sleeps mid-update | The host holds a power assertion; the bootloader keeps its state through USB suspend | E-14 |
| K-38 | No VBUS sensing (PA9 is the debug UART) | Suspend and resume, and host timeouts, detect a disconnect instead | E-06 |
| K-39 | Linux ModemManager probes new CDC devices | Unrecognised frames are dropped; documented `udev` rule | P-03 |
| K-40 | Several decks connected | Everything is keyed by UID | H-09 |

### 5.6 Protocol and versions

| ID | Case | Answer | Tests |
| :-- | :-- | :-- | :-- |
| K-41 | Duplicate, reordered or retried writes | Offset-based, idempotent `WRITE` | B-17, B-19 |
| K-42 | Lost or corrupted frames | Dropped by the CRC; the host retries by `seq` | H-05, E-18 |
| K-43 | A future host talks to a v1.0 bootloader, or the reverse | Capability bits, ignored TLVs, `ERR_UNSUPPORTED`, frozen fixtures | C-01 to C-04 |
| K-44 | A bootloader protocol bug ships for ever | Host workarounds keyed off capability bits and `INFO`, never off versions; the fuzzers and the coverage gate make this unlikely | C-02, F-* |

### 5.7 Recovery and installation

| ID | Case | Answer | Tests |
| :-- | :-- | :-- | :-- |
| K-45 | The bootloader itself has a fatal bug | The ROM and SWD stay available (RDP 0); the USART path avoids the ROM DFU's 25 MHz issue | HW-12 |
| K-46 | Option bytes written wrongly during the one-time install | The script reads them back and refuses to finish on a mismatch; firmware never writes them | HW-02 |
| K-47 | The ROM DFU doesn't enumerate on a 25 MHz Black Pill | The USART bootloader on PA9/PA10 | HW-12 |

## 6. Validation

### 6.1 Layers

| Layer | What | Runs in | ctest label |
| :-- | :-- | :-- | :-- |
| L1 | Unit tests of `firmware_image`, `bootloader_protocol` and `bootloader_core` | Ubuntu, macOS, Windows CI; wasm for the shared C | `unit` |
| L2 | The **crash-consistency simulator** (§6.2) | Ubuntu, macOS, Windows CI (bounded); the soak (deep) | `bootsim` |
| L3 | **Branch coverage** of `bootloader_core`: 100% of lines and branches, or a written exclusion in the source | Ubuntu CI (gcovr) | `coverage` |
| L4 | **Fuzzing** (libFuzzer with ASan and UBSan): 60 s per target in CI, 1 h in the soak | Ubuntu CI (Clang) | `fuzz` |
| L5 | **Renode full-ELF**: the real bootloader and app binaries, strict flash and reset models, the real host updater | Ubuntu and macOS CI | `e2e` |
| L6 | **Compatibility fixtures**: recorded transcripts and packages from every release | All CI | `unit` |
| L7 | **Soak**: L2, L4 and L5 at depth | `bootloader-soak.yml`: weekly and on demand | — |
| L8 | **Hardware**: the checklist (§9), then the optional power-cut rig (D12) | The bench | — |

Static analysis covers the bootloader like the rest of the firmware:
clang-tidy at the project's settings, plus GCC's `-fanalyzer` on the
bootloader.

### 6.2 The crash-consistency simulator

The simulator is a host C++ harness around the unchanged `bootloader_core`
and a fake flash that is stricter than the chip. It is modelled on MCUboot's
simulator.

- **The fake flash:**
  - It has the F411's real sector map, and programming can only clear bits.
  - It counts operations, and a cut can be injected at operation *n*. A cut
    program clears a random subset of the bits it was clearing. A cut erase
    sets a random subset of the bits it was setting.
  - Every bit a cut touched is **unstable**: it reads randomly, from a seeded
    generator, until the next erase or a program that clears it. A program
    that finishes solidifies the bits it clears.
- **Resets:**
  - A power cut randomises SRAM, so the mailbox is lost.
  - A system reset or watchdog reset keeps SRAM.
  - A watchdog reset fires if the core goes too long without a refresh, in
    simulated time.
- **Scenarios:**
  - a first install onto a blank chip
  - an update over a confirmed app
  - a resumed upload, and a fresh `BEGIN` after an unfinished one
  - a reinstall of the same version
  - trial boots, confirmation, a crash loop
- **Exhaustive mode:** for every scenario, a cut at every operation index,
  repeated for 8 seeds of partial effects and unstable reads. After each cut,
  the harness powers on, runs the host's procedure again, and checks every
  invariant.
- **Deep mode** (in the soak): up to 3 cuts per scenario, combined with
  system resets, 1,000,000 random sequences. Every failure prints its seed,
  and `--seed` replays it exactly.
- **An oracle:** after every run, the harness checks I-1 to I-6 directly from
  the fake flash and the operation log, not from the core's own view.

### 6.3 Done before hardware

Hardware work (§9) starts only when all of these hold on `main`:

1. Every test in §7 except HW-* is green in CI on all platforms.
2. The exhaustive simulator passes for every scenario.
3. A clean soak has run, including 1,000,000 deep sequences.
4. Branch coverage of `bootloader_core` is at 100% (or documented
   exclusions).
5. The fuzzers have run 1 h each with no findings.
6. Renode has shown 1,000 consecutive updates with random power cuts and zero
   flash-model violations.
7. The bootloader is under 44 KB, and its worst-case stack fits with 50%
   headroom.
8. The one-time install has been rehearsed in Renode from a v0.4.0 flash
   image.

## 7. Test Cases

IDs are stable, so failures, commits and this plan can refer to each other.
"Fake flash" is the simulator of §6.2; "Renode" means the real binaries in
emulation.

### 7.1 Image format, hashing and signatures (unit, host and wasm): `U-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| U-01 | SHA-256 NIST vectors (empty, "abc", 448-bit, 896-bit, 1,000,000 × 'a') | Exact digests |
| U-02 | SHA-256 fed in random chunk sizes (1 B … 4 KB) | Same digest as one call |
| U-03 | The CRC unit's algorithm: published MPEG-2 vectors, and vectors captured from the real F411 in Phase 0 | Exact |
| U-04 | A valid header round-trips (write, then parse) | Identical fields |
| U-05 | Each wrong field in turn: magic, version 0 and 2, size, board, load address, body size 0, too large, not a multiple of 4, CRC off by one bit | Each rejected with its own reason |
| U-06 | Every single-bit flip in the header (2,048 cases) | Rejected (CRC, magic or signature) |
| U-07 | `min_protocol_minor` above, equal to and below the bootloader's | Rejected, accepted, accepted |
| U-08 | Unknown `flags` bits and non-`0xFF` reserved bytes | Accepted, still covered by the CRC |
| U-09 | Ed25519: RFC 8032 vectors; a valid signature; one flipped bit in the signature, the signed bytes or the key | Accept; then reject each |
| U-10 | An unknown `key_id`, `signature_scheme` 0, and an unknown scheme | "Needs consent", "needs consent", rejected |
| U-11 | `make_package.py` and `sign_package.py` output parsed by the C code | Valid; the hashes match `client.bin` |
| U-12 | `static_assert`s on every header, state-word and `INFO` offset and size | Compile-time |
| U-13 | State-word decoding: erased, set, and torn values (random, `0x7FFFFFFF`, set-value with one bit still 1) | Unset, set, torn (§4.3) |
| U-14 | The bootloader info block layout and CRC | Exact; readable by the app's parser |

### 7.2 Protocol codec (unit, host and wasm): `P-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| P-01 | Every request and response round-trips | Identical |
| P-02 | Payloads at the maximum and one byte over | Accepted / dropped |
| P-03 | Bad CRC, truncated frame, empty frame, COBS error, missing delimiter, random bytes, AT commands | Dropped, no response; the decoder resyncs at the next delimiter |
| P-04 | An app-protocol frame sent to the bootloader decoder, and the reverse | Each side ignores the other's |
| P-05 | `INFO` with a longer prefix, extra TLVs and unknown types | The host parses what it knows and skips the rest |
| P-06 | `INFO` cut inside the prefix or a TLV | Rejected cleanly |
| P-07 | A TLV length past the end; zero-length TLVs; 255 TLVs | Bounded parse, no over-read (ASan) |
| P-08 | `seq` wraps from 255 to 0 | Responses still matched |

### 7.3 Bootloader core (fake flash, host): `B-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| B-01 | Blank flash | Update mode, "no valid app" |
| B-02 | Valid confirmed app | Jumps; the operation log is empty |
| B-03 | Valid unconfirmed app, boots 1–3 | Programs TRIAL 0, 1, 2 in turn and jumps each time |
| B-04 | Unconfirmed after 3 trials | Update mode, "new firmware failed to start"; no fourth word |
| B-05 | The app confirms during trial 2 | Later boots jump without writing |
| B-06 | Mailbox request with a valid app | Update mode, "requested"; mailbox cleared |
| B-07 | Mailbox with a bad CRC, or random SRAM | Ignored; normal boot |
| B-08 | Knob or KEY held for less than and more than 1 s at reset | Normal boot / update mode, "button" |
| B-09 | One flipped body bit at 1,000 random positions | Update mode, "corrupt app" |
| B-10 | Full update: `BEGIN`, `WRITE`s, `FINISH`, `REBOOT`, then boot | The new image runs as trial 1; the mailbox notes "first boot after update" |
| B-11 | `BEGIN` with each bad header from U-05 | Error; **flash untouched**; the old app still boots |
| B-12 | Body sizes 1; 65,024; 65,028; 196,096; 196,100; 327,168; 327,172; 458,240 | Erases exactly sectors {4}, {4}, {4,5}, {4,5}, {4–6}, {4–6}, {4–7}, {4–7} |
| B-13 | The largest image, and one 4 bytes too large | Accepted / `ERR_TOO_LARGE` before any erase |
| B-14 | `BEGIN` twice with different headers | The second erases again and restarts |
| B-15 | `BEGIN` again with the same header after a reset; and with "erase anyway" | Resumes with no erase / erases |
| B-16 | `WRITE` or `FINISH` before `BEGIN`; any command during an erase | `ERR_BAD_STATE` (`GET_INFO` and `STATUS` always answer) |
| B-17 | The same `WRITE` repeated | `OK`; the words are programmed again; flash reads unchanged |
| B-18 | `WRITE` that would set a cleared bit | `ERR_NOT_ERASED`; flash unchanged; `BEGIN` with "erase anyway" recovers |
| B-19 | Writes in any order, overlapping identically, every chunk size from 4 B to the maximum | Image valid |
| B-20 | `FINISH` with a gap, or with one wrong byte | `ERR_HASH_MISMATCH`; magic not written |
| B-21 | `FINISH` success | The magic programmed last, after the hash and signature checks |
| B-22 | `FINISH` again on a finished app | `OK`; no flash operation |
| B-23 | `ABORT` mid-transfer | Idle in update mode; a later `BEGIN` with the same header resumes |
| B-24 | Any address outside the app slot asked of the flash driver | Refused by the driver itself |
| B-25 | Sectors 0–3 before and after every scenario | Byte-identical |
| B-26 | A flash error flag injected on operation *n* | `ERR_FLASH`; a fresh `BEGIN` recovers |
| B-27 | Idle timeout: requested entry, valid confirmed app, no `BEGIN` for 30 s | Resets into the app |
| B-28 | Idle timeout with no valid app, or after a `BEGIN` | Never leaves update mode |
| B-29 | `GET_INFO` in every state | Correct state, reasons, statuses and capabilities |
| B-30 | Unknown command codes, `0x05` and `0x09`–`0x7F` | `ERR_UNSUPPORTED`; state unchanged |
| B-31 | The jump: stack pointer and reset vector checks (out of RAM, unaligned, outside the body, no Thumb bit); only from the fast path; no interrupt enabled | Each bad value refused; checked through the HAL fakes |
| B-32 | Boot-time cycle count with today's body and the largest | Within the budgets of §4.4 |
| B-33 | `BEGIN`'s operation log | Magic zeroed, needed sectors erased, blank check, header bytes 4–255, `CONSENTED` (if any), `UPLOAD_OPEN`, in that order |
| B-34 | BOR level below 3 reported by the option bytes | Writes refused with `ERR_UNSAFE_POWER`; `INFO` reports it |
| B-35 | A torn `UPLOAD_OPEN` | The next `BEGIN` erases again (no resume) |
| B-36 | A known `key_id` with a bad signature | `ERR_BAD_SIGNATURE` at `BEGIN`; no consent offered; flash untouched |
| B-37 | An unsigned image: no press within 60 s / a press | `ERR_CONSENT_DENIED`, flash untouched / the erase proceeds and `CONSENTED` is programmed; a resumed `BEGIN` doesn't ask again |
| B-38 | The first boot after an update with "first boot after update" in the mailbox | `CONFIRMED` is written only after the handshake signal (through the app-side test double) |
| B-39 | A confirmed app: 4 crashes, then 5, with the counter cleared by 60 s of health in between | Boots; then update mode, "app keeps restarting" |
| B-40 | A torn magic after a cut in `FINISH` | Update mode, "update not finished"; `BEGIN` resumes and `FINISH` completes |
| B-41 | The IWDG already running at boot | Re-programmed and refreshed before anything else |
| B-42 | The linker map: stacks, `.noinit` and the mailbox | The mailbox lies outside every other section |
| B-43 | Each `RCC_CSR` reset flag | Passed to the app in the mailbox; flags cleared |
| B-44 | Sector 4 holding random bits after a cut erase (10,000 seeds) | Never jumps |

### 7.4 Power cuts and crash consistency (fake flash): `X-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| X-01 | Cut at every operation of a maximum-size update; power on | Never runs a partial image; a cut before the erase leaves the old app running (I-1 to I-3) |
| X-02 | After each X-01 cut, the update run again | Completes with the new image |
| X-03 | Cut while programming each state word and the magic, at every bit pattern | Each counts as §4.3 says; no action on unverified data |
| X-04 | Cut while programming each TRIAL word | Counted as burned; never more than 3 trials (I-4) |
| X-05 | Cut while the app programs `CONFIRMED` | Confirmed or one more trial; never a fourth trial |
| X-06 | Two cuts in a row during the retry | Still converges |
| X-07 | 10,000 random multi-cut sequences per CI run (1,000,000 in the soak) | Always converges; seeds printed |
| X-08 | A system reset (SRAM kept) instead of a power cut at each operation | Same guarantees |
| X-09 | Unstable bits after every cut, read differently each time | No decision differs from the one the re-checked data supports; I-1 and I-2 hold |
| X-10 | A cut erase followed by a resumed `BEGIN` | Detected (no `UPLOAD_OPEN`); erased again; the bootloader never jumps meanwhile |
| X-11 | Cut at every operation of `FINISH` | The magic ends set or the update stays unfinished; the app never runs on an unverified body |
| X-12 | A watchdog reset in the middle of each `BEGIN`, `WRITE` and `FINISH` step | Same as a cut, with SRAM kept |
| X-13 | A resumed upload after cut programs whose torn bits happen to read correctly | Every word re-programmed; the app passes every later boot check, with unstable reads re-drawn on each boot |

### 7.5 Fuzzing (libFuzzer with ASan and UBSan): `F-*`

| ID | Target | Property |
| :-- | :-- | :-- |
| F-01 | Frame decoder fed random bytes | No crash, no over-read, no hang |
| F-02 | Bootloader core fed random command sequences on fake flash | No write outside the app slot; no flash-model violation; `GET_INFO` always answers |
| F-03 | Header parser fed random 256-byte inputs | Same verdict as a reference Python parser (differential) |
| F-04 | Host `INFO` and `STATUS` parsers fed random responses | No crash; unknown data ignored |
| F-05 | Boot decision fed random flash states (the slot, state words, mailbox) | Never a jump to an image failing its checks; never a write outside the app slot |

### 7.6 Host updater (C++, the real core in-process): `H-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| H-01 | Happy path | Progress events in order; final version and SHA check pass |
| H-02 | Package for the wrong board | Refused before touching the deck |
| H-03 | Package needing a newer bootloader protocol | Refused before `BEGIN`, with a clear message |
| H-04 | Corrupt package (truncated, bad hash, bad CRC, bad signature) | Refused locally |
| H-05 | Each response dropped once at random | Retry succeeds; no duplicate side effects |
| H-06 | Each response delayed past its timeout once | Retry succeeds |
| H-07 | The transport closes mid-`WRITE` | "Reconnect the deck"; the next run resumes |
| H-08 | The deck never re-appears after the touch | Times out with the knob-at-power-up instructions |
| H-09 | Two decks; update one by UID | The other's session is untouched |
| H-10 | `ClientHost` hand-over: pause, release, resume after the update | Mixer state resyncs; no duplicate sessions |
| H-11 | Cancelled before `BEGIN`'s erase / after it | The old app untouched / `ABORT` sent; the deck waits with "update not finished" and the host says so |
| H-12 | A smaller advertised maximum payload | The host chunks to fit |
| H-13 | Unknown capabilities and TLVs | Ignored; update proceeds |
| H-14 | After install, the app reports the wrong version or SHA prefix | Reported as a failure |
| H-15 | The new app fails its trials | "New firmware failed to start"; offers the previous package |
| H-16 | The port is held by another process | A clear message; nothing sent |
| H-17 | Unsigned package | The host tells the user to press the knob on the deck; consent timeout reported |
| H-18 | Downgrade | Warning; proceeds when the user confirms |
| H-19 | A deck reporting "update not finished": with the kept package / on a host that never sent it | Resumes / starts afresh with the bundled package and "erase anyway"; both complete |

### 7.7 Compatibility (the stable interface): `C-*`

Fixtures live in `tests/fixtures/bootloader/<protocol version>/` and are
**never edited**, only added to.

| ID | Case | Expected |
| :-- | :-- | :-- |
| C-01 | Every recorded bootloader transcript replayed against the current host | Update completes |
| C-02 | Every recorded host request sequence replayed into the current core | The recorded responses, or a documented superset |
| C-03 | A synthetic "future minor" bootloader: new commands, TLVs, capabilities, a longer `INFO` prefix | The current host updates it |
| C-04 | A synthetic "future host" using a new command on a v1.0 bootloader | `ERR_UNSUPPORTED`; it falls back by capability |
| C-05 | Every released app `.elf` in Renode answers the 1200-baud touch | Enters the bootloader, for every app version ever released |
| C-06 | Wire constants (commands, status codes, header, state-word and `INFO` offsets) against a frozen table | Exact; any change fails the build |
| C-07 | The scoring code of every released host (`scoreSerialPort()` from v0.4.0 onwards) against the bootloader's USB strings | Score 0 |
| C-08 | A new host against a v0.4.0 deck (no bootloader capability in `CLIENT_HELLO`) | "Needs a one-time install"; no update offered |

### 7.8 Emulation end to end (Renode, real binaries, real host): `E-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| E-01 | The full image (bootloader + app A) boots | App A runs; existing e2e checks 1–10 pass behind the bootloader |
| E-02 | `server --update-firmware B.vxfw` | Touch, `VXB-` enumeration, upload, reboot; app B reports B's version and SHA |
| E-03 | Reinstall of the same version | Works |
| E-04 | Downgrade B to A | Works, with the host's warning |
| E-05 | Power cut at 50 random operations across E-02 (seeded), then rerun | Always recovers; zero flash-model violations |
| E-06 | USB detach mid-upload, then reattach | The deck waits in update mode; the host resumes by itself |
| E-07 | App built with `VMXDECK_TEST_HANG_AT_BOOT` | 3 watchdog resets, then update mode; flashing A recovers |
| E-08 | App built with `VMXDECK_TEST_CRASH_AFTER_CONFIRM` | 5 crashes, then "app keeps restarting"; flashing A recovers |
| E-09 | Knob held at power-up | Update mode on screen; the idle timeout returns to the app |
| E-10 | Stray touch with no update | Back to the app after 30 s |
| E-11 | Package for another board | Refused before `BEGIN`; app A still runs |
| E-12 | The flash model's log after E-02 | Only the sectors the image needs touched; the magic zeroed before the erase and programmed last |
| E-13 | Test app writes to sector 0 | WRP error; bootloader intact |
| E-14 | Host suspend and resume (existing toggle) during upload and during erase | The transfer continues or resumes |
| E-15 | Bootloader screens (each reason, progress, consent) | Golden images, as `ClientUiGoldenTest` does |
| E-16 | Worst-case erase timing | Host timeouts hold; the watchdog never fires; USB keeps answering |
| E-17 | `GET_INFO` during every erase | Each answered within 50 ms of virtual time |
| E-18 | 1% of USB packets dropped by the model | Completes through retries |
| E-19 | Boot-time budget | Reset to the app's reset handler within 30 ms of virtual time |
| E-20 | The one-time install, rehearsed from a v0.4.0 flash image | The deck ends on the bootloader + app with the expected option bytes in the model |
| E-21 | Unsigned package with a knob press in Renode | Installs; without the press, `ERR_CONSENT_DENIED` |
| E-22 | Package signed by an unknown key | Consent prompt; a tampered package signed by the known key is refused |
| E-23 | App built with `VMXDECK_TEST_NO_USB` (runs, never enumerates) | Never confirms on the first boot after the update; 3 trials, then update mode; the host reports it |
| E-24 | The app corrupted in the flash file | Update mode, "corrupt app"; the host reflashes with its kept package |
| E-25 | IWDG at the fastest and slowest LSI | No spurious reset in any path; a hang still resets |
| E-26 | A v0.4.0 `server` binary running while a deck is in update mode | It doesn't open the bootloader's port |
| E-27 | Power cut mid-upload, then the host app restarted | The host finds "update not finished" and resumes by itself |

### 7.9 Soak (weekly and on demand): `S-*`

| ID | Case | Pass criterion |
| :-- | :-- | :-- |
| S-01 | 1,000 consecutive Renode updates alternating A and B, with a power cut in a random 30% of them | 1,000 of 1,000 end on a valid image; zero violations |
| S-02 | X-07 at 1,000,000 sequences | Zero failures |
| S-03 | F-01 to F-05 for 1 h each | No findings |

## 8. Phases

Each phase is one branch and one PR, with the full local gate and CI green.

| Phase | Work | Done when |
| :-- | :-- | :-- |
| **0. Spikes** | Confirm in RM0383, the datasheet and on the bench: reprogramming zeroes over torn words (K-08); exact erase and program timings; the CRC unit's vectors and its time over 448 KB at 16 MHz; LSI range. In Renode: SRAM across `SYSRESETREQ`, what a machine reset reloads, the IWDG model, `RCC_CSR` flags. Size: the USB CDC without the RTOS (D7), Ed25519 verify (size and cycles), the display. Linking the app at `0x08010200`. | A written note per spike in this plan; the size budget confirmed |
| **1. Shared C libraries** | `firmware_image`, `bootloader_protocol`, the spec in `docs/topics/bootloader_protocol.md`, the packaging and signing tools, the first fixtures | U-*, P-* green on host and wasm |
| **2. The simulator** | The strict fake flash with cuts and unstable bits, the reset models, the oracle | Its own tests catch seeded bugs (a deliberately wrong core must fail) |
| **3. The core on the host** | `bootloader_core`: boot decision, upload, state words, protocol handler | B-*, X-*, F-* green; 100% branch coverage |
| **4. Firmware** | Flash HAL and the bootloader target (runs from RAM, size and stack gates); the app relocated, with VTOR, the touch, IWDG supervision, confirm, the crash counter, the version in `CLIENT_HELLO` | Builds in every firmware preset; existing e2e 1–10 green behind the bootloader |
| **5. Emulation** | `VmxDeckFlash.cs` (strict, timed, persistent, cut injection, unstable bits); USB re-enumeration with string descriptors and `bcdDevice`; reset-cause and LSI control; power, reset and button commands; `run_bootloader_e2e.py` | E-* green |
| **6. Host updater** | `firmware_update`, `server --update-firmware`, `ClientHost` hand-over and the update-mode state, power assertions | H-*, C-* green; E-* driven by the real host code |
| **7. Apps and release** | The update row in both apps; bundled signed `.vxfw`; release signing; `install_bootloader.py`; user docs for the recovery ladder | A release dry run produces every asset; snapshot tests of the update UI |
| **8. Soak** | `bootloader-soak.yml` | S-* green; every item of §6.3 met |
| **9. Hardware** | §9 at the bench, then the rig (D12) | Every HW-* passes |

## 9. Hardware Bring-up (at the bench, after §6.3 is met)

Keep the ST-Link and a USB-serial adapter at hand: until these pass, they are
the recovery path.

| ID | Step | Expected |
| :-- | :-- | :-- |
| HW-01 | Rehearse recovery first: put the deck into the ROM bootloader (BOOT0 + NRST) and reach it over USART1 and over USB DFU | At least the USART path works on this board |
| HW-02 | `install_bootloader.py` over SWD; read the option bytes back | WRP on sectors 0–2 only, BOR level 3, RDP level 0, software watchdog |
| HW-03 | macOS: update from the menu bar app | Completes; the new version is reported |
| HW-04 | Windows: update from the tray app, the first time and again | No driver install; the first `VXB-` setup within 60 s |
| HW-05 | Pull the cable during `BEGIN`'s consent prompt, then at about 25%, 50% and 99% of an upload | Before the erase the old app runs; after it the deck shows "update not finished" and the host resumes on reconnect |
| HW-06 | Pull the cable during `FINISH` | The deck boots the new app or shows "update not finished"; the host completes it |
| HW-07 | Hold the knob while plugging in | Update mode; back to the app after 30 s |
| HW-08 | Flash the hang test build | Three resets, then update mode; flashing a good image recovers |
| HW-09 | Ten updates back to back | All succeed |
| HW-10 | K-08: program zeroes over a deliberately torn word (cut with the ST-Link during a program) | The F4 accepts it, as Phase 0 expected |
| HW-11 | Halt the core in the debugger for 30 s in the bootloader and in the app | No watchdog reset |
| HW-12 | Erase sector 0 with the ST-Link, then recover over the USART bootloader alone | The deck is fully restored |
| HW-13 | Time a full update and a cold boot | Update within 20 s; boot to the UI no slower than today plus 30 ms |
| HW-14 | The power-cut rig (D12): 1,000 cuts at random moments during updates | 1,000 of 1,000 end on a valid image, or in update mode with every retry completing |

## 10. Risks

| Risk | Mitigation |
| :-- | :-- |
| Renode resets or the IWDG don't behave like the chip | Phase 0 spikes; the custom flash model owns persistence and power semantics; HW-10 to HW-14 check the chip itself |
| The F4 rejects reprogramming zeroes over torn bits | Phase 0 and HW-10; the fallback treats any torn word as burned and erases instead (K-08) |
| The bootloader exceeds 44 KB | Size gate in CI; the display goes first, then the second key slot; TinyUSB if the HAL-based USB is too large |
| Ed25519 verification is too slow | Measured in Phase 0; it runs at `BEGIN` and `FINISH`, never at boot |
| An interrupted update leaves the deck without an app until the host resumes | Everything checkable is checked before the erase (I-3); resume; the host keeps the package and a bundled one; the deck's screen says what to do; the knob and ROM paths remain |
| The signing key is lost or leaked | Two key slots; an offline backup; unsigned images remain installable with consent |
| A host process holds the port during re-enumeration | The update runs in the process that owns the port; exclusive opens; H-16 and E-26 |
| The ROM DFU doesn't work on this board | The USART bootloader on PA9/PA10, rehearsed first (HW-01) |
| A released bootloader has a protocol bug for ever | Fixtures, the coverage gate and fuzzing; host workarounds keyed off capabilities and `INFO`, never off versions |
| Borrowing ST's VID/PID (`0483:5740`) | Fine for a hobby device. A pid.codes PID is a later, separate change; identity rests on the serial prefix and `GET_INFO`, not the PID |
