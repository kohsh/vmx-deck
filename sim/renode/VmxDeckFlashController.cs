//
// VmxDeckFlashController.cs - A stricter STM32F411 flash interface for the
// bootloader tests (RM0383 §3), replacing Renode's STM32F4_FlashController.
//
// What it adds over the stock model:
// - The F411's real sector map (4 x 16 KB, 64 KB, 3 x 128 KB).
// - Sector erase is asynchronous: SR.BSY stays set for a number of status
//   reads after STRT ($erasePolls), so the bootloader's erase-poll path runs.
// - The control and option registers only take writes after their key
//   sequences, and STRT is a one-shot.
// - Option bytes: BOR_LEV, nWRP and RDP are real, written with OPTSTRT after
//   the option-key unlock, as the one-time install does (plan D11). Erasing a
//   write-protected sector sets WRPERR and leaves it intact.
//
// Word programming goes straight to the flash memory on the bus, as with the
// stock model; the host simulator (tests/bootloader/sim) checks that bits are
// only ever cleared.
//
using System;
using System.Linq;
using Antmicro.Renode.Core;
using Antmicro.Renode.Logging;
using Antmicro.Renode.Peripherals.Bus;
using Antmicro.Renode.Peripherals.Memory;

namespace Antmicro.Renode.Peripherals.MTD
{
    // The HAL sets ACR.LATENCY with a byte write.
    [AllowedTranslations(AllowedTranslation.ByteToDoubleWord | AllowedTranslation.WordToDoubleWord)]
    public class VmxDeckFlashController : IDoubleWordPeripheral, IKnownSize
    {
        public long Size => 0x400;

        // ==== Registers (RM0383 §3.8) ====
        private const long ACR = 0x00, KEYR = 0x04, OPTKEYR = 0x08, SR = 0x0C;
        private const long CR = 0x10, OPTCR = 0x14;

        private const uint SrEop = 1u << 0, SrWrperr = 1u << 4, SrPgserr = 1u << 7;
        private const uint SrBsy = 1u << 16;
        private const uint SrErrors = 0x1F2u;
        private const uint CrPg = 1u << 0, CrSer = 1u << 1, CrMer = 1u << 2;
        private const uint CrStrt = 1u << 16, CrLock = 1u << 31;
        private const uint OptLock = 1u << 0, OptStrt = 1u << 1;
        // OPTCR fields that OPTSTRT commits: BOR_LEV, USER, RDP, nWRP.
        private const uint OptWritable = 0x0FFFFFECu;
        private const uint OptReset = 0x0FFFAAEDu;

        private static readonly uint[] Keys = { 0x45670123u, 0xCDEF89ABu };
        private static readonly uint[] OptKeys = { 0x08192A3Bu, 0x4C5D6E7Fu };

        private static readonly (long Offset, int Size)[] Sectors =
        {
            (0x00000, 0x4000), (0x04000, 0x4000), (0x08000, 0x4000), (0x0C000, 0x4000),
            (0x10000, 0x10000), (0x20000, 0x20000), (0x40000, 0x20000), (0x60000, 0x20000),
        };

        private readonly MappedMemory flash;
        private uint acr, sr, cr = CrLock, optcr = OptReset, optcrPending = OptReset;
        private int keyStep, optKeyStep;
        private bool optLocked = true;
        private int busyPolls;
        private int pendingSector = -1;

        public VmxDeckFlashController(MappedMemory flash, int erasePolls = 200)
        {
            this.flash = flash;
            ErasePolls = erasePolls;
        }

        /// <summary>Status reads an erase stays busy for.</summary>
        public int ErasePolls { get; set; }

        /// <summary>Sectors erased since the last reset of the counter.</summary>
        public int ErasesDone { get; private set; }

        public void Reset()
        {
            // The option bytes live in flash: a system reset keeps them.
            acr = 0;
            sr = 0;
            cr = CrLock;
            keyStep = 0;
            optKeyStep = 0;
            optLocked = true;
            optcrPending = optcr;
            busyPolls = 0;
            pendingSector = -1;
        }

