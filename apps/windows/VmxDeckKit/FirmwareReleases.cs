// Deck firmware from the project's GitHub releases: the versions a deck can
// be moved to besides the one the app bundles. Each release ships
// vmxdeck-firmware-<version>-<board tag>.embr and a SHA256SUMS listing it
// (tools/release/package.py); a download must match that sum before the app
// installs it, and the deck's bootloader checks the package's signature too.

using System.Globalization;
using System.Net.Http.Headers;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;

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
public sealed partial record FirmwareRelease(
    string Version,
    uint VersionCode,
    string BoardTag,
    string Tag,
    string AssetName,
    Uri AssetUrl,
    Uri SumsUrl,
    DateTimeOffset? PublishedAt)
{
    [GeneratedRegex(@"^vmxdeck-firmware-(\d+\.\d+\.\d+)-([a-z0-9-]+)\.embr$")]
    private static partial Regex PackageName();

    /// <summary>Packs "major.minor.patch"; null if <paramref name="text"/> isn't one.</summary>
    public static uint? VersionCodeOf(string text)
    {
        var parts = text.Split('.');
        if (parts.Length != 3
            || !uint.TryParse(parts[0], NumberStyles.None, CultureInfo.InvariantCulture, out var major)
            || !uint.TryParse(parts[1], NumberStyles.None, CultureInfo.InvariantCulture, out var minor)
            || !uint.TryParse(parts[2], NumberStyles.None, CultureInfo.InvariantCulture, out var patch)
            || major > 0xFF || minor > 0xFF || patch > 0xFFFF)
        {
            return null;
        }
        return major << 24 | minor << 16 | patch;
    }

    /// <summary>The firmware packages in a GitHub "list releases" response:
    /// published releases (no drafts or pre-releases) with a SHA256SUMS,
    /// newest first.</summary>
    public static IReadOnlyList<FirmwareRelease> Parse(string releasesJson)
    {
        using var doc = JsonDocument.Parse(releasesJson);
        var found = new List<FirmwareRelease>();
        foreach (var release in doc.RootElement.EnumerateArray())
        {
            if (release.GetProperty("draft").GetBoolean() || release.GetProperty("prerelease").GetBoolean())
            {
                continue;
            }
            var assets = release.GetProperty("assets").EnumerateArray()
                .Select(a => (Name: a.GetProperty("name").GetString() ?? "",
                              Url: new Uri(a.GetProperty("browser_download_url").GetString() ?? "")))
                .ToList();
            var sums = assets.FirstOrDefault(a => a.Name == "SHA256SUMS");
            if (sums.Url is null)
            {
                continue;
            }
            DateTimeOffset? published =
                release.TryGetProperty("published_at", out var p) && p.ValueKind == JsonValueKind.String
                    && DateTimeOffset.TryParse(p.GetString(), CultureInfo.InvariantCulture, DateTimeStyles.None, out var when)
                    ? when : null;
            var tag = release.GetProperty("tag_name").GetString() ?? "";
            foreach (var asset in assets)
            {
                var match = PackageName().Match(asset.Name);
                if (!match.Success || VersionCodeOf(match.Groups[1].Value) is not { } code)
                {
                    continue;
                }
                found.Add(new(match.Groups[1].Value, code, match.Groups[2].Value, tag, asset.Name, asset.Url,
                              sums.Url, published));
            }
        }
        return [.. found.OrderByDescending(r => r.VersionCode)];
    }

    /// <summary>The SHA-256 SHA256SUMS lists for <paramref name="name"/>
    /// (lowercase hex); null if it isn't listed.</summary>
    public static string? SumFor(string name, string sums)
    {
        foreach (var line in sums.Split('\n'))
        {
            var fields = line.Split(' ', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
            if (fields.Length != 2)
            {
                continue;
            }
            if (fields[1].TrimStart('*') == name)
            {
                return fields[0].ToLowerInvariant();
            }
        }
        return null;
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
    /// against the release's SHA256SUMS, and returns where it is kept.</summary>
    /// <exception cref="InvalidDataException">It isn't listed, or doesn't match.</exception>
    public async Task<string> DownloadAsync(FirmwareRelease release, CancellationToken cancel = default)
    {
        var sums = await http.GetStringAsync(release.SumsUrl, cancel).ConfigureAwait(false);
        var want = FirmwareRelease.SumFor(release.AssetName, sums)
            ?? throw new InvalidDataException($"{release.AssetName} isn't listed in the release's SHA256SUMS.");
        var bytes = await http.GetByteArrayAsync(release.AssetUrl, cancel).ConfigureAwait(false);
        if (Convert.ToHexStringLower(SHA256.HashData(bytes)) != want)
        {
            throw new InvalidDataException($"{release.AssetName} doesn't match the release's SHA256SUMS.");
        }
        Directory.CreateDirectory(_cacheDirectory);
        var file = Path.Combine(_cacheDirectory, release.AssetName);
        await File.WriteAllBytesAsync(file, bytes, cancel).ConfigureAwait(false);
        return file;
    }
}
