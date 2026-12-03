using System.Text.Json;
using System.Text.RegularExpressions;
using UExplorer.Config;

namespace UExplorer.Services;

public sealed record PakingsVersionEntry(string Game, string Version, string AesUrl, string? MappingUrl)
{
    public string DisplayLabel => MappingUrl is not null
        ? $"{Game} {Version} (AES + Mappings)"
        : $"{Game} {Version} (AES only)";
}

public sealed record PakingsCatalog(string ApiBaseUrl, IReadOnlyList<PakingsVersionEntry> Versions);

public sealed record PakingsAesResult(string MainKey, List<DynamicAesEntry> DynamicKeys);

/// <summary>
/// Fetches game version catalogs, AES keys, and streamed .usmap mappings from UExPakings.
/// </summary>
public static class UExPakingsService
{
    public const string DefaultListUrl = "https://raw.githubusercontent.com/Editza1/UExPakings/refs/heads/main/api/list.json";

    private static readonly HttpClient Http = new()
    {
        Timeout = TimeSpan.FromSeconds(25)
    };

    public static bool IsHttpUrl(string? pathOrUrl) =>
        !string.IsNullOrWhiteSpace(pathOrUrl) &&
        Uri.TryCreate(pathOrUrl.Trim(), UriKind.Absolute, out var uri) &&
        (uri.Scheme == Uri.UriSchemeHttp || uri.Scheme == Uri.UriSchemeHttps);

    public static async Task<PakingsCatalog> FetchCatalogAsync(CancellationToken ct = default)
    {
        var json = await Http.GetStringAsync(DefaultListUrl, ct).ConfigureAwait(false);
        using var doc = JsonDocument.Parse(json);
        var root = doc.RootElement;

        var apiBase = root.TryGetProperty("api", out var apiProp) && apiProp.ValueKind == JsonValueKind.String
            ? apiProp.GetString() ?? string.Empty
            : "https://raw.githubusercontent.com/Editza1/UExPakings/refs/heads/main/api/";
        if (!apiBase.EndsWith('/'))
            apiBase += "/";
        var baseUri = new Uri(apiBase, UriKind.Absolute);

        var versions = new List<PakingsVersionEntry>();
        foreach (var gameProp in root.EnumerateObject())
        {
            if (gameProp.NameEquals("api") || gameProp.Value.ValueKind != JsonValueKind.Object)
                continue;

            var gameName = gameProp.Name;
            foreach (var verProp in gameProp.Value.EnumerateObject())
            {
                if (verProp.Value.ValueKind != JsonValueKind.Object)
                    continue;

                var aesRel = verProp.Value.TryGetProperty("aes", out var aProp) ? aProp.GetString() : null;
                if (string.IsNullOrWhiteSpace(aesRel) || aesRel.Equals("none", StringComparison.OrdinalIgnoreCase))
                    continue;

                var mapRel = verProp.Value.TryGetProperty("mapping", out var mProp) ? mProp.GetString() : null;
                string? mapUrl = !string.IsNullOrWhiteSpace(mapRel) && !mapRel.Equals("none", StringComparison.OrdinalIgnoreCase)
                    ? new Uri(baseUri, mapRel).ToString()
                    : null;

                var aesUrl = new Uri(baseUri, aesRel).ToString();
                versions.Add(new PakingsVersionEntry(gameName, verProp.Name, aesUrl, mapUrl));
            }
        }

        // Show newest versions first while preserving relative order per game
        versions.Reverse();
        return new PakingsCatalog(apiBase, versions);
    }

    public static async Task<PakingsAesResult> FetchAesAsync(string aesUrl, CancellationToken ct = default)
    {
        var json = await Http.GetStringAsync(aesUrl, ct).ConfigureAwait(false);
        using var doc = JsonDocument.Parse(json);
        var root = doc.RootElement;

        var mainKey = root.TryGetProperty("mainKey", out var mk) && mk.ValueKind == JsonValueKind.String
            ? mk.GetString()?.Trim() ?? string.Empty
            : string.Empty;

        var dynKeys = new List<DynamicAesEntry>();
        if (root.TryGetProperty("dynamicKeys", out var dk) && dk.ValueKind == JsonValueKind.Array)
        {
            foreach (var item in dk.EnumerateArray())
            {
                var guid = item.TryGetProperty("guid", out var gProp) ? gProp.GetString()?.Trim() ?? string.Empty : string.Empty;
                var key = item.TryGetProperty("key", out var kProp) ? kProp.GetString()?.Trim() ?? string.Empty : string.Empty;
                if (!string.IsNullOrWhiteSpace(key))
                    dynKeys.Add(new DynamicAesEntry { Guid = guid, Key = key });
            }
        }

        return new PakingsAesResult(mainKey, dynKeys);
    }

    public static async Task<byte[]> StreamMappingsAsync(string mappingUrl, CancellationToken ct = default) =>
        await Http.GetByteArrayAsync(mappingUrl.Trim(), ct).ConfigureAwait(false);

    public static int TryMatchVersionIndex(string? gameDirectory, IReadOnlyList<PakingsVersionEntry> versions)
    {
        if (string.IsNullOrWhiteSpace(gameDirectory) || versions.Count == 0)
            return -1;

        // Match version numbers like 17.50, 18.40, 43.10 from directory names such as ++Fortnite+Release-17.50-CL-...
        var matches = Regex.Matches(gameDirectory, @"(?<!\d)(\d{1,3}\.\d{1,3}(?:\.\d{1,2})?)(?!\d)");
        foreach (Match m in matches)
        {
            var token = m.Groups[1].Value;
            for (var i = 0; i < versions.Count; i++)
            {
                var ver = versions[i].Version.TrimStart('V', 'v');
                if (ver.Equals(token, StringComparison.OrdinalIgnoreCase))
                    return i;
            }
        }
        return -1;
    }
}
