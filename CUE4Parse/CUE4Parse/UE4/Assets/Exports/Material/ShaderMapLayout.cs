using System.Diagnostics;
using System.Security.Cryptography;
using System.Text;
using CUE4Parse.UE4.Readers;
using CUE4Parse.UE4.Versions;
using Newtonsoft.Json;

namespace CUE4Parse.UE4.Assets.Exports.Material;

/// <summary>Thrown when frozen shader map data does not look like a valid parse (wrong layout).</summary>
public sealed class LayoutMismatchException(string message) : Exception(message);

public sealed class ShaderMapLayoutProfile
{
    public string Game = "";
    public string FittedAt = "";
    /// <summary>Extra bytes to skip or branch choices at each named hook point. Anything not listed means 0.</summary>
    public Dictionary<string, int> Gaps = new();
    /// <summary>Type layout name:size:hash list of the build this was fitted on. Diff two of these to see what changed between builds.</summary>
    public List<string> Fingerprint = new();
}

/// <summary>
/// Automatic byte-offset and version-branch fitting for frozen (memory image) shader maps.
/// </summary>
public static class ShaderMapLayout
{
    public static bool AutoFitEnabled = true;
    public static int MaxNonZeroGaps = 4;
    public static int MaxAttempts = 200_000;
    public static TimeSpan MaxFitTime = TimeSpan.FromSeconds(20);

    public static string ProfilePath = Path.Combine(AppContext.BaseDirectory, "ShaderMapLayoutProfiles.json");

    /// <summary>Byte amounts tried at every gap point, in order. Keep 0 first.</summary>
    public static readonly int[] Candidates = [0, 4, 8, 12, 16, 24, 32, 40, 48, 64, -4, -8];

    /// <summary>Human readable log of what the fitter did (newest last). Show it in your UI or probe report.</summary>
    public static readonly List<string> Events = [];

    private static readonly object Sync = new();
    private static readonly Dictionary<string, ShaderMapLayoutProfile> Profiles = LoadProfiles();
    private static readonly HashSet<string> FailedKeys = [];

    [ThreadStatic] private static Dictionary<string, int>? _active;
    [ThreadStatic] private static FitState? _fit;

    private sealed class FitState
    {
        public readonly Dictionary<string, int> Values = new();
        public readonly Dictionary<string, int[]> PointCandidates = new();
        public readonly List<string> Order = new();
    }

    private sealed class Scope(Action restore) : IDisposable
    {
        public void Dispose() => restore();
    }

    /// <summary>
    /// Call at a place where an engine fork might have inserted bytes.
    /// </summary>
    public static void Gap(FArchive Ar, string name)
    {
        int bytes;
        var fit = _fit;
        if (fit != null)
        {
            if (!fit.Values.TryGetValue(name, out bytes))
            {
                bytes = 0;
                fit.Values[name] = 0;
                fit.PointCandidates[name] = Candidates;
                fit.Order.Add(name);
            }
        }
        else if (_active == null || !_active.TryGetValue(name, out bytes))
        {
            bytes = BuiltInGap(Ar.Game, name);
        }

        if (bytes != 0)
        {
            var nextPos = Ar.Position + bytes;
            if (nextPos < 0 || nextPos > Ar.Length)
                throw new LayoutMismatchException($"Gap {name} ({bytes}) moves position {nextPos} outside archive length {Ar.Length}");
            Ar.Position = nextPos;
        }
    }

    /// <summary>
    /// Call at a place where an engine fork or mid-generation build (e.g. FN 17.50) might use an older or newer struct layout.
    /// Option 0 is always the default for the current EGame.
    /// </summary>
    public static int Branch(FArchive Ar, string name, params int[] options)
    {
        if (options.Length == 0)
            return 0;

        var fit = _fit;
        if (fit != null)
        {
            if (!fit.Values.TryGetValue(name, out var choice))
            {
                choice = options[0];
                fit.Values[name] = choice;
                fit.PointCandidates[name] = options;
                fit.Order.Add(name);
            }
            return choice;
        }

        if (_active != null && _active.TryGetValue(name, out var cached))
            return cached;

        return options[0];
    }

