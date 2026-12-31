using System.Diagnostics;
using CUE4Parse.Encryption.Aes;
using CUE4Parse.FileProvider;
using CUE4Parse.MappingsProvider.Usmap;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Versions;
using UExplorer.Config;

namespace UExplorer.Services;

public sealed record MountProgress(string Stage, float? Progress = null, TimeSpan Elapsed = default);

public sealed record MountResult(
    DefaultFileProvider? Provider,
    int FileCount,
    string GameSummary,
    TimeSpan Elapsed,
    string? Error,
    string? ResolvedMappingsPath = null,
    IReadOnlyList<string>? Warnings = null);

public sealed class StreamedUsmapTypeMappingsProvider : UsmapTypeMappingsProvider
{
    private readonly byte[] _bytes;
    private readonly StringComparer? _comparer;

    public StreamedUsmapTypeMappingsProvider(byte[] bytes, StringComparer? comparer = null)
    {
        _bytes = bytes;
        _comparer = comparer;
        Load(bytes, comparer);
    }

    public override void Reload() => Load(_bytes, _comparer);
}

/// <summary>
/// Mounts an Unreal Engine game directory with AES keys and .usmap mappings into a CUE4Parse DefaultFileProvider.
/// </summary>
public sealed class GameMountService : IDisposable
{
    private DefaultFileProvider? _provider;
    private volatile string _status = "No game mounted. Open Settings tab on the top bar to configure.";
    private volatile bool _isMounting;
    private volatile bool _disposed;
    private readonly SemaphoreSlim _mountLock = new(1, 1);
    private readonly object _ctsLock = new();
    private CancellationTokenSource? _activeMountCts;

    public DefaultFileProvider? Provider => Volatile.Read(ref _provider);
    public string Status => _status;
    public bool IsMounting => _isMounting;
    public bool IsMounted => Provider is { Files.Count: > 0 };

    public bool Mount(UexManifest manifest, out string status)
    {
        var result = MountAsync(manifest).GetAwaiter().GetResult();
        status = result.Error ?? result.GameSummary;
        return result.Error is null && result.Provider is not null;
    }

