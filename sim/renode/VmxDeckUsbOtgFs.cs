//
// VmxDeckUsbOtgFs.cs — Custom Renode peripheral emulating enough of the
// STM32F4 USB OTG_FS device controller (Synopsys DWC2) for the STM32 HAL PCD
// driver, together with the USB host on the other end of the cable.
//
// The host side plays the computer: once the firmware connects (DCTL.SDIS
// cleared) it resets the bus and enumerates the deck (descriptors, address,
// configuration). Over a command socket a test then opens and closes the
// serial port (SET_LINE_CODING + SET_CONTROL_LINE_STATE, as macOS does) and
// suspends and resumes the bus (as when the computer sleeps, or leaves an
// idle device suspended). The CDC data endpoints are bridged to a data
// socket, so `server` can talk to the deck through it like a serial port.
// The newest connection to the data socket owns the port, as an app that
// opens a serial port takes it over (the updater, while `server` holds it);
// when it closes, the port goes back to the connection before it.
//
// Command socket (`commandPort`), one line each, answered with the state line
// "configured=<0|1> dtr=<0|1> suspended=<0|1>":
//   state | open | close | touch | suspend | resume | reset | powercycle
// (touch: the 1200-baud touch - open at 1200 baud, then drop DTR;
//  reset: the reset button (NRST); powercycle: power off and on - RAM is
//  lost. Both need vmxdeck_board.resc's reset-cause hooks.)
//
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using Antmicro.Renode.Core;
using Antmicro.Renode.Logging;
using Antmicro.Renode.Peripherals.Bus;
using Antmicro.Renode.Time;

namespace Antmicro.Renode.Peripherals.Miscellaneous
{
    public class VmxDeckUsbOtgFs : IDoubleWordPeripheral, IKnownSize, IDisposable
    {
        public long Size => 0x40000;
        public GPIO IRQ { get; } = new GPIO();

        // ==== Register offsets and bits (RM0383 §22) ====
        private const long GAHBCFG = 0x008, GUSBCFG = 0x00C, GRSTCTL = 0x010;
        private const long GINTSTS = 0x014, GINTMSK = 0x018, GRXSTSR = 0x01C;
        private const long GRXSTSP = 0x020, CID = 0x03C, SNPSID = 0x040;
        private const long DCFG = 0x800, DCTL = 0x804, DSTS = 0x808;
        private const long DIEPMSK = 0x810, DOEPMSK = 0x814, DAINT = 0x818;
        private const long DAINTMSK = 0x81C, DIEPEMPMSK = 0x834;
        private const long InEpBase = 0x900, OutEpBase = 0xB00, EpStride = 0x20;
        private const long EpCtl = 0x00, EpInt = 0x08, EpTsiz = 0x10, DTXFSTS = 0x18;
        private const long FifoBase = 0x1000, FifoStride = 0x1000, FifoEnd = 0x20000;

        private const uint GintCmod = 1u << 0, GintRxflvl = 1u << 4;
        private const uint GintUsbsusp = 1u << 11, GintUsbrst = 1u << 12;
        private const uint GintEnumdne = 1u << 13, GintIepint = 1u << 18;
        private const uint GintOepint = 1u << 19, GintWkuint = 1u << 31;
        private const uint EpEna = 1u << 31, EpDis = 1u << 30, EpStall = 1u << 21;
        private const uint EpSnak = 1u << 27, EpCnak = 1u << 26;
        private const uint InXfrc = 1u << 0, InTxfe = 1u << 7;
        private const uint OutXfrc = 1u << 0, OutStup = 1u << 3;
        private const uint PktOutData = 2, PktOutDone = 3, PktSetupDone = 4, PktSetupData = 6;
        private const int Eps = 4, Ep0Max = 64, BulkMax = 64;
        private const int DataInEp = 1, DataOutEp = 1;

        private readonly IMachine machine;
        private readonly object sync = new object();
        private readonly Dictionary<long, uint> regs = new Dictionary<long, uint>();
        private uint gintLatched;

        private readonly uint[] diepctl = new uint[Eps], diepint = new uint[Eps], dieptsiz = new uint[Eps];
        private readonly uint[] doepctl = new uint[Eps], doepint = new uint[Eps], doeptsiz = new uint[Eps];
        private readonly List<byte>[] txFifo = new List<byte>[Eps];
        private readonly bool[] inArmed = new bool[Eps];
        private readonly uint[] inSize = new uint[Eps];