    public static void CheckCount(FArchive Ar, long count, long elementSize)
    {
        if (count < 0 || (elementSize > 0 && count * elementSize > Ar.Length))
            throw new LayoutMismatchException($"Array of {count} x {elementSize} bytes does not fit in {Ar.Length} bytes");
    }

    private static int BuiltInGap(EGame game, string name)
    {
        return 0;
    }

    public static string MakeKey(EGame game, FPointerTableBase? table, int frozenLength, out List<string> fingerprint)
    {
        fingerprint = [];
        if (table?.TypeDependencies is { Length: > 0 })
        {
            foreach (var d in table.TypeDependencies)
                fingerprint.Add($"{d.Name}:{d.SavedLayoutSize}:{d.SavedLayoutHash}");
        }
        else if (table is FShaderMapPointerTable smTable)
        {
            fingerprint.Add($"Types:{smTable.Types?.Length ?? 0}:VFTypes:{smTable.VFTypes?.Length ?? 0}");
        }

        fingerprint.Sort(StringComparer.Ordinal);
        var hashInput = fingerprint.Count > 0 ? string.Join('|', fingerprint) : $"NoDeps:{game}";
        var hash = Convert.ToHexString(SHA1.HashData(Encoding.UTF8.GetBytes(hashInput)));
        return $"{game}:{hash[..16]}";
    }

    public static IDisposable UseProfile(string key)
    {
        var previous = _active;
        lock (Sync)
        {
            _active = Profiles.TryGetValue(key, out var profile) ? profile.Gaps : null;
        }

        return new Scope(() => _active = previous);
    }

    public static bool TryFit(string key, EGame game, List<string> fingerprint, Func<FShaderMapContent> attempt, out FShaderMapContent? fitted)
    {
        fitted = null;
        if (!AutoFitEnabled)
            return false;

        lock (Sync)
        {
            if (Profiles.TryGetValue(key, out var existing))
            {
                var prev = _active;
                _active = existing.Gaps;
                try
                {
                    fitted = attempt();
                    return true;
                }
                catch
                {
                    fitted = null;
                }
                finally
                {
                    _active = prev;
                }
            }

            if (FailedKeys.Contains(key))
                return false;
        }

        var sw = Stopwatch.StartNew();
        var attempts = 0;

        // Try known mid-generation engine presets before backtracking (0.2 ms, fingerprinted safely on success).
        var presets = game switch
        {
            EGame.GAME_UE4_25 => new[]
            {
                new Dictionary<string, int>
                {
                    ["Bindings.MergedResources"] = 1,
                    ["Shader.AfterParameterMapInfo"] = 8,
                    ["UES.TexParamCount"] = 6
                }
            },
            EGame.GAME_UE5_7 => new[]
            {
                new Dictionary<string, int>
                {
                    ["UES.Header58"] = 1,
                    ["UES.HasPreshaderFields"] = 0,
                    ["UES.TexParamCount"] = 7,
                    ["UES.HasTexCollections"] = 1,
                    ["MPD.HasPreshader2"] = 1,
                    ["MPD.Version"] = 3,
                    ["UES.HasCompactVS"] = 1
                }
            },
            _ => []
        };
        foreach (var preset in presets)
        {
            attempts++;
            var prev = _active;
            _active = preset;
            try
            {
                fitted = attempt();
            }
            catch
            {
                fitted = null;
            }
            finally
            {
                _active = prev;
            }
            if (fitted != null)
            {
                var profile = new ShaderMapLayoutProfile
                {
                    Game = game.ToString(),
                    FittedAt = DateTime.Now.ToString("s"),
                    Gaps = preset,
                    Fingerprint = fingerprint
                };
                lock (Sync)
                {
                    Profiles[key] = profile;
                    SaveProfiles();
                }
                Record($"Fitted {key} via preset in {sw.ElapsedMilliseconds} ms: {string.Join(", ", preset.Select(kv => $"{kv.Key}={kv.Value}"))}");
                return true;
            }
        }

        var state = new FitState();
        Exception? lastErr = null;

        for (var maxNonZero = 0; maxNonZero <= MaxNonZeroGaps; maxNonZero++)
        {
            state.Values.Clear();
            state.PointCandidates.Clear();
            state.Order.Clear();

            while (true)
            {
                if (++attempts > MaxAttempts || sw.Elapsed > MaxFitTime)
                    goto failed;

                _fit = state;
                try
                {
                    fitted = attempt();
                }
                catch (Exception ex)
                {
                    lastErr = ex;
                    fitted = null;
                }
                finally
                {
                    _fit = null;
                }

                if (fitted != null)
                {
                    var nonDefault = new Dictionary<string, int>();
                    foreach (var kv in state.Values)
                    {
                        var cands = state.PointCandidates[kv.Key];
                        if (kv.Value != cands[0])
                            nonDefault[kv.Key] = kv.Value;
                    }

                    var profile = new ShaderMapLayoutProfile
                    {
                        Game = game.ToString(),
                        FittedAt = DateTime.Now.ToString("s"),
                        Gaps = nonDefault,
                        Fingerprint = fingerprint
                    };

                    lock (Sync)
                    {
                        Profiles[key] = profile;
                        SaveProfiles();
                    }

                    var used = string.Join(", ", nonDefault.Select(kv => $"{kv.Key}={kv.Value}"));
                    Record($"Fitted {key} in {attempts} attempts ({sw.ElapsedMilliseconds} ms): {(used.Length == 0 ? "default layout" : used)}");
                    return true;
                }

                if (!Backtrack(state, maxNonZero))
                    break;
            }
        }

    failed:
        // Only lock out keys that actually had a valid TypeDependencies fingerprint
        if (fingerprint.Count > 1)
        {
            lock (Sync)
            {
                FailedKeys.Add(key);
            }
        }

        Record($"Could not fit {key} after {attempts} attempts ({sw.ElapsedMilliseconds} ms). Last error: {lastErr?.GetType().Name}: {lastErr?.Message}");
        return false;
    }