    public async Task<MountResult> MountAsync(
        UexManifest manifest,
        IProgress<MountProgress>? progress = null,
        CancellationToken ct = default,
        bool saveManifest = true)
    {
        ArgumentNullException.ThrowIfNull(manifest);
        if (_disposed)
            return new MountResult(null, 0, "Mount service disposed.", TimeSpan.Zero, "Mount service disposed.");

        // Snapshot manifest inputs on caller thread before entering ThreadPool work
        var gameDirectory = CleanInput(manifest.GameDirectory);
        var engineVersion = manifest.EngineVersion;
        var readShaderMaps = manifest.ReadShaderMaps;
        var mainAesKey = CleanInput(manifest.MainAesKey);
        var dynamicKeys = manifest.DynamicKeys.Select(d => (CleanInput(d.Guid), CleanInput(d.Key))).ToList();
        var mappingsPathSpec = CleanInput(manifest.MappingsPath);
        var useMappings = manifest.UseMappings;

        var myCts = CancellationTokenSource.CreateLinkedTokenSource(ct);
        lock (_ctsLock)
        {
            if (_disposed)
            {
                myCts.Dispose();
                return new MountResult(null, 0, "Mount service disposed.", TimeSpan.Zero, "Mount service disposed.");
            }
            var prev = _activeMountCts;
            _activeMountCts = myCts;
            try { prev?.Cancel(); } catch { }
        }

        return await Task.Run(async () =>
        {
            var sw = Stopwatch.StartNew();
            var lockAcquired = false;
            DefaultFileProvider? provider = null;

            void Report(string stage, float? pct = null)
            {
                _status = stage;
                progress?.Report(new MountProgress(stage, pct, sw.Elapsed));
            }

            try
            {
                await _mountLock.WaitAsync(myCts.Token).ConfigureAwait(false);
                lockAcquired = true;
                myCts.Token.ThrowIfCancellationRequested();

                if (_disposed)
                    return new MountResult(null, 0, "Mount service disposed.", sw.Elapsed, "Mount service disposed.");

                _isMounting = true;
                Report("Validating game directory...", 0.05f);

                if (string.IsNullOrWhiteSpace(gameDirectory) || !Directory.Exists(gameDirectory))
                {
                    const string errMsg = "Game directory does not exist.";
                    _status = errMsg;
                    return new MountResult(null, 0, errMsg, sw.Elapsed, errMsg);
                }

                myCts.Token.ThrowIfCancellationRequested();
                Report("Scanning archives (Initialize)...", 0.20f);

                var fnProfile = UExPakingsService.TryGuessFortniteProfile(gameDirectory);
                var applyProfile = fnProfile is not null && fnProfile.EngineVersion == engineVersion;
                var versions = new VersionContainer(
                    engineVersion,
                    ver: applyProfile && fnProfile!.FileVersionOverride is { } verOverride ? verOverride : default,
                    optionOverrides: applyProfile ? fnProfile!.OptionOverrides : null);
                provider = new DefaultFileProvider(gameDirectory, SearchOption.AllDirectories, versions, StringComparer.OrdinalIgnoreCase)
                {
                    ReadShaderMaps = readShaderMaps
                };
                provider.Initialize();

                myCts.Token.ThrowIfCancellationRequested();
                Report("Decrypting archives (SubmitKeys)...", 0.45f);

                var warnings = new List<string>();
                var keys = new Dictionary<FGuid, FAesKey>();
                var guidlessKeys = new List<FAesKey>();
                if (!string.IsNullOrWhiteSpace(mainAesKey))
                {
                    if (TryParseAesKey(mainAesKey, out var mainKey, out var keyErr))
                        keys[new FGuid()] = mainKey!;
                    else
                        warnings.Add($"Invalid Main AES key ignored: {keyErr}");
                }

                foreach (var (guid, key) in dynamicKeys)
                {
                    if (string.IsNullOrWhiteSpace(key))
                        continue;
                    if (!TryParseAesKey(key, out var aesKey, out var keyErr))
                    {
                        warnings.Add($"Invalid dynamic AES key ignored: {keyErr}");
                        continue;
                    }
                    if (string.IsNullOrWhiteSpace(guid))
                    {
                        guidlessKeys.Add(aesKey!);
                    }
                    else
                    {
                        try
                        {
                            keys[new FGuid(guid.Trim().Replace("-", ""))] = aesKey!;
                        }
                        catch (Exception ex)
                        {
                            warnings.Add($"Invalid dynamic AES GUID '{guid}': {ex.Message}");
                        }
                    }
                }

                // Always mount unencrypted archives (e.g. OT6.5, OT11, Cert+Full, or games without AES keys)
                provider.Mount();

                if (keys.Count > 0)
                    provider.SubmitKeys(keys);

                // Auto-detect GUIDs for custom AES keys (like FModel) by testing against remaining encrypted VFS readers
                if (guidlessKeys.Count > 0 && provider.UnloadedVfs.Count > 0)
                {
                    var autoResolved = new Dictionary<FGuid, FAesKey>();
                    foreach (var reader in provider.UnloadedVfs.ToArray())
                    {
                        if (!reader.IsEncrypted)
                            continue;
                        foreach (var candidate in guidlessKeys)
                        {
                            try
                            {
                                if (reader.TestAesKey(candidate))
                                {
                                    autoResolved[reader.EncryptionKeyGuid] = candidate;
                                    break;
                                }
                            }
                            catch
                            {
                            }
                        }
                    }
                    if (autoResolved.Count > 0)
                        provider.SubmitKeys(autoResolved);
                }

                myCts.Token.ThrowIfCancellationRequested();
                Report("Mounting file index (PostMount)...", 0.70f);
                provider.PostMount();

                myCts.Token.ThrowIfCancellationRequested();
                var resolvedMappingsPath = mappingsPathSpec;
                if (useMappings && UExPakingsService.IsHttpUrl(resolvedMappingsPath))
                {
                    Report("Streaming type mappings (.usmap)...", 0.90f);
                    var bytes = UExPakingsService.StreamMappingsAsync(resolvedMappingsPath!, myCts.Token).GetAwaiter().GetResult();
                    provider.MappingsContainer = new StreamedUsmapTypeMappingsProvider(bytes, StringComparer.Ordinal);
                }
                else
                {
                    Report("Loading type mappings (.usmap)...", 0.90f);
                    if (useMappings && !string.IsNullOrWhiteSpace(mappingsPathSpec) && !File.Exists(mappingsPathSpec))
                        warnings.Add($"Mappings file not found: '{mappingsPathSpec}'");
                    if (useMappings && (string.IsNullOrWhiteSpace(resolvedMappingsPath) || !File.Exists(resolvedMappingsPath)))
                    {
                        if (Directory.Exists(AppContext.BaseDirectory))
                        {
                            var verMatch = System.Text.RegularExpressions.Regex.Match(gameDirectory, @"(?<!\d)(\d{1,3})\.(\d{1,3})(?!\d)");
                            if (verMatch.Success)
                            {
                                var tokDot = $"{verMatch.Groups[1].Value}.{verMatch.Groups[2].Value}";
                                var tokUnd = $"{verMatch.Groups[1].Value}_{verMatch.Groups[2].Value}";
                                var matchedUsmap = Directory.EnumerateFiles(AppContext.BaseDirectory, "*.usmap")
                                    .FirstOrDefault(f =>
                                    {
                                        var name = Path.GetFileNameWithoutExtension(f);
                                        return name.Contains(tokDot, StringComparison.OrdinalIgnoreCase) ||
                                               name.Contains(tokUnd, StringComparison.OrdinalIgnoreCase);
                                    });
                                if (matchedUsmap is not null)
                                    resolvedMappingsPath = matchedUsmap;
                            }
                        }
                    }

                    if (useMappings && !string.IsNullOrWhiteSpace(resolvedMappingsPath) && File.Exists(resolvedMappingsPath))
                    {
                        provider.MappingsContainer = new FileUsmapTypeMappingsProvider(resolvedMappingsPath, StringComparer.Ordinal);
                    }
                    else
                    {
                        resolvedMappingsPath = null;
                    }
                }

                // Repair known broken .usmap schemas (e.g. Fortnite 21.51 UExPakings dumps
                // MaterialCachedParameterEntry.ParameterInfoSet as ByteProperty instead of SetProperty<MaterialParameterInfo>).
                // UsmapRepair already handles full-size lossy dumps that keep the Set element type; this
                // covers the partially repaired dump whose element type is also missing.
                if (provider.MappingsContainer?.MappingsForGame?.Types is { } mappingTypes &&
                    mappingTypes.TryGetValue("MaterialCachedParameterEntry", out var cachedParamEntry))
                {
                    foreach (var paramInfoSetProp in cachedParamEntry.Properties.Values)
                    {
                        if (paramInfoSetProp.Name == "ParameterInfoSet" &&
                            paramInfoSetProp.MappingType.Type == "ByteProperty")
                        {
                            paramInfoSetProp.MappingType = new CUE4Parse.MappingsProvider.PropertyType(
                                "SetProperty",
                                innerType: new CUE4Parse.MappingsProvider.PropertyType("StructProperty", structType: "MaterialParameterInfo"));
                        }
                    }
                }

                myCts.Token.ThrowIfCancellationRequested();
                if (_disposed)
                {
                    provider.Dispose();
                    provider = null;
                    return new MountResult(null, 0, "Mount service disposed.", sw.Elapsed, "Mount service disposed.");
                }

                if (saveManifest)
                    manifest.SaveDefault();

                var summary = $"Mounted {provider.MountedVfs.Count} archives | {provider.Files.Count:N0} files | AES={provider.Keys.Count}";
                var oldProvider = Interlocked.Exchange(ref _provider, provider);
                var fileCount = provider.Files.Count;
                var mounted = provider;
                provider = null;
                oldProvider?.Dispose();

                _status = summary;
                Report(summary, 1.0f);
                return new MountResult(mounted, fileCount, summary, sw.Elapsed, null, resolvedMappingsPath, warnings.Count > 0 ? warnings : null);
            }
            catch (OperationCanceledException)
            {
                provider?.Dispose();
                const string cancelMsg = "Mount cancelled.";
                if (!_disposed && Volatile.Read(ref _provider) is null)
                    _status = cancelMsg;
                return new MountResult(null, 0, cancelMsg, sw.Elapsed, cancelMsg);
            }
            catch (ObjectDisposedException)
            {
                provider?.Dispose();
                return new MountResult(null, 0, "Mount service disposed.", sw.Elapsed, "Mount service disposed.");
            }
            catch (Exception e)
            {
                provider?.Dispose();
                var errMsg = $"Mount failed: {e.Message}";
                _status = errMsg;
                return new MountResult(null, 0, errMsg, sw.Elapsed, errMsg);
            }
            finally
            {
                _isMounting = false;
                lock (_ctsLock)
                {
                    if (ReferenceEquals(_activeMountCts, myCts))
                        _activeMountCts = null;
                }
                myCts.Dispose();
                if (lockAcquired)
                {
                    try { _mountLock.Release(); }
                    catch (ObjectDisposedException) { }
                }
            }
        }, CancellationToken.None).ConfigureAwait(false);
    }

    private static string CleanInput(string? raw)
    {
        if (string.IsNullOrWhiteSpace(raw)) return string.Empty;
        var s = raw.Trim();
        if (s.Length >= 2 && ((s[0] == '"' && s[^1] == '"') || (s[0] == '\'' && s[^1] == '\'')))
            s = s[1..^1].Trim();
        return s;
    }

    private static bool TryParseAesKey(string raw, out FAesKey? key, out string? error)
    {
        key = null;
        error = null;
        var clean = CleanInput(raw);
        if (clean.StartsWith("0X", StringComparison.Ordinal))
            clean = "0x" + clean[2..];
        try
        {
            key = new FAesKey(clean);
            return true;
        }
        catch (Exception ex)
        {
            error = $"{ex.Message} (expected 0x + 64 hex chars or 64 hex chars)";
            return false;
        }
    }

    public void Dispose()
    {
        _disposed = true;
        lock (_ctsLock)
        {
            try { _activeMountCts?.Cancel(); } catch { }
        }
        Interlocked.Exchange(ref _provider, null)?.Dispose();
        _mountLock.Dispose();
    }
}
