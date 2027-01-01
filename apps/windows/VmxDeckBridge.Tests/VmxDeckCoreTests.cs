// Tests of VmxDeck.Bridge.VmxDeckCore on the mock mixer: settings, the mixer model
// and commands, the wake event, peaks, and the TCP and web sources.

using System.Net.Sockets;
using System.Security.Cryptography;
using VmxDeck.Bridge;
using Xunit;

namespace VmxDeck.Bridge.Tests;

public sealed class VmxDeckCoreTests : IDisposable
{
    private readonly VmxDeckCore _core;

    public VmxDeckCoreTests()
    {
        var core = VmxDeckCore.Create(true, "");
        Assert.True(core is not null, VmxDeckCore.LastCreateError);
        _core = core!;
    }

    public void Dispose() => _core.Dispose();

    /// <summary>Settings that start nothing but the mixer: no serial port,
    /// and no web mixer, whose default port (8080) a running VMX Deck holds.</summary>
    private static Settings Quiet() => new() { SerialEnabled = false, WebEnabled = false };

    /// <summary>Polls <paramref name="done"/> for up to three seconds.</summary>
    private static bool WaitUntil(Func<bool> done)
    {
        var deadline = DateTime.UtcNow + TimeSpan.FromSeconds(3);
        while (DateTime.UtcNow < deadline)
        {
            if (done())
            {
                return true;
            }
            Thread.Sleep(5);
        }
        return done();
    }

    [Fact]
    public void NewSettingsHoldAppCoresDefaults()
    {
        var settings = new Settings();
        Assert.True(settings.SerialEnabled);
        Assert.Equal("", settings.SerialPort);
        Assert.Equal(115200U, settings.SerialBaudRate);
        Assert.False(settings.TcpEnabled);
        Assert.Equal("127.0.0.1", settings.TcpBindHost);
        Assert.Equal((ushort)9000, settings.TcpPort);
        Assert.Equal(8U, settings.MaxTcpClients);
        Assert.True(settings.WebEnabled);
        Assert.Equal("0.0.0.0", settings.WebBindHost);
        Assert.Equal((ushort)8080, settings.WebPort);
        Assert.True(settings.RequirePairing);
        Assert.Equal("", settings.PairingFile);
    }

    [Fact]
    public void OffersPairingCodes()
    {
        Assert.True(_core.Start(Quiet()), _core.LastError);
        var offer = Assert.IsType<PairingOffer>(_core.BeginPairing());
        Assert.Equal(6, offer.Code.Length);
        Assert.True(offer.ExpiresAt > DateTimeOffset.UtcNow);
        Assert.Equal(offer.QrSize * offer.QrSize, offer.QrModules.Length);
        _core.CancelPairing();
        Assert.Empty(_core.GetPairedClients());
        Assert.False(_core.RevokePairedClient("nobody"));
        _core.Stop();
    }

    [Fact]
    public void SettingsRoundTripThroughUtf8()
    {
        var settings = Quiet();
        settings.SerialPort = "COM5 üß ♫";
        Assert.True(_core.Start(settings), _core.LastError);
        Assert.True(_core.IsRunning);
        Assert.Equal(settings.SerialPort, _core.CurrentSettings.SerialPort);
        _core.Stop();
        Assert.False(_core.IsRunning);
    }

    [Fact]
    public void ReadsTheMockMixer()
    {
        Assert.True(_core.Start(Quiet()), _core.LastError);
        var snapshot = _core.GetMixerSnapshot();
        var speakers = Assert.Single(snapshot.Devices, d => d.Id == "mock-speakers");
        Assert.Equal("Mock Speakers", speakers.Name);
        Assert.True(speakers.IsDefault);
        Assert.Equal(DeviceState.Active, speakers.State);
        Assert.Equal(0.75F, speakers.Volume, 3);
        Assert.Contains(snapshot.Sessions, s => s.DeviceId == "mock-speakers" && s.Id == "mock-music");
    }