    private static bool Backtrack(FitState s, int maxNonZero)
    {
        while (s.Order.Count > 0)
        {
            var name = s.Order[^1];
            var candidates = s.PointCandidates[name];
            var index = Array.IndexOf(candidates, s.Values[name]);
            var nonZeroElsewhere = s.Values.Count(kv => kv.Key != name && kv.Value != s.PointCandidates[kv.Key][0]);

            if (index + 1 < candidates.Length && nonZeroElsewhere + 1 <= maxNonZero)
            {
                s.Values[name] = candidates[index + 1];
                return true;
            }

            s.Values.Remove(name);
            s.PointCandidates.Remove(name);
            s.Order.RemoveAt(s.Order.Count - 1);
        }

        return false;
    }

    public static void Record(string message)
    {
        lock (Sync)
        {
            Events.Add($"{DateTime.Now:HH:mm:ss} {message}");
            if (Events.Count > 200)
                Events.RemoveAt(0);
        }

        Log.Information("[ShaderMapLayout] {Message}", message);
    }

    private static Dictionary<string, ShaderMapLayoutProfile> LoadProfiles()
    {
        try
        {
            if (File.Exists(ProfilePath))
            {
                var loaded = JsonConvert.DeserializeObject<Dictionary<string, ShaderMapLayoutProfile>>(File.ReadAllText(ProfilePath));
                if (loaded != null)
                    return loaded;
            }
        }
        catch
        {
            // a broken cache file is simply ignored
        }

        return new Dictionary<string, ShaderMapLayoutProfile>();
    }

    private static void SaveProfiles()
    {
        try
        {
            File.WriteAllText(ProfilePath, JsonConvert.SerializeObject(Profiles, Formatting.Indented));
        }
        catch
        {
            // read-only folder: the profile just stays in memory for this session
        }
    }
}
