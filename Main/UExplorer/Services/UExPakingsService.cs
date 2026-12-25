using System.Text.Json;
using System.Text.RegularExpressions;
using CUE4Parse.UE4.Versions;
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

public sealed record FortniteEngineProfile(
    EGame EngineVersion,
    FPackageFileVersion? FileVersionOverride = null,
    IDictionary<string, bool>? OptionOverrides = null);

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

    private static string NormalizeVersion(string ver)
    {
        var s = ver.Trim().TrimStart('V', 'v');
        while (s.EndsWith(".0", StringComparison.Ordinal) && s.Count(c => c == '.') > 1)
            s = s[..^2];
        return s;
    }

    public static int TryMatchVersionIndex(string? gameDirectory, IReadOnlyList<PakingsVersionEntry> versions)
    {
        if (string.IsNullOrWhiteSpace(gameDirectory) || versions.Count == 0)
            return -1;

        // Match version numbers like 17.50, 18.40, 2.5, 10.40.2, 43.10 from directory names such as ++Fortnite+Release-17.50-CL-...
        var matches = Regex.Matches(gameDirectory, @"(?<!\d)(\d{1,3}\.\d{1,3}(?:\.\d{1,2})?)(?!\d)");
        foreach (Match m in matches)
        {
            var token = m.Groups[1].Value;
            var normToken = NormalizeVersion(token);
            for (var i = 0; i < versions.Count; i++)
            {
                var ver = versions[i].Version.TrimStart('V', 'v');
                if (ver.Equals(token, StringComparison.OrdinalIgnoreCase) ||
                    NormalizeVersion(ver).Equals(normToken, StringComparison.OrdinalIgnoreCase))
                    return i;
            }
            // Patch fallback: e.g. 10.40.2 -> V10.40
            var parts = token.Split('.');
            if (parts.Length >= 3)
            {
                var majorMinor = $"{parts[0]}.{parts[1]}";
                for (var i = 0; i < versions.Count; i++)
                {
                    if (NormalizeVersion(versions[i].Version).Equals(majorMinor, StringComparison.OrdinalIgnoreCase))
                        return i;
                }
            }
        }
        return -1;
    }

    private static readonly IDictionary<string, bool> Pre110StaticMeshOptions =
        new Dictionary<string, bool> { ["StaticMesh.HasLODsShareStaticLighting"] = false };

    private static readonly IDictionary<string, bool> Fn2To3Options =
        new Dictionary<string, bool> { ["SkeletalMesh.HasSectionDisabledFlag"] = false };

    private static readonly IDictionary<string, bool> Fn14Options =
        new Dictionary<string, bool> { ["SkeletalMesh.HasRecomputeTangentVertexColorMask"] = false };

    private static readonly IDictionary<string, bool> Fn8Options =
        new Dictionary<string, bool>
        {
            ["VirtualTextures"] = false,
            ["SkeletalMesh.HasSkinWeightProfiles"] = false
        };

    private static readonly IDictionary<string, bool> Fn8To10Options =
        new Dictionary<string, bool> { ["VirtualTextures"] = false };

    private static readonly IDictionary<string, bool> Fn10Options =
        new Dictionary<string, bool>
        {
            ["VirtualTextures"] = false,
            ["SkeletalMesh.UseNewCookedFormat"] = true
        };

    private static readonly IDictionary<string, bool> Fn17To18Options =
        new Dictionary<string, bool> { ["SkeletalMesh.HasRayTracingData"] = false };

    private static readonly IDictionary<string, bool> Fn19To21Options =
        new Dictionary<string, bool>
        {
            ["StaticMesh.KeepMobileMinLODSettingOnDesktop"] = true,
            ["Nanite.HasInputMeshesAndTexCoords"] = false,
            ["SkeletalMesh.HasRayTracingData"] = false
        };

    /// <summary>
    /// Detects the verified EGame, package file version, and VersionContainer option overrides
    /// for known Fortnite archive builds based on the game directory name.
    /// Returns null for non-Fortnite or unrecognized builds.
    /// </summary>
    public static FortniteEngineProfile? TryGuessFortniteProfile(string? gameDirectory)
    {
        if (string.IsNullOrWhiteSpace(gameDirectory) ||
            !gameDirectory.Contains("Fortnite", StringComparison.OrdinalIgnoreCase))
            return null;

        if (gameDirectory.Contains("OT6.5", StringComparison.OrdinalIgnoreCase) ||
            gameDirectory.Contains("CL-2870186", StringComparison.OrdinalIgnoreCase))
            return new FortniteEngineProfile(EGame.GAME_UE4_11);

        if (gameDirectory.Contains("OT11", StringComparison.OrdinalIgnoreCase) ||
            gameDirectory.Contains("Cert+Full", StringComparison.OrdinalIgnoreCase) ||
            gameDirectory.Contains("CL-3471515", StringComparison.OrdinalIgnoreCase) ||
            gameDirectory.Contains("CL-3532353", StringComparison.OrdinalIgnoreCase))
            return new FortniteEngineProfile(EGame.GAME_UE4_16, null, Pre110StaticMeshOptions);

        var m = Regex.Match(gameDirectory, @"Release-(\d{1,3})\.(\d{1,3})", RegexOptions.IgnoreCase);
        if (!m.Success)
            m = Regex.Match(gameDirectory, @"(?<!\d)(\d{1,3})\.(\d{1,3})(?:\.\d{1,2})?(?!\d)");
        if (!m.Success)
            return null;

        var major = int.Parse(m.Groups[1].Value);
        return major switch
        {
            1 => new FortniteEngineProfile(EGame.GAME_UE4_17),
            2 or 3 => new FortniteEngineProfile(EGame.GAME_UE4_19, null, Fn2To3Options),
            4 => new FortniteEngineProfile(EGame.GAME_UE4_19),
            5 => new FortniteEngineProfile(EGame.GAME_UE4_20),
            6 or 7 => new FortniteEngineProfile(EGame.GAME_UE4_21),
            8 => new FortniteEngineProfile(EGame.GAME_UE4_23, null, Fn8Options),
            9 => new FortniteEngineProfile(EGame.GAME_UE4_23, null, Fn8To10Options),
            10 => new FortniteEngineProfile(EGame.GAME_UE4_23, null, Fn10Options),
            11 or 12 => new FortniteEngineProfile(EGame.GAME_UE4_24),
            13 => new FortniteEngineProfile(EGame.GAME_UE4_25),
            14 or 15 => new FortniteEngineProfile(EGame.GAME_UE4_26, null, Fn14Options),
            16 => new FortniteEngineProfile(EGame.GAME_UE4_26),
            17 or 18 => new FortniteEngineProfile(EGame.GAME_UE4_27, null, Fn17To18Options),
            19 or 20 or 21 => new FortniteEngineProfile(EGame.GAME_UE5_0, new FPackageFileVersion(522, 1003), Fn19To21Options),
            22 => new FortniteEngineProfile(EGame.GAME_UE5_1),
            40 => new FortniteEngineProfile(EGame.GAME_UE5_7),
            41 => new FortniteEngineProfile(EGame.GAME_UE5_8),
            _ => null
        };
    }
}
