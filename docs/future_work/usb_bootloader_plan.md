# USB Bootloader Plan: Firmware Updates over the Deck's USB-C Cable

Status: **proposed, not started**. Nothing in this plan touches a real deck
until every gate in [Ready for Hardware](#ready-for-hardware) is green in
simulation and emulation.

## 1. Goal

A user updates the deck's firmware from the host app over the same USB-C cable
the deck already uses. No debugger, no drivers, no buttons in the normal case.

Requirements, in priority order:

1. **The deck can't be bricked by an update.** A power cut, an unplugged
   cable, a crashed host, a corrupt or wrong file, or a new firmware that
   hangs at boot must always leave the deck either running a valid image or
   waiting in the bootloader for the host to try again.
2. **A stable interface.** Every future host can find, identify and flash
   every bootloader ever shipped, and every future app firmware can be put
   into the bootloader the same way. Versions are negotiated with capability
   bits, never by assuming the other side's version.
3. **Proven in emulation first.** The real bootloader and app binaries run in
   Renode against a strict flash model that injects power cuts, and the real
   host code drives them. Hardware comes last, as a short checklist.
4. **Small and simple.** It fits in 48 KB, updates only the app (never
   itself), and has one image slot.

Out of scope for v1: updating the bootloader itself over USB, A/B image slots
with rollback, encrypted images, updates over TCP or the web mixer.

## 2. Decisions to Confirm

The plan proceeds on the recommended option for each of these.

| # | Question | Recommended | Why | Alternative |
| :-- | :-- | :-- | :-- | :-- |
| D1 | Own bootloader, or the STM32's built-in DFU? | **Own bootloader** | DFU needs a WinUSB driver on Windows (Zadig) and a DFU library in every host app. Our own bootloader uses the CDC serial driver every OS already has. | ST system-memory DFU |
| D2 | How the host asks a running app to enter the bootloader | **"1200-baud touch"**: open the port at 1200 baud and drop DTR | Handled in the USB driver, below the app protocol, so it never changes with app protocol versions. Arduino has used it for a decade. Fallback: hold K1 while plugging in. | A new app wire-protocol message (ties the entry path to the app protocol) |
| D3 | One image slot or two (A/B)? | **One slot** | The bootloader itself is the recovery path and stays intact, so a failed update can't brick the deck. A/B needs position-independent images or a swap. | A/B with rollback (more flash, more code, more states to test) |
| D4 | Signed images? | **Integrity only (SHA-256) in v1**, with the signature field and capability bit reserved | Anyone who can send bytes to the deck's USB port already controls the host. A signing key in CI is real work. The format can add Ed25519 later without breaking anything. | Ed25519-signed images from day one (Monocypher is already a dependency) |
| D5 | Does the bootloader draw on the screen? | **Yes, minimal**: "UPDATE MODE", the reason, and a progress bar, using the existing ST7789 driver and a built-in font | It tells you the deck is alive and waiting. It must fit the size budget, so drop it if it doesn't. | Status LED blink codes only |

## 3. Design

### 3.1 Flash layout (STM32F411CE, 512 KB, 8 sectors)

| Sector | Address | Size | Use | Written by |
| :-- | :-- | :-- | :-- | :-- |
| 0–2 | `0x08000000`–`0x0800BFFF` | 48 KB | Bootloader (size gate: 44 KB) | Debugger only; write-protected with the WRP option bytes |
| 3 | `0x0800C000`–`0x0800FFFF` | 16 KB | Reserved for app settings, kept across updates | The app (in future), never the bootloader |
| 4–7 | `0x08010000`–`0x0807FFFF` | 448 KB | App slot (today's app: 107 KB release, 139 KB debug) | The bootloader |

App slot layout:

| Offset | Size | Contents | Mutable? |
| :-- | :-- | :-- | :-- |
| `0x000` | 256 B | **Image header**: immutable, written last, CRC-protected | No |
| `0x100` | 256 B | **Boot state**: trial-boot tally bytes and confirm byte. Each byte goes from `0xFF` to `0x00` once and is never reprogrammed. | Program-only |
| `0x200` | ≤ 447.5 KB | **Body**: the app's vector table (aligned to 512 B, as VTOR needs) and code | No |

The app is linked at `0x08010200`. Its startup sets `SCB->VTOR` from a linker
symbol, so it doesn't depend on the bootloader having done so.

RAM: the top 32 bytes of SRAM (`0x2001FFE0`) are a `.noinit` **boot mailbox**
that both linker scripts reserve. It holds a magic word, its complement, an
entry reason and a trial-boot counter. It survives a reset but not a power
cycle.

### 3.2 Image header (format version 1)

All fields are little-endian. The layout is frozen: new fields go only into
the reserved space, and readers ignore what they don't understand.

| Field | Type | Notes |
| :-- | :-- | :-- |
| `magic` | u32 | `"VXFW"`. Programmed **last of all**, so an interrupted update never looks valid. |
| `header_version` | u16 | 1 |
| `header_size` | u16 | 256 |
| `board_id` | u32 | From the board spec, e.g. `stm32f411ce_blackpill` → a fixed number. The bootloader refuses any other value. |
| `load_address` | u32 | `0x08010200`; must equal the bootloader's slot body address |
| `body_size` | u32 | 1 … 458,240 |
| `body_sha256` | u8[32] | SHA-256 of the body |
| `app_version` | u8 major, u8 minor, u16 patch | From `project(VERSION)` |
| `min_bootloader_protocol` | u16 major, u16 minor | The oldest bootloader protocol this image needs |
| `flags` | u32 | bit 0: debug build; the rest are reserved (0) |
| `git_sha` | u8[20] | For support |
| `signature_scheme` | u16 | 0 = none (v1); 1 = Ed25519 (reserved) |
| `signature` | u8[64] | Zero in v1 |
| `reserved` | … | `0xFF` up to offset 252 |
| `header_crc32` | u32 | CRC-32 of bytes 4–251 (everything but the magic and itself) |

An update package (`.vxfw`) is just the 256-byte header followed by the body.
`tools/firmware/make_package.py` writes it from `client.bin` at build time,
next to `client.elf`.

### 3.3 Boot flow

```text
reset
 ├─ mailbox says "enter bootloader" (touch from the app)     → BOOTLOADER (reason: requested)
 ├─ K1 held for 1 s at power-up                              → BOOTLOADER (reason: button)
 ├─ header invalid (magic, CRC, board, address, size)        → BOOTLOADER (reason: no valid app)
 ├─ body SHA-256 mismatch                                    → BOOTLOADER (reason: corrupt app)
 ├─ not confirmed and 3 tally bytes already burned           → BOOTLOADER (reason: app failed trial boots)
 ├─ not confirmed → burn the next tally byte, start IWDG     → APP (trial boot)
 └─ confirmed → start IWDG                                   → APP
```

- **Trial boot and confirm.** A newly flashed app gets three boots to prove
  itself. Once it has run for 5 s with every task's watchdog check-in healthy,
  it programs the confirm byte. Confirmation doesn't depend on a host, so a
  deck on a charger still confirms. A hang becomes an IWDG reset. Because the
  tally is kept in flash, the count also survives a user unplugging a hung
  deck.
- **Half-programmed bytes** (power cut during a byte write): a tally byte
  counts as burned if it isn't `0xFF`, and the confirm byte counts as set if
  it isn't `0xFF`.
- **Jump to the app:** de-initialise USB, clocks and SysTick; disable and clear
  every IRQ; set VTOR and MSP from the body's vector table; branch to its
  reset handler.
- **Bootloader idle timeout:** if it was entered by request or button, a valid
  confirmed app exists, and no `BEGIN` has arrived within 30 s, it boots the
  app. A stray 1200-baud touch therefore never strands the deck.
- **Boot time budget:** reset to app reset handler in ≤ 150 ms, including the
  full SHA-256. Software SHA-256 at 96 MHz on ≤ 448 KB fits, and CI checks the
  emulated cycle count.

### 3.4 Running from RAM

The whole bootloader (≤ 48 KB) is copied to SRAM at startup and runs from
there, vector table included. The F411 has a single flash bank, so code
executing from flash stalls for the whole of a sector erase (up to 2 s per
128 KB, worst case 4 s). Running from RAM keeps USB interrupts and the
protocol answering during erases, and no code can be fetched from a sector
that is being erased.

### 3.5 Updating the app (bootloader side)

1. `BEGIN(header)`: validate the header before touching flash (board,
   address, size, protocol needs, CRC). If it is bad, reply with an error and
   the old app stays intact. If it is good, mark the update in progress and
   erase only the sectors the new body needs, plus sector 4 for the
   header. This runs in the background; the host polls `STATUS`.
2. `WRITE(offset, bytes)`: the offset is relative to the body start. The bytes
   must be in range, and the target must be erased or already hold the same
   bytes, which makes retries idempotent. Writing different bytes over
   programmed ones is refused (`ERR_NOT_ERASED`), never silently ANDed.
3. `FINISH`: read the body back from flash, SHA-256 it, and compare with the
   header. On a match, program header bytes 4–255 and verify them, then
   program the magic and verify it. Reply `OK`.
4. `BOOT`: reset into the app, which runs its first trial boot.

The bootloader never writes outside sectors 4–7, never erases sector 3, and
can't write sectors 0–2 (WRP, and the flash driver's own bounds check).

### 3.6 The stable host interface

**USB identity.**
- The bootloader uses the same VID/PID as the app (`0x0483:0x5740`), the same
  manufacturer string ("VMX Deck") and the **same serial number**
  (`VXD-<UID>`). This lets the host recognise the same deck after it
  re-enumerates, and Windows keeps the same COM port.
- The product string is **"VMX Deck Bootloader"**. It lives in `usb_identity.h`
  beside the app's, and host discovery uses it to tell the two modes apart.
  The app's ClientHost never opens a port in bootloader mode.
- Older hosts that don't know the bootloader would try the app protocol on it.
  The bootloader ignores frames it can't parse, so nothing happens.

**Bootloader protocol v1** (`src/bootloader_protocol/`, C11, shared by the
bootloader and the host):
- Framing is the same as the app's: COBS-delimited frames with a CRC-16. The
  header is `'V' 'B' version type seq len16`, so neither side can mistake one
  protocol for the other.
- One request gets one response, and the response echoes `seq`. Payloads are
  ≤ the frame size the bootloader advertises (at least 1,024 B).
- Commands. Their numbers are **never reused or renumbered**:

  | Code | Command | Request | Response |
  | :-- | :-- | :-- | :-- |
  | `0x01` | `GET_INFO` | none | `INFO` (below) |
  | `0x02` | `BEGIN` | 256-byte header | status |
  | `0x03` | `WRITE` | u32 offset, bytes | status |
  | `0x04` | `FINISH` | none | status |
  | `0x05` | `BOOT` | none | status, then a reset |
  | `0x06` | `STATUS` | none | state, progress, last error |
  | `0x07` | `ABORT` | none | status |
  | `0x08`–`0x7F` | reserved for later minor versions | | |

- Status codes are also frozen: `OK`, `BUSY`, `ERR_UNSUPPORTED`,
  `ERR_BAD_FRAME`, `ERR_BAD_STATE`, `ERR_BAD_HEADER`, `ERR_WRONG_BOARD`,
  `ERR_TOO_LARGE`, `ERR_NEEDS_NEWER_BOOTLOADER`, `ERR_OUT_OF_RANGE`,
  `ERR_NOT_ERASED`, `ERR_FLASH`, `ERR_HASH_MISMATCH`.
- `INFO` has a fixed prefix (protocol major and minor, bootloader version,
  board ID, MCU UID, slot address and size, max frame size, capability bits,
  app status, app version, entry reason). A TLV list follows for anything
  added later.
- **Compatibility rules**, which also go into `docs/topics/bootloader_protocol.md`:
  1. Major version 1 is forever. A different major would be a different
     protocol on a different product string, and the host would keep its
     v1 client.
  2. A minor version only adds commands, TLVs and capability bits.
  3. The host uses capability bits to decide what to do, never version
     comparisons.
  4. Both sides ignore TLVs they don't know and accept longer `INFO` and
     `STATUS` payloads than they expect.
  5. An unknown command gets `ERR_UNSUPPORTED` and never a hang. A malformed
     frame is dropped.
  6. The host never sends more than the advertised max frame size.

**Entering the bootloader from the app.**
- The 1200-baud touch is permanent and lives in `serial_usb.c`. On
  `SET_LINE_CODING` to 1200 baud followed by DTR dropping, the app writes the
  mailbox and resets.
- Every app version must keep it, and an emulation check on every app build
  enforces that.

**The app reports its firmware version.** A firmware version and a
"has bootloader" capability bit are added to `CLIENT_HELLO` as a backward-
compatible extension, so the host can offer an update while the deck is
running normally. v0.4.0 decks don't send it; the host shows "needs a
one-time install with a debugger" for those.

### 3.7 Host side

- `vmxdeck::firmware_image` (C11, shared): header struct, validation,
  SHA-256 and CRC-32. It runs on the deck, in the host and in tests.
- `vmxdeck::bootloader_protocol` (C11, shared): codec, commands, status codes,
  `INFO`/TLV.
- `vmxdeck::firmware_update` (C++20, host):
  - `Package`: reads and validates a `.vxfw`.
  - `BootloaderClient`: commands with timeouts and retries over any byte
    transport.
  - `Updater`: the state machine below, which reports progress events.

  ```text
  find deck → touch 1200 → wait for "VMX Deck Bootloader" with the same serial → GET_INFO
   → check board, size, needs, capabilities → BEGIN → poll erase → WRITE chunks
     (retry each up to 5×; idempotent) → FINISH → BOOT → wait for the app port with the
     same serial → handshake → check the reported version
  ```

  - **Resume.** If anything fails after `BEGIN`, the deck stays in the
    bootloader. The Updater starts again at `GET_INFO`. A fresh `BEGIN`
    re-erases, so v1 needs no partial-resume bookkeeping.
- `ClientHost` pauses the deck's serial session for the update and gives the
  port back afterwards.
- **Interfaces:**
  - `server --update-firmware <file.vxfw> [--serial <port>]`
  - an "Update deck firmware" row in the macOS and Windows apps when the
    bundled firmware is newer
  - a workbench item in `vmxdeck.py`
- **Release:**
  - `vmxdeck-firmware-<v>-blackpill-f411.vxfw`, which the apps bundle.
  - `…-full.hex` (bootloader + app) for the one-time debugger install, which
    also sets the WRP option bytes.
  - `.elf` files for both.

## 4. Emulation Infrastructure

Everything here is built before the bootloader, so the bootloader is
developed against it.

1. **`sim/renode/VmxDeckFlash.cs`**: a strict STM32F4 flash controller plus
   memory, replacing Renode's lenient `STM32F4_FlashController`.
   - **Registers:**
     - `KEYR` unlock sequence, where a wrong key locks until reset.
     - `CR`: `LOCK`, `PG`, `SER`, `SNB`, `PSIZE`, `STRT`, `MER`.
     - `SR`: `BSY`, `EOP`, `WRPERR`, `PGAERR`, `PGPERR`, `PGSERR`, `OPERR`.
     - `OPTCR` WRP bits.
   - **Strictness.** Each of these is a bus error plus a logged violation that
     fails the test:
     - writing flash without `PG` or while locked;
     - programming a byte that isn't `0xFF`;
     - writing a WRP sector;
     - wrong `PSIZE` alignment;
     - reading flash while `BSY` with code executing from flash (detected
       through the CPU's PC).
   - **Timing.** Erase and program take configurable virtual time, by default
     the datasheet's typical values, with worst-case values as an option.
   - **Persistence.** The flash contents are backed by a file, so they survive
     machine resets and Renode restarts.
   - **Power-cut injection.**
     - `CutPowerAtOp(n, seed)`: when flash operation *n* begins, apply a
       partial effect and power off. A program clears a random subset of its
       bits. An erase leaves a random mix of erased and old words.
     - Powering back on clears SRAM to a random pattern, so the mailbox is
       lost as on real hardware. A plain reset (`SYSRESETREQ`, IWDG) keeps
       SRAM.
   - **An op log** that tests read: every erase and program with address,
     size and time.
2. **`VmxDeckUsbOtgFs.cs` extensions:**
   - `SET_LINE_CODING` and `SET_CONTROL_LINE_STATE` from the emulated host.
   - a `touch1200` command.
   - a soft disconnect (`DCTL.SDIS`) followed by re-enumeration that reads the
     new descriptors.
   - `state` also reports `product=` and `serial=`.
3. **Power, reset and button control:** `power-cycle`, `reset` and
   `hold-k1 <ms>` commands on the existing command port.
4. **`sim/renode/run_bootloader_e2e.py`:**
   - Loads `bootloader.elf` and a chosen app package into the flash file, then
     drives everything through the real `server --update-firmware` over the
     emulated USB data socket.
   - Every random choice comes from a printed seed, and `--seed` replays a
     failure exactly.

## 5. Phases

| Phase | Work | Done when |
| :-- | :-- | :-- |
| **0. Spikes** | Renode semantics: does SRAM survive `SYSRESETREQ`, and does machine reset reload flash? A bootloader running from RAM under stm32-cmake. Linking the app at `0x08010200` (custom linker script vs stm32-cmake's generator). A size estimate with USB + SHA-256 + LCD. | A written note per spike in this plan; budget ≤ 44 KB confirmed |
| **1. Shared C libraries** | `firmware_image`, `bootloader_protocol`, `docs/topics/bootloader_protocol.md` (the spec), and the first compatibility fixtures | Unit tests U-*, P-* green on host and wasm |
| **2. Bootloader core on the host** | `bootloader_core.c`: the state machine, compiled for the host against a fake flash with the same strictness and power-cut injection as the Renode model | Tests B-*, X-* and the fuzzers green |
| **3. Firmware** | Flash HAL (stm32 + host fake); the `bootloader.elf` target (`-Os`, runs from RAM, size gate); the app relocated, with VTOR, the 1200-baud touch, IWDG + task health, the confirm byte, and the version in `CLIENT_HELLO`; `make_package.py` | Both build in every firmware preset; existing e2e 1–10 still green with the app now behind the bootloader |
| **4. Emulation** | `VmxDeckFlash.cs`, USB extensions, power and button control, `run_bootloader_e2e.py` | Tests E-* green |
| **5. Host updater** | `firmware_update` library, `server --update-firmware`, ClientHost hand-over, compatibility fixtures | Tests H-*, C-* green; E-* now driven by the real host code |
| **6. Apps and release** | Update row in both apps, bundled `.vxfw`, release assets, `vmxdeck.py` items, docs | Release dry run produces every asset; snapshot tests for the update UI |
| **7. Soak** | `bootloader-soak.yml` (manual dispatch and weekly): thousands of randomized updates with fault injection | S-* green; zero flash-model violations |
| **8. Hardware** | The checklist in §7, with you at the bench | Every HW-* item passes |

Each phase is one branch and one PR, with the full local gate and CI green.

## 6. Test Cases

IDs are stable, so failures and this plan can refer to each other. "Fake
flash" is the host-side model; "Renode" is the real binaries in emulation.

### 6.1 Image format and hashing (unit, host + wasm): `U-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| U-01 | SHA-256 against the NIST vectors (empty, "abc", 448-bit, 896-bit, 1,000,000 × 'a') | Exact digests |
| U-02 | SHA-256 fed in random chunk sizes (1 B … 4 KB) | Same digest as one call |
| U-03 | CRC-32 known vectors | Exact |
| U-04 | Valid header round-trips (write → parse) | Identical fields |
| U-05 | Each wrong field in turn: magic, `header_version` 0 and 2, `header_size`, board, load address, size 0, size > slot, CRC off by one bit | Each rejected with its own reason code |
| U-06 | Every single-bit flip in the 256-byte header (2,048 cases) | Rejected (CRC or magic) |
| U-07 | `min_bootloader_protocol` above, equal to and below this bootloader's | Rejected, accepted, accepted |
| U-08 | Unknown `flags` bits and non-`0xFF` reserved bytes | Accepted (forward compatibility), but they still count in the CRC |
| U-09 | `signature_scheme` 1 on a bootloader without the capability | `ERR_UNSUPPORTED` reason, not a crash |
| U-10 | `make_package.py` output parsed by the C parser | Valid; hash matches `client.bin` |
| U-11 | Struct layout: `static_assert`s on every offset and on `sizeof` == 256 | Compile-time |
| U-12 | Boot-state decoding: tally bytes in every pattern (`FF`, `00`, half-programmed values such as `7F`, `A5`), confirm byte `FF`/`00`/other | Burned count and confirmed flag as §3.3 defines |

### 6.2 Protocol codec (unit, host + wasm): `P-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| P-01 | Every request and response type round-trips | Identical |
| P-02 | Frames at max size and max + 1 | Accepted / `ERR_BAD_FRAME` |
| P-03 | CRC error, truncated frame, empty frame, COBS error, missing delimiter | Dropped, no response, decoder resyncs at the next delimiter |
| P-04 | An app-protocol frame sent to the bootloader decoder, and the other way round | Each side ignores the other's |
| P-05 | `INFO` with extra TLVs, unknown TLV types, a longer fixed prefix (future minor) | The current host parses what it knows and ignores the rest |
| P-06 | `INFO` truncated inside the fixed prefix or a TLV | Rejected cleanly |
| P-07 | TLV length pointing past the end; zero-length TLV; 255 TLVs | Bounded parse, no overread (ASan) |
| P-08 | `seq` wrap-around 255 → 0 | Responses still matched |

### 6.3 Bootloader core (fake flash, host): `B-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| B-01 | Blank flash at boot | Bootloader, reason "no valid app" |
| B-02 | Valid confirmed app | Jumps; no flash writes at all (op log empty) |
| B-03 | Valid unconfirmed app, boots 1–3 | Burns tally byte 1, 2, 3 in turn, jumps each time |
| B-04 | Unconfirmed after 3 burned | Bootloader, reason "failed trial boots"; no 4th byte burned |
| B-05 | App confirms during trial 2 | Later boots jump without burning |
| B-06 | Mailbox request with a valid app | Bootloader, reason "requested"; mailbox cleared |
| B-07 | Mailbox magic without its complement, or a random SRAM pattern | Ignored; normal boot |
| B-08 | K1 held < 1 s / ≥ 1 s at power-up | Normal boot / bootloader, reason "button" |
| B-09 | Body hash mismatch (one flipped body bit anywhere: 1,000 random positions) | Bootloader, reason "corrupt app" |
| B-10 | Full update: `BEGIN` → `WRITE`s → `FINISH` → `BOOT` | New app valid, unconfirmed, tally fresh |
| B-11 | `BEGIN` with each bad header (U-05 list) | Error; **flash untouched**; the old app still boots |
| B-12 | `BEGIN` for a 10 KB image | Erases only sector 4; sectors 5–7 untouched |
| B-13 | `BEGIN` for a maximum-size image | Erases 4–7 |
| B-14 | `BEGIN` twice | Second one restarts cleanly |
| B-15 | `WRITE` before `BEGIN`, `FINISH` before `BEGIN`, `BOOT` during an erase | `ERR_BAD_STATE` |
| B-16 | `WRITE` at offset < 0, at or past `body_size`, straddling the end, of length 0 | `ERR_OUT_OF_RANGE` (0 length: `OK`, no op) |
| B-17 | Same `WRITE` repeated (retry) | `OK`, no second program op |
| B-18 | `WRITE` of different bytes over programmed ones | `ERR_NOT_ERASED`; flash unchanged |
| B-19 | Writes out of order, overlapping identical, every chunk size 1 … max | Image valid |
| B-20 | `FINISH` with a body gap (never written) | `ERR_HASH_MISMATCH`; header not written |
| B-21 | `FINISH` with one wrong body byte | `ERR_HASH_MISMATCH`; header not written |
| B-22 | `FINISH` success | Header programmed; magic is the **last** op in the log |
| B-23 | `ABORT` mid-transfer | Back to idle; the slot has no valid magic |
| B-24 | Any address the flash driver is asked to touch outside sectors 4–7 | Refused by the driver itself (defence in depth) |
| B-25 | Sector 3 contents before and after any update | Byte-identical |
| B-26 | Flash error flag (`PGSERR` etc.) injected on op *n* | `ERR_FLASH`; state recoverable by a new `BEGIN` |
| B-27 | Idle timeout: requested entry, valid confirmed app, no `BEGIN` for 30 s | Boots the app |
| B-28 | Idle timeout with no valid app, or after a `BEGIN` | Never leaves the bootloader |
| B-29 | `GET_INFO` in every state | Correct state, reason, app version and capabilities |
| B-30 | Unknown command codes `0x08`–`0xFF` | `ERR_UNSUPPORTED`, state unchanged |
| B-31 | Jump preparation: IRQs disabled and pending cleared, SysTick off, VTOR and MSP from the image | Checked through the HAL fakes |
| B-32 | Boot time: SHA-256 of a maximum-size body | Within the budget's cycle count (checked again on Renode, E-20) |

### 6.4 Power cuts and crash consistency (fake flash, host): `X-*`

These are exhaustive: every flash operation of a full update gets a cut.

| ID | Case | Expected |
| :-- | :-- | :-- |
| X-01 | For each op *n* of a maximum-size update (erases, every program, header, magic): cut at *n* with a partial effect, power on | Ends in exactly one of: the old app boots (cut before the first erase), or the bootloader waits with "no valid app". **Never** a jump to an image that fails validation. |
| X-02 | After each X-01 cut, run the update again from `GET_INFO` | Completes; the new app is valid |
| X-03 | Cut during the magic program itself (partial bits) | Magic is not "VXFW", so the bootloader waits; a retry completes |
| X-04 | Cut while burning a tally byte, at every bit pattern | Counted as burned; never more than 3 trial boots in total |
| X-05 | Cut while programming the confirm byte | Either confirmed or one more trial counted; never a 4th trial |
| X-06 | Two cuts in a row during the retry | Still converges |
| X-07 | 10,000 random multi-cut sequences (seeded) | Always converges; every seed is printed on failure |
| X-08 | A plain reset (SRAM kept) instead of a power cut at each op | Same guarantees |

### 6.5 Fuzzing (libFuzzer + ASan/UBSan, Clang hosts in CI for a fixed time; longer in the soak): `F-*`

| ID | Target | Property |
| :-- | :-- | :-- |
| F-01 | Frame decoder fed random bytes | No crash, no overread, no hang |
| F-02 | Bootloader core fed random command sequences on fake flash | No writes outside sectors 4–7; no flash-model violation; `INFO` always answers |
| F-03 | Header parser fed random 256-byte inputs | Rejects or accepts consistently with a reference Python parser (differential) |
| F-04 | Host `INFO`/`STATUS` parser fed random responses | No crash; unknown data ignored |

### 6.6 Host updater (C++, simulated bootloader in-process): `H-*`

The bootloader core from phase 2 runs behind a loopback transport, so these
tests use the real bootloader logic, not a mock.

| ID | Case | Expected |
| :-- | :-- | :-- |
| H-01 | Happy path | Progress events in order; the final version check passes |
| H-02 | Package for the wrong board | Refused **before** touching the deck |
| H-03 | Package needing a newer bootloader protocol | Refused with a clear message, before `BEGIN` |
| H-04 | Corrupt `.vxfw` (truncated, bad hash, bad CRC) | Refused locally |
| H-05 | Each response dropped once at random | Retry succeeds; no duplicate side effects |
| H-06 | Every response delayed past the timeout once | Retry succeeds |
| H-07 | Transport closes mid-`WRITE` (cable pull) | Updater reports "reconnect the deck"; the next run completes from `GET_INFO` |
| H-08 | Deck never reappears after the touch (old firmware without a bootloader) | Times out with "hold K1 while plugging in" instructions |
| H-09 | Two decks connected; update one by serial | The other deck's session is untouched |
| H-10 | ClientHost hand-over: the session pauses, the port is released, then resumes after the update | Mixer state resyncs; no duplicate sessions |
| H-11 | Host cancelled mid-update | `ABORT` sent; deck in bootloader; clean retry |
| H-12 | Bootloader advertises a smaller max frame | Host chunks to fit |
| H-13 | Bootloader advertises unknown capabilities and TLVs | Ignored; update proceeds |
| H-14 | After `BOOT`, the app reports the wrong version | Updater reports failure (a deck stuck on the old image is still usable) |
| H-15 | After `BOOT`, the app fails its trial boots and the deck returns to the bootloader | Updater reports "new firmware failed to start", offers reflashing a chosen file |

### 6.7 Compatibility (the stable interface): `C-*`

Fixtures live in `tests/fixtures/bootloader/<protocol version>/` and are
**never edited**, only added to.

| ID | Case | Expected |
| :-- | :-- | :-- |
| C-01 | Every recorded bootloader transcript (each released bootloader's responses to a full update) replayed against the current host | Update completes |
| C-02 | Every recorded host request sequence (each released host) replayed into the current bootloader core | Same responses as recorded, or a documented superset |
| C-03 | Synthetic "future minor" bootloader: extra commands, TLVs, capabilities, larger `INFO` | Current host updates it |
| C-04 | Synthetic "future host" using a new command on a v1.0 bootloader | Gets `ERR_UNSUPPORTED` and falls back by capability |
| C-05 | Every released app `.elf` in Renode answers the 1200-baud touch by entering the bootloader | Pass, for every app version ever released (the list grows) |
| C-06 | Wire constants: command codes, status codes, header offsets checked against a frozen table | Exact; any change fails the build |
| C-07 | A v0.4.0 host (the released binary) against a deck in bootloader mode | Doesn't crash; doesn't hold the port forever |
| C-08 | A new host against a v0.4.0 deck (no bootloader, no version in `CLIENT_HELLO`) | Shows "needs a one-time debugger install"; offers no update |

### 6.8 Emulation end to end (Renode, real binaries, real host): `E-*`

| ID | Case | Expected |
| :-- | :-- | :-- |
| E-01 | Full image (bootloader + app A) boots | App A runs; existing e2e checks 1–10 pass behind the bootloader |
| E-02 | `server --update-firmware B.vxfw` | Touch, re-enumeration as "VMX Deck Bootloader" with the same serial, update, reboot; app B handshakes and reports B's version |
| E-03 | E-02 with app B = A (same version) | Works (reinstall) |
| E-04 | Downgrade B → A | Works (allowed; the host warns) |
| E-05 | Power cut at 50 random ops across E-02 (seeded), then rerun the update | Always recovers; zero flash-model violations |
| E-06 | Cable pull (USB detach) mid-transfer, then reattach | Deck stays in the bootloader; the rerun completes |
| E-07 | App C built with `VMXDECK_TEST_HANG_AT_BOOT` | 3 watchdog resets, then the bootloader reports "failed trial boots"; flashing A recovers |
| E-08 | App D built with `VMXDECK_TEST_CRASH_AFTER_CONFIRM` (crashes later) | Stays on D (it was confirmed); an IWDG reset loop is visible; the button path recovers |
| E-09 | Hold K1 at power-up | Bootloader with LCD "UPDATE MODE"; idle timeout returns to the app |
| E-10 | Stray touch with no update | Boots back to the app after 30 s |
| E-11 | Package for another board | Refused before `BEGIN`; app A still runs |
| E-12 | The strict flash model's op log after E-02 | Only sectors 4–7 touched; magic programmed last; no reprogrammed bytes |
| E-13 | App A writes to sector 0 (test build) | WRP error; bootloader intact |
| E-14 | Host suspend/resume (existing HOST toggle) during an update | The transfer resumes or the rerun completes |
| E-15 | LCD frames in the bootloader show the reason and progress | Golden images, as `ClientUiGoldenTest` does |
| E-16 | Update with worst-case erase timing | Host timeouts hold; USB stays responsive during the erase (bootloader runs from RAM) |
| E-17 | `GET_INFO` keeps answering during every erase | Each response ≤ 50 ms of virtual time |
| E-18 | Update over the simulated low-speed path (frames dropped by the USB model at 1%) | Completes via retries |
| E-19 | The SDL front panel and `run_emulator.py` show an update | Manual tool; also covered by E-15 |
| E-20 | Boot-time budget | Bootloader reset → app reset handler ≤ 150 ms of virtual time with a maximum-size image |

### 6.9 Soak (manual and weekly workflow): `S-*`

| ID | Case | Pass criterion |
| :-- | :-- | :-- |
| S-01 | 1,000 consecutive Renode updates alternating A ↔ B, power cut on a random 30% of them | 1,000/1,000 end on a valid image; zero violations |
| S-02 | X-07 at 1,000,000 sequences | Zero failures |
| S-03 | Fuzzers F-01 to F-04 for 1 hour each | No findings |

## 7. Hardware Bring-up (you, at the bench, after everything above passes)

Keep the ST-Link at hand: until these pass, it is the recovery path.

| ID | Step | Expected |
| :-- | :-- | :-- |
| HW-01 | Flash `…-full.hex` with the debugger (also sets WRP on sectors 0–2) | App runs as before |
| HW-02 | Option bytes read back | WRP set on sectors 0–2 only |
| HW-03 | macOS: update from the menu bar app | Completes; app reports the new version |
| HW-04 | Windows: the same from the tray app | Completes **with no driver install**; same COM port before and after |
| HW-05 | Pull the cable at roughly 25%, 50% and 99% of a transfer | Plug back in: bootloader on the screen; the update completes |
| HW-06 | Hold K1 while plugging in | Bootloader screen; returns to the app after 30 s |
| HW-07 | Flash the hang test build (E-07's app C) | Three resets, then the bootloader; flashing a good image recovers |
| HW-08 | Ten updates back to back | All succeed |
| HW-09 | Time a full update and a cold boot | Update ≤ 20 s; boot to UI no slower than today + 150 ms |

## 8. Risks

| Risk | Mitigation |
| :-- | :-- |
| Renode resets don't behave like the chip (SRAM, flash reload) | Phase 0 spike; the flash model owns persistence and power semantics instead of relying on Renode |
| Bootloader exceeds 48 KB | Size gate in CI; LCD (D5) is the first thing to drop |
| A host-side update tool holds the port while the OS re-enumerates | Updater closes every handle before the touch; H-07/H-10 and E-02 cover it |
| A brownout during a flash program leaves weird bits | Strict model's partial-bit effects (X-*, E-05) |
| The 1200-baud touch triggered by other software | Idle timeout (B-27, E-10) returns to the app |
| A released bootloader has a protocol bug forever | Fixtures plus the compatibility rules; the host carries per-capability workarounds keyed off `INFO`, never off versions |
| Borrowing ST's VID/PID (`0x0483:0x5740`) | Fine for a hobby device; a pid.codes PID is a later, separate change. The bootloader's identity is tied to the product string and serial, not the PID. |
