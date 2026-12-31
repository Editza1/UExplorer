using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using CUE4Parse.FileProvider;
using CUE4Parse.FileProvider.Objects;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Material;
using UExplorer.Config;
using UExplorer.Export;
using UExplorer.Scene;

namespace UExplorer.Services;

public static class HeadlessCliRunner
{
    private static readonly string[] CliFlags =
    [
        "--cli", "--find", "--export", "--export-match",
        "--inspect-niagara", "--inspect-material", "--help", "-h"
    ];

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool AttachConsole(int dwProcessId);

    public static bool ShouldRun(string[] args) =>
        args.Any(a => CliFlags.Contains(a, StringComparer.OrdinalIgnoreCase));

    public static int Run(string[] args)
    {
        if (!Console.IsOutputRedirected)
            AttachConsole(-1);

        if (args.Contains("--help", StringComparer.OrdinalIgnoreCase) || args.Contains("-h", StringComparer.OrdinalIgnoreCase))
        {
            PrintUsage();
            return 0;
        }

        string? outFile = GetArgValue(args, "--out");
        StreamWriter? fileWriter = null;
        var origOut = Console.Out;
        var origErr = Console.Error;

        try
        {
            if (!string.IsNullOrWhiteSpace(outFile))
            {
                var fullOut = Path.GetFullPath(outFile);
                Directory.CreateDirectory(Path.GetDirectoryName(fullOut)!);
                fileWriter = new StreamWriter(fullOut, append: false) { AutoFlush = true };
                Console.SetOut(fileWriter);
                Console.SetError(fileWriter);
            }

            string? manifestPath = GetArgValue(args, "--manifest");
            var manifest = !string.IsNullOrWhiteSpace(manifestPath)
                ? UexManifest.LoadFromFile(manifestPath) ?? new UexManifest()
                : UexManifest.LoadDefault();
            if (string.IsNullOrWhiteSpace(manifest.GameDirectory))
                manifest.TryImportFromFModel(out _);
            if (GetArgValue(args, "--mappings") is { } mappingsArg && !string.IsNullOrWhiteSpace(mappingsArg))
                manifest.MappingsPath = mappingsArg;

            if (string.IsNullOrWhiteSpace(manifest.GameDirectory) || !Directory.Exists(manifest.GameDirectory))
            {
                Console.Error.WriteLine($"[FAIL] GameDirectory not configured or missing: '{manifest.GameDirectory}'");
                return 1;
            }

            using var mount = new GameMountService();
            var result = mount.MountAsync(manifest, progress: null, saveManifest: false).GetAwaiter().GetResult();
            if (result.Error is not null || result.Provider is null)
            {
                Console.Error.WriteLine($"[FAIL] Mount failed: {result.Error}");
                return 1;
            }

            var prov = result.Provider;
            Console.WriteLine($"[OK] Mounted {prov.Files.Count:N0} files from {manifest.GameDirectory} in {result.Elapsed.TotalMilliseconds:F0} ms");

            int limit = int.TryParse(GetArgValue(args, "--limit"), out var parsedLimit) && parsedLimit > 0 ? parsedLimit : 50;
            int exitCode = 0;
            bool didWork = false;

            if (GetArgValue(args, "--find") is { } findPat)
            {
                didWork = true;
                RunFind(prov, findPat, limit);
            }

            if (GetArgValue(args, "--export") is { } exportPkg)
            {
                didWork = true;
                if (!RunExport(prov, exportPkg))
                    exitCode = 1;
            }

            if (GetArgValue(args, "--export-match") is { } exportMatch)
            {
                didWork = true;
                var matches = FindMatches(prov, exportMatch, limit).ToList();
                Console.WriteLine($"[export-match] Found {matches.Count} matching packages for '{exportMatch}'");
                foreach (var m in matches)
                {
                    if (!RunExport(prov, m))
                        exitCode = 1;
                }
            }

            if (GetArgValue(args, "--inspect-niagara") is { } niagPkg)
            {
                didWork = true;
                if (!RunInspectNiagara(prov, niagPkg))
                    exitCode = 1;
            }

            if (GetArgValue(args, "--inspect-material") is { } matPkg)
            {
                didWork = true;
                if (!RunInspectMaterial(prov, matPkg))
                    exitCode = 1;
            }

            if (!didWork)
            {
                PrintUsage();
                return 1;
            }

            return exitCode;
        }
        finally
        {
            Console.SetOut(origOut);
            Console.SetError(origErr);
            fileWriter?.Dispose();
        }
    }

