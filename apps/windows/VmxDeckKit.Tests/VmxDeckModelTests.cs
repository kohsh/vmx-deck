// Tests of VmxDeckModel on the mock mixer.

using System.Collections.Concurrent;
using System.ComponentModel;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using VmxDeck.Bridge;
using Xunit;

namespace VmxDeck.Kit.Tests;

public sealed class VmxDeckModelTests : IDisposable
{
    // Stands in for the UI thread: the model posts its wake hops here and
    // the test runs them.
    private readonly ConcurrentQueue<Action> _posted = new();
    private readonly VmxDeckModel _model;

    public VmxDeckModelTests()
    {
        _model = new VmxDeckModel(mockMixer: true, post: _posted.Enqueue);
        Assert.True(_model.IsAvailable, _model.LastError);
    }

    public void Dispose() => _model.Dispose();

    private static HostSettings Quiet() => new() { SerialEnabled = false, WebEnabled = false };

    /// <summary>Runs posted hops until <paramref name="done"/> holds, for up
    /// to three seconds.</summary>
    private bool PumpUntil(Func<bool> done)
    {
        var deadline = DateTime.UtcNow + TimeSpan.FromSeconds(3);
        while (DateTime.UtcNow < deadline)
        {
            while (_posted.TryDequeue(out var action))
            {
                action();
            }
            if (done())
            {
                return true;
            }
            Thread.Sleep(5);
        }
        return done();
    }

    [Fact]
    public void OffersNoFirmwareWithoutAPackage()
    {
        using var model = new VmxDeckModel(mockMixer: true, post: _posted.Enqueue, firmwarePackage: "nonexistent-client.embr");
        Assert.Equal("", model.BundledFirmwareVersion);
        Assert.Equal(FirmwareUpdateStep.Idle, model.FirmwareUpdate.Step);
        Assert.False(model.FirmwareUpdate.IsRunning);
        Assert.Equal("Updated to 1.2.3", (FirmwareUpdateInfo.Idle with { Step = FirmwareUpdateStep.Succeeded, Version = "1.2.3" }).StepText);
    }

    [Fact]
    public void ReadsTheMockMixerSorted()
    {
        Assert.True(_model.Start(Quiet()), _model.LastError);
        Assert.True(_model.IsRunning);
        Assert.Equal("Mock Speakers", _model.Devices[0].Name);
        Assert.True(_model.Devices[0].IsDefault);
        var sessions = _model.SessionsOn(_model.Devices[0]);
        Assert.Equal(["Mock Browser", "Mock Music"], sessions.Select(s => s.Name).ToArray());
        Assert.All(sessions, s => Assert.True(s.IsControllable));
        Assert.Equal(SerialSourceState.Off, _model.Serial.State);
    }

    [Fact]
    public void CommandsComeBackThroughTheWake()
    {
        Assert.True(_model.Start(Quiet()));
        List<string> changed = [];
        _model.PropertyChanged += (_, e) => changed.Add(e.PropertyName!);
        var speakers = _model.Devices[0];
        var music = _model.SessionsOn(speakers).Single(s => s.Name == "Mock Music");

        _model.SetVolume(speakers, 0.3F);
        _model.SetMuted(music, true);
        Assert.True(PumpUntil(() =>
            Math.Abs(_model.Devices[0].Volume - 0.3F) < 0.001F
            && _model.Sessions.Single(s => s.Key == music.Key).IsMuted));
        Assert.Contains(nameof(VmxDeckModel.Devices), changed);
        Assert.Contains(nameof(VmxDeckModel.Sessions), changed);

        var gone = speakers with { Id = "no-such-device" };
        var e = Assert.Throws<MixerCommandException>(() => _model.SetVolume(gone, 0.5F));
        Assert.Equal(CommandStatus.UnknownTarget, e.Status);
    }

    [Fact]
    public void PeaksFlowOnlyWhileActive()
    {
        Assert.True(_model.Start(Quiet()));
        var speakers = _model.Devices[0];
        var music = _model.SessionsOn(speakers).Single(s => s.Name == "Mock Music");
        _model.SetPeaksActive(true);
        Assert.True(PumpUntil(() =>
        {
            _model.PollPeaks();
            return _model.Peaks.ContainsKey(PeakKeys.Device(speakers.Id))
                && _model.Peaks.ContainsKey(PeakKeys.Session(music.DeviceId, music.SessionId));
        }));
        _model.SetPeaksActive(false);
        Assert.Empty(_model.Peaks);
    }

    [Fact]
    public void ListsNetworkClientsAndTheirSource()
    {
        Assert.True(_model.Start(Quiet() with { TcpEnabled = true, TcpPort = 0 }));
        Assert.Equal(NetworkSourceState.Listening, _model.Tcp.State);
        var port = int.Parse(_model.Tcp.Endpoint[(_model.Tcp.Endpoint.LastIndexOf(':') + 1)..]);

        using var client = new TcpClient();
        client.Connect("127.0.0.1", port);
        Assert.True(PumpUntil(() => _model.Clients.Any(c => c.Kind == ClientKind.Tcp)));
        Assert.StartsWith("127.0.0.1:", ConnectionText.ClientTitle(_model.Clients[0]));

        // Switching network clients off drops the client, but not the mixer.
        Assert.True(_model.Apply(_model.Settings with { TcpEnabled = false }));
        Assert.True(PumpUntil(() => _model.Clients.Count == 0));
        Assert.Equal(NetworkSourceState.Off, _model.Tcp.State);
        Assert.NotEmpty(_model.Devices);
    }