        private sealed class RxEntry
        {
            public uint Status;
            public byte[] Data = new byte[0];
        }
        private readonly Queue<RxEntry> rxFifo = new Queue<RxEntry>();
        private byte[] rxData = new byte[0];
        private int rxPos;

        // ==== The emulated host ====
        private enum Stage { Setup, DataIn, DataOut, StatusIn, StatusOut }
        private sealed class Control
        {
            public string Name;
            public byte[] Setup;
            public byte[] OutData;
            public Action Done;
            public Stage Stage;
            public readonly List<byte> In = new List<byte>();
            public int Waited;
        }
        private readonly Queue<Control> controls = new Queue<Control>();
        private Control current;
        private bool attached, suspended, configured, dtr, ticking;
        private int attachCountdown = -1;
        private readonly Queue<byte> toDevice = new Queue<byte>();

        private TcpListener dataListener, commandListener;
        private NetworkStream dataStream;
        private readonly List<NetworkStream> dataOwners = new List<NetworkStream>();
        private bool powerCyclePending;

        // vmxdeck_board.resc's reset-cause cells: the cause of the next reset.
        private const ulong NextResetCause = 0x60000004;
        private const uint ResetCausePin = 0x04000000;
        private const uint ResetCausePower = 0x0A000000; // POR | BOR (+ PIN)
        private volatile bool running;

        public VmxDeckUsbOtgFs(IMachine machine)
        {
            this.machine = machine;
            for (int i = 0; i < Eps; i++)
            {
                txFifo[i] = new List<byte>();
            }
        }

        // Called from the .resc (monitor variables cannot reach a .repl).
        public void StartSockets(int dataPort, int commandPort)
        {
            running = true;
            dataListener = Listen(dataPort, DataLoop, "VmxDeckUsbData");
            commandListener = Listen(commandPort, CommandLoop, "VmxDeckUsbCommand");
        }

        public void Reset()
        {
            lock (sync)
            {
                regs.Clear();
                gintLatched = 0;
                Array.Clear(diepctl, 0, Eps); Array.Clear(diepint, 0, Eps); Array.Clear(dieptsiz, 0, Eps);
                Array.Clear(doepctl, 0, Eps); Array.Clear(doepint, 0, Eps); Array.Clear(doeptsiz, 0, Eps);
                for (int i = 0; i < Eps; i++) { txFifo[i].Clear(); inArmed[i] = false; }
                rxFifo.Clear();
                controls.Clear();
                current = null;
                attached = suspended = configured = dtr = false;
                attachCountdown = -1;
                UpdateIrq();
            }
            if (powerCyclePending)
            {
                // The machine is stopped here: power loss takes SRAM with it.
                powerCyclePending = false;
                machine.SystemBus.WriteBytes(new byte[0x20000], 0x20000000);
            }
        }

        public void Dispose()
        {
            running = false;
            try { dataListener?.Stop(); } catch (Exception) { }
            try { commandListener?.Stop(); } catch (Exception) { }
        }

        // ==== Bus access ====

        public uint ReadDoubleWord(long offset)
        {
            lock (sync)
            {
                StartTicking();
                if (offset >= FifoBase && offset < FifoEnd)
                {
                    return PopRxWord();
                }
                switch (offset)
                {
                    case GRSTCTL: return (Reg(GRSTCTL) & ~0x31u) | (1u << 31); // AHBIDL; resets done
                    case GINTSTS: return Gintsts();
                    case GRXSTSR: return rxFifo.Count > 0 ? rxFifo.Peek().Status : 0;
                    case GRXSTSP: return PopRxStatus();
                    case CID: return 0x00001200;
                    case SNPSID: return 0x4F54281A; // core 2.81a, as on the STM32F411
                    case DSTS: return (suspended ? 1u : 0u) | (attached ? (3u << 1) : 0u);
                    case DAINT: return Daint();
                }
                if (TryEp(offset, InEpBase, out int n, out long r))
                {
                    if (r == EpCtl) return diepctl[n];
                    if (r == EpInt) return diepint[n] | InTxfe;
                    if (r == EpTsiz) return dieptsiz[n];
                    if (r == DTXFSTS) return 0x200; // room for any packet
                    return 0;
                }
                if (TryEp(offset, OutEpBase, out n, out r))
                {
                    if (r == EpCtl) return doepctl[n];
                    if (r == EpInt) return doepint[n];
                    if (r == EpTsiz) return doeptsiz[n];
                    return 0;
                }
                return Reg(offset);
            }
        }