    private static void PrintUsage()
    {
        Console.WriteLine("UExplorer Headless CLI:");
        Console.WriteLine("  --manifest <uexmanif>               Load manifest file (.uexmanif)");
        Console.WriteLine("  --mappings <usmap>                  Override mappings (.usmap) path");
        Console.WriteLine("  --find <pattern> [--limit N]        Search mounted packages");
        Console.WriteLine("  --export <packagePath>              Export asset (mesh/material/niagara/world) to UnrealBridge");
        Console.WriteLine("  --export-match <pattern> [--limit N] Export matching packages");
        Console.WriteLine("  --inspect-niagara <packagePath>     Print Niagara emitters, parameters & VM samples");
        Console.WriteLine("  --inspect-material <packagePath>    Print Material properties & parameters");
        Console.WriteLine("  --out <filePath>                    Write output to file");
    }

    private static string? GetArgValue(string[] args, string flag)
    {
        for (int i = 0; i < args.Length - 1; i++)
        {
            if (args[i].Equals(flag, StringComparison.OrdinalIgnoreCase))
                return args[i + 1];
        }
        return null;
    }

    private static IEnumerable<string> FindMatches(IFileProvider prov, string pattern, int limit)
    {
        var rx = new Regex(Regex.Escape(pattern).Replace("\\*", ".*"), RegexOptions.IgnoreCase);
        return prov.Files.Keys
            .Where(k => (k.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase) || k.EndsWith(".umap", StringComparison.OrdinalIgnoreCase))
                        && rx.IsMatch(k))
            .OrderBy(k => k, StringComparer.OrdinalIgnoreCase)
            .Take(limit);
    }

    private static void RunFind(IFileProvider prov, string pattern, int limit)
    {
        var matches = FindMatches(prov, pattern, limit).ToList();
        Console.WriteLine($"[find] '{pattern}' -> {matches.Count} results (limit {limit}):");
        foreach (var m in matches)
            Console.WriteLine($"  {m}");
    }

    private static bool TryFindGameFile(IFileProvider prov, string path, out CUE4Parse.FileProvider.Objects.GameFile? gf)
    {
        if (prov.Files.TryGetValue(path, out gf))
            return true;
        gf = prov.Files.FirstOrDefault(kv => kv.Key.Equals(path, StringComparison.OrdinalIgnoreCase)).Value;
        return gf is not null;
    }

    private static bool TryLoadAnyPackage(IFileProvider prov, string path, out CUE4Parse.UE4.Assets.IPackage? pkg)
    {
        pkg = null;
        try
        {
            if (TryFindGameFile(prov, path, out var gf) && gf is not null)
            {
                pkg = prov.LoadPackage(gf);
                return pkg is not null;
            }
            var noExt = path.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase) || path.EndsWith(".umap", StringComparison.OrdinalIgnoreCase)
                ? path[..path.LastIndexOf('.')]
                : path;
            return prov.TryLoadPackage(noExt, out pkg);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"[LoadPackage Error] {path}: {ex.Message}");
            return false;
        }
    }

    private static bool RunExport(IFileProvider prov, string packagePath)
    {
        UnrealBridgeExporter.ExportOutcome outcome;
        if (TryFindGameFile(prov, packagePath, out var gf) && gf is not null && prov.TryLoadPackage(gf, out var pkg))
        {
            var exports = pkg.GetExports().ToList();
            var primary = exports.FirstOrDefault(e => e is CUE4Parse.UE4.Objects.Engine.UWorld)
                ?? exports.FirstOrDefault(e => e is CUE4Parse.UE4.Assets.Exports.StaticMesh.UStaticMesh or CUE4Parse.UE4.Assets.Exports.SkeletalMesh.USkeletalMesh or UUnrealMaterial)
                ?? exports.FirstOrDefault(e => e.ExportType is "NiagaraSystem")
                ?? exports.FirstOrDefault(e => e.ExportType is "NiagaraEmitter")
                ?? exports.FirstOrDefault();
            outcome = primary is not null
                ? UnrealBridgeExporter.ExportObject(primary, prov, Console.WriteLine)
                : new UnrealBridgeExporter.ExportOutcome(false, "Unknown", packagePath, "", "", $"No exportable objects in '{packagePath}'.");
        }
        else
        {
            outcome = UnrealBridgeExporter.ExportByPackagePath(prov, packagePath, log: Console.WriteLine);
        }
        Console.WriteLine($"[export] success={outcome.Success} kind={outcome.AssetKind} name={outcome.AssetName}");
        Console.WriteLine($"  dir={outcome.OutputDirectory}");
        Console.WriteLine($"  manifest={outcome.ManifestPath}");
        Console.WriteLine($"  msg={outcome.Message}");
        return outcome.Success;
    }

    private static bool RunInspectNiagara(IFileProvider prov, string packagePath)
    {
        if (!TryLoadAnyPackage(prov, packagePath, out var pkg) || pkg is null)
        {
            Console.Error.WriteLine($"[FAIL] Could not load package '{packagePath}'");
            return false;
        }
        var exports = pkg.GetExports().ToList();
        var obj = exports.FirstOrDefault(e => e.ExportType is "NiagaraSystem")
            ?? exports.FirstOrDefault(e => e.ExportType is "NiagaraEmitter")
            ?? exports.FirstOrDefault();
        if (obj is null)
        {
            Console.Error.WriteLine($"[FAIL] No NiagaraSystem/NiagaraEmitter in '{packagePath}'");
            return false;
        }

        var asset = new NiagaraAsset(obj, obj.Name);
        Console.WriteLine($"=== Niagara: {obj.Name} ({obj.ExportType}) ===");
        Console.WriteLine($"Sprites={asset.SpriteEmitters.Count}, Meshes={asset.MeshEmitters.Count}, Lights={asset.LightEmitters.Count}");

        foreach (var se in asset.SpriteEmitters)
        {
            Console.WriteLine($"[Sprite] {se.EmitterName} enabled={se.Enabled} local={se.LocalSpace} max={se.MaxParticles} life={se.Lifetime:F2}");
            Console.WriteLine($"  size=({se.SpriteSize.X:F1},{se.SpriteSize.Y:F1}) mult={se.SizeMultiplier:F2} spawnRad={se.SpawnRadius:F1} lineLen={se.VerticalLineLength:F1} turb={se.TurbulenceStrength:F3}");
            Console.WriteLine($"  velZ={se.VelocitySpeed:F1} gravZ={se.GravityZ:F1} origin=({se.OriginOffset.X:F1},{se.OriginOffset.Y:F1},{se.OriginOffset.Z:F1}) mat={se.Material?.Name}");
            PrintVmSummary(se.VmSimulation);
            PrintBaked(UExplorer.Export.NiagaraMotionBaker.Bake(asset, se.VmSimulation, false, se.Lifetime, se.OriginOffset, se.SizeMultiplier));
        }

        foreach (var me in asset.MeshEmitters)
        {
            Console.WriteLine($"[Mesh] {me.EmitterName} enabled={me.Enabled} local={me.LocalSpace} max={me.MaxParticles} life={me.Lifetime:F2} mesh={me.Mesh.Name}");
            Console.WriteLine($"  scale=({me.Scale.X:F2},{me.Scale.Y:F2},{me.Scale.Z:F2}) rot=({me.RotationEuler.X:F1},{me.RotationEuler.Y:F1},{me.RotationEuler.Z:F1}) spin=({me.SpinSpeedEuler.X:F1},{me.SpinSpeedEuler.Y:F1},{me.SpinSpeedEuler.Z:F1})");
            Console.WriteLine($"  travel=({me.TravelVector.X:F1},{me.TravelVector.Y:F1},{me.TravelVector.Z:F1}) facing={me.FacingMode} lockedAxis={me.LockedAxisEnable} mat={me.Material?.Name}");
            PrintVmSummary(me.VmSimulation);
            PrintBaked(UExplorer.Export.NiagaraMotionBaker.Bake(asset, me.VmSimulation, true, me.Lifetime, System.Numerics.Vector3.Zero, 1f));
        }
        return true;
    }

    private static void PrintBaked(UExplorer.Export.NiagaraMotionBaker.BakedMotion? b)
    {
        if (b is null)
        {
            Console.WriteLine("  Baked: none (VM produced no particles; UE import falls back to module heuristics)");
            return;
        }
        Console.WriteLine($"  Baked: model={b.Model} life={b.Lifetime:F3}s rate={b.SpawnRate:F2}/s max={b.MaxParticles} samples={b.SampleCount} orbit={b.OrbitRadPerSec:F3}rad/s spawn={b.SpawnShape} center=({b.SpawnCenter[0]:F1},{b.SpawnCenter[1]:F1},{b.SpawnCenter[2]:F1}) size=({b.SpawnSize[0]:F1},{b.SpawnSize[1]:F1},{b.SpawnSize[2]:F1}) radius={b.SpawnRadius:F1} inner={b.SpawnInnerRadius:F1} height={b.SpawnHeight:F1}");
        var mp = b.MeanPosition;
        if (mp.Length > 0)
            Console.WriteLine($"  Baked mean pos age0=({mp[0][0]:F1},{mp[0][1]:F1},{mp[0][2]:F1}) age0.5=({mp[mp.Length / 2][0]:F1},{mp[mp.Length / 2][1]:F1},{mp[mp.Length / 2][2]:F1}) age1=({mp[^1][0]:F1},{mp[^1][1]:F1},{mp[^1][2]:F1}) totalAngle={(b.Angle.Length > 0 ? b.Angle[^1] : 0f):F2}rad");
        if (b.VelocityKeys.Length > 0)
            Console.WriteLine("  Baked velocity (cm/s): " + string.Join(" ", b.VelocityKeys.Where((_, i) => i % 3 == 0).Select(k => $"a{k[0]:F2}=({k[1]:F0},{k[2]:F0},{k[3]:F0})")));
    }

    private static void PrintVmSummary(NiagaraEmitterVmSimulation? vmSim)
    {
        if (vmSim is null)
        {
            Console.WriteLine("  VM: null");
            return;
        }
        foreach (var t in new[] { 0.1f, 0.5f, 1.0f })
        {
            if (vmSim.TrySimulate(t, out var parts) && parts.Length > 0)
            {
                var p0 = parts[0];
                Console.WriteLine($"  VM t={t:F1}s count={parts.Length} p0.pos=({p0.Position.X:F1},{p0.Position.Y:F1},{p0.Position.Z:F1}) p0.vel=({p0.Velocity.X:F1},{p0.Velocity.Y:F1},{p0.Velocity.Z:F1}) p0.scale=({p0.Scale.X:F2},{p0.Scale.Y:F2},{p0.Scale.Z:F2})");
            }
            else
            {
                Console.WriteLine($"  VM t={t:F1}s count=0");
            }
        }
    }

    private static bool RunInspectMaterial(IFileProvider prov, string packagePath)
    {
        if (!TryLoadAnyPackage(prov, packagePath, out var pkg) || pkg is null)
        {
            Console.Error.WriteLine($"[FAIL] Could not load package '{packagePath}'");
            return false;
        }
        var matObj = pkg.GetExports().OfType<UUnrealMaterial>().FirstOrDefault();
        if (matObj is null)
        {
            Console.Error.WriteLine($"[FAIL] No UUnrealMaterial in '{packagePath}'");
            return false;
        }

        var mat = new MaterialAsset(matObj);
        Console.WriteLine($"=== Material: {mat.Name} ({matObj.ExportType}) ===");
        Console.WriteLine($"Parent={mat.Parent?.Name ?? "<none>"} BlendMode={mat.BlendMode} ShadingModel={mat.ShadingModel} Domain={mat.MaterialDomain} TwoSided={mat.TwoSided} IsUnlit={mat.IsUnlit} Clip={mat.OpacityMaskClipValue:F3}");
        var exports = pkg.GetExports().ToArray();
        Console.WriteLine($"Exports={exports.Length}: {string.Join(", ", exports.Take(12).Select(e => $"{e.Name}:{e.ExportType}"))}");
        var exprCount = exports.Count(e => (e.ExportType ?? string.Empty).StartsWith("MaterialExpression", StringComparison.OrdinalIgnoreCase));
        var editorData = exports.FirstOrDefault(e => (e.ExportType ?? string.Empty).Contains("MaterialEditorOnlyData", StringComparison.OrdinalIgnoreCase));
        Console.WriteLine($"ExpressionExports={exprCount}; EditorOnlyData={(editorData is null ? "<none>" : editorData.ExportType)}");
        return true;
    }
}