    [Fact]
    public async Task ServesTheWebMixerWhenAsked()
    {
        Assert.True(_model.Start(Quiet() with { WebEnabled = true, WebBindHost = HostSettings.Loopback, WebPort = 0 }));
        Assert.Equal(NetworkSourceState.Listening, _model.Web.State);
        var urls = LocalNetwork.WebMixerUrls(_model.Web.Endpoint, LocalNetwork.Ipv4Addresses());
        var url = Assert.Single(urls);

        using var socket = new System.Net.WebSockets.ClientWebSocket();
        await socket.ConnectAsync(new Uri(url.Replace("http://", "ws://") + "/ws"), CancellationToken.None);
        Assert.True(PumpUntil(() => _model.Clients.Any(c => c.Kind == ClientKind.Web)));

        Assert.True(_model.Apply(_model.Settings with { WebEnabled = false }));
        Assert.Equal(NetworkSourceState.Off, _model.Web.State);
        Assert.True(PumpUntil(() => _model.Clients.Count == 0));
    }

    [Fact]
    public void ReportsABadBind()
    {
        Assert.False(_model.Start(Quiet() with { TcpEnabled = true, TcpBindHost = "not-an-address" }));
        Assert.Equal(NetworkSourceState.Error, _model.Tcp.State);
        Assert.Equal("Error", ConnectionText.Network(_model.Tcp, "tcp://").Text);
        Assert.NotEqual("", _model.LastError);
    }

    [Fact]
    public void CoalescesWakesIntoOneHop()
    {
        Assert.True(_model.Start(Quiet()));
        var speakers = _model.Devices[0];
        for (var i = 0; i < 20; i++)
        {
            _model.SetVolume(speakers, i / 20.0F);
        }
        Thread.Sleep(100);
        Assert.InRange(_posted.Count, 1, 2);
    }

    [Fact]
    public void RaisesPropertyChangedOnlyForChanges()
    {
        Assert.True(_model.Start(Quiet()));
        List<string> changed = [];
        PropertyChangedEventHandler handler = (_, e) => changed.Add(e.PropertyName!);
        _model.PropertyChanged += handler;
        _model.Refresh();
        Assert.Empty(changed);
        _model.PropertyChanged -= handler;
    }

    [Fact]
    public async Task LoadsMultiBoardFirmwareDirectoryAndMatchesPerBoard()
    {
        var dir = Path.Combine(Path.GetTempPath(), $"vmxdeck-kit-fw-{Guid.NewGuid():N}");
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

            const string json = """
                [
                  {"tag_name": "v0.6.3", "draft": false, "prerelease": false, "published_at": "2027-02-01T00:00:00Z",
                   "assets": [
                     {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/063/SHA256SUMS"},
                     {"name": "vmxdeck-firmware-0.6.3-pico2-rp2350-arm.embr", "browser_download_url": "https://example.invalid/063/arm.embr"},
                     {"name": "vmxdeck-firmware-0.6.3-pico2-rp2350-riscv.embr", "browser_download_url": "https://example.invalid/063/rv.embr"}]},
                  {"tag_name": "v0.6.4", "draft": false, "prerelease": false, "published_at": "2027-02-02T00:00:00Z",
                   "assets": [
                     {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/064/SHA256SUMS"},
                     {"name": "vmxdeck-firmware-0.6.4-pico2-rp2350-arm.embr", "browser_download_url": "https://example.invalid/064/arm.embr"},
                     {"name": "vmxdeck-firmware-0.6.4-pico2-rp2350-riscv.embr", "browser_download_url": "https://example.invalid/064/rv.embr"}]}
                ]
                """;
            using var http = new HttpClient(new StaticReleasesHandler(json));
            using var model = new VmxDeckModel(
                mockMixer: true, post: _posted.Enqueue, firmwareDirectory: dir,
                releaseSource: new FirmwareReleaseSource(http));
            await model.LoadFirmwareReleasesAsync();
            Assert.Equal(FirmwareReleasesState.Loaded, model.FirmwareReleasesState);

            foreach (var (id, tag, version) in boards)
            {
                var deck = new ClientInfo(id, ClientKind.Serial, ClientState.Connected, "", "", 0, "")
                {
                    BoardId = id,
                    BoardReleaseTag = tag,
                };
                var pkg = model.BundledFirmwareFor(deck);
                Assert.NotNull(pkg);
                Assert.Equal(id, pkg!.BoardId);
                Assert.Equal(version, pkg.VersionCode);
            }

            var armDeck = new ClientInfo(1, ClientKind.Serial, ClientState.Connected, "", "", 0, "")
            {
                BoardId = 0x2350_0A01U,
                BoardReleaseTag = "pico2-rp2350-arm",
            };
            var riscvDeck = armDeck with { Id = 2, BoardId = 0x2350_0501U, BoardReleaseTag = "pico2-rp2350-riscv" };
            Assert.Equal("0.6.4", Assert.Single(model.FirmwareReleasesFor(armDeck)).Version);
            Assert.Equal("0.6.3", Assert.Single(model.FirmwareReleasesFor(riscvDeck)).Version);
            Assert.Null(model.BundledFirmwareFor(armDeck with { BoardId = 0x1234_5678U }));
            Assert.Null(model.BundledFirmwareFor(armDeck with { BoardId = 0U }));
        }
        finally
        {
            if (Directory.Exists(dir))
            {
                Directory.Delete(dir, recursive: true);
            }
        }
    }

    private sealed class StaticReleasesHandler(string json) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancel) =>
            Task.FromResult(new HttpResponseMessage(HttpStatusCode.OK) { Content = new StringContent(json) });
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