        public void WriteDoubleWord(long offset, uint value)
        {
            lock (sync)
            {
                StartTicking();
                if (offset >= FifoBase && offset < FifoEnd)
                {
                    int ep = (int)((offset - FifoBase) / FifoStride);
                    if (ep < Eps)
                    {
                        txFifo[ep].AddRange(BitConverter.GetBytes(value));
                        TryCompleteIn(ep);
                    }
                }
                else if (offset == GINTSTS)
                {
                    gintLatched &= ~value; // write 1 to clear
                }
                else if (offset == GRSTCTL)
                {
                    if ((value & (1u << 5)) != 0) // TXFFLSH
                    {
                        uint num = (value >> 6) & 0x1F;
                        for (int i = 0; i < Eps; i++)
                        {
                            if (num == 0x10 || num == i)
                            {
                                txFifo[i].Clear();
                                inArmed[i] = false;
                            }
                        }
                    }
                    if ((value & (1u << 4)) != 0) rxFifo.Clear(); // RXFFLSH
                    regs[GRSTCTL] = value;
                }
                else if (TryEp(offset, InEpBase, out int n, out long r))
                {
                    if (r == EpCtl) WriteInCtl(n, value);
                    else if (r == EpInt) diepint[n] &= ~value;
                    else if (r == EpTsiz) dieptsiz[n] = value;
                }
                else if (TryEp(offset, OutEpBase, out n, out r))
                {
                    if (r == EpCtl) WriteOutCtl(n, value);
                    else if (r == EpInt) doepint[n] &= ~value;
                    else if (r == EpTsiz) doeptsiz[n] = value;
                }
                else
                {
                    regs[offset] = value;
                }
                UpdateIrq();
            }
        }

        private void WriteInCtl(int n, uint value)
        {
            uint keep = value & ~(EpSnak | EpCnak | EpDis);
            if ((value & EpDis) != 0)
            {
                keep &= ~EpEna;
                inArmed[n] = false;
            }
            // A transfer starts when EPENA is set on an endpoint with none in
            // flight. A FIFO flush ends the one in flight (the firmware flushes
            // EP1 IN on suspend and starts a new transfer after resume).
            bool arm = (value & EpEna) != 0 && !inArmed[n];
            diepctl[n] = keep;
            if (arm)
            {
                inArmed[n] = true;
                inSize[n] = dieptsiz[n] & 0x7FFFF;
                txFifo[n].Clear();
                TryCompleteIn(n);
            }
        }

        private void WriteOutCtl(int n, uint value)
        {
            uint keep = value & ~(EpSnak | EpCnak | EpDis);
            if ((value & EpDis) != 0) keep &= ~EpEna;
            doepctl[n] = keep;
        }

        // ==== Interrupts ====

        private uint Gintsts()
        {
            uint v = gintLatched & ~GintCmod; // always device mode
            if (rxFifo.Count > 0) v |= GintRxflvl;
            uint daint = Daint() & Reg(DAINTMSK);
            if ((daint & 0xFFFF) != 0) v |= GintIepint;
            if ((daint >> 16) != 0) v |= GintOepint;
            return v;
        }

        private uint Daint()
        {
            uint v = 0;
            for (int n = 0; n < Eps; n++)
            {
                uint emp = ((Reg(DIEPEMPMSK) >> n) & 1) << 7;
                if (((diepint[n] | InTxfe) & (Reg(DIEPMSK) | emp)) != 0) v |= 1u << n;
                if ((doepint[n] & Reg(DOEPMSK)) != 0) v |= 1u << (16 + n);
            }
            return v;
        }

        private void UpdateIrq()
        {
            bool on = (Reg(GAHBCFG) & 1) != 0 && (Gintsts() & Reg(GINTMSK)) != 0;
            IRQ.Set(on);
        }

        // ==== RX FIFO (host -> device) ====

        private void PushRx(int ep, uint pktsts, byte[] data)
        {
            rxFifo.Enqueue(new RxEntry
            {
                Status = (uint)ep | ((uint)data.Length << 4) | (pktsts << 17),
                Data = data,
            });
        }

