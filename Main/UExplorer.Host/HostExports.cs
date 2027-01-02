using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Assets;
using CUE4Parse.UE4.Assets.Exports.Sound;
using CUE4Parse.UE4.Assets.Exports.Texture;
using CUE4Parse.UE4.Objects.Engine;
using CUE4Parse.UE4.Objects.Engine.Animation;
using CUE4Parse.GameTypes.FN.Assets.Exports.DataAssets;
using CUE4Parse_Conversion.Sounds;
using CUE4Parse_Conversion.Textures;
using SixLabors.ImageSharp;
using UExplorer.Config;
using UExplorer.Export;
using UExplorer.Scene;
using UExplorer.Services;

namespace UExplorer.Host;

/// <summary>
/// Native entry points called by the UExplorerBridge plugin (UExplorerDotNetHost.cpp) through hostfxr.
/// One JSON RPC function keeps the C++ side tiny:  char* Call(const char* utf8Json)  ->  UTF-8 JSON (free with FreeString).
///
/// Commands ({"cmd": "...", ...}):
///   status                                   -> { mounted, files, game, error }
///   mount   { manifest?, mappings? }         -> mounts the game (manifest = .uexmanif path, default: UExplorer's saved config)
///   list    { path }                         -> { folders:[name], assets:[{name,path,kind}] } for a pak folder ("" = root)
///   classify{ paths:[...] }                  -> { kinds:{path:kind} } from each package's export map (no export is deserialized)
///   search  { query, limit? }                -> { assets:[...] }
///   export  { path, name? }                  -> { ok, manifest, kind, message, log:[...] } (manifest.json for ImportManifestFile)
///   preview { path, size? }                  -> { ok, pngPath } small cached PNG decoded directly from a texture (no asset import). size default 128, clamped 32-512.
///   fulltree {}                              -> { ok, total, folders:[path], assets:[{name,path,kind}] } ENTIRE pak tree in one call, kinds from fast name-guessing only (no package loads) — for a one-time full load at mount, like FModel's tree.
/// </summary>
public static class HostExports
{
    private static readonly object MountLock = new();
    private static readonly object ExportLock = new();
    private static GameMountService? _mount;
    private static DefaultFileProvider? _provider;
    private static string _game = "";
    private static string? _mountError;

    // path -> cached small preview PNG on disk, keyed by "path@size" so different sizes don't collide
    private static readonly ConcurrentDictionary<string, string> PreviewCache = new(StringComparer.OrdinalIgnoreCase);

    // folder index: "FortniteGame/Content/Athena" -> children
    private sealed class FolderNode
    {
        public readonly SortedSet<string> Folders = new(StringComparer.OrdinalIgnoreCase);
        public readonly List<(string Name, string Path)> Assets = [];
    }

    private static Dictionary<string, FolderNode> _folders = new(StringComparer.OrdinalIgnoreCase);
    private static readonly ConcurrentDictionary<string, string> KindCache = new(StringComparer.OrdinalIgnoreCase);
    private static DateTime _lastKindCacheSaveUtc = DateTime.MinValue;
    private static int _kindCacheSaving = 0;