    [Fact]
    public void CommandsChangeTheMixerAndRaiseWake()
    {
        using var woken = new ManualResetEventSlim();
        _core.Wake += (_, _) => woken.Set();
        Assert.True(_core.Start(Quiet()), _core.LastError);
        _core.TakeMixerChanges();
        woken.Reset();

        Assert.Equal(CommandStatus.Ok, _core.SetDeviceVolume("mock-speakers", 0.25F));
        Assert.Equal(CommandStatus.Ok, _core.SetSessionMute("mock-speakers", "mock-music", true));
        Assert.True(woken.Wait(TimeSpan.FromSeconds(3)), "Wake was raised");
        Assert.True(WaitUntil(() =>
        {
            var snapshot = _core.GetMixerSnapshot();
            return snapshot.Devices.Exists(d => d.Id == "mock-speakers" && Math.Abs(d.Volume - 0.25F) < 0.001F)
                && snapshot.Sessions.Exists(s => s.Id == "mock-music" && s.IsMuted);
        }));
        Assert.True(WaitUntil(_core.TakeMixerChanges));

        Assert.Equal(CommandStatus.UnknownTarget, _core.SetDeviceVolume("no-such-device", 0.5F));
        Assert.Equal(CommandStatus.UnknownTarget, _core.SetSessionVolume("mock-speakers", "nope", 0.5F));
        Assert.Equal(CommandStatus.InvalidValue, _core.SetDeviceVolume("mock-speakers", float.NaN));
    }

    [Fact]
    public void SamplesPeaksOnlyWhenAsked()
    {
        Assert.True(_core.Start(Quiet()), _core.LastError);
        _core.SetPeakPeriodMs(20);
        List<Peak> peaks = [];
        Assert.True(WaitUntil(() =>
        {
            peaks.AddRange(_core.TakePeaks());
            return peaks.Exists(p => p.Target == PeakTarget.Device)
                && peaks.Exists(p => p.Target == PeakTarget.Session);
        }));
        Assert.All(peaks, p => Assert.InRange(p.Level, 0.0F, 1.0F));
        Assert.Contains(peaks, p => p.Target == PeakTarget.Session && p.SessionId.Length > 0);
    }

    [Fact]
    public void ServesTcpClients()
    {
        var settings = Quiet();
        settings.TcpEnabled = true;
        settings.TcpPort = 0;
        Assert.True(_core.Start(settings), _core.LastError);
        var tcp = _core.GetClientSnapshot().Tcp;
        Assert.Equal(NetworkSourceState.Listening, tcp.State);
        Assert.StartsWith("tcp://127.0.0.1:", tcp.Endpoint);
        Assert.Equal(SerialSourceState.Off, _core.GetClientSnapshot().Serial.State);

        var port = int.Parse(tcp.Endpoint[(tcp.Endpoint.LastIndexOf(':') + 1)..]);
        using var client = new TcpClient();
        client.Connect("127.0.0.1", port);
        Assert.True(WaitUntil(() => _core.GetClientSnapshot().Clients.Exists(c => c.Kind == ClientKind.Tcp)));
        Assert.True(_core.TakeClientChanges());
    }

    [Fact]
    public async Task ServesTheWebMixerPage()
    {
        var settings = Quiet();
        settings.WebEnabled = true;
        settings.WebBindHost = "127.0.0.1";
        settings.WebPort = 0;
        Assert.True(_core.Start(settings), _core.LastError);
        var web = _core.GetClientSnapshot().Web;
        Assert.Equal(NetworkSourceState.Listening, web.State);
        Assert.StartsWith("http://127.0.0.1:", web.Endpoint);

        using var http = new HttpClient();
        var page = await http.GetStringAsync(web.Endpoint + "/");
        Assert.Contains("<html", page, StringComparison.OrdinalIgnoreCase);
    }

    [Fact]
    public void ReportsABadBind()
    {
        var settings = Quiet();
        settings.TcpEnabled = true;
        settings.TcpBindHost = "not-an-address";
        Assert.False(_core.Start(settings));
        Assert.Equal(NetworkSourceState.Error, _core.GetClientSnapshot().Tcp.State);
        Assert.NotEqual("", _core.LastError);
    }

    [Fact]
    public void ADisposedCoreAnswersHarmlessly()
    {
        var core = VmxDeckCore.Create(true, "")!;
        Assert.True(core.Start(Quiet()));
        core.Dispose();
        Assert.False(core.IsRunning);
        Assert.Empty(core.GetMixerSnapshot().Devices);
        Assert.Equal(CommandStatus.BackendFailed, core.SetDeviceVolume("mock-speakers", 0.5F));
        Assert.False(core.TakeMixerChanges());
        Assert.Empty(core.TakePeaks());
        Assert.Equal(SerialSourceState.Off, core.GetClientSnapshot().Serial.State);
        Assert.False(core.SetFirmwareDirectory(""));
        Assert.Null(core.BundledFirmwareForBoard(0x0F411B01U));
    }