        private uint PopRxStatus()
        {
            if (rxFifo.Count == 0) return 0;
            RxEntry e = rxFifo.Dequeue();
            rxData = e.Data;
            rxPos = 0;
            int ep = (int)(e.Status & 0xF);
            uint pktsts = (e.Status >> 17) & 0xF;
            if (pktsts == PktSetupDone)
            {
                doepint[ep] |= OutStup;
            }
            else if (pktsts == PktOutDone)
            {
                doepint[ep] |= OutXfrc;
                doepctl[ep] &= ~EpEna;
            }
            return e.Status;
        }

        private uint PopRxWord()
        {
            uint w = 0;
            for (int i = 0; i < 4; i++)
            {
                if (rxPos < rxData.Length) w |= (uint)rxData[rxPos] << (8 * i);
                rxPos++;
            }
            return w;
        }

        // An OUT packet for an armed endpoint: the data, then (it is the
        // last packet the transfer takes) the transfer-complete entry.
        private void DeliverOut(int ep, byte[] data)
        {
            uint size = doeptsiz[ep] & 0x7FFFF;
            uint pkts = (doeptsiz[ep] >> 19) & 0x3FF;
            size = (uint)Math.Max(0, (int)size - data.Length);
            if (pkts > 0) pkts--;
            doeptsiz[ep] = (doeptsiz[ep] & ~0x1FFFFFFFu) | size | (pkts << 19);
            PushRx(ep, PktOutData, data);
            PushRx(ep, PktOutDone, new byte[0]);
        }

        // ==== TX (device -> host) ====

        private void TryCompleteIn(int n)
        {
            if (!inArmed[n] || suspended || !attached || txFifo[n].Count < inSize[n])
            {
                return;
            }
            byte[] data = txFifo[n].GetRange(0, (int)inSize[n]).ToArray();
            txFifo[n].Clear();
            inArmed[n] = false;
            diepctl[n] &= ~EpEna;
            dieptsiz[n] = 0;
            diepint[n] |= InXfrc;
            if (n == 0) OnEp0In(data);
            else if (n == DataInEp) SendToSocket(data);
            UpdateIrq();
        }

        // ==== The host's control transfers ====

        private void Enqueue(string name, byte[] setup, byte[] outData = null, Action done = null)
        {
            controls.Enqueue(new Control { Name = name, Setup = setup, OutData = outData, Done = done });
        }

        private void Enumerate()
        {
            Enqueue("GET_DESCRIPTOR(device)", new byte[] { 0x80, 0x06, 0x00, 0x01, 0, 0, 0x40, 0 });
            Enqueue("SET_ADDRESS", new byte[] { 0x00, 0x05, 0x07, 0, 0, 0, 0, 0 });
            Enqueue("GET_DESCRIPTOR(config, 9)", new byte[] { 0x80, 0x06, 0x00, 0x02, 0, 0, 0x09, 0 });
            Enqueue("GET_DESCRIPTOR(config)", new byte[] { 0x80, 0x06, 0x00, 0x02, 0, 0, 0xFF, 0 });
            Enqueue("SET_CONFIGURATION(1)", new byte[] { 0x00, 0x09, 0x01, 0, 0, 0, 0, 0 },
                null, () => configured = true);
        }

        private void OpenPort()
        {
            // 115200 8N1, then DTR + RTS: what macOS sends when an app opens
            // the port.
            Enqueue("SET_LINE_CODING", new byte[] { 0x21, 0x20, 0, 0, 0, 0, 0x07, 0 },
                new byte[] { 0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08 });
            Enqueue("SET_CONTROL_LINE_STATE(DTR)", new byte[] { 0x21, 0x22, 0x03, 0, 0, 0, 0, 0 },
                null, () => dtr = true);
        }

        private void ClosePort()
        {
            Enqueue("SET_CONTROL_LINE_STATE(0)", new byte[] { 0x21, 0x22, 0x00, 0, 0, 0, 0, 0 },
                null, () => dtr = false);
        }

        private void TouchPort()
        {
            // The 1200-baud touch: open at 1200 baud, then close (DTR drops
            // while the line coding is 1200).
            Enqueue("SET_LINE_CODING(1200)", new byte[] { 0x21, 0x20, 0, 0, 0, 0, 0x07, 0 },
                new byte[] { 0xB0, 0x04, 0x00, 0x00, 0x00, 0x00, 0x08 });
            Enqueue("SET_CONTROL_LINE_STATE(DTR)", new byte[] { 0x21, 0x22, 0x03, 0, 0, 0, 0, 0 },
                null, () => dtr = true);
            ClosePort();
        }

