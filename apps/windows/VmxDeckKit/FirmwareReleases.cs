// Deck firmware from the project's GitHub releases: the versions a deck can
// be moved to besides the one the app bundles. The release list rules and
// SHA256SUMS verification live in Embr's ReleaseCatalog (via VmxDeckCore);
// this file only fetches over HTTPS and caches verified downloads.

using System.Globalization;
using System.Net.Http.Headers;
using VmxDeck.Bridge;

namespace VmxDeck.Kit;

/// <summary>A deck firmware package published with a GitHub release.</summary>
/// <param name="Version">"0.5.0".</param>
/// <param name="VersionCode">Packed (major &lt;&lt; 24 | minor &lt;&lt; 16 | patch), for comparing.</param>
/// <param name="BoardTag">The board the package is for, as asset names tag it ("blackpill-f411").</param>
/// <param name="Tag">The release's tag ("v0.5.0").</param>
/// <param name="AssetName">The package file's name.</param>
/// <param name="AssetUrl">Where to download the package.</param>
/// <param name="SumsUrl">Where to download the release's SHA256SUMS.</param>
/// <param name="PublishedAt">When the release was published.</param>
public sealed record FirmwareRelease(
    string Version,
    uint VersionCode,
    string BoardTag,
    string Tag,
    string AssetName,
    Uri AssetUrl,
    Uri SumsUrl,
    DateTimeOffset? PublishedAt)
{
    /// <summary>The firmware packages in a GitHub "list releases" response,
    /// parsed and ordered by <see cref="VmxDeckCore.ParseGitHubFirmwareReleases"/>.</summary>
    /// <param name="releasesJson">The raw JSON body from GitHub's releases API.</param>
    /// <exception cref="InvalidDataException">The JSON could not be parsed as a release list.</exception>
    public static IReadOnlyList<FirmwareRelease> Parse(string releasesJson)
    {
        var result = VmxDeckCore.ParseGitHubFirmwareReleases(releasesJson);
        if (!result.Ok)
        {
            throw new InvalidDataException(result.Error);
        }
        var found = new List<FirmwareRelease>(result.Releases.Count);
        foreach (var item in result.Releases)
        {
            if (!Uri.TryCreate(item.AssetUrl, UriKind.Absolute, out var assetUrl)
                || !Uri.TryCreate(item.SumsUrl, UriKind.Absolute, out var sumsUrl))
            {
                continue;
            }
            DateTimeOffset? published =
                item.PublishedAt.Length > 0
                    && DateTimeOffset.TryParse(
                        item.PublishedAt, CultureInfo.InvariantCulture, DateTimeStyles.None, out var when)
                    ? when : null;
            found.Add(new(item.Version, item.VersionCode, item.BoardTag, item.Tag, item.AssetName,
                          assetUrl, sumsUrl, published));
        }
        return found;
    }
}

/// <summary>Lists and downloads deck firmware from the project's GitHub releases.</summary>
/// <param name="http">The client to fetch with.</param>
/// <param name="cacheDirectory">Where downloads are kept (by default
/// <c>%LOCALAPPDATA%\VMX Deck\firmware</c>).</param>
public sealed class FirmwareReleaseSource(HttpClient http, string? cacheDirectory = null)
{
    /// <summary>The releases API of the project's repository.</summary>
    public Uri ReleasesUrl { get; init; } = new("https://api.github.com/repos/kohsh/vmx-deck/releases?per_page=50");

    private readonly string _cacheDirectory = cacheDirectory ?? Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "VMX Deck", "firmware");

    /// <summary>Every firmware package the published releases carry, newest first.</summary>
    public async Task<IReadOnlyList<FirmwareRelease>> ListAsync(CancellationToken cancel = default)
    {
        using var request = new HttpRequestMessage(HttpMethod.Get, ReleasesUrl);
        request.Headers.Accept.Add(new MediaTypeWithQualityHeaderValue("application/vnd.github+json"));
        request.Headers.UserAgent.Add(new ProductInfoHeaderValue("VMX-Deck-App", "1"));
        using var response = await http.SendAsync(request, cancel).ConfigureAwait(false);
        response.EnsureSuccessStatusCode();
        return FirmwareRelease.Parse(await response.Content.ReadAsStringAsync(cancel).ConfigureAwait(false));
    }

    /// <summary>Downloads <paramref name="release"/>'s package, checks it
    /// against the release's SHA256SUMS via <see cref="VmxDeckCore.VerifyFirmwareDownload"/>,
    /// and returns where it is kept.</summary>
    /// <exception cref="InvalidDataException">It isn't listed, or doesn't match.</exception>
    public async Task<string> DownloadAsync(FirmwareRelease release, CancellationToken cancel = default)
    {
        var sums = await http.GetStringAsync(release.SumsUrl, cancel).ConfigureAwait(false);
        var bytes = await http.GetByteArrayAsync(release.AssetUrl, cancel).ConfigureAwait(false);
        switch (VmxDeckCore.VerifyFirmwareDownload(release.AssetName, sums, bytes))
        {
            case FirmwareChecksumStatus.Valid:
                break;
            case FirmwareChecksumStatus.NotListed:
                throw new InvalidDataException($"{release.AssetName} isn't listed in the release's SHA256SUMS.");
            default:
                throw new InvalidDataException($"{release.AssetName} doesn't match the release's SHA256SUMS.");
        }
        Directory.CreateDirectory(_cacheDirectory);
        var file = Path.Combine(_cacheDirectory, release.AssetName);
        await File.WriteAllBytesAsync(file, bytes, cancel).ConfigureAwait(false);
        return file;
    }
}