    [Fact]
    public void LoadsMultiBoardFirmwareDirectory()
    {
        var dir = Path.Combine(Path.GetTempPath(), $"vmxdeck-bridge-fw-{Guid.NewGuid():N}");
        Directory.CreateDirectory(dir);
        try
        {
            (uint id, string tag, uint version)[] boards =
            [
                (0x0F41_1B01U, "blackpill-f411", 0x0006_0001U),
                (0x0474_0B01U, "weact-g474", 0x0006_0002U),
                (0x2350_0A01U, "pico2-rp2350-arm", 0x0006_0003U),
                (0x2350_0501U, "pico2-rp2350-riscv", 0x0006_0004U),
                (0xE532_9401U, "esp32p4-pico", 0x0006_0005U),
                (0xE532_5301U, "esp32s3-feather", 0x0006_0006U),
            ];
            foreach (var (id, tag, version) in boards)
            {
                File.WriteAllBytes(Path.Combine(dir, $"{tag}.embr"), MakeTestEmbrPackage(id, version));
            }
            File.WriteAllText(Path.Combine(dir, "ignored.embr"), "not-a-package");

            Assert.True(_core.SetFirmwareDirectory(dir));
            foreach (var (id, _, version) in boards)
            {
                var pkg = _core.BundledFirmwareForBoard(id);
                Assert.NotNull(pkg);
                Assert.Equal(id, pkg!.BoardId);
                Assert.Equal(version, pkg.VersionCode);
            }
            Assert.Null(_core.BundledFirmwareForBoard(0x1234_5678U));
            Assert.Null(_core.BundledFirmwareForBoard(0U));
            Assert.False(_core.SetFirmwareDirectory(Path.Combine(dir, "missing")));
            Assert.Null(_core.BundledFirmwareForBoard(0x0F41_1B01U));
        }
        finally
        {
            if (Directory.Exists(dir))
            {
                Directory.Delete(dir, recursive: true);
            }
        }
    }

    private static byte[] MakeTestEmbrPackage(uint boardId, uint version)
    {
        var body = new byte[64];
        Array.Fill(body, (byte)0x5A);
        var header = new byte[256];
        Array.Fill(header, (byte)0xFF);
        static void PutU16(byte[] buf, int off, ushort v)
        {
            buf[off] = (byte)(v & 0xFF);
            buf[off + 1] = (byte)((v >> 8) & 0xFF);
        }
        static void PutU32(byte[] buf, int off, uint v)
        {
            buf[off] = (byte)(v & 0xFF);
            buf[off + 1] = (byte)((v >> 8) & 0xFF);
            buf[off + 2] = (byte)((v >> 16) & 0xFF);
            buf[off + 3] = (byte)((v >> 24) & 0xFF);
        }
        static uint Crc32Mpeg2(ReadOnlySpan<byte> bytes)
        {
            var crc = 0xFFFF_FFFFU;
            for (var i = 0; i + 4 <= bytes.Length; i += 4)
            {
                var w = (uint)bytes[i]
                        | ((uint)bytes[i + 1] << 8)
                        | ((uint)bytes[i + 2] << 16)
                        | ((uint)bytes[i + 3] << 24);
                crc ^= w;
                for (var b = 0; b < 32; b++)
                {
                    crc = (crc & 0x8000_0000U) != 0 ? ((crc << 1) ^ 0x04C1_1DB7U) : (crc << 1);
                }
            }
            return crc;
        }

        PutU32(header, 0, 0x5746_4D45U);
        PutU16(header, 4, 1);
        PutU16(header, 6, 256);
        PutU32(header, 8, boardId);
        PutU32(header, 12, 0x0801_0200U);
        PutU32(header, 16, (uint)body.Length);
        PutU32(header, 20, Crc32Mpeg2(body));
        SHA512.HashData(body).AsSpan(0, 32).CopyTo(header.AsSpan(24, 32));
        PutU32(header, 56, version);
        PutU32(header, 60, 0U);
        PutU16(header, 64, 0);
        PutU16(header, 66, 0);
        Array.Clear(header, 68, 20);
        PutU16(header, 128, 0);
        header[130] = 0;
        Array.Clear(header, 132, 64);
        PutU32(header, 252, Crc32Mpeg2(header.AsSpan(4, 248)));

        var outBytes = new byte[header.Length + body.Length];
        header.CopyTo(outBytes, 0);
        body.CopyTo(outBytes, header.Length);
        return outBytes;
    }
}