        private void RunControl()
        {
            if (current == null)
            {
                if (controls.Count == 0 || rxFifo.Count > 0) return;
                current = controls.Dequeue();
                diepctl[0] &= ~EpStall;
                doepctl[0] &= ~EpStall;
                PushRx(0, PktSetupData, current.Setup);
                PushRx(0, PktSetupDone, new byte[0]);
                int len = current.Setup[6] | (current.Setup[7] << 8);
                bool isIn = (current.Setup[0] & 0x80) != 0;
                current.Stage = len == 0 ? Stage.StatusIn : (isIn ? Stage.DataIn : Stage.DataOut);
                return;
            }
            if (((diepctl[0] | doepctl[0]) & EpStall) != 0)
            {
                this.Log(LogLevel.Debug, "USB host: {0} stalled", current.Name);
                FinishControl(false);
                return;
            }
            if (current.Stage == Stage.DataOut && (doepctl[0] & EpEna) != 0 && rxFifo.Count == 0)
            {
                DeliverOut(0, current.OutData ?? new byte[0]);
                current.Stage = Stage.StatusIn;
            }
            else if (current.Stage == Stage.StatusOut && (doepctl[0] & EpEna) != 0 && rxFifo.Count == 0)
            {
                DeliverOut(0, new byte[0]);
                FinishControl(true);
                return;
            }
            if (++current.Waited > 500)
            {
                this.Log(LogLevel.Warning, "USB host: {0} timed out in {1}", current.Name, current.Stage);
                FinishControl(false);
            }
        }

        private void OnEp0In(byte[] data)
        {
            if (current == null) return;
            if (current.Stage == Stage.DataIn)
            {
                current.In.AddRange(data);
                int len = current.Setup[6] | (current.Setup[7] << 8);
                if (data.Length < Ep0Max || current.In.Count >= len) current.Stage = Stage.StatusOut;
            }
            else if (current.Stage == Stage.StatusIn && data.Length == 0)
            {
                FinishControl(true);
            }
        }

        private void FinishControl(bool ok)
        {
            Control done = current;
            current = null;
            if (ok)
            {
                this.Log(LogLevel.Debug, "USB host: {0} done", done.Name);
                done.Done?.Invoke();
            }
        }

        // ==== Time ====

        private void StartTicking()
        {
            if (ticking) return;
            ticking = true;
            machine.ScheduleAction(TimeInterval.FromMilliseconds(1), _ => Tick());
        }

        private void Tick()
        {
            lock (sync)
            {
                if (!attached)
                {
                    bool connectedByFirmware = (Reg(GAHBCFG) & 1) != 0 && (Reg(DCTL) & 2) == 0;
                    if (connectedByFirmware && attachCountdown < 0) attachCountdown = 5;
                    if (attachCountdown > 0 && --attachCountdown == 0)
                    {
                        attached = true;
                        gintLatched |= GintUsbrst | GintEnumdne;
                        Enumerate();
                    }
                }
                else if (!suspended)
                {
                    RunControl();
                    if (configured && (doepctl[DataOutEp] & EpEna) != 0 && rxFifo.Count == 0)
                    {
                        int n = Math.Min(BulkMax, toDevice.Count);
                        n = (int)Math.Min(n, doeptsiz[DataOutEp] & 0x7FFFF);
                        if (n > 0)
                        {
                            byte[] pkt = new byte[n];
                            for (int i = 0; i < n; i++) pkt[i] = toDevice.Dequeue();
                            DeliverOut(DataOutEp, pkt);
                        }
                    }
                    for (int ep = 0; ep < Eps; ep++) TryCompleteIn(ep);
                }
                UpdateIrq();
            }
            machine.ScheduleAction(TimeInterval.FromMilliseconds(1), _ => Tick());
        }

        // ==== Commands (from the command socket's thread) ====

