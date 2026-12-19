// Tests of downloading deck firmware from GitHub releases, model state, and
// what an install would be. Release list parsing and SHA256SUMS rules are
// tested in Embr (ReleaseCatalogTest) and AppCoreTest.

using System.Net;
using System.Security.Cryptography;
using System.Text;
using VmxDeck.Bridge;
using Xunit;

namespace VmxDeck.Kit.Tests;

public sealed class FirmwareReleasesTests
{
    // A minimal GitHub "list releases" response for download and model tests.
    private const string ReleasesJson = """
        [
          {"tag_name": "v0.5.0", "draft": false, "prerelease": false, "published_at": "2027-01-01T00:00:00Z",
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/050/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.5.0-blackpill-f411.embr", "browser_download_url": "https://example.invalid/050/fw.embr"}]}
        ]
        """;

    private static readonly ClientInfo Deck =
        new(1, ClientKind.Serial, ClientState.Connected, "", "", 0, "")
        {
            FirmwareVersionCode = 0x0005_0000,
            BoardId = 0x0F41_1B01,
            BoardReleaseTag = "blackpill-f411",
        };

    [Fact]
    public void SaysWhatAnInstallWouldBe()
    {
        Assert.Equal(FirmwareInstallKind.Update, FirmwarePackage.KindOfInstall(0x0005_0001, Deck));
        Assert.Equal(FirmwareInstallKind.Reinstall, FirmwarePackage.KindOfInstall(0x0005_0000, Deck));
        Assert.Equal(FirmwareInstallKind.Downgrade, FirmwarePackage.KindOfInstall(0x0004_0000, Deck));
        Assert.Equal(FirmwareInstallKind.Update,
                     FirmwarePackage.KindOfInstall(0x0004_0000, Deck with { FirmwareVersionCode = 0 }));

        var package = new FirmwarePackage("0.5.0", 0x0005_0000, 0x0F41_1B01);
        Assert.True(package.Fits(Deck));
        Assert.False(package.Fits(Deck with { BoardId = 0x0F40_1B01 }));
        Assert.True(package.Fits(Deck with { BoardId = 0 }), "its bootloader still checks the board");

        // Cross-ISA mismatch on RP2350.
        var armPkg = new FirmwarePackage("0.6.0", 0x0006_0000, 0x2350_0A01);
        var riscvPkg = new FirmwarePackage("0.6.0", 0x0006_0000, 0x2350_0501);
        var picoArm = Deck with { BoardId = 0x2350_0A01, BoardReleaseTag = "pico2-rp2350-arm" };
        var picoRiscv = Deck with { BoardId = 0x2350_0501, BoardReleaseTag = "pico2-rp2350-riscv" };
        Assert.True(armPkg.Fits(picoArm));
        Assert.False(armPkg.Fits(picoRiscv));
        Assert.True(riscvPkg.Fits(picoRiscv));
        Assert.False(riscvPkg.Fits(picoArm));
    }

    [Fact]
    public async Task DownloadsOnlyWhatMatchesTheSums()
    {
        var body = Encoding.ASCII.GetBytes("not really a package");
        var sum = Convert.ToHexStringLower(SHA256.HashData(body));
        var release = FirmwareRelease.Parse(ReleasesJson)[0];
        var cache = Path.Combine(Path.GetTempPath(), $"vmxdeck-fw-test-{Guid.NewGuid():N}");
        try
        {
            var good = new FirmwareReleaseSource(Fake(body, $"{sum}  {release.AssetName}\n"), cache);
            var file = await good.DownloadAsync(release);
            Assert.Equal(body, await File.ReadAllBytesAsync(file));

            var tampered = new FirmwareReleaseSource(Fake([.. body, 0], $"{sum}  {release.AssetName}\n"), cache);
            await Assert.ThrowsAsync<InvalidDataException>(() => tampered.DownloadAsync(release));
            var unlisted = new FirmwareReleaseSource(Fake(body, $"{sum}  other.embr\n"), cache);
            await Assert.ThrowsAsync<InvalidDataException>(() => unlisted.DownloadAsync(release));
        }
        finally
        {
            if (Directory.Exists(cache))
            {
                Directory.Delete(cache, recursive: true);
            }
        }
    }

    [Fact]
    public async Task TheModelListsReleasesForADecksBoard()
    {
        using var model = new VmxDeckModel(
            mockMixer: true, post: a => a(), firmwarePackage: "",
            releaseSource: new FirmwareReleaseSource(Fake([], "", ReleasesJson)));
        Assert.Equal(FirmwareReleasesState.NotLoaded, model.FirmwareReleasesState);
        await model.LoadFirmwareReleasesAsync();
        Assert.Equal(FirmwareReleasesState.Loaded, model.FirmwareReleasesState);
        Assert.Equal("0.5.0", Assert.Single(model.FirmwareReleasesFor(Deck)).Version);
        Assert.Empty(model.FirmwareReleasesFor(Deck with { BoardReleaseTag = "" }));
        Assert.Empty(model.FirmwareReleasesFor(Deck with { BoardReleaseTag = "other-board" }));
        Assert.Null(model.BundledFirmware);
        Assert.False(model.InstallBundledFirmware(Deck), "nothing bundled, and the deck can't take it");

        using var offline = new VmxDeckModel(
            mockMixer: true, post: a => a(), firmwarePackage: "",
            releaseSource: new FirmwareReleaseSource(Fake([], "", releasesJson: null)));
        await offline.LoadFirmwareReleasesAsync();
        Assert.Equal(FirmwareReleasesState.Failed, offline.FirmwareReleasesState);
        Assert.NotEmpty(offline.FirmwareReleasesError);
    }

    // An HttpClient that answers SHA256SUMS with sums, the releases API with
    // releasesJson (404 if null), and anything else with body.
    private static HttpClient Fake(byte[] body, string sums, string? releasesJson = null) =>
        new(new FakeHandler(request =>
        {
            var path = request.RequestUri!.AbsolutePath;
            if (path.EndsWith("/SHA256SUMS", StringComparison.Ordinal))
            {
                return new HttpResponseMessage(HttpStatusCode.OK) { Content = new StringContent(sums) };
            }
            if (path.EndsWith("/releases", StringComparison.Ordinal))
            {
                return releasesJson is null
                    ? new HttpResponseMessage(HttpStatusCode.NotFound)
                    : new HttpResponseMessage(HttpStatusCode.OK) { Content = new StringContent(releasesJson) };
            }
            return new HttpResponseMessage(HttpStatusCode.OK) { Content = new ByteArrayContent(body) };
        }));

    private sealed class FakeHandler(Func<HttpRequestMessage, HttpResponseMessage> answer) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancel) =>
            Task.FromResult(answer(request));
    }
}