    private static string KindCacheDir =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "UExplorer", "KindCache");

    [UnmanagedCallersOnly(EntryPoint = "UExplorerHost_Call")]
    public static IntPtr Call(IntPtr utf8Request)
    {
        string response;
        try
        {
            var request = Marshal.PtrToStringUTF8(utf8Request) ?? "{}";
            response = Dispatch(JsonNode.Parse(request) as JsonObject ?? new JsonObject()).ToJsonString();
        }
        catch (Exception e)
        {
            response = new JsonObject { ["ok"] = false, ["error"] = e.ToString() }.ToJsonString();
        }
        return Marshal.StringToCoTaskMemUTF8(response);
    }

    [UnmanagedCallersOnly(EntryPoint = "UExplorerHost_Free")]
    public static void FreeString(IntPtr ptr)
    {
        if (ptr != IntPtr.Zero) Marshal.FreeCoTaskMem(ptr);
    }

    private static JsonObject Dispatch(JsonObject req)
    {
        var cmd = req["cmd"]?.GetValue<string>() ?? "";
        return cmd switch
        {
            "status" => Status(),
            "mount" => Mount(req),
            "list" => List(req),
            "classify" => Classify(req),
            "search" => Search(req),
            "export" => ExportAsset(req),
            "preview" => Preview(req),
            "sound" => PreviewSound(req),
            "fulltree" => FullTree(req),
            "engineversions" => EngineVersions(),
            "pakingsversions" => PakingsVersions(),
            "pluginroots" => PluginRoots(),
            "enumerate" => Enumerate(req),
            _ => new JsonObject { ["ok"] = false, ["error"] = $"unknown command '{cmd}'" }
        };
    }

    private static JsonObject Status() => new()
    {
        ["ok"] = true,
        ["mounted"] = _provider is not null,
        ["files"] = _provider?.Files.Count ?? 0,
        ["game"] = _game,
        ["error"] = _mountError,
        ["pakings"] = _pakingsLabel
    };

    private static JsonObject Mount(JsonObject req)
    {
        lock (MountLock)
        {
            var manifest = BuildManifest(req, out var buildError);
            if (manifest is null)
            {
                _mountError = buildError;
                return new JsonObject { ["ok"] = false, ["error"] = _mountError };
            }

            _mount?.Dispose();
            _mount = new GameMountService();
            var result = _mount.MountAsync(manifest, progress: null, saveManifest: false).GetAwaiter().GetResult();
            if (result.Error is not null || result.Provider is null)
            {
                _mountError = result.Error ?? "Mount failed";
                _provider = null;
                return new JsonObject { ["ok"] = false, ["error"] = _mountError };
            }

            _provider = result.Provider;
            _game = result.GameSummary;
            _mountError = null;
            KindCache.Clear();
            BuildFolderIndex(_provider);
            LoadKindCacheFromDisk(_game, _provider.Files.Count);
            _allAssets = null;
            _fullTreeFlat = null;
            // exports stay on disk only; the plugin imports them in-process (no queue file / HTTP ping)
            UnrealBridgeExporter.QueueForBridge = false;
            var warnings = new List<string>();
            if (!string.IsNullOrWhiteSpace(_pakingsWarning)) warnings.Add(_pakingsWarning);
            if (result.Warnings is { Count: > 0 }) warnings.AddRange(result.Warnings);
            var combinedWarning = warnings.Count > 0 ? string.Join(" | ", warnings) : null;
            return new JsonObject
            {
                ["ok"] = true, ["files"] = _provider.Files.Count, ["game"] = _game, ["elapsedMs"] = result.Elapsed.TotalMilliseconds,
                ["gameRoot"] = DetectGameRoot(_provider), ["mappings"] = result.ResolvedMappingsPath,
                ["pakings"] = _pakingsLabel, ["pakingsWarning"] = combinedWarning
            };
        }
    }

    /// <summary>Plugin settings (or a legacy .uexmanif via "manifest") -> UexManifest, with AES keys + mappings from UExPakings.</summary>
    private static UexManifest? BuildManifest(JsonObject req, out string? error)
    {
        error = null;
        _pakingsLabel = null;
        _pakingsWarning = null;
        string? Clean(string? raw)
        {
            if (string.IsNullOrWhiteSpace(raw)) return null;
            var s = raw.Trim();
            if (s.Length >= 2 && ((s[0] == '"' && s[^1] == '"') || (s[0] == '\'' && s[^1] == '\'')))
                s = s[1..^1].Trim();
            return s.Length > 0 ? s : null;
        }
        string? S(string key) => Clean(req[key]?.GetValue<string>());
        UexManifest manifest;
        if (S("manifest") is { } legacy)
            manifest = UexManifest.LoadFromFile(legacy) ?? new UexManifest();
        else
        {
            manifest = new UexManifest { Name = "Unreal", GameDirectory = S("gameDirectory") ?? "" };
            var ev = S("engineVersion");
            if (ev is null || ev.Equals("auto", StringComparison.OrdinalIgnoreCase))
            {
                if (UExPakingsService.TryGuessFortniteProfile(manifest.GameDirectory) is { } fnProfile)
                    manifest.EngineVersion = fnProfile.EngineVersion;
            }
            else if (Enum.TryParse<CUE4Parse.UE4.Versions.EGame>(ev, true, out var game))
            {
                manifest.EngineVersion = game;
                if (UExPakingsService.TryGuessFortniteProfile(manifest.GameDirectory) is { } fnProfile &&
                    fnProfile.EngineVersion != game)
                {
                    _pakingsWarning = $"EngineVersion override '{game}' differs from detected Fortnite profile '{fnProfile.EngineVersion}' for '{manifest.GameDirectory}'. Shader extraction may return 0 nodes — set EngineVersion to 'auto' (or '{fnProfile.EngineVersion}').";
                    Console.Error.WriteLine($"[UExplorer.Host] WARNING: {_pakingsWarning}");
                }
            }
            if (S("mainAesKey") is { } key) manifest.MainAesKey = key;
            if (req["dynamicAesKeys"] is JsonArray dynArr)
            {
                foreach (var item in dynArr)
                {
                    var entry = Clean(item?.GetValue<string>());
                    if (entry is null) continue;
                    var colon = entry.IndexOf(':');
                    if (colon > 0)
                        manifest.DynamicKeys.Add(new DynamicAesEntry { Guid = entry[..colon].Trim(), Key = entry[(colon + 1)..].Trim() });
                    else
                        manifest.DynamicKeys.Add(new DynamicAesEntry { Guid = string.Empty, Key = entry });
                }
            }
            if (S("mappings") is { } map) manifest.MappingsPath = map;
        }

        if (string.IsNullOrWhiteSpace(manifest.GameDirectory) || !Directory.Exists(manifest.GameDirectory))
        {
            error = $"Game directory not set or missing: '{manifest.GameDirectory}'. Set it in Project Settings > Plugins > UExplorer.";
            return null;
        }

        if (req["useUExPakings"]?.GetValue<bool>() ?? false)
        {
            try
            {
                var catalog = UExPakingsService.FetchCatalogAsync().GetAwaiter().GetResult();
                var wanted = S("pakingsVersion");
                var idx = wanted is not null ? UExPakingsService.TryFindVersionIndex(wanted, catalog.Versions) : -1;
                if (idx < 0) idx = UExPakingsService.TryMatchVersionIndex(manifest.GameDirectory, catalog.Versions);
                if (idx >= 0)
                {
                    var entry = catalog.Versions[idx];
                    var aes = UExPakingsService.FetchAesAsync(entry.AesUrl).GetAwaiter().GetResult();
                    if (string.IsNullOrWhiteSpace(manifest.MainAesKey)) manifest.MainAesKey = aes.MainKey;
                    foreach (var dk in aes.DynamicKeys)
                    {
                        if (!manifest.DynamicKeys.Any(existing =>
                                string.Equals(existing.Guid, dk.Guid, StringComparison.OrdinalIgnoreCase) &&
                                string.Equals(existing.Key, dk.Key, StringComparison.OrdinalIgnoreCase)))
                            manifest.DynamicKeys.Add(dk);
                    }
                    if (string.IsNullOrWhiteSpace(manifest.MappingsPath) && entry.MappingUrl is { } mapUrl)
                        manifest.MappingsPath = mapUrl; // streamed by GameMountService
                    _pakingsLabel = entry.DisplayLabel;
                }
                else
                {
                    _pakingsWarning = wanted is not null
                        ? $"UExPakings build '{wanted}' was not found and the game directory did not match a known version."
                        : "No UExPakings build matched the game directory name — select Pakings Version in Project Settings > Plugins > UExplorer.";
                    _pakingsLabel = _pakingsWarning;
                }
            }
            catch (Exception e)
            {
                _pakingsWarning = "UExPakings unavailable: " + e.Message;
                _pakingsLabel = _pakingsWarning;
            }
        }
        manifest.UseMappings = !string.IsNullOrWhiteSpace(manifest.MappingsPath);
        return manifest;
    }

    private static string? _pakingsLabel;
    private static string? _pakingsWarning;

    private static string DetectGameRoot(IFileProvider provider)
    {
        var counts = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        foreach (var f in provider.Files.Values)
        {
            var path = f.Path;
            var slash = path.IndexOf('/');
            if (slash <= 0) continue;
            var root = path[..slash];
            if (root.Equals("Engine", StringComparison.OrdinalIgnoreCase)) continue;
            counts[root] = counts.GetValueOrDefault(root) + 1;
        }
        return counts.Count == 0 ? "" : counts.MaxBy(kv => kv.Value).Key;
    }

    private static JsonObject EngineVersions()
    {
        var arr = new JsonArray { "Auto" };
        foreach (var name in Enum.GetNames<CUE4Parse.UE4.Versions.EGame>())
            if (name.StartsWith("GAME_UE", StringComparison.Ordinal)) arr.Add(name);
        return new JsonObject { ["ok"] = true, ["versions"] = arr };
    }

    private static JsonObject PakingsVersions()
    {
        var arr = new JsonArray();
        try
        {
            foreach (var v in UExPakingsService.FetchCatalogAsync().GetAwaiter().GetResult().Versions)
                arr.Add(v.DisplayLabel);
        }
        catch (Exception e)
        {
            return new JsonObject { ["ok"] = false, ["error"] = e.Message, ["versions"] = arr };
        }
        return new JsonObject { ["ok"] = true, ["versions"] = arr };
    }

    private static List<(string Name, string Path)>? _allAssets;

    /// <summary>Flat, sorted page of every .uasset/.umap (optionally under path prefixes) with kinds from the export map.
    /// { offset, count, prefixes?:[...], resolveKinds? } -> { total, assets:[{name,path,kind}] }</summary>
    private static JsonObject Enumerate(JsonObject req)
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };
        var prefixes = (req["prefixes"]?.AsArray() ?? []).Select(p => p?.GetValue<string>()?.Trim('/') ?? "").Where(p => p.Length > 0).ToList();
        var key = string.Join("|", prefixes);
        if (_allAssets is null || _allAssetsKey != key)
        {
            _allAssets = _folders.SelectMany(kv => kv.Value.Assets)
                .Where(a => prefixes.Count == 0 || prefixes.Any(p => a.Path.StartsWith(p + "/", StringComparison.OrdinalIgnoreCase)))
                .OrderBy(a => a.Path, StringComparer.OrdinalIgnoreCase).ToList();
            _allAssetsKey = key;
        }
        var offset = Math.Max(0, req["offset"]?.GetValue<int>() ?? 0);
        var count = Math.Clamp(req["count"]?.GetValue<int>() ?? 200, 1, 2000);
        var resolve = req["resolveKinds"]?.GetValue<bool>() ?? true;
        var assets = new JsonArray();
        for (var i = offset; i < Math.Min(_allAssets.Count, offset + count); i++)
        {
            var (name, path) = _allAssets[i];
            string kind;
            if (!KindCache.TryGetValue(path, out kind!))
            {
                kind = resolve ? ResolveKind(_provider, path) ?? GuessKind(name, path) : GuessKind(name, path);
                if (resolve) KindCache[path] = kind;
            }
            assets.Add(new JsonObject { ["name"] = name, ["path"] = path, ["kind"] = kind });
        }
        return new JsonObject { ["ok"] = true, ["total"] = _allAssets.Count, ["offset"] = offset, ["assets"] = assets };
    }

    private static string? _allAssetsKey;

    private static JsonObject PluginRoots()
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };
        var roots = new JsonObject();
        foreach (var (name, root) in UnrealBridgeExporter.GetPluginContentPrefixes(_provider))
            roots[name] = root;
        return new JsonObject { ["ok"] = true, ["roots"] = roots };
    }

    /// <summary>
    /// One-shot full tree dump: every folder path and every asset (name/path/kind) in the mounted
    /// paks, in a single response. Kinds come ONLY from the fast name-prefix guess (GuessKind) — no
    /// package loading — so this stays fast even for a huge game, matching how FModel's own tree
    /// populates instantly. The plugin calls this once right after mount and builds one static
    /// in-memory index from it; no further per-folder or per-search RPC calls are needed afterward.

    // Cached flattened view for paged FullTree calls — rebuilt once per mount (folders never change
    // between pages of the same session), same memoization pattern as _allAssets for Enumerate.
    private static List<(string Name, string Path)>? _fullTreeFlat;

    /// <summary>
    /// Paged version of the full-tree dump: { offset, count } -> one page of assets, plus ALL folder
    /// paths every time (folder count is tiny compared to asset count, so always sending the full
    /// folder list is cheap and keeps the client's parent/child wiring simple). The plugin pages
    /// through until it has collected `total` assets. Paging exists because a single huge JSON
    /// response for an entire large game risks truncation crossing the native char*/UTF8 marshal
    /// boundary — observed in practice as "some assets silently missing" (e.g. Levels) rather than an
    /// outright error, which is exactly the kind of failure a hard size cap avoids.
    /// </summary>
    private static JsonObject FullTree(JsonObject req)
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };

        var sw = System.Diagnostics.Stopwatch.StartNew();
        _fullTreeFlat ??= _folders.SelectMany(kv => kv.Value.Assets)
            .OrderBy(a => a.Path, StringComparer.OrdinalIgnoreCase).ToList();

        var offset = Math.Max(0, req["offset"]?.GetValue<int>() ?? 0);
        var count = Math.Clamp(req["count"]?.GetValue<int>() ?? 5000, 1, 5000);

        // Send the full folder list only on the first page (offset == 0). Previously all ~46k
        // folder paths were serialized and parsed on every single 2000-asset page (300+ times = 14M+ strings!).
        var folders = new JsonArray();
        if (offset == 0)
        {
            foreach (var folderPath in _folders.Keys) folders.Add(folderPath);
        }

        var assets = new JsonArray();
        var end = Math.Min(_fullTreeFlat.Count, offset + count);
        for (var i = offset; i < end; i++)
        {
            var (name, path) = _fullTreeFlat[i];
            var resolved = KindCache.TryGetValue(path, out var cached);
            var kind = resolved ? cached! : GuessKind(name, path);
            var obj = new JsonObject { ["name"] = name, ["path"] = path, ["kind"] = kind };
            if (resolved) obj["resolved"] = true;
            assets.Add(obj);
        }

        return new JsonObject { ["ok"] = true, ["total"] = _fullTreeFlat.Count, ["offset"] = offset, ["folders"] = folders, ["assets"] = assets, ["ms"] = sw.ElapsedMilliseconds };
    }

    private static void BuildFolderIndex(IFileProvider provider)
    {
        var folders = new Dictionary<string, FolderNode>(StringComparer.OrdinalIgnoreCase) { [""] = new FolderNode() };
        FolderNode Ensure(string path)
        {
            if (folders.TryGetValue(path, out var node)) return node;
            node = new FolderNode();
            folders[path] = node;
            var slash = path.LastIndexOf('/');
            var parent = slash < 0 ? "" : path[..slash];
            Ensure(parent).Folders.Add(slash < 0 ? path : path[(slash + 1)..]);
            return node;
        }

        foreach (var file in provider.Files.Values)
        {
            var ext = file.Extension;
            if (!ext.Equals("uasset", StringComparison.OrdinalIgnoreCase) && !ext.Equals("umap", StringComparison.OrdinalIgnoreCase))
                continue;
            var path = file.Path;
            var slash = path.LastIndexOf('/');
            var dir = slash < 0 ? "" : path[..slash];
            var name = Path.GetFileNameWithoutExtension(path);
            Ensure(dir).Assets.Add((name, path));
        }
        foreach (var node in folders.Values)
            node.Assets.Sort((a, b) => string.Compare(a.Name, b.Name, StringComparison.OrdinalIgnoreCase));
        _folders = folders;
    }

    // ----------------------------------------------------------------- persistent kind cache

    private static string GetKindCacheFilePath(string game)
    {
        var safeGame = string.IsNullOrWhiteSpace(game) ? "Unknown" : SanitizeFileNameSegment(game);
        Directory.CreateDirectory(KindCacheDir);
        return Path.Combine(KindCacheDir, $"{safeGame}.json");
    }

    private static string SanitizeFileNameSegment(string value)
        => string.Concat(value.Select(c => char.IsLetterOrDigit(c) || c is '-' or '_' ? c : '_'));

    /// <summary>
    /// Load any previously-resolved Kind values for this game from disk, so the slow ConstructObject
    /// resolution pass (TickClassifyRefine on the plugin side) doesn't have to redo work across
    /// editor restarts. Invalidated (not loaded) if the pak file count differs from when it was saved
    /// — a cheap signal that the mounted content changed (a different build, added/removed paks),
    /// avoiding a slow full hash while still catching the common "paks changed" case.
    /// </summary>
    private static void LoadKindCacheFromDisk(string game, int currentFileCount)
    {
        try
        {
            var path = GetKindCacheFilePath(game);
            if (!File.Exists(path)) return;
            var doc = JsonNode.Parse(File.ReadAllText(path)) as JsonObject;
            if (doc is null) return;
            var savedFileCount = doc["fileCount"]?.GetValue<int>() ?? -1;
            if (savedFileCount != currentFileCount) return; // pak set likely changed — don't trust stale kinds

            if (doc["kinds"] is JsonObject kindsObj)
            {
                foreach (var (p, v) in kindsObj)
                {
                    if (v?.GetValue<string>() is { Length: > 0 } k)
                    {
                        var fileName = Path.GetFileNameWithoutExtension(p);
                        if (k == "Niagara" &&
                            (fileName.StartsWith("NPC_", StringComparison.OrdinalIgnoreCase) ||
                             fileName.StartsWith("NPCI_", StringComparison.OrdinalIgnoreCase)))
                        {
                            continue; // Self-heal stale pre-NPC KindCache entries
                        }
                        KindCache[p] = k;
                    }
                }
            }
        }
        catch
        {
            // corrupt/unreadable cache file — ignore, classification just falls back to re-resolving
        }
    }

    private static void SaveKindCacheToDisk(string game, int currentFileCount)
    {
        try
        {
            var snapshot = new JsonObject();
            foreach (var (p, k) in KindCache) snapshot[p] = k;
            var doc = new JsonObject { ["fileCount"] = currentFileCount, ["kinds"] = snapshot };
            File.WriteAllText(GetKindCacheFilePath(game), doc.ToJsonString());
        }
        catch
        {
            // best-effort persistence — a failed save just means next mount re-resolves from scratch
        }
    }

    private static JsonObject AssetJson(string name, string path) => new()
    {
        ["name"] = name,
        ["path"] = path,
        ["kind"] = KindCache.TryGetValue(path, out var k) ? k : GuessKind(name, path)
    };

    private static JsonObject List(JsonObject req)
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };
        var path = (req["path"]?.GetValue<string>() ?? "").Trim('/');
        if (!_folders.TryGetValue(path, out var node))
            return new JsonObject { ["ok"] = false, ["error"] = $"No folder '{path}'" };
        var folders = new JsonArray();
        foreach (var f in node.Folders) folders.Add(f);
        var assets = new JsonArray();
        foreach (var (name, p) in node.Assets) assets.Add(AssetJson(name, p));
        return new JsonObject { ["ok"] = true, ["path"] = path, ["folders"] = folders, ["assets"] = assets };
    }

    private static JsonObject Search(JsonObject req)
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };
        var query = req["query"]?.GetValue<string>() ?? "";
        var limit = req["limit"]?.GetValue<int>() ?? 500;
        var assets = new JsonArray();
        if (query.Length >= 2)
        {
            foreach (var node in _folders.Values)
            {
                foreach (var (name, p) in node.Assets)
                {
                    if (!name.Contains(query, StringComparison.OrdinalIgnoreCase)) continue;
                    assets.Add(AssetJson(name, p));
                    if (assets.Count >= limit) break;
                }
                if (assets.Count >= limit) break;
            }
        }
        return new JsonObject { ["ok"] = true, ["assets"] = assets };
    }

    private static JsonObject Classify(JsonObject req)
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };
        var kinds = new JsonObject();
        var bAnyNewlyResolved = false;
        foreach (var p in req["paths"]?.AsArray() ?? [])
        {
            var path = p?.GetValue<string>();
            if (string.IsNullOrEmpty(path)) continue;
            if (!KindCache.TryGetValue(path, out var kind))
            {
                kind = ResolveKind(_provider, path) ?? GuessKind(Path.GetFileNameWithoutExtension(path), path);
                KindCache[path] = kind;
                bAnyNewlyResolved = true;
            }
            kinds[path] = kind;
        }
        // Persist newly-resolved kinds to disk asynchronously so saving a large KindCache
        // never blocks the classify RPC or stalls the Content Browser.
        if (bAnyNewlyResolved && (DateTime.UtcNow - _lastKindCacheSaveUtc).TotalSeconds >= 10)
        {
            if (Interlocked.CompareExchange(ref _kindCacheSaving, 1, 0) == 0)
            {
                _lastKindCacheSaveUtc = DateTime.UtcNow;
                var gameSnapshot = _game;
                var fileCountSnapshot = _provider.Files.Count;
                _ = Task.Run(() =>
                {
                    try { SaveKindCacheToDisk(gameSnapshot, fileCountSnapshot); }
                    finally { Interlocked.Exchange(ref _kindCacheSaving, 0); }
                });
            }
        }
        return new JsonObject { ["ok"] = true, ["kinds"] = kinds };
    }

    private static JsonObject ExportAsset(JsonObject req)
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };
        var path = req["path"]?.GetValue<string>() ?? "";
        var name = req["name"]?.GetValue<string>();
        var log = new JsonArray();
        lock (ExportLock)
        {
            UnrealBridgeExporter.QueueForBridge = false;
            var outcome = UnrealBridgeExporter.ExportByPackagePath(_provider, path, name, msg => log.Add(msg));
            return new JsonObject
            {
                ["ok"] = outcome.Success,
                ["manifest"] = outcome.ManifestPath,
                ["kind"] = outcome.AssetKind,
                ["name"] = outcome.AssetName,
                ["message"] = outcome.Message,
                ["log"] = log
            };
        }
    }

    /// <summary>
    /// Decode a texture directly from the pak, at a small size, to a cached PNG on disk — without
    /// running the full asset import pipeline. Used to show a ghost item's real thumbnail before the
    /// user double-clicks to materialize it. Non-texture kinds are not supported yet (returns ok=false).
    /// </summary>
    private static JsonObject Preview(JsonObject req)
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };
        var path = req["path"]?.GetValue<string>() ?? "";
        if (string.IsNullOrWhiteSpace(path))
            return new JsonObject { ["ok"] = false, ["error"] = "Preview requires a path" };
        var size = Math.Clamp(req["size"]?.GetValue<int>() ?? 128, 32, 512);
        var cacheKey = $"{path}@{size}";

        if (PreviewCache.TryGetValue(cacheKey, out var cached) && File.Exists(cached))
            return new JsonObject { ["ok"] = true, ["pngPath"] = cached };

        try
        {
            if (!_provider.TryLoadPackage(path, out var pkg))
                return new JsonObject { ["ok"] = false, ["error"] = $"Could not load package '{path}'" };

            var tex = pkg.GetExports().OfType<UTexture>().FirstOrDefault();
            if (tex is null)
                return new JsonObject { ["ok"] = false, ["error"] = "Not a texture (or no texture export found)" };

            var decoded = tex.Decode(size, ExplorerBridge.ToExportOptions());
            if (decoded is null)
                return new JsonObject { ["ok"] = false, ["error"] = "Texture decode failed" };

            var dir = Path.Combine(Path.GetTempPath(), "UExplorerPreviews");
            Directory.CreateDirectory(dir);
            var safeName = string.Concat(path.Select(c => char.IsLetterOrDigit(c) ? c : '_'));
            var outPath = Path.Combine(dir, $"{safeName}_{size}.png");
            using var img = decoded.ToImage();
            img.SaveAsPng(outPath);

            PreviewCache[cacheKey] = outPath;
            return new JsonObject { ["ok"] = true, ["pngPath"] = outPath };
        }
        catch (Exception e)
        {
            return new JsonObject { ["ok"] = false, ["error"] = e.Message };
        }
    }

    /// <summary>
    /// Decode a SoundWave (or SoundCue's first SoundWave) directly from the pak to a cached audio
    /// file in %TEMP%/UExplorerSounds so the UE editor can preview-play it without importing a .uasset.
    /// </summary>
    private static JsonObject PreviewSound(JsonObject req)
    {
        if (_provider is null) return new JsonObject { ["ok"] = false, ["error"] = "Not mounted" };
        var path = req["path"]?.GetValue<string>() ?? "";
        if (string.IsNullOrWhiteSpace(path))
            return new JsonObject { ["ok"] = false, ["error"] = "PreviewSound requires a path" };

        try
        {
            if (!_provider.TryLoadPackage(path, out var pkg))
                return new JsonObject { ["ok"] = false, ["error"] = $"Could not load package '{path}'" };

            USoundWave? sw = null;
            foreach (var exp in pkg.GetExports())
            {
                sw = UnrealBridgeExporter.ResolveSoundWave(exp, _provider);
                if (sw is not null) break;
            }
            if (sw is null)
                return new JsonObject { ["ok"] = false, ["error"] = "No USoundWave audio data found in package" };

            sw.Decode(true, out var audioFormat, out var data);
            if (data is null || data.Length == 0 || string.IsNullOrWhiteSpace(audioFormat))
                return new JsonObject { ["ok"] = false, ["error"] = $"Sound decode failed (format='{audioFormat}')" };

            var dir = Path.Combine(Path.GetTempPath(), "UExplorerSounds");
            Directory.CreateDirectory(dir);
            var safeName = string.Concat(path.Select(c => char.IsLetterOrDigit(c) ? c : '_'));
            var ext = audioFormat.ToLowerInvariant();
            var outPath = Path.Combine(dir, $"{safeName}.{ext}");
            File.WriteAllBytes(outPath, data);

            return new JsonObject
            {
                ["ok"] = true,
                ["audioPath"] = outPath,
                ["format"] = audioFormat.ToUpperInvariant()
            };
        }
        catch (Exception e)
        {
            return new JsonObject { ["ok"] = false, ["error"] = e.Message };
        }
    }

    // ----------------------------------------------------------------- asset kinds

    private static string GuessKind(string name, string path)
    {
        if (path.EndsWith(".umap", StringComparison.OrdinalIgnoreCase)) return "World";
        string[][] prefixes =
        [
            ["MI_", "MaterialInstance"], ["M_", "Material"], ["MF_", "MaterialFunction"], ["MPC_", "MaterialParameterCollection"],
            ["T_", "Texture"], ["TC_", "TextureCube"], ["NPCI_", "NiagaraParameterCollectionInstance"], ["NPC_", "NiagaraParameterCollection"], ["NS_", "Niagara"], ["NE_", "Niagara"], ["P_", "ParticleSystem"],
            ["CLA_", "CurveLinearColorAtlas"], ["CLC_", "CurveLinearColor"], ["CL_", "CurveLinearColor"],
            ["CV_", "CurveVector"], ["CF_", "CurveFloat"],
            ["WBP_", "WidgetBlueprint"], ["LS_", "LevelSequence"], ["BP_", "Blueprint"], ["B_", "Blueprint"],
            ["SK_", "SkeletalMesh"], ["SM_", "StaticMesh"], ["S_", "StaticMesh"],
            ["A_", "Animation"], ["SW_", "Sound"], ["SC_", "Sound"],
            ["DT_", "DataTable"], ["CT_", "CurveTable"], ["DA_", "DataAsset"],
            // Fast zero-I/O hints for Fortnite / UE Item Definitions (refined to exact subclass by Classify)
            ["CID_", "ItemDefinition"], ["BID_", "ItemDefinition"], ["WID_", "ItemDefinition"], ["EID_", "ItemDefinition"],
            ["PID_", "ItemDefinition"], ["LSID_", "ItemDefinition"], ["AGID_", "ItemDefinition"], ["HID_", "ItemDefinition"],
            ["SID_", "ItemDefinition"], ["TID_", "ItemDefinition"], ["VID_", "ItemDefinition"], ["DID_", "ItemDefinition"],
            ["FID_", "ItemDefinition"], ["GID_", "ItemDefinition"], ["IID_", "ItemDefinition"], ["JID_", "ItemDefinition"],
            ["KID_", "ItemDefinition"], ["MID_", "ItemDefinition"], ["NID_", "ItemDefinition"], ["OID_", "ItemDefinition"],
            ["Pickaxe_ID_", "ItemDefinition"], ["Glider_ID_", "ItemDefinition"], ["Trails_ID_", "ItemDefinition"],
            ["Contrail_", "ItemDefinition"], ["Wrap_", "ItemDefinition"], ["MusicPack_", "ItemDefinition"],
            ["Spray_", "ItemDefinition"], ["Emoji_", "ItemDefinition"], ["Toy_", "ItemDefinition"],
            ["AthenaCharacter", "ItemDefinition"], ["AthenaBackpack", "ItemDefinition"], ["AthenaPickaxe", "ItemDefinition"],
            ["AthenaGlider", "ItemDefinition"], ["AthenaDance", "ItemDefinition"], ["AthenaItemWrap", "ItemDefinition"],
            ["AthenaMusicPack", "ItemDefinition"], ["AthenaLoadingScreen", "ItemDefinition"], ["AthenaSkyDiveContrail", "ItemDefinition"]
        ];
        foreach (var p in prefixes)
            if (name.StartsWith(p[0], StringComparison.OrdinalIgnoreCase)) return p[1];

        // Path-based zero-I/O hint for item definitions that don't use a standard prefix
        if (path.Contains("/ItemDefinitions/", StringComparison.OrdinalIgnoreCase) ||
            path.Contains("/Items/Cosmetics/", StringComparison.OrdinalIgnoreCase) ||
            path.Contains("/Items/Weapons/", StringComparison.OrdinalIgnoreCase) ||
            path.Contains("/Items/Consumables/", StringComparison.OrdinalIgnoreCase) ||
            path.Contains("/Items/Playsets/", StringComparison.OrdinalIgnoreCase))
        {
            return "ItemDefinition";
        }
        return "Asset";
    }

    private static string? ResolveKind(IFileProvider provider, string path)
    {
        // Fast single-load export-map class lookup: TryLoadPackage only reads the package summary +
        // export/import tables (no export property deserialization and no reflection ConstructObject).
        // Preserves exact game-specific subclass names (e.g. "FortPlaysetPropItemDefinition",
        // "AthenaCharacterItemDefinition") while normalizing core UE asset kinds.
        try
        {
            if (path.EndsWith(".umap", StringComparison.OrdinalIgnoreCase)) return "World";
            if (!provider.TryLoadPackage(path, out var pkg)) return null;
            var exportCount = pkg.ExportMapLength;
            if (exportCount <= 0) return "Asset";

            var assetName = Path.GetFileNameWithoutExtension(path);
            var mainIndex = pkg.GetExportIndex(assetName, StringComparison.OrdinalIgnoreCase);
            if (mainIndex < 0) mainIndex = pkg.GetExportIndex(assetName + "_C", StringComparison.OrdinalIgnoreCase);

            string? mainClass = null;
            if (mainIndex >= 0 && mainIndex < exportCount)
            {
                mainClass = pkg.ResolvePackageIndex(new FPackageIndex(pkg, mainIndex + 1))?.Class?.Name.Text;
            }

            // Fast path: if the main export class is already decisive, skip scanning the rest of the export map.
            if (!string.IsNullOrEmpty(mainClass))
            {
                if (mainClass == "WidgetBlueprintGeneratedClass") return "WidgetBlueprint";
                if (mainClass is "BlueprintGeneratedClass" or "AnimBlueprintGeneratedClass") return "Blueprint";
                if (mainClass is "LevelSequence" or "TemplateSequence") return "LevelSequence";
                if (mainClass == "World") return "World";
                if (mainClass == "StaticMesh") return "StaticMesh";
                if (mainClass == "SkeletalMesh") return "SkeletalMesh";
                if (mainClass == "Material") return "Material";
                if (mainClass.StartsWith("MaterialInstance", StringComparison.Ordinal)) return "MaterialInstance";
                if (mainClass.StartsWith("MaterialFunction", StringComparison.Ordinal)) return "MaterialFunction";
                if (mainClass == "CurveLinearColorAtlas") return "CurveLinearColorAtlas";
                if (mainClass == "CurveLinearColor") return "CurveLinearColor";
                if (mainClass == "CurveFloat") return "CurveFloat";
                if (mainClass == "CurveVector") return "CurveVector";
                if (mainClass == "TextureCube") return "TextureCube";
                if (mainClass == "VolumeTexture") return "VolumeTexture";
                if (mainClass.StartsWith("Texture", StringComparison.Ordinal)) return "Texture";
                if (mainClass == "NiagaraParameterCollection") return "NiagaraParameterCollection";
                if (mainClass == "NiagaraParameterCollectionInstance") return "NiagaraParameterCollectionInstance";
                if (mainClass.StartsWith("Niagara", StringComparison.Ordinal)) return "Niagara";
                if (mainClass.StartsWith("Anim", StringComparison.Ordinal)) return "Animation";
                if (mainClass.StartsWith("Sound", StringComparison.Ordinal)) return "Sound";
                // Game-specific DataAssets / ItemDefinitions (e.g. FortPlaysetPropItemDefinition, AthenaCharacterItemDefinition, AthenaItemWrapDefinition)
                if (mainClass.Contains("ItemDefinition", StringComparison.OrdinalIgnoreCase) ||
                    mainClass.Contains("ItemWrapDefinition", StringComparison.OrdinalIgnoreCase) ||
                    mainClass.EndsWith("DataAsset", StringComparison.OrdinalIgnoreCase) ||
                    mainClass is "DataTable" or "CurveTable" or "MaterialParameterCollection" or "ParticleSystem")
                {
                    return mainClass;
                }
            }

            // Secondary scan only for ambiguous/blueprint packages where a Widget/Blueprint/Sequence export
            // may live at another index.
            bool hasBlueprint = false;
            string? firstClass = mainClass;
            for (var i = 0; i < exportCount; i++)
            {
                var cls = pkg.ResolvePackageIndex(new FPackageIndex(pkg, i + 1))?.Class?.Name.Text;
                if (string.IsNullOrEmpty(cls)) continue;
                firstClass ??= cls;
                if (cls == "WidgetBlueprintGeneratedClass") return "WidgetBlueprint";
                if (cls is "LevelSequence" or "TemplateSequence") return "LevelSequence";
                if (cls is "BlueprintGeneratedClass" or "AnimBlueprintGeneratedClass") hasBlueprint = true;
            }
            if (hasBlueprint) return "Blueprint";

            var c = firstClass ?? "";
            return c switch
            {
                "World" => "World",
                "StaticMesh" => "StaticMesh",
                "SkeletalMesh" => "SkeletalMesh",
                "Material" => "Material",
                _ when c.StartsWith("MaterialInstance", StringComparison.Ordinal) => "MaterialInstance",
                _ when c.StartsWith("MaterialFunction", StringComparison.Ordinal) => "MaterialFunction",
                "CurveLinearColorAtlas" => "CurveLinearColorAtlas",
                "CurveLinearColor" => "CurveLinearColor",
                "CurveFloat" => "CurveFloat",
                "CurveVector" => "CurveVector",
                "TextureCube" => "TextureCube",
                "VolumeTexture" => "VolumeTexture",
                _ when c.StartsWith("Texture", StringComparison.Ordinal) => "Texture",
                "NiagaraParameterCollection" => "NiagaraParameterCollection",
                "NiagaraParameterCollectionInstance" => "NiagaraParameterCollectionInstance",
                _ when c.StartsWith("Niagara", StringComparison.Ordinal) => "Niagara",
                _ when c.StartsWith("Anim", StringComparison.Ordinal) => "Animation",
                _ when c.StartsWith("Sound", StringComparison.Ordinal) => "Sound",
                _ => c.Length > 0 ? c : "Asset"
            };
        }
        catch
        {
            return null;
        }
    }
}
