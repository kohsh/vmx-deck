// Tests of listing deck firmware from GitHub releases, checking downloads,
// and what an install would be.

using System.Net;
using System.Security.Cryptography;
using System.Text;
using VmxDeck.Bridge;
using Xunit;

namespace VmxDeck.Kit.Tests;

public sealed class FirmwareReleasesTests
{
    // A trimmed GitHub "list releases" response.
    private const string ReleasesJson = """
        [
          {"tag_name": "v0.6.0-rc1", "draft": false, "prerelease": true, "published_at": "2027-01-02T00:00:00Z",
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/rc/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.6.0-blackpill-f411.embr", "browser_download_url": "https://example.invalid/rc/fw.embr"}]},
          {"tag_name": "v0.4.0", "draft": false, "prerelease": false, "published_at": "2026-12-12T00:00:00Z",
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/040/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.4.0-blackpill-f411.hex", "browser_download_url": "https://example.invalid/040/fw.hex"}]},
          {"tag_name": "v0.5.0", "draft": false, "prerelease": false, "published_at": "2027-01-01T00:00:00Z",
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/050/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.5.0-blackpill-f411.embr", "browser_download_url": "https://example.invalid/050/fw.embr"},
             {"name": "vmxdeck-firmware-0.5.0-blackpill-f411-full.hex", "browser_download_url": "https://example.invalid/050/full.hex"}]},
          {"tag_name": "v0.5.1", "draft": true, "prerelease": false, "published_at": null,
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/051/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.5.1-blackpill-f411.embr", "browser_download_url": "https://example.invalid/051/fw.embr"}]},
          {"tag_name": "v0.4.5", "draft": false, "prerelease": false, "published_at": "2026-12-20T00:00:00Z",
           "assets": [
             {"name": "vmxdeck-firmware-0.4.5-blackpill-f411.embr", "browser_download_url": "https://example.invalid/045/fw.embr"}]}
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
    public void ListsPublishedPackagesWithSums()
    {
        var releases = FirmwareRelease.Parse(ReleasesJson);
        // No pre-release, draft, release without SHA256SUMS, or release
        // without a package (v0.4.0 came before the bootloader).
        var release = Assert.Single(releases);
        Assert.Equal("0.5.0", release.Version);
        Assert.Equal("blackpill-f411", release.BoardTag);
        Assert.Equal("v0.5.0", release.Tag);
        Assert.Equal(0x0005_0000U, release.VersionCode);
        Assert.Equal("https://example.invalid/050/SHA256SUMS", release.SumsUrl.ToString());
        Assert.NotNull(release.PublishedAt);
    }

    [Fact]
    public void ReadsVersionsAndSums()
    {
        Assert.Equal(0x0102_0003U, FirmwareRelease.VersionCodeOf("1.2.3"));
        Assert.Null(FirmwareRelease.VersionCodeOf("1.2"));
        Assert.Null(FirmwareRelease.VersionCodeOf("1.300.0"));
        const string sums = "ab12  vmxdeck-firmware-0.5.0-blackpill-f411.elf\n"
                            + "CD34 *vmxdeck-firmware-0.5.0-blackpill-f411.embr\n";
        Assert.Equal("cd34", FirmwareRelease.SumFor("vmxdeck-firmware-0.5.0-blackpill-f411.embr", sums));
        Assert.Null(FirmwareRelease.SumFor("missing.embr", sums));
    }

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