        private string RunCommand(string cmd)
        {
            var doneEv = new ManualResetEventSlim(false);
            uint resetCause = 0;
            machine.LocalTimeSource.ExecuteInNearestSyncedState(_ =>
            {
                lock (sync)
                {
                    switch (cmd)
                    {
                        case "suspend":
                            if (attached && !suspended)
                            {
                                suspended = true;
                                gintLatched |= GintUsbsusp;
                            }
                            break;
                        case "resume":
                            Resume();
                            break;
                        case "open":
                            Resume(); // opening a suspended device wakes it first
                            OpenPort();
                            break;
                        case "close":
                            ClosePort();
                            break;
                        case "touch":
                            Resume();
                            TouchPort();
                            break;
                        case "reset":
                            resetCause = ResetCausePin;
                            break;
                        case "powercycle":
                            resetCause = ResetCausePower;
                            powerCyclePending = true;
                            break;
                    }
                    UpdateIrq();
                }
                doneEv.Set();
            });
            doneEv.Wait(TimeSpan.FromSeconds(5));
            if (resetCause != 0)
            {
                machine.SystemBus.WriteDoubleWord(NextResetCause, resetCause);
                machine.RequestReset();
            }
            lock (sync)
            {
                return $"configured={(configured ? 1 : 0)} dtr={(dtr ? 1 : 0)} suspended={(suspended ? 1 : 0)}";
            }
        }

        private void Resume()
        {
            if (suspended)
            {
                suspended = false;
                gintLatched |= GintWkuint;
            }
        }

        // ==== Sockets ====

        private TcpListener Listen(int port, Action<TcpClient> serve, string name)
        {
            if (port <= 0) return null;
            try
            {
                var listener = new TcpListener(IPAddress.Loopback, port);
                listener.Start();
                new Thread(() =>
                {
                    while (running)
                    {
                        try
                        {
                            TcpClient c = listener.AcceptTcpClient();
                            c.NoDelay = true;
                            new Thread(() => serve(c)) { IsBackground = true, Name = name }.Start();
                        }
                        catch (Exception)
                        {
                            if (!running) return;
                        }
                    }
                }) { IsBackground = true, Name = name + "Accept" }.Start();
                this.Log(LogLevel.Info, "{0} listening on 127.0.0.1:{1}", name, port);
                return listener;
            }
            catch (Exception ex)
            {
                this.Log(LogLevel.Warning, "Could not listen on port {0}: {1}", port, ex.Message);
                return null;
            }
        }

        private void DataLoop(TcpClient c)
        {
            NetworkStream s = c.GetStream();
            lock (sync)
            {
                dataOwners.Add(s);
                dataStream = s;
                toDevice.Clear();
            }
            var buf = new byte[1024];
            try
            {
                int n;
                while (running && (n = s.Read(buf, 0, buf.Length)) > 0)
                {
                    lock (sync)
                    {
                        if (dataStream != s) continue; // another app has the port
                        for (int i = 0; i < n; i++) toDevice.Enqueue(buf[i]);
                    }
                }
            }
            catch (Exception) { }
            lock (sync)
            {
                dataOwners.Remove(s);
                if (dataStream == s)
                {
                    dataStream = dataOwners.Count > 0 ? dataOwners[dataOwners.Count - 1] : null;
                    toDevice.Clear();
                }
            }
            c.Close();
        }

        private void SendToSocket(byte[] data)
        {
            if (data.Length == 0 || dataStream == null) return;
            try { dataStream.Write(data, 0, data.Length); } catch (Exception) { } // DataLoop sees the close
        }

        private void CommandLoop(TcpClient c)
        {
            try
            {
                using (var reader = new StreamReader(c.GetStream(), Encoding.ASCII))
                using (var writer = new StreamWriter(c.GetStream(), Encoding.ASCII) { AutoFlush = true, NewLine = "\n" })
                {
                    string line;
                    while (running && (line = reader.ReadLine()) != null)
                    {
                        writer.WriteLine(RunCommand(line.Trim()));
                    }
                }
            }
            catch (Exception) { }
            c.Close();
        }

        // ==== Helpers ====

        private uint Reg(long offset) => regs.TryGetValue(offset, out uint v) ? v : 0u;

        private static bool TryEp(long offset, long baseOffset, out int n, out long reg)
        {
            n = 0;
            reg = 0;
            if (offset < baseOffset || offset >= baseOffset + Eps * EpStride) return false;
            n = (int)((offset - baseOffset) / EpStride);
            reg = (offset - baseOffset) % EpStride;
            return true;
        }
    }
}