        public uint ReadDoubleWord(long offset)
        {
            switch(offset)
            {
                case ACR: return acr;
                case SR:
                    if(busyPolls > 0 && --busyPolls == 0)
                    {
                        CompleteErase();
                    }
                    return sr | (busyPolls > 0 ? SrBsy : 0u);
                case CR: return cr & ~CrStrt;
                case OPTCR:
                    return (optLocked ? optcr : optcrPending) | (optLocked ? OptLock : 0u);
                default: return 0;
            }
        }

        public void WriteDoubleWord(long offset, uint value)
        {
            switch(offset)
            {
                case ACR:
                    // ICRST/DCRST are one-shots.
                    acr = value & ~((1u << 11) | (1u << 12));
                    break;
                case KEYR:
                    keyStep = Unlock(value, Keys, keyStep, () => cr &= ~CrLock);
                    break;
                case OPTKEYR:
                    optKeyStep = Unlock(value, OptKeys, optKeyStep, () => optLocked = false);
                    break;
                case SR:
                    sr &= ~(value & (SrEop | SrErrors));
                    break;
                case CR:
                    WriteControl(value);
                    break;
                case OPTCR:
                    WriteOptionControl(value);
                    break;
                default:
                    this.Log(LogLevel.Warning, "Write to unknown offset 0x{0:X}", offset);
                    break;
            }
        }

        private int Unlock(uint value, uint[] keys, int step, Action unlock)
        {
            if(value == keys[step])
            {
                if(step == 1)
                {
                    unlock();
                    return 0;
                }
                return 1;
            }
            this.Log(LogLevel.Warning, "Wrong flash key 0x{0:X8}", value);
            return 0;
        }

        private void WriteControl(uint value)
        {
            if((cr & CrLock) != 0)
            {
                this.Log(LogLevel.Warning, "Write 0x{0:X8} to locked FLASH_CR ignored", value);
                return;
            }
            if(busyPolls > 0)
            {
                // Writing CR while busy stalls on real hardware; the
                // bootloader never does it.
                this.Log(LogLevel.Error, "FLASH_CR written while an erase is busy");
            }
            cr = value & ~CrStrt;
            if((value & CrStrt) == 0)
            {
                return;
            }
            if((value & CrMer) != 0)
            {
                this.Log(LogLevel.Error, "Mass erase requested: refused (never used)");
                sr |= SrPgserr;
                return;
            }
            if((value & CrSer) == 0 || (value & CrPg) != 0)
            {
                sr |= SrPgserr;
                return;
            }
            var sector = (int)((value >> 3) & 0xF);
            if(sector >= Sectors.Length)
            {
                sr |= SrPgserr;
                return;
            }
            var nWrp = (optcr >> 16) & 0xFFF;
            if((nWrp & (1u << sector)) == 0)
            {
                this.Log(LogLevel.Warning, "Erase of write-protected sector {0} refused", sector);
                sr |= SrWrperr;
                return;
            }
            pendingSector = sector;
            busyPolls = Math.Max(1, ErasePolls);
        }

        private void CompleteErase()
        {
            var (offset, size) = Sectors[pendingSector];
            flash.WriteBytes(offset, Enumerable.Repeat((byte)0xFF, size).ToArray(), 0, size);
            this.Log(LogLevel.Info, "Erased sector {0}", pendingSector);
            pendingSector = -1;
            sr |= SrEop;
            ErasesDone++;
        }

        private void WriteOptionControl(uint value)
        {
            if(optLocked)
            {
                this.Log(LogLevel.Warning, "Write 0x{0:X8} to locked FLASH_OPTCR ignored", value);
                return;
            }
            optcrPending = value & OptWritable;
            if((value & OptStrt) != 0)
            {
                optcr = optcrPending;
                this.Log(LogLevel.Info, "Option bytes programmed: OPTCR=0x{0:X8}", optcr);
            }
            if((value & OptLock) != 0)
            {
                optLocked = true;
            }
        }
    }
}
